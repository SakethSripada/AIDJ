#include "TitleBar.h"
#import <AppKit/AppKit.h>

namespace spritz::app
{
void matchTitleBar (juce::Component& window, juce::Colour color)
{
    auto* peer = window.getPeer();
    if (peer == nullptr) return;
    NSWindow* native = [(__bridge NSView*) peer->getNativeHandle() window];
    native.appearance = [NSAppearance appearanceNamed: NSAppearanceNameDarkAqua];
    native.titlebarAppearsTransparent = YES;
    native.backgroundColor = [NSColor colorWithSRGBRed: color.getFloatRed() green: color.getFloatGreen() blue: color.getFloatBlue() alpha: 1.0];
}
}
