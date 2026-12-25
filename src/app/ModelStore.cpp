#include "ModelStore.h"
#include "app/clients/ConfigFile.h"
#include <algorithm>
#include <juce_events/juce_events.h>
#include <map>
#include <mutex>

namespace spritz::app
{
namespace fs = std::filesystem;
using State = ui::ModelInfo::State;

namespace
{
juce::String toJuce (const std::string& s)      { return juce::String::fromUTF8 (s.data(), (int) s.size()); }

std::int64_t sizeOf (const std::string& path)
{
    std::error_code error;
    const auto size = fs::file_size (toPath (path), error);
    return error ? 0 : (std::int64_t) size;
}
}

std::int64_t ModelPack::bytes() const
{
    std::int64_t sum = 0;
    for (auto& f : files) sum += f.bytes;
    return sum;
}

std::vector<ModelPack> offeredModels()
{
    std::vector<ModelPack> packs { { "stems", "Stems", "Takes vocals, melody, bass and drums of any track apart", {} },
                                   { "beats", "Beats and keys", "Finds beats, bars and keys more surely, also in live recordings", {} } };
    for (auto& f : analysis::modelFiles())
        if (f.isOffered) packs[f.set == analysis::ModelSet::spleeter ? 0 : 1].files.push_back (f);
    std::erase_if (packs, [] (auto& p) { return p.files.empty(); });
    return packs;
}

//==============================================================================
struct ModelStore::Impl final : private juce::Thread, private juce::AsyncUpdater
{
    Impl (ModelStore& o, std::string f, std::string a, std::vector<ModelPack> p)
        : Thread ("Model downloads"), owner (o), folder (std::move (f)), address (std::move (a)), packs (std::move (p))
    {
        for (auto& pack : packs) states[pack.id].state = isComplete (pack) ? State::ready : State::absent;
    }

    ~Impl() override
    {
        cancelPendingUpdate();
        signalThreadShouldExit();
        notify();
        stopThread (20000);
    }

    struct Entry { State state = State::absent; std::string problem; bool isWanted = false; };

    ModelStore& owner;
    const std::string folder, address;
    const std::vector<ModelPack> packs;
    mutable std::mutex mutex;                   // of what follows
    std::map<std::string, Entry> states;
    std::vector<std::string> ready;             // not told yet

    bool isComplete (const ModelPack& p) const  { return std::all_of (p.files.begin(), p.files.end(), [this] (auto& f) { return analysis::isPresent (folder, f); }); }
    std::string partOf (const analysis::ModelFile& f) const { return analysis::pathOf (folder, f.name) + ".part"; }

    std::int64_t arrived (const ModelPack& p) const
    {
        std::int64_t sum = 0;
        for (auto& f : p.files) sum += analysis::isPresent (folder, f) ? f.bytes : sizeOf (partOf (f));
        return sum;
    }

    void want (const std::string& id, bool isWantedNow)
    {
        {
            const std::scoped_lock hold (mutex);
            const auto found = states.find (id);
            if (found == states.end() || found->second.state == State::ready) return;
            found->second = { isWantedNow ? State::downloading : State::absent, {}, isWantedNow };
        }
        if (isWantedNow && ! isThreadRunning()) startThread();
        notify();
    }

    bool isWanted (const std::string& id) const
    {
        const std::scoped_lock hold (mutex);
        return ! threadShouldExit() && states.at (id).isWanted;
    }

    void show (const std::string& id, State state)
    {
        const std::scoped_lock hold (mutex);
        if (states.at (id).isWanted) states.at (id).state = state;
    }

    void finish (const std::string& id, State state, std::string problem = {})
    {
        const std::scoped_lock hold (mutex);
        auto& entry = states.at (id);
        if (! entry.isWanted) return;
        entry = { state, std::move (problem), false };
        if (state != State::ready) return;
        ready.push_back (id);
        triggerAsyncUpdate();
    }

    void run() override
    {
        while (! threadShouldExit())
        {
            const auto next = std::find_if (packs.begin(), packs.end(), [this] (auto& p) { return isWanted (p.id); });
            if (next == packs.end()) { wait (-1); continue; }
            fetch (*next);
        }
    }

    void fetch (const ModelPack& pack)
    {
        std::error_code error;
        fs::create_directories (toPath (folder), error);
        const auto missing = (std::uintmax_t) std::max<std::int64_t> (0, pack.bytes() - arrived (pack));
        if (const auto space = fs::space (toPath (folder), error); ! error && space.available < missing + 200'000'000u)
            return finish (pack.id, State::failed, "There isn't enough room on the disk");

        for (auto& f : pack.files)
        {
            if (analysis::isPresent (folder, f)) continue;
            show (pack.id, State::downloading);
            const auto problem = fetch (pack.id, f);
            if (! isWanted (pack.id)) return;
            if (! problem.empty()) return finish (pack.id, State::failed, problem);
        }
        finish (pack.id, State::ready);
    }

    /** Returns what went wrong. */
    std::string fetch (const std::string& id, const analysis::ModelFile& f)
    {
        const auto part = partOf (f);
        if (sizeOf (part) < f.bytes)
        {
            juce::ChildProcess curl;
            const juce::StringArray command { "curl", "--location", "--fail", "--silent", "--show-error", "--retry", "3", "--connect-timeout", "20", "--speed-limit", "1", "--speed-time", "60",
                                              "--continue-at", "-", "--output", toJuce (part), toJuce (address + std::string (f.name)) };
            if (! curl.start (command, juce::ChildProcess::wantStdErr)) return "curl, which does the downloading, isn't installed";
            while (curl.isRunning())
            {
                if (! isWanted (id)) { curl.kill(); return {}; }
                wait (100);
            }
            if (curl.getExitCode() != 0)
            {
                const auto said = curl.readAllProcessOutput().trim().fromLastOccurrenceOf ("curl: ", false, false);
                return "The download failed: " + (said.isEmpty() ? juce::String ("no connection") : said).toStdString();
            }
        }

        show (id, State::checking);
        std::error_code error;
        if (! analysis::verify (part, f))
        {
            fs::remove (toPath (part), error);
            return "What arrived isn't the file that was expected";
        }
        fs::rename (toPath (part), toPath (analysis::pathOf (folder, f.name)), error);
        return error ? "It can't be stored: " + error.message() : std::string();
    }

    void handleAsyncUpdate() override
    {
        std::vector<std::string> told;
        {
            const std::scoped_lock hold (mutex);
            told = std::exchange (ready, {});
        }
        for (auto& id : told) if (owner.onReady) owner.onReady (id);
    }
};

ModelStore::ModelStore (std::string folder, std::string address, std::vector<ModelPack> packs)
    : impl (std::make_unique<Impl> (*this, std::move (folder), std::move (address), std::move (packs))) {}
ModelStore::~ModelStore() = default;

void ModelStore::download (const std::string& id)       { impl->want (id, true); }
void ModelStore::cancel (const std::string& id)         { impl->want (id, false); }

std::vector<ui::ModelInfo> ModelStore::list() const
{
    std::vector<ui::ModelInfo> result;
    const std::scoped_lock hold (impl->mutex);
    for (auto& p : impl->packs)
    {
        const auto& entry = impl->states.at (p.id);
        ui::ModelInfo info { p.id, p.name, p.what, p.bytes(), entry.state, 0, entry.problem };
        if (entry.state == State::downloading) info.progress = info.bytes > 0 ? (float) ((double) impl->arrived (p) / (double) info.bytes) : 0.0f;
        result.push_back (std::move (info));
    }
    return result;
}
}
