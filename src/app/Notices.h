#pragma once

#include "devices/CardSettings.h"
#include <string>
#include <vector>

namespace spritz::app
{
/** What the bar under the top of the window says about the sound card and an interrupted set. Only words, so that
    its rules can be tested. */
struct Notice
{
    enum class Does { goOn, endSet, useUsualCard, openSettings };
    struct Choice { std::string name; Does does; };

    std::string text;                           // empty: there is nothing to say
    std::vector<Choice> choices;
};

struct Situation
{
    devices::CardStatus card;
    std::string usualCard;                      // the one that the system uses now
    bool isInterrupted = false;                 // a set that stood when the program ended waits
    std::string track;                          // that it would go on with
};

Notice noticeFor (const Situation&);
}
