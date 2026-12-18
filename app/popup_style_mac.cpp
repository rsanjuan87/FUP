#include "popup_style.h"

#ifdef Q_OS_MAC

#include <CoreFoundation/CoreFoundation.h>

// Reads the "Reduce motion" accessibility switch from the preferences domain it lives in.
// This avoids Objective-C++ (NSWorkspace.accessibilityDisplayShouldReduceMotion).
bool popupStyleMacReducedMotion()
{
    const CFStringRef key = CFSTR("reduceMotion");
    const CFStringRef domain = CFSTR("com.apple.universalaccess");
    Boolean valid = false;
    const Boolean value = CFPreferencesGetAppBooleanValue(key, domain, &valid);
    return valid && value;
}

#endif
