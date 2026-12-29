// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include "bc98/bakery.h"
#include <memory>
#include <string_view>

namespace bc98::detail {

RgbaImage filterPlate(const RgbaImage& source, unsigned width, unsigned height);

struct Color {
    std::uint8_t r;
    std::uint8_t g;
    std::uint8_t b;
    std::uint8_t a;
};

constexpr Color rgb(std::uint8_t r, std::uint8_t g, std::uint8_t b, std::uint8_t a = 255) noexcept {
    return {r, g, b, a};
}

enum class PipMode : std::uint8_t { Solid, Outline, Dithered };

enum class BlitFilter : std::uint8_t {
    None = 0,
    TintMultiply = 1,
    RecolorMask = 2,
    Monochrome = 3,
    HalftoneDither = 4,
    DarkInvert = 5,
};

struct BlitOptions {
    BlitFilter filter{BlitFilter::None};
    Color tint{255, 255, 255, 255};
    Color bgColor{255, 255, 255, 255};
    bool rot180{false};
};

struct FitRect {
    int x;
    int y;
    int w;
    int h;
};

RgbaImage makeImage(unsigned w, unsigned h, Color fill);
void setPixel(RgbaImage& img, int x, int y, Color c) noexcept;
float hashFloat2D(int x, int y, std::uint32_t seed) noexcept;
void strokeRoundedRect(RgbaImage& img, float x, float y, float w, float h, float r, float t, Color c) noexcept;
Color shadeColor(Color c, int delta) noexcept;
void blendPixel(RgbaImage& img, int x, int y, Color c) noexcept;
std::uint32_t hash2D(int x, int y, std::uint32_t seed) noexcept;
void fillRect(RgbaImage& img, int x, int y, int w, int h, Color c) noexcept;
void strokeRect(RgbaImage& img, int x, int y, int w, int h, int t, Color c) noexcept;
void fillRoundedRect(RgbaImage& img, float x, float y, float w, float h, float r, Color c) noexcept;
void fillCircle(RgbaImage& img, float cx, float cy, float r, Color c) noexcept;
void strokeCircle(RgbaImage& img, float cx, float cy, float r, float t, Color c) noexcept;
void drawLine(RgbaImage& img, float ax, float ay, float bx, float by, float t, Color c) noexcept;
void finalizeCardFrame(RgbaImage& img, Color border, float borderThick, float inset, float cornerR) noexcept;
void compositeCornerMirrored(RgbaImage& dst, const RgbaImage& corner) noexcept;
void drawSuitPip(RgbaImage& img, Suit suit, float cx, float cy, float radius, Color c, PipMode mode, bool flipY);
void drawTextCentered(RgbaImage& img, float cx, float cy, std::string_view text, float pxSize, Color c, int maxWidth);
void drawCondensedTen(RgbaImage& img, float cx, float cy, float pxSize, float condenseX, int maxWidth, Color c);
std::string_view rankLabel(std::uint8_t rank) noexcept;
std::string_view rankWord(std::uint8_t rank) noexcept;
std::string_view suitWord(Suit suit) noexcept;
std::string_view suitLetter(Suit suit) noexcept;
std::shared_ptr<const RgbaImage> loadBakeryRaster(std::string_view relativePath);
FitRect computeFitRect(unsigned srcW, unsigned srcH, int frameX, int frameY, int frameW, int frameH) noexcept;
void blitImageResized(RgbaImage& dst, const RgbaImage& src, int dstX, int dstY,
                      int dstW, int dstH, const BlitOptions& opts) noexcept;

} // namespace bc98::detail
