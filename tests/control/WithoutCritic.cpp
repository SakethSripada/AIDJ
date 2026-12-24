#include "critic/Critic.h"
#include <algorithm>

bool aidj::critic::Report::hasFault() const
{
    return std::any_of (findings.begin(), findings.end(), [] (auto& f) { return f.level == Finding::Level::fault && ! f.isIntended; });
}
