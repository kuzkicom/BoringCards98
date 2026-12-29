// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include "bc98/bakery.h"
#include "render/appearance.h"
#include <nuski/ui/ui_context.h>

#include <algorithm>
#include <cmath>

namespace bc98 {

// Copies in multi-deck games share the same ink. An invalid card requests
// the common back. Reserve a texel of bleed for rotation and fractional DPI.
inline std::optional<nuski::gfx::AtlasRegion> cardSprite(
        nuski::ui::UiContext& c, Card card, FaceStyle face, BackStyle back, unsigned w, unsigned h,
        bool band = false) {
    const auto id = card.valid() ? (band ? "band:" : "face:") + std::to_string(static_cast<int>(face)) +
                                   ":" + std::to_string(card.faceId())
                                 : "back:" + std::to_string(static_cast<int>(back));
    const bool dark = desktop::isDark(c);
    const auto key = (dark ? "bc98:night:" : "bc98:print:") + id + ":" + std::to_string(w) + "x" + std::to_string(h);
    auto region = c.sprites.find(key);
    if (!region) {
        const auto plate = !card.valid() ? printCardBack(back, w, h, dark)
                         : band ? printCardBand(card, face, w, h, dark) : printCardFace(card, face, w, h, dark);
        if (plate.pixels.empty()) return {};
        nuski::gfx::Image sprite{w + 2, h + 2, std::vector<std::uint8_t>((w + 2) * (h + 2) * 4)};
        for (unsigned y = 0; y < h + 2; ++y) {
            const auto* src = plate.pixels.data() + (std::clamp(y, 1u, h) - 1) * w * 4;
            auto* dst = sprite.pixels.data() + y * (w + 2) * 4;
            std::copy_n(src, 4, dst);
            std::copy_n(src, w * 4, dst + 4);
            std::copy_n(src + (w - 1) * 4, 4, dst + (w + 1) * 4);
        }
        region = c.sprites.get(key, sprite);
    }
    if (region) {
        ++region->rect.x;
        ++region->rect.y;
        region->rect.width -= 2;
        region->rect.height -= 2;
    }
    return region;
}

} // namespace bc98
