#include "Motion.h"

#if __APPLE__
 #include <objc/message.h>
 #include <objc/runtime.h>
#elif _WIN32
 #define NOMINMAX
 #include <windows.h>
#endif

namespace spritz::ui::motion
{
bool isReducedBySystem()
{
   #if __APPLE__
    // Through the runtime, so that this one question needs no file in another language.
    using Get = id (*) (id, SEL);
    using Ask = BOOL (*) (id, SEL);
    const auto workspace = reinterpret_cast<Get> (objc_msgSend) (reinterpret_cast<id> (objc_getClass ("NSWorkspace")), sel_registerName ("sharedWorkspace"));
    return reinterpret_cast<Ask> (objc_msgSend) (workspace, sel_registerName ("accessibilityDisplayShouldReduceMotion")) != NO;
   #elif _WIN32
    BOOL areAnimationsOn = TRUE;
    return SystemParametersInfoW (SPI_GETCLIENTAREAANIMATION, 0, &areAnimationsOn, 0) && ! areAnimationsOn;
   #else
    return false;
   #endif
}

void apply (Setting s)      { isReduced = s == Setting::reduced || (s == Setting::system && isReducedBySystem()); }
}
