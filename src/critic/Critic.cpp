#include "critic/Critic.h"
#include "critic/Score.h"
#include <algorithm>

namespace spritz::critic
{
bool Report::hasFault() const
{
    return std::any_of (findings.begin(), findings.end(), [] (auto& f) { return f.level == Finding::Level::fault && ! f.isIntended; });
}

Result<Audition> audition (const AuditionRequest& request, const Sources& sources, const std::function<bool (double)>& keepGoing)
{
    const auto scene = renderScene (request, sources, keepGoing);
    if (! scene) return scene.error();
    if (keepGoing && ! keepGoing (0.95)) return Error { "canceled" };

    const Evidence evidence (**scene);
    const auto all = judge (evidence);

    Audition result;
    result.report.mix = request.spot.mix;
    for (const auto& j : all) result.report.findings.push_back (j.finding);
    result.report.score = scoreOf (all);
    result.report.energyPerBar = energyOf (evidence.heard);
    result.timeline = (*scene)->compiled.timeline;
    result.firstBar = (*scene)->firstBeat / 4.0;
    if (request.keepAudio) result.audio = std::move ((*scene)->sound);
    if (keepGoing) keepGoing (1);
    return result;
}
}
