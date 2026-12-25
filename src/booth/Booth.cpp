#include "booth/Booth.h"
#include "booth/Deck.h"
#include "booth/Knobs.h"
#include "booth/TempoSource.h"
#include <algorithm>
#include <chrono>
#include <mutex>

namespace spritz::booth
{
struct Booth::Impl
{
    Impl (Booth& b, engine::Engine& e, Loader l, const TrackSource* tracks) : booth (b), desk (e, tracks), loader (std::move (l))
    {
        for (int i = 0; i < std::clamp (e.config().decks, 1, engine::maxDecks); ++i) desk.decks.push_back (std::make_unique<Deck> (desk, i));
        desk.knobs = std::make_unique<Knobs> (desk);

        // Whoever is called may well press something, so the lock has to be free by then.
        desk.announceTaken = [this] (int deck) { desk.afterwards.push_back ([this, deck] { if (booth.onTaken) booth.onTaken (deck); }); };
        desk.announceEdit = [this] (const TrackRef& t) { desk.afterwards.push_back ([this, t] { if (booth.onTrackEdited) booth.onTrackEdited (*t); }); };
        desk.beatsUntilPlanned = [this] (int deck) { return booth.beatsUntilPlanned ? booth.beatsUntilPlanned (deck) : 1.0e9; };
    }

    void refresh()
    {
        desk.seconds = clock ? (double) clock() * 1.0e-9 : std::chrono::duration<double> (std::chrono::steady_clock::now().time_since_epoch()).count();
        desk.link.refresh();
        for (auto& d : desk.decks) d->refresh();
    }

    /** Does something with an up-to-date picture under the lock, and then makes the calls that came of it. */
    template <typename Action>
    auto locked (Action action)
    {
        std::vector<std::function<void()>> calls;
        const auto run = [&]
        {
            const std::lock_guard guard (lock);
            refresh();

            if constexpr (std::is_void_v<decltype (action())>)
            {
                action();
                calls.swap (desk.afterwards);
            }
            else
            {
                auto result = action();
                calls.swap (desk.afterwards);
                return result;
            }
        };
        const auto callAll = [&] { for (auto& c : calls) c(); };

        if constexpr (std::is_void_v<decltype (action())>)
        {
            run();
            callAll();
        }
        else
        {
            auto result = run();
            callAll();
            return result;
        }
    }

    /** The same for one deck, if there is one with this number. */
    template <typename Action>
    auto onDeck (int deck, Action action)
    {
        return locked ([&]
        {
            using Result = decltype (action (*desk.decks.front()));
            const bool exists = deck >= 0 && deck < (int) desk.decks.size();
            if constexpr (std::is_void_v<Result>)   { if (exists) action (*desk.decks[(std::size_t) deck]); }
            else                                    return exists ? action (*desk.decks[(std::size_t) deck]) : Result {};
        });
    }

    LoadResult load (int deck, LoadRequest request)
    {
        if (request.track == nullptr) return LoadResult::notFound;
        const auto accepted = onDeck (deck, [&] (Deck& d) { return d.beginLoading (std::move (request)); });
        if (! accepted) return LoadResult::deckIsPlaying;

        if (! loader)
        {
            mailbox->put ({ deck, *accepted, { nullptr, "There is nothing that could load it", {} } });
            return LoadResult::started;
        }

        loader (accepted->track, [box = mailbox, deck, request = *accepted, rate = desk.link.sampleRate()] (Result<AssetRef> sound)
        {
            Loaded loaded;
            if (! sound)
            {
                loaded.problem = sound.error().message;
            }
            else if (*sound != nullptr)
            {
                loaded.asset = *sound;
                loaded.ends = endsOf (*loaded.asset, gridOf (*request.track), rate);
            }
            box->put ({ deck, request, std::move (loaded) });
        });
        return LoadResult::started;
    }

    void finishLoads()
    {
        for (auto& letter : mailbox->takeAll()) desk.decks[(std::size_t) letter.deck]->finishLoading (letter.request, letter.loaded);
    }

    Booth& booth;
    std::mutex lock;
    std::function<std::uint64_t()> clock;
    Desk desk;
    TempoSource source;
    const Loader loader;
    std::shared_ptr<Mailbox> mailbox = std::make_shared<Mailbox>();
};

Booth::Booth (engine::Engine& e, Loader l, const TrackSource* tracks) : impl (std::make_unique<Impl> (*this, e, std::move (l), tracks)) {}
Booth::~Booth() = default;

void Booth::setSettings (const Settings& s)
{
    impl->locked ([&]
    {
        impl->desk.settings = s;
        if (! (s.snapBeats > 0)) impl->desk.settings.snapBeats = 1;
    });
}

Settings Booth::settings() const                        { return impl->locked ([&] { return impl->desk.settings; }); }

void Booth::setLatency (double seconds, std::function<std::uint64_t()> clockNs)
{
    impl->locked ([&]
    {
        impl->clock = clockNs;
        impl->desk.link.setLatency (seconds, std::move (clockNs));
    });
}

//==============================================================================
bool Booth::press (int deck, Button b, int argument, Hand hand)
{
    return impl->onDeck (deck, [&] (Deck& d) { return Knobs::has (b) ? impl->desk.knobs->press (deck, b, argument, hand) : d.press (b, argument, hand); });
}

void Booth::release (int deck, Button b, int argument, Hand hand)
{
    impl->onDeck (deck, [&] (Deck& d)
    {
        if (Knobs::has (b)) impl->desk.knobs->release (deck, b, argument, hand);
        else                d.release (b, argument, hand);
    });
}

void Booth::releaseAll()
{
    impl->locked ([&]
    {
        for (auto& d : impl->desk.decks) d->releaseAll();
        impl->desk.knobs->releaseAll();
    });
}

Booth::LoadResult Booth::load (int deck, TrackRef track, bool evenIfPlaying, Hand hand)
{
    LoadRequest request;
    request.track = std::move (track);
    request.hand = hand;
    request.evenIfPlaying = evenIfPlaying;
    return impl->load (deck, std::move (request));
}

void Booth::eject (int deck, Hand hand)
{
    auto last = impl->onDeck (deck, [&] (Deck& d) -> std::optional<LoadRequest>
    {
        if (d.currentTrack() == nullptr) return d.lastRequest();
        d.eject (hand);
        return std::nullopt;
    });

    if (! last) return;
    last->hand = hand;
    impl->load (deck, std::move (*last));
}

void Booth::copyDeck (int from, int to, Hand hand)
{
    LoadRequest request;
    AssetRef sound;
    if (from == to) return;

    impl->onDeck (from, [&] (Deck& d)
    {
        request.track = d.currentTrack();
        sound = d.sound();
    });

    request.hand = hand;
    request.doubleOf = from;
    if (request.track == nullptr) return;

    if (sound == nullptr)
    {
        impl->load (to, std::move (request));
        return;
    }

    impl->onDeck (to, [&] (Deck& d)
    {
        if (const auto accepted = d.beginLoading (request))
            d.finishLoading (*accepted, { sound, {}, endsOf (*sound, gridOf (*request.track), impl->desk.link.sampleRate()) });
    });
}

void Booth::updateTrack (const TrackRef& t)
{
    impl->locked ([&] { for (auto& d : impl->desk.decks) d->updateTrack (t); });
}

void Booth::replaceSound (TrackId id, AssetRef sound)
{
    if (sound == nullptr) return;
    impl->locked ([&]
    {
        impl->desk.link.engine.replaceAsset ((std::uint64_t) id, sound);
        for (auto& d : impl->desk.decks)
            if (d->currentTrack() != nullptr && d->currentTrack()->id == id) d->replaceSound (sound);
    });
}

void Booth::undoCueEdit (int deck)                      { impl->onDeck (deck, [] (Deck& d) { d.undoCueEdit(); }); }

//==============================================================================
bool Booth::set (engine::ParamId p, float value, Hand hand)     { return impl->locked ([&] { return impl->desk.knobs->set (p, value, hand); }); }
void Booth::letGo (engine::ParamId p, Hand hand)                { impl->locked ([&] { impl->desk.knobs->letGo (p, hand); }); }

void Booth::letGoOfAll()
{
    impl->locked ([&] { impl->desk.knobs->letGoOfAll(); });
    letGoOfTempo();
}

void Booth::letGoOfTempo()
{
    impl->locked ([&]
    {
        impl->desk.tempoHeldBy.reset();
        if (impl->desk.link.snapshot().tempoIsTaken) impl->desk.link.releaseTempo();
    });
}

bool Booth::setFilter (int deck, float position, Hand hand)     { return impl->onDeck (deck, [&] (Deck&) { return impl->desk.knobs->setFilter (deck, position, hand); }); }
float Booth::filter (int deck) const                            { return impl->onDeck (deck, [&] (Deck&) { return impl->desk.knobs->filter (deck); }); }
bool Booth::setTempo (int deck, double rate, Hand hand)         { return impl->onDeck (deck, [&] (Deck& d) { return d.setTempo (rate, hand); }); }
void Booth::setTempoRange (int deck, float range)               { impl->onDeck (deck, [&] (Deck& d) { d.setTempoRange (range); }); }
void Booth::giveTempo (int deck)                                { impl->onDeck (deck, [&] (Deck&) { impl->source.choose (deck); }); }

bool Booth::seek (int deck, double seconds, Hand hand)          { return impl->onDeck (deck, [&] (Deck& d) { return d.seek (seconds, hand); }); }
bool Booth::nudge (int deck, double beats, Hand hand)           { return impl->onDeck (deck, [&] (Deck& d) { return d.nudge (beats, hand); }); }
void Booth::scratch (int deck, float rate)                      { impl->onDeck (deck, [&] (Deck& d) { d.scratch (rate, Hand::person); }); }
void Booth::endScratch (int deck)                               { impl->onDeck (deck, [] (Deck& d) { d.endScratch(); }); }
bool Booth::takeDeck (int deck, Hand hand)                      { return impl->onDeck (deck, [&] (Deck& d) { return d.take (hand); }); }

bool Booth::setLoop (int deck, double startBeat, double beats, Hand hand)
{
    return impl->onDeck (deck, [&] (Deck& d) { return d.setLoop (startBeat, beats, hand); });
}

void Booth::giveBack (int deck)
{
    impl->onDeck (deck, [&] (Deck& d)
    {
        d.giveBack();
        impl->desk.knobs->letGoOfLoaded (deck);
    });
}

DeckStatus Booth::status (int deck) const                       { return impl->onDeck (deck, [] (Deck& d) { return d.status(); }); }

void Booth::tick()
{
    impl->locked ([&]
    {
        impl->finishLoads();
        for (auto& d : impl->desk.decks) d->tick();
        impl->source.update (impl->desk.decks);
    });
}
}
