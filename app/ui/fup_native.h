#ifndef FUP_NATIVE_H
#define FUP_NATIVE_H

#include "../mac_effects.h"

/// Kit-facing view of the single native macOS layer (app/mac_effects.{h,mm}): system accessibility
/// switches and the system accent color. These are forwarders, there is no second native
/// implementation. On every platform but macOS they are inline no-ops that report "not set", so
/// the kit falls back to its own tokens.
namespace fup_native {

using mac_effects::accentColor;
using mac_effects::increaseContrast;
using mac_effects::observeAccessibility;
using mac_effects::reduceMotion;
using mac_effects::reduceTransparency;

} // namespace fup_native

#endif // FUP_NATIVE_H
