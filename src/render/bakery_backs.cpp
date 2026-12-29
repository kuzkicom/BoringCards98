// SPDX-License-Identifier: GPL-3.0-only
#include "bc98/bakery.h"

#include <array>
#include <cmath>
#include <cstdint>
#include <memory>
#include <string_view>

namespace bc98::detail {

struct Color {
    std::uint8_t r;
    std::uint8_t g;
    std::uint8_t b;
    std::uint8_t a;
};

constexpr Color rgb(std::uint8_t r, std::uint8_t g, std::uint8_t b, std::uint8_t a = 255) noexcept {
    return {r, g, b, a};
}

enum class TextAlign : std::uint8_t { Left, Center, Right };

enum class BlitFilter : std::uint8_t {
    None = 0,
    TintMultiply = 1,
    RecolorMask = 2,
    PhotocopyMono = 3,
    DotMatrixDither = 4,
    MicroficheNeg = 5,
};

struct BlitOptions {
    BlitFilter filter{BlitFilter::None};
    Color tint{255, 255, 255, 255};
    Color bgColor{255, 255, 255, 255};
    bool rot180{false};
};

RgbaImage makeImage(unsigned w, unsigned h, Color fill);
Color lerpColor(Color a, Color b, float t) noexcept;
Color shadeColor(Color c, int delta) noexcept;
void blendPixel(RgbaImage& img, int x, int y, Color c) noexcept;
std::uint32_t hash2D(int x, int y, std::uint32_t seed) noexcept;
float hashFloat2D(int x, int y, std::uint32_t seed) noexcept;
void fillRect(RgbaImage& img, int x, int y, int w, int h, Color c) noexcept;
void strokeRect(RgbaImage& img, int x, int y, int w, int h, int t, Color c) noexcept;
void fillRoundedRect(RgbaImage& img, float x, float y, float w, float h, float r, Color c) noexcept;
void strokeRoundedRect(RgbaImage& img, float x, float y, float w, float h, float r, float t, Color c) noexcept;
void fillCircle(RgbaImage& img, float cx, float cy, float r, Color c) noexcept;
void strokeCircle(RgbaImage& img, float cx, float cy, float r, float t, Color c) noexcept;
void drawLine(RgbaImage& img, float ax, float ay, float bx, float by, float t, Color c) noexcept;
void drawDashedHLine(RgbaImage& img, int startX, int endX, int y, int dash, int gap, Color c) noexcept;
void finalizeCardFrame(RgbaImage& img, Color border, float borderThick, float inset, float cornerR) noexcept;
void drawText5x7(RgbaImage& img, int x, int y, std::string_view text, int scale, Color c, TextAlign align, bool rot180) noexcept;
void drawText8x12(RgbaImage& img, int x, int y, std::string_view text, int scale, Color c, TextAlign align, bool rot180) noexcept;
std::shared_ptr<const RgbaImage> loadBakeryRaster(std::string_view relativePath);
void blitImageResized(RgbaImage& dst, const RgbaImage& src, int dstX, int dstY,
                      int dstW, int dstH, const BlitOptions& opts) noexcept;

namespace {

constexpr unsigned kW = CardMetrics::kCardWidth;
constexpr unsigned kH = CardMetrics::kCardHeight;
constexpr float kCardInset = 1.5f;
constexpr float kCardCornerR = 5.0f;

void applyPaperSpeckle(RgbaImage& img, Color base, int amp, std::uint32_t seed) {
    for (int y = 0; y < static_cast<int>(kH); ++y) {
        for (int x = 0; x < static_cast<int>(kW); ++x) {
            const int n = static_cast<int>(hash2D(x, y, seed) % static_cast<std::uint32_t>(amp * 2 + 1)) - amp;
            blendPixel(img, x, y, shadeColor(base, n));
        }
    }
}

// ---------------------------------------------------------------------------
// 6 approved boring-object backs (indices 0..5)
// ---------------------------------------------------------------------------

RgbaImage backManilaFolder() {
    RgbaImage img = makeImage(kW, kH, rgb(230, 213, 169));
    applyPaperSpeckle(img, rgb(230, 213, 169), 5, 101);
    fillRect(img, 0, 0, static_cast<int>(kW), 26, rgb(198, 179, 128));
    fillRoundedRect(img, 14.0f, 10.0f, 64.0f, 20.0f, 3.0f, rgb(232, 216, 174));
    fillRect(img, 14, 24, 64, 6, rgb(232, 216, 174));
    fillRect(img, 0, 26, static_cast<int>(kW), 2, rgb(174, 155, 108));
    fillRect(img, 0, 28, static_cast<int>(kW), 1, rgb(245, 234, 198));
    fillRect(img, 14, 48, 132, 1, rgb(186, 169, 124));
    strokeRect(img, 24, 86, 112, 52, 2, rgb(142, 112, 74));
    drawText8x12(img, 80, 96, "FILE NO.", 1, rgb(118, 86, 56), TextAlign::Center, false);
    drawText8x12(img, 80, 114, "00", 2, rgb(118, 86, 56), TextAlign::Center, false);
    drawText5x7(img, 46, 16, "ARCHIVE", 1, rgb(104, 88, 56), TextAlign::Center, false);
    for (int i = 0; i < 3; ++i) {
        fillRect(img, 28, 162 + i * 14, 104, 1, rgb(176, 158, 114));
    }
    finalizeCardFrame(img, rgb(124, 108, 74), 1.2f, kCardInset, kCardCornerR);
    return img;
}

RgbaImage backDrywallEggshell() {
    RgbaImage img = makeImage(kW, kH, rgb(237, 235, 228));
    for (int y = 0; y < static_cast<int>(kH); ++y) {
        for (int x = 0; x < static_cast<int>(kW); ++x) {
            const float coarse = hashFloat2D(x / 3, y / 3, 505) - 0.5f;
            const float fine = hashFloat2D(x, y, 509) - 0.5f;
            const int d = static_cast<int>(std::lround(coarse * 9.0f + fine * 5.0f));
            blendPixel(img, x, y, shadeColor(rgb(237, 235, 228), d));
        }
    }
    fillRect(img, 76, 0, 8, static_cast<int>(kH), rgb(228, 225, 217, 70));
    drawText5x7(img, 80, 198, "EGGSHELL FLAT", 1, rgb(186, 183, 174), TextAlign::Center, false);
    finalizeCardFrame(img, rgb(168, 165, 156), 1.2f, kCardInset, kCardCornerR);
    return img;
}

RgbaImage backBeigePcCase98() {
    RgbaImage img = makeImage(kW, kH, rgb(212, 208, 200));
    fillRect(img, 6, 6, 148, 3, rgb(242, 240, 234));
    fillRect(img, 6, 6, 3, 212, rgb(242, 240, 234));
    fillRect(img, 6, 215, 148, 3, rgb(138, 134, 126));
    fillRect(img, 151, 6, 3, 212, rgb(138, 134, 126));
    strokeRect(img, 20, 22, 120, 28, 2, rgb(156, 152, 144));
    fillRect(img, 26, 30, 108, 5, rgb(92, 88, 82));
    fillRect(img, 112, 39, 18, 6, rgb(186, 182, 174));
    strokeRect(img, 20, 62, 120, 22, 2, rgb(156, 152, 144));
    fillRect(img, 36, 70, 88, 4, rgb(64, 62, 58));
    strokeRect(img, 28, 98, 26, 18, 2, rgb(132, 128, 120));
    fillRect(img, 66, 102, 8, 5, rgb(96, 158, 92));
    fillRect(img, 66, 112, 8, 5, rgb(146, 142, 132));
    drawText5x7(img, 80, 101, "PWR", 1, rgb(88, 84, 76), TextAlign::Left, false);
    drawText5x7(img, 80, 111, "TURBO", 1, rgb(118, 114, 106), TextAlign::Left, false);
    for (int i = 0; i < 11; ++i) {
        const int ly = 134 + i * 6;
        fillRect(img, 24, ly, 112, 3, rgb(94, 90, 84));
        fillRect(img, 24, ly + 3, 112, 1, rgb(232, 228, 220));
    }
    finalizeCardFrame(img, rgb(112, 108, 100), 1.2f, kCardInset, kCardCornerR);
    return img;
}

RgbaImage backYellowLegalPad() {
    RgbaImage img = makeImage(kW, kH, rgb(247, 237, 170));
    fillRect(img, 0, 0, static_cast<int>(kW), 26, rgb(116, 74, 52));
    fillRect(img, 0, 26, static_cast<int>(kW), 3, rgb(86, 54, 38));
    drawDashedHLine(img, 6, 154, 31, 3, 4, rgb(170, 154, 104));
    for (int y = 44; y < static_cast<int>(kH) - 6; y += 12) {
        fillRect(img, 0, y, static_cast<int>(kW), 1, rgb(156, 190, 214));
    }
    fillRect(img, 28, 29, 1, static_cast<int>(kH) - 29, rgb(206, 98, 92));
    fillRect(img, 32, 29, 1, static_cast<int>(kH) - 29, rgb(206, 98, 92));
    drawText5x7(img, 80, 11, "LEGAL PAD", 1, rgb(240, 224, 188), TextAlign::Center, false);
    finalizeCardFrame(img, rgb(132, 112, 68), 1.2f, kCardInset, kCardCornerR);
    return img;
}

RgbaImage backDmvTicketStub() {
    RgbaImage img = makeImage(kW, kH, rgb(239, 235, 225));
    for (int y = 0; y < static_cast<int>(kH); ++y) {
        const int band = static_cast<int>(hash2D(0, y / 2, 1313) % 7u) - 3;
        fillRect(img, 0, y, static_cast<int>(kW), 1, shadeColor(rgb(239, 235, 225), band));
    }
    for (int x = 14; x < static_cast<int>(kW) - 10; x += 12) {
        fillCircle(img, x + 0.5f, 16.0f, 2.2f, rgb(162, 156, 146));
        fillCircle(img, x + 0.5f, 208.0f, 2.2f, rgb(162, 156, 146));
    }
    const Color ink = rgb(52, 50, 48);
    drawText5x7(img, 80, 42, "PLEASE WAIT", 1, ink, TextAlign::Center, false);
    fillRect(img, 24, 58, 112, 2, ink);
    drawText5x7(img, 80, 72, "NOW SERVING", 1, ink, TextAlign::Center, false);
    drawText8x12(img, 80, 96, "B-042", 3, rgb(32, 30, 30), TextAlign::Center, false);
    fillRect(img, 24, 148, 112, 2, ink);
    drawText5x7(img, 80, 162, "EST: 47 MIN", 1, rgb(92, 86, 80), TextAlign::Center, false);
    drawText5x7(img, 80, 180, "WINDOW 03", 1, rgb(118, 112, 104), TextAlign::Center, false);
    finalizeCardFrame(img, rgb(134, 128, 118), 1.2f, kCardInset, kCardCornerR);
    return img;
}

RgbaImage backPlainBack() {
    RgbaImage img = makeImage(kW, kH, rgb(254, 254, 253));
    strokeRect(img, 12, 12, 136, 200, 1, rgb(206, 208, 212));
    drawText8x12(img, 80, 94, "CARD", 2, rgb(108, 112, 118), TextAlign::Center, false);
    drawText8x12(img, 80, 120, "BACK", 2, rgb(108, 112, 118), TextAlign::Center, false);
    finalizeCardFrame(img, rgb(132, 136, 142), 1.2f, kCardInset, kCardCornerR);
    return img;
}

// ---------------------------------------------------------------------------
// 10 generic cheap playing-card backs (indices 6..15): PNG + crisp fallbacks
// ---------------------------------------------------------------------------

constexpr int kInX = 11;
constexpr int kInY = 11;
constexpr int kInW = static_cast<int>(kW) - kInX * 2;
constexpr int kInH = static_cast<int>(kH) - kInY * 2;

void finishCheapFrame(RgbaImage& img, Color accent) {
    strokeRect(img, kInX, kInY, kInW, kInH, 2, accent);
    strokeRect(img, kInX + 3, kInY + 3, kInW - 6, kInH - 6, 1, rgb(248, 248, 246));
    finalizeCardFrame(img, rgb(52, 56, 62), 1.0f, kCardInset, kCardCornerR);
}

RgbaImage makeCheapPlaidFallback(Color base, Color stripe, Color light) {
    RgbaImage img = makeImage(kW, kH, rgb(252, 252, 250));
    fillRect(img, kInX, kInY, kInW, kInH, base);
    for (int y = kInY; y < kInY + kInH; ++y) {
        for (int x = kInX; x < kInX + kInW; ++x) {
            const int xm = (x - kInX) % 16;
            const int ym = (y - kInY) % 16;
            const bool bandX = (xm < 5);
            const bool bandY = (ym < 5);
            const bool thin = (xm == 10 || ym == 10);
            if (bandX && bandY) blendPixel(img, x, y, shadeColor(base, -24));
            else if (bandX || bandY) blendPixel(img, x, y, stripe);
            else if (thin) blendPixel(img, x, y, light);
        }
    }
    finishCheapFrame(img, shadeColor(base, -28));
    return img;
}

RgbaImage makeCheapDiamondFallback(Color primary, Color light) {
    RgbaImage img = makeImage(kW, kH, rgb(252, 252, 250));
    fillRect(img, kInX, kInY, kInW, kInH, primary);
    for (int y = kInY; y < kInY + kInH; ++y) {
        for (int x = kInX; x < kInX + kInW; ++x) {
            const int u = std::abs(((x - kInX) % 12) - 6);
            const int v = std::abs(((y - kInY) % 12) - 6);
            const int manhattan = u + v;
            if (manhattan == 5 || manhattan == 6) blendPixel(img, x, y, light);
            else if (manhattan <= 2) blendPixel(img, x, y, shadeColor(primary, 26));
        }
    }
    finishCheapFrame(img, shadeColor(primary, -26));
    return img;
}

RgbaImage makeCheapLatticeFallback(Color primary, Color light) {
    RgbaImage img = makeImage(kW, kH, rgb(252, 252, 250));
    fillRect(img, kInX, kInY, kInW, kInH, primary);
    for (int y = kInY; y < kInY + kInH; ++y) {
        for (int x = kInX; x < kInX + kInW; ++x) {
            const int d1 = (x + y) % 10;
            const int d2 = (x - y + 400) % 10;
            if (d1 < 2 || d2 < 2) blendPixel(img, x, y, light);
            else if (d1 == 5 && d2 == 5) blendPixel(img, x, y, shadeColor(primary, 32));
        }
    }
    finishCheapFrame(img, shadeColor(primary, -24));
    return img;
}

RgbaImage makeCheapFiligreeFallback(Color primary, Color light) {
    RgbaImage img = makeImage(kW, kH, rgb(252, 252, 250));
    fillRect(img, kInX, kInY, kInW, kInH, primary);
    for (int y = kInY + 6; y < kInY + kInH - 6; y += 8) {
        for (int x = kInX + 6; x < kInX + kInW - 6; x += 8) {
            fillCircle(img, static_cast<float>(x), static_cast<float>(y), 1.4f, shadeColor(primary, 28));
        }
    }
    strokeRect(img, 20, 20, 120, 184, 2, light);
    strokeRect(img, 26, 26, 108, 172, 1, shadeColor(light, -24));
    strokeCircle(img, 80.0f, 112.0f, 30.0f, 2.0f, light);
    strokeCircle(img, 80.0f, 112.0f, 20.0f, 1.5f, light);
    fillCircle(img, 80.0f, 112.0f, 7.0f, light);
    const std::array<int, 2> cx{34, 126};
    const std::array<int, 2> cy{34, 190};
    for (int x : cx) {
        for (int y : cy) strokeCircle(img, static_cast<float>(x), static_cast<float>(y), 6.0f, 1.5f, light);
    }
    finishCheapFrame(img, shadeColor(primary, -20));
    return img;
}

RgbaImage makeCheapCheckerFallback(Color darkCol, Color lightCol) {
    RgbaImage img = makeImage(kW, kH, rgb(252, 252, 250));
    for (int y = kInY; y < kInY + kInH; ++y) {
        for (int x = kInX; x < kInX + kInW; ++x) {
            const int u = (x + y) / 5;
            const int v = (x - y + 400) / 5;
            blendPixel(img, x, y, ((u + v) & 1) ? darkCol : lightCol);
        }
    }
    finishCheapFrame(img, shadeColor(darkCol, -24));
    return img;
}

bool isTealTileLine(int mx, int my) noexcept {
    if (mx == 0 || my == 0) return true;
    const bool inBox = (mx >= 4 && mx <= 9 && my >= 4 && my <= 9);
    const bool onEdge = (mx == 4 || mx == 9 || my == 4 || my == 9);
    return inBox && onEdge;
}

RgbaImage makeCheapTealFallback(Color primary, Color light) {
    RgbaImage img = makeImage(kW, kH, rgb(252, 252, 250));
    fillRect(img, kInX, kInY, kInW, kInH, primary);
    for (int y = kInY; y < kInY + kInH; ++y) {
        for (int x = kInX; x < kInX + kInW; ++x) {
            if (isTealTileLine((x - kInX) % 14, (y - kInY) % 14)) blendPixel(img, x, y, light);
        }
    }
    finishCheapFrame(img, shadeColor(primary, -24));
    return img;
}

RgbaImage makeCheapHerringboneFallback(Color darkCol, Color midCol, Color lightCol) {
    RgbaImage img = makeImage(kW, kH, rgb(252, 252, 250));
    for (int y = kInY; y < kInY + kInH; ++y) {
        for (int x = kInX; x < kInX + kInW; ++x) {
            const int col = ((x - kInX) / 8) & 1;
            const int diag = col ? ((x + y) % 6) : ((x - y + 400) % 6);
            const Color c = (diag < 2) ? darkCol : (diag == 2 ? lightCol : midCol);
            blendPixel(img, x, y, c);
        }
    }
    finishCheapFrame(img, shadeColor(darkCol, -24));
    return img;
}

using FallbackFn = RgbaImage (*)();

RgbaImage fbBluePlaid() { return makeCheapPlaidFallback(rgb(34, 68, 120), rgb(64, 102, 156), rgb(214, 228, 244)); }
RgbaImage fbRedPlaid() { return makeCheapPlaidFallback(rgb(138, 36, 42), rgb(174, 68, 72), rgb(244, 218, 218)); }
RgbaImage fbBlueDiamond() { return makeCheapDiamondFallback(rgb(32, 74, 130), rgb(218, 232, 246)); }
RgbaImage fbRedDiamond() { return makeCheapDiamondFallback(rgb(148, 36, 42), rgb(246, 222, 222)); }
RgbaImage fbGreenLattice() { return makeCheapLatticeFallback(rgb(44, 94, 64), rgb(206, 228, 210)); }
RgbaImage fbNavyFiligree() { return makeCheapFiligreeFallback(rgb(28, 48, 86), rgb(212, 224, 240)); }
RgbaImage fbBurgundyFiligree() { return makeCheapFiligreeFallback(rgb(104, 30, 44), rgb(238, 216, 222)); }
RgbaImage fbGrayChecker() { return makeCheapCheckerFallback(rgb(102, 108, 116), rgb(212, 216, 220)); }
RgbaImage fbTealGeometric() { return makeCheapTealFallback(rgb(36, 102, 106), rgb(202, 228, 230)); }
RgbaImage fbBrownHerringbone() { return makeCheapHerringboneFallback(rgb(112, 80, 52), rgb(148, 114, 82), rgb(224, 206, 182)); }

struct CheapBackDesc {
    std::string_view assetPath;
    FallbackFn fallback;
};

constexpr std::array<CheapBackDesc, 10> kCheapBacks{{
    {"cards/backs/cheap_01_blue_plaid.png", fbBluePlaid},
    {"cards/backs/cheap_02_red_plaid.png", fbRedPlaid},
    {"cards/backs/cheap_03_blue_diamond.png", fbBlueDiamond},
    {"cards/backs/cheap_04_red_diamond.png", fbRedDiamond},
    {"cards/backs/cheap_05_green_lattice.png", fbGreenLattice},
    {"cards/backs/cheap_06_navy_filigree.png", fbNavyFiligree},
    {"cards/backs/cheap_07_burgundy_filigree.png", fbBurgundyFiligree},
    {"cards/backs/cheap_08_gray_checker.png", fbGrayChecker},
    {"cards/backs/cheap_09_teal_geometric.png", fbTealGeometric},
    {"cards/backs/cheap_10_brown_herringbone.png", fbBrownHerringbone},
}};

RgbaImage bakeCheapBack(std::size_t cheapIdx) {
    const CheapBackDesc& desc = kCheapBacks[cheapIdx < kCheapBacks.size() ? cheapIdx : 0u];
    if (const auto raster = loadBakeryRaster(desc.assetPath)) {
        RgbaImage img = makeImage(kW, kH, rgb(252, 252, 250));
        blitImageResized(img, *raster, 0, 0, static_cast<int>(kW), static_cast<int>(kH), {});
        finalizeCardFrame(img, rgb(52, 56, 62), 1.0f, kCardInset, kCardCornerR);
        return img;
    }
    return desc.fallback();
}

using BackFn = RgbaImage (*)();

constexpr std::array<BackFn, 6> kBoringBacks{{
    backManilaFolder,
    backDrywallEggshell,
    backBeigePcCase98,
    backYellowLegalPad,
    backDmvTicketStub,
    backPlainBack,
}};

} // namespace
} // namespace bc98::detail

namespace bc98 {

RgbaImage bakeCardBack(BackStyle style) {
    const auto idx = static_cast<std::size_t>(style);
    if (idx < detail::kBoringBacks.size()) return detail::kBoringBacks[idx]();
    const std::size_t cheapIdx = idx - detail::kBoringBacks.size();
    if (cheapIdx < detail::kCheapBacks.size()) return detail::bakeCheapBack(cheapIdx);
    return detail::kBoringBacks[0]();
}

} // namespace bc98
