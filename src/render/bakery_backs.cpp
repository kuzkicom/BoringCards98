// SPDX-License-Identifier: GPL-3.0-only
#include "bakery_detail.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <memory>
#include <string_view>

namespace bc98::detail {

namespace {

constexpr unsigned kW = CardMetrics::kCardWidth;
constexpr unsigned kH = CardMetrics::kCardHeight;
constexpr float kCardInset = 1.5f;
constexpr float kCardCornerR = 6.0f;

// ---------------------------------------------------------------------------
// 6 clean, real-life, boring classic card backs (indices 0..5)
// ---------------------------------------------------------------------------

RgbaImage makeDoubleHairlineBack(Color stock, Color outerLine, Color innerLine, Color edgeBorder, bool linenWeave) {
    RgbaImage img = makeImage(kW, kH, stock);
    if (linenWeave) {
        for (int y = 0; y < static_cast<int>(kH); ++y) {
            for (int x = 0; x < static_cast<int>(kW); ++x) {
                const int weave = ((x & 3) == 0 ? 2 : 0) + ((y & 3) == 0 ? -2 : 0);
                const int grain = static_cast<int>(hash2D(x, y, 505u) % 3u) - 1;
                blendPixel(img, x, y, shadeColor(stock, weave + grain));
            }
        }
    }
    const int iw = static_cast<int>(kW);
    const int ih = static_cast<int>(kH);
    strokeRoundedRect(img, 12.0f, 12.0f, static_cast<float>(iw - 24), static_cast<float>(ih - 24), 3.0f, 1.0f, outerLine);
    strokeRoundedRect(img, 17.0f, 17.0f, static_cast<float>(iw - 34), static_cast<float>(ih - 34), 2.0f, 1.0f, innerLine);
    finalizeCardFrame(img, edgeBorder, 1.0f, kCardInset, kCardCornerR);
    return img;
}

RgbaImage makeSolidClassicBack(Color fieldColor, Color innerHairline) {
    RgbaImage img = makeImage(kW, kH, rgb(252, 252, 250));
    const float margin = 12.0f;
    const float fw = static_cast<float>(kW) - margin * 2.0f;
    const float fh = static_cast<float>(kH) - margin * 2.0f;
    fillRoundedRect(img, margin, margin, fw, fh, 3.0f, fieldColor);
    strokeRoundedRect(img, margin + 5.0f, margin + 5.0f, fw - 10.0f, fh - 10.0f, 2.0f, 1.0f, innerHairline);
    finalizeCardFrame(img, rgb(56, 60, 66), 1.0f, kCardInset, kCardCornerR);
    return img;
}

RgbaImage backPlainWhite() {
    return makeDoubleHairlineBack(rgb(253, 253, 252), rgb(184, 188, 194),
                                  rgb(214, 217, 222), rgb(96, 100, 106), false);
}

RgbaImage backSolidNavy() {
    return makeSolidClassicBack(rgb(24, 48, 82), rgb(216, 226, 240, 175));
}

RgbaImage backSolidBurgundy() {
    return makeSolidClassicBack(rgb(98, 29, 40), rgb(238, 216, 220, 175));
}

RgbaImage backSolidForest() {
    return makeSolidClassicBack(rgb(23, 75, 50), rgb(210, 232, 218, 175));
}

RgbaImage backSolidSlate() {
    return makeSolidClassicBack(rgb(62, 69, 78), rgb(218, 222, 228, 175));
}

RgbaImage backWarmCream() {
    return makeDoubleHairlineBack(rgb(239, 234, 216), rgb(172, 162, 142),
                                  rgb(198, 190, 170), rgb(120, 112, 96), true);
}

// ---------------------------------------------------------------------------
// 10 generic cheap playing-card backs (indices 6..15): PNG + crisp fallbacks
// ---------------------------------------------------------------------------

constexpr int kInX = 14;
constexpr int kInY = 14;
constexpr int kInW = static_cast<int>(kW) - kInX * 2;
constexpr int kInH = static_cast<int>(kH) - kInY * 2;

void finishCheapFrame(RgbaImage& img, Color accent) {
    strokeRect(img, kInX, kInY, kInW, kInH, 2, accent);
    strokeRect(img, kInX + 4, kInY + 4, kInW - 8, kInH - 8, 1, rgb(248, 248, 246));
    finalizeCardFrame(img, rgb(52, 56, 62), 1.0f, kCardInset, kCardCornerR);
}

RgbaImage makeCheapPlaidFallback(Color base, Color stripe, Color light) {
    RgbaImage img = makeImage(kW, kH, rgb(252, 252, 250));
    fillRect(img, kInX, kInY, kInW, kInH, base);
    for (int y = kInY; y < kInY + kInH; ++y) {
        for (int x = kInX; x < kInX + kInW; ++x) {
            const int xm = (x - kInX) % 20;
            const int ym = (y - kInY) % 20;
            const bool bandX = (xm < 6);
            const bool bandY = (ym < 6);
            const bool thin = (xm == 13 || ym == 13);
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
            const int u = std::abs(((x - kInX) % 16) - 8);
            const int v = std::abs(((y - kInY) % 16) - 8);
            const int manhattan = u + v;
            if (manhattan == 7 || manhattan == 8) blendPixel(img, x, y, light);
            else if (manhattan <= 3) blendPixel(img, x, y, shadeColor(primary, 26));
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
            const int d1 = (x + y) % 12;
            const int d2 = (x - y + 500) % 12;
            if (d1 < 2 || d2 < 2) blendPixel(img, x, y, light);
            else if (d1 == 6 && d2 == 6) blendPixel(img, x, y, shadeColor(primary, 32));
        }
    }
    finishCheapFrame(img, shadeColor(primary, -24));
    return img;
}

RgbaImage makeCheapFiligreeFallback(Color primary, Color light) {
    RgbaImage img = makeImage(kW, kH, rgb(252, 252, 250));
    fillRect(img, kInX, kInY, kInW, kInH, primary);
    for (int y = kInY + 8; y < kInY + kInH - 8; y += 10) {
        for (int x = kInX + 8; x < kInX + kInW - 8; x += 10) {
            fillCircle(img, static_cast<float>(x), static_cast<float>(y), 1.6f, shadeColor(primary, 28));
        }
    }
    strokeRect(img, 25, 25, 150, 230, 2, light);
    strokeRect(img, 32, 32, 136, 216, 1, shadeColor(light, -24));
    strokeCircle(img, 100.0f, 140.0f, 38.0f, 2.2f, light);
    strokeCircle(img, 100.0f, 140.0f, 25.0f, 1.8f, light);
    fillCircle(img, 100.0f, 140.0f, 9.0f, light);
    const std::array<int, 2> cx{42, 158};
    const std::array<int, 2> cy{42, 238};
    for (int x : cx) {
        for (int y : cy) strokeCircle(img, static_cast<float>(x), static_cast<float>(y), 7.5f, 1.8f, light);
    }
    finishCheapFrame(img, shadeColor(primary, -20));
    return img;
}

RgbaImage makeCheapCheckerFallback(Color darkCol, Color lightCol) {
    RgbaImage img = makeImage(kW, kH, rgb(252, 252, 250));
    for (int y = kInY; y < kInY + kInH; ++y) {
        for (int x = kInX; x < kInX + kInW; ++x) {
            const int u = (x + y) / 6;
            const int v = (x - y + 500) / 6;
            blendPixel(img, x, y, ((u + v) & 1) ? darkCol : lightCol);
        }
    }
    finishCheapFrame(img, shadeColor(darkCol, -24));
    return img;
}

bool isTealTileLine(int mx, int my) noexcept {
    if (mx == 0 || my == 0) return true;
    const bool inBox = (mx >= 5 && mx <= 11 && my >= 5 && my <= 11);
    const bool onEdge = (mx == 5 || mx == 11 || my == 5 || my == 11);
    return inBox && onEdge;
}

RgbaImage makeCheapTealFallback(Color primary, Color light) {
    RgbaImage img = makeImage(kW, kH, rgb(252, 252, 250));
    fillRect(img, kInX, kInY, kInW, kInH, primary);
    for (int y = kInY; y < kInY + kInH; ++y) {
        for (int x = kInX; x < kInX + kInW; ++x) {
            if (isTealTileLine((x - kInX) % 16, (y - kInY) % 16)) blendPixel(img, x, y, light);
        }
    }
    finishCheapFrame(img, shadeColor(primary, -24));
    return img;
}

RgbaImage makeCheapHerringboneFallback(Color darkCol, Color midCol, Color lightCol) {
    RgbaImage img = makeImage(kW, kH, rgb(252, 252, 250));
    for (int y = kInY; y < kInY + kInH; ++y) {
        for (int x = kInX; x < kInX + kInW; ++x) {
            const int col = ((x - kInX) / 10) & 1;
            const int diag = col ? ((x + y) % 7) : ((x - y + 500) % 7);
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

// A two-way intaglio print. Work in a single quarter so that even the
// smallest marks on opposite ends of the deck have identical registration.
float rosette(float x, float y) noexcept {
    const float r = std::hypot(x, y);
    const float a = std::atan2(y, x);
    if (r < 5.0f) return (r < 2.3f || r > 3.5f) ? 1.f : 0.f;
    if (r < 22.f) {
        const float blade = std::cos(12.f * a);
        return blade > 0.06f + std::pow((r - 13.5f) / 9.f, 2.f) ? 1.f : 0.f;
    }
    if (r < 25.f) return r > 23.f ? 1.f : 0.f;
    if (r < 39.f) {
        const float weave = (r - 32.f) / 5.5f;
        const float phase = 18.f * a;
        const float d1 = std::abs(weave - std::sin(phase));
        const float d2 = std::abs(weave + std::sin(phase));
        return std::min(d1, d2) < 0.23f ? 1.f : 0.f;
    }
    if (r < 43.f) return (r > 39.5f && r < 41.5f) ? 1.f : 0.f;
    return r < 46.3f + 2.f * std::cos(24.f * a) ? 1.f : 0.f;
}

float engraving(float x, float y) noexcept {
    const float edge = std::max(x - 90.f, y - 130.f);
    if (edge > 0.f) return 0.f;
    if (edge > -3.f) return 1.f;
    if (edge > -5.f) return 0.f;
    if (edge > -10.f) {
        const float t = x - 90.f > y - 130.f ? y : x;
        return std::hypot(std::remainder(t, 6.f), edge + 7.5f) < 1.25f ? 0.f : 1.f;
    }
    if (edge > -11.5f) return 0.f;
    const float ry = y - 57.f;
    if (x*x + ry*ry < 2500.f) return rosette(x, ry);
    const float corner = std::hypot(78.5f - x, 118.5f - y);
    if (corner < 24.f) {
        if (corner > 18.f) return corner > 20.f && corner < 22.f ? 1.f : 0.f;
        return rosette(1.3f * (78.5f - x), 1.3f * (118.5f - y));
    }
    // Alternating diamonds with a single reserve dot at each crossing.
    const float u = std::abs(std::remainder(x + y, 13.f));
    const float v = std::abs(std::remainder(x - y, 13.f));
    if (x + y < 12.f) return x + y < 7.f ? 1.f : 0.f;
    if (u + v < 3.8f) return 0.f;
    return std::min(u, v) < 1.f ? 0.54f : 1.f;
}

RgbaImage engravedBack(bool red, unsigned scale, bool dark=false) {
    const unsigned w = kW * scale;
    const unsigned h = kH * scale;
    const Color stock = dark ? (red ? rgb(73,21,39) : rgb(19,45,84)) : rgb(255,254,248);
    const Color ink = dark ? (red ? rgb(244,154,150) : rgb(133,185,244))
                           : (red ? rgb(157,19,41) : rgb(14,51,127));
    RgbaImage img = makeImage(w, h, stock);
    const auto channel = [](int base, int dye, float coverage) {
        return static_cast<std::uint8_t>(std::lround(base + coverage * (dye - base)));
    };
    constexpr int samples = 3;
    for (unsigned y = 0; y < h / 2; ++y) {
        for (unsigned x = 0; x < w / 2; ++x) {
            float coverage = 0.f;
            for (int j = 0; j < samples; ++j)
                for (int i = 0; i < samples; ++i)
                    coverage += engraving((x + (i + .5f) / samples) / scale,
                                          (y + (j + .5f) / samples) / scale);
            coverage /= samples * samples;
            const auto col = rgb(channel(stock.r, ink.r, coverage), channel(stock.g, ink.g, coverage),
                                 channel(stock.b, ink.b, coverage));
            for (unsigned px : {w / 2 - 1 - x, w / 2 + x})
                for (unsigned py : {h / 2 - 1 - y, h / 2 + y})
                    blendPixel(img, px, py, col);
        }
    }
    finalizeCardFrame(img, rgb(60, 64, 68), scale, kCardInset * scale, kCardCornerR * scale);
    return img;
}

// Two-way designs drawn in plate coordinates. Each top edge carries the
// palette of the full back so even a short stack exposes a recognizable print.
constexpr Color pearl = rgb(255,254,247);
constexpr Color gold = rgb(255,192,28);
constexpr Color blue = rgb(14,48,105);
constexpr Color azure = rgb(29,112,187);
constexpr Color silver = rgb(203,224,241);
constexpr Color graphite = rgb(38,40,45);
constexpr float tau = 6.28318530718f;

Color sunburst(float x, float y) {
    const float u = std::abs(x), v = std::abs(y-58);
    const float r2 = u*u + v*v;
    if (r2 < 49*49) {
        if (r2 > 45*45) return blue;
        if (r2 > 42*42) return pearl;
        if (r2 < 13*13) return gold;
        if (r2 < 17*17) return blue;
        const float ray = std::cos(12*std::atan2(y-58,x));
        if (ray > 0.0012f*(r2-850)) return gold;
        return r2 > 34*34 ? azure : blue;
    }
    const float a = std::abs(std::remainder(x+y,28.f));
    const float b = std::abs(std::remainder(x-y,28.f));
    if (std::max(a,b)>12) return rgb(194,95,4);
    if (a+b < 4) return blue;
    return a+b < 10 ? pearl : (x+y - std::round((x+y)/28)*28 < 0 ? rgb(255,222,76) : gold);
}

Color fan(float x, float y) {
    constexpr Color indigo = rgb(41,40,97);
    constexpr Color bands[]{rgb(96,179,68),rgb(255,207,47),rgb(255,139,36),
                            rgb(218,48,70),rgb(148,65,160),rgb(50,153,214)};
    const float u = std::abs(x);
    const float dy = y-34;
    const float r = std::sqrt(u*u+dy*dy);
    if (dy > -2 && r < 61) {
        if (r > 58 || dy < 1) return pearl;
        if (r < 12) return pearl;
        if (r < 16) return indigo;
        const float sector = std::atan2(u,dy) * 24 / tau;
        if (std::abs(sector - std::round(sector))*r < 4.2f) return indigo;
        return bands[std::min(5,static_cast<int>(sector))];
    }
    if (y > 105 && y < 116 && std::abs(std::remainder(x,24.f)) + std::abs(y-110) < 6)
        return bands[std::clamp(static_cast<int>((x+72)/24),0,5)];
    if (y < 28 && u + y < 45) return std::abs(u-y)<2 ? pearl : rgb(81,86,148);
    return std::abs(std::remainder(r,8.f)) < 1.1f ? rgb(133,151,204) : indigo;
}

Color gearTrain(float x, float y) {
    const float h = y-58;
    const float r = std::sqrt(x*x+h*h);
    const Color midnight = rgb(11,46,120);
    const Color cobalt = rgb(35,91,181);
    if (r <= 52) {
        const auto a = std::atan2(x,h);
        if (r < 8) return midnight;
        if (r < 15) return pearl;
        if (r < 31) return std::cos(8*a) > .66f ? silver : midnight;
        if (r < 39) return pearl;
        if (r < 42 || std::cos(16*a) > .1f) return silver;
        return midnight;
    }
    const float u = std::remainder(x + 16*std::round(y/24),32.f);
    const float v = std::remainder(y,24.f);
    const float d = u*u+v*v;
    if (d < 9) return pearl;
    if (d < 52) return midnight;
    if (d < 85 || (d < 159 && std::cos(8*std::atan2(u,v)) > 0)) return cobalt;
    return midnight;
}

Color persianStar(float x, float y) {
    constexpr Color turquoise = rgb(44,185,181);
    constexpr Color ochre = rgb(248,195,91);
    constexpr Color wine = rgb(89,25,76);
    constexpr Color bottle = rgb(8,75,88);
    const float u = std::abs(x), v = std::abs(y-58);
    const float a = std::max(u,v), b = std::min(u,v);
    const float star = std::min(a, (a+b)*.7071f);
    if (star < 40) {
        if (star < 6) return pearl;
        if (star < 10 || star > 36 || (star > 21 && star < 25)) return ochre;
        if (a-2.4142f*b > -2 && a-2.4142f*b < 2) return bottle;
        return star < 21 ? wine : turquoise;
    }
    const float s = std::abs(std::remainder(x+y,30.f));
    const float t = std::abs(std::remainder(x-y,30.f));
    if (std::max(s,t) < 2.6f || s+t > 22) return turquoise;
    if (std::min(s,t) < 1.6f || std::abs(s+t-20) < 1.6f) return ochre;
    return s+t > 12 ? wine : bottle;
}

Color cubes(float x, float y) {
    const float u = std::remainder(x,40.f);
    const float v = y - std::abs(u)*.5f;
    const float w = v - std::floor(v/40.f)*40.f;
    const Color dark = rgb(41,43,47), grey = rgb(145,151,156);
    if (w < 2 || std::abs(w-20) < 1 || (w < 20 && std::abs(u)<1) ||
        (w >= 20 && std::abs(u)>19)) return rgb(12,12,15);
    if (w < 20) return u < 0 ? grey : dark;
    if (w > 40-std::abs(u)) return u < 0 ? dark : grey;
    return pearl;
}

Color orbital(float x, float y) {
    constexpr auto night=rgb(14,37,87), sea=rgb(16,114,177), ice=rgb(135,225,246);
    float h=y-59;
    const float longitude=.94f*x+.34f*h;
    const float latitude=.94f*h-.34f*x;
    const float ring=longitude*longitude/(67*67)+latitude*latitude/(16*16);
    const float r2=x*x+h*h;
    if (std::abs(ring-1)<.19f && (latitude<0 || r2>42*42)) return rgb(255,170,53);
    if (r2<43*43) {
        if (r2>40*40) return pearl;
        const float a=.95f*x-.31f*h, b=.95f*h+.31f*x;
        if (std::abs(std::remainder(b,13.f))<1.2f ||
            std::abs(a)<1.2f || std::abs(a*a*3.6f+b*b-1600)<140) return ice;
        return a-b>12 ? blue : sea;
    }
    const float s=std::abs(std::remainder(x+15*std::floor((y+12)/24),30.f));
    const float t=std::abs(std::remainder(y,24.f));
    if (s+t<4 || (s+t<7 && std::min(s,t)<.9f)) return silver;
    return std::abs(std::remainder(y,6.f))<1 ? rgb(46,72,134) : night;
}

Color scarlet(float x, float y) {
    constexpr auto red=rgb(192,12,42), shadow=rgb(123,7,35), rose=rgb(232,59,74);
    const float u=std::abs(x), v=std::abs(y-60);
    const float d=u+v*.8f;
    if (d<47) {
        if (d>44 || (d>34 && d<38) || (d>23 && d<27)) return pearl;
        if (d<20) return std::abs(u-v*.8f)<2 ? pearl : red;
        return d>34 ? shadow : rose;
    }
    const float a=std::abs(std::remainder(x+.8f*y,24.f));
    const float b=std::abs(std::remainder(x-.8f*y,24.f));
    if (std::min(a,b)<1.3f || std::max(a,b)<4) return pearl;
    if (std::max(a,b)>10) return shadow;
    return a>b ? rose : red;
}

Color olive(float x, float y) {
    constexpr auto dark=rgb(19,59,50), leaf=rgb(150,187,112), brass=rgb(239,203,125);
    float u=std::abs(x);
    const float h=y-58;
    if (u+std::abs(h)*.77f<58) {
        if (u<1.8f && h<38) return brass;
        for (int n=0;n<4;++n) {
            const float a=20-2*n, b=-38+20*n;
            const float s=.79f*(u-a)+.61f*(h-b);
            const float t=.79f*(h-b)-.61f*(u-a);
            if (t*t+std::abs(s)*4<83) return t<0 ? leaf : brass;
            if (s<0 && std::abs(t)<1.4f && u<a) return brass;
        }
        if (u*u*.15f+(h-40)*(h-40)*.04f<5) return leaf;
        return dark;
    }
    const float a=std::abs(std::remainder(u+.77f*h,20.f));
    const float b=std::abs(std::remainder(u-.77f*h,20.f));
    if (a+b<4) return brass;
    return std::min(a,b)<1.4f ? rgb(113,154,114) : dark;
}

Color sundial(float x, float y) {
    constexpr auto plum=rgb(67,40,98), ink=rgb(42,34,83), amber=rgb(255,189,78), copper=rgb(198,88,49);
    const float h=y-59;
    float r=std::sqrt(x*x+h*h);
    if (r<53) {
        if (r>49 || (r<20 && r>17)) return amber;
        if (r<17) return r<12 ? amber : copper;
        const float rays=std::cos(16*std::atan2(x,h));
        if (rays>(r-36)*.074f) return rays>.6f ? pearl : amber;
        return r>46 ? copper : ink;
    }
    const float u=std::abs(std::remainder(x+14*std::round(y/22),28.f));
    const float v=std::abs(std::remainder(y,22.f));
    if (u+v<4) return amber;
    if (std::abs(u+v-10)<1.4f) return copper;
    return u+v<10 ? ink : plum;
}

struct Printing {
    Color edge, keyline;
    Color (*pattern)(float,float);
};

constexpr Printing prints[]{
    {blue, gold, sunburst},
    {rgb(42,34,87), rgb(181,190,230), fan},
    {blue, silver, gearTrain},
    {rgb(84,20,56), rgb(246,206,115), persianStar},
    {graphite, pearl, cubes},
    {blue, silver, orbital},
    {rgb(158,12,38), pearl, scarlet},
    {rgb(19,59,50),rgb(239,203,125),olive},
    {rgb(42,34,83),rgb(255,189,78),sundial},
};

static_assert(std::size(prints)==unsigned(BackStyle::Count)-unsigned(BackStyle::SunburstTiles));

RgbaImage desktopBack(BackStyle style, unsigned scale) {
    const auto& print = prints[static_cast<unsigned>(style)-static_cast<unsigned>(BackStyle::SunburstTiles)];
    const unsigned w = kW*scale, h = kH*scale;
    auto img = makeImage(w,h,pearl);
    constexpr unsigned samples = 2;
    for (unsigned j=0; j<h/2; ++j) {
        for (unsigned i=0; i<w; ++i) {
            unsigned red=0, green=0, blueInk=0;
            for (unsigned n=0; n<samples*samples; ++n) {
                const float x = (i + (n%samples+.5f)/samples)/scale - kW/2;
                const float y = kH/2 - (j + (n/samples+.5f)/samples)/scale;
                const float margin = std::min(kW/2-std::abs(x), kH/2-y);
                const auto ink = margin < 9 ? pearl : margin < 13 ? print.edge
                    : margin < 15 ? pearl : margin < 18 ? print.edge
                    : margin < 21 ? print.keyline : print.pattern(x,y);
                red += ink.r;
                green += ink.g;
                blueInk += ink.b;
            }
            const auto ink = rgb(red/(samples*samples), green/(samples*samples), blueInk/(samples*samples));
            setPixel(img,i,j,ink);
            setPixel(img,w-1-i,h-1-j,ink);
        }
    }
    finalizeCardFrame(img,rgb(60,64,68),scale,kCardInset*scale,kCardCornerR*scale);
    return img;
}

using BackFn = RgbaImage (*)();

constexpr std::array<BackFn, 6> kClassicBacks{{
    backPlainWhite,
    backSolidNavy,
    backSolidBurgundy,
    backSolidForest,
    backSolidSlate,
    backWarmCream,
}};

} // namespace
} // namespace bc98::detail

namespace bc98 {

RgbaImage bakeCardBack(BackStyle style) {
    if (style >= BackStyle::SunburstTiles && style < BackStyle::Count)
        return detail::desktopBack(style,1u);
    if (style == BackStyle::EngravedBlue || style == BackStyle::EngravedRed) {
        return detail::engravedBack(style == BackStyle::EngravedRed, 1u);
    }
    const auto idx = static_cast<std::size_t>(style);
    if (idx < detail::kClassicBacks.size()) return detail::kClassicBacks[idx]();
    const std::size_t cheapIdx = idx - detail::kClassicBacks.size();
    if (cheapIdx < detail::kCheapBacks.size()) return detail::bakeCheapBack(cheapIdx);
    return detail::kClassicBacks[0]();
}

RgbaImage printCardBack(BackStyle style, unsigned width, unsigned height, bool dark) {
    if (style == BackStyle::EngravedBlue || style == BackStyle::EngravedRed) {
        const auto plate = detail::engravedBack(style == BackStyle::EngravedRed, width > 156 ? 2u : 1u, dark);
        return detail::filterPlate(plate, width, height);
    }
    auto print = [&](const RgbaImage& source) {
        auto plate=detail::filterPlate(source,width,height);
        if (dark) {
            // Cool the paper highlights without losing the pattern's hues.
            for (std::size_t i=0;i<plate.pixels.size();i+=4) {
                auto* p=plate.pixels.data()+i;
                const int white=std::min({p[0],p[1],p[2]});
                p[0]=std::uint8_t(8+p[0]*85/100-white*30/100);
                p[1]=std::uint8_t(12+p[1]*88/100-white*29/100);
                p[2]=std::uint8_t(18+p[2]*92/100-white*26/100);
            }
        }
        return plate;
    };
    if (style >= BackStyle::SunburstTiles && style < BackStyle::Count)
        return print(detail::desktopBack(style,width > 156 ? 2u : 1u));
    const auto idx = static_cast<unsigned>(style) - detail::kClassicBacks.size();
    if (idx < detail::kCheapBacks.size()) {
        if (const auto plate = detail::loadBakeryRaster(detail::kCheapBacks[idx].assetPath))
            return print(*plate);
    }
    return print(bakeCardBack(style));
}

} // namespace bc98
