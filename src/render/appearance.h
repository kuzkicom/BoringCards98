// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include "bc98/catalog.h"
#include <nuski/ui/ui_context.h>

namespace bc98::desktop {
// Read the active window's ink and paper, including uncommitted previews.
// Keep one source of truth for every widget and its cached artwork.
inline bool isDark(const nuski::ui::UiContext& c) {
    return c.theme.text.g > c.theme.surface.g;
}

inline nuski::gfx::Rgba8 feltTint(const nuski::ui::UiContext& c, FeltStyle felt) {
    if (isDark(c)) {
        // Leave enough grain in the darker fabrics. The blue channel keeps
        // the default baize a cool bottle green under the dimmer light.
        if (felt == FeltStyle::ClassicGreenBaize) return {145,164,185,255};
        if (felt >= FeltStyle::DesktopTeal98 && felt < FeltStyle::PacificBlue) return {120,130,149,255};
        return {156,161,181,255};
    }
    return felt == FeltStyle::ClassicGreenBaize ? nuski::gfx::Rgba8{220,233,255,255}
                                               : nuski::gfx::Rgba8{255,255,255,255};
}
} // namespace bc98::desktop
