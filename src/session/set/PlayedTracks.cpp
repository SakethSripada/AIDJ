#include "PlayedTracks.h"
#include <algorithm>

namespace spritz::session
{
namespace
{
constexpr float audible = 0.003f;               // -50 dB, after the fader
constexpr double enough = 30;                   // seconds
}

void PlayedTracks::conclude (Heard& heard, const TrackSource& tracks, const std::string& set, std::vector<library::Played>& played)
{
    if (heard.track != 0)
    {
        const auto track = tracks.find ((TrackId) heard.track);
        const double needed = track != nullptr && track->seconds > 0 ? std::min (enough, track->seconds / 2) : enough;
        if (heard.seconds >= needed)
        {
            library::Played p;
            p.track = (TrackId) heard.track;
            p.at = heard.since;
            p.secondsHeard = heard.seconds;
            p.set = set;
            if (track != nullptr) { p.artist = track->artist; p.title = track->title; }
            played.push_back (std::move (p));
        }
    }
    heard = {};
}

std::vector<library::Played> PlayedTracks::look (const engine::Snapshot& s, const TrackSource& tracks, std::int64_t now, const std::string& set)
{
    std::vector<library::Played> played;
    const double passed = std::clamp ((double) (s.frame - lastFrame) / sampleRate, 0.0, 5.0);
    lastFrame = s.frame;

    for (std::size_t d = 0; d < decks.size(); ++d)
    {
        auto& heard = decks[d];
        const auto& deck = s.decks[d];
        if (deck.track != heard.track)
        {
            conclude (heard, tracks, set, played);
            heard.track = deck.track;
        }

        if (deck.track == 0 || ! deck.isPlaying || std::max (deck.peak[0], deck.peak[1]) < audible) continue;
        if (heard.seconds == 0) heard.since = now;
        heard.seconds += passed;
    }

    return played;
}

std::vector<library::Played> PlayedTracks::finish (const TrackSource& tracks, const std::string& set)
{
    std::vector<library::Played> played;
    for (auto& heard : decks) conclude (heard, tracks, set, played);
    return played;
}
}
