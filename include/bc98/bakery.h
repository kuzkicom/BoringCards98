// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include "bc98/card.h"
#include "bc98/catalog.h"

#include <cstdint>
#include <filesystem>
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

// Configure directory containing generated card art (cards/suits/, cards/courts/, cards/backs/).
// Calling this clears the decoded PNG asset cache so subsequent bake calls load from the directory.
void setBakeryAssetsDir(const std::filesystem::path& assetsDir);
std::filesystem::path bakeryAssetsDir();

// Returns the number of raster PNG card art assets currently loaded from disk (suits + courts + backs).
std::size_t loadedBakeryRasterCount();

// Rasterize a crisp 2x-DPI (160x224) boring card back (loads raster PNG for generic backs).
RgbaImage bakeCardBack(BackStyle style);

// Rasterize a crisp 2x-DPI (160x224) boring card face (uses raster PNG suits, courts, Ace of Spades, Jokers).
RgbaImage bakeCardFace(Card card, FaceStyle style);

// Rasterize a subtle 160x224 empty slot / pile placeholder marker.
RgbaImage bakeEmptySlot(std::uint8_t variant = 0);

// Rasterize a strictly seamless 256x256 periodic felt / desk surface tile.
RgbaImage bakeFeltTile(FeltStyle style);

} // namespace bc98
