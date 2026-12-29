// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include "bc98/card.h"
#include "bc98/catalog.h"

#include <array>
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
    static constexpr unsigned kCardWidth = 200;
    static constexpr unsigned kCardHeight = 280;
    static constexpr unsigned kTableWidth = 960;
    static constexpr unsigned kTableHeight = 540;
    static constexpr unsigned kCursorSize = 64;
};

// Configure directory containing generated card & table art (cards/suits/, cards/courts/, cards/backs/, tables/).
// Calling this clears the decoded PNG asset cache so subsequent bake calls load from the directory.
void setBakeryAssetsDir(const std::filesystem::path& assetsDir);
std::filesystem::path bakeryAssetsDir();

// Optional override path for the TrueType bold font used on card indices and slot labels.
void setBakeryFontPath(const std::filesystem::path& fontPath);
std::filesystem::path bakeryFontPath();

// Returns the number of raster PNG assets currently loaded from disk (suits + courts + backs + tables).
std::size_t loadedBakeryRasterCount();

// Rasterize a crisp 200x280 boring card back (loads raster PNG for generic backs).
RgbaImage bakeCardBack(BackStyle style);

// Rasterize a crisp 200x280 card face (TrueType corner indices + raster PNG suits, courts, Ace of Spades, Jokers).
RgbaImage bakeCardFace(Card card, FaceStyle style);

// Print to the actual device grid. These opaque plates are clipped and
// edged once by Nuski's rounded sprite, including during flips and drags.
RgbaImage printCardBand(Card card, FaceStyle style, unsigned width, unsigned height, bool dark = false);
RgbaImage printCardFace(Card card, FaceStyle style, unsigned width, unsigned height, bool dark = false);
RgbaImage printCardBack(BackStyle style, unsigned width, unsigned height, bool dark = false);

// Rasterize a clean 200x280 recessed empty card slot marker (TrueType A/K/FREE).
RgbaImage bakeEmptySlot(std::uint8_t variant = 0);

std::array<std::uint8_t, 3> feltSwatch(FeltStyle style);

// Rasterize a seamless 960x540 photo or matte table surface.
RgbaImage bakeFeltTile(FeltStyle style);

// Rasterize a crisp 64x64 boring real-life mouse cursor sprite and return its active hotspot in sprite pixels.
RgbaImage bakeCursorSprite(CursorStyle style, int& outHotspotX, int& outHotspotY);

} // namespace bc98
