// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include "bc98/card.h"
#include "bc98/catalog.h"

#include <cstdint>
#include <vector>

namespace bc98 {

struct RgbaImage {
    unsigned width{0};
    unsigned height{0};
    // Straight-alpha RGBA8, top-down tightly packed (width * height * 4 bytes).
    std::vector<std::uint8_t> pixels;
};

struct CardMetrics {
    static constexpr unsigned kCardWidth = 160;
    static constexpr unsigned kCardHeight = 224;
    static constexpr unsigned kFeltTileSize = 256;
};

// Procedurally rasterize a crisp 2x-DPI (160x224) super-boring card back.
RgbaImage bakeCardBack(BackStyle style);

// Procedurally rasterize a crisp 2x-DPI (160x224) super-boring card face.
RgbaImage bakeCardFace(Card card, FaceStyle style);

// Procedurally rasterize a subtle 160x224 empty slot / pile placeholder marker.
RgbaImage bakeEmptySlot(std::uint8_t variant = 0);

// Procedurally rasterize a strictly seamless 256x256 periodic felt / desk surface tile.
RgbaImage bakeFeltTile(FeltStyle style);

} // namespace bc98
