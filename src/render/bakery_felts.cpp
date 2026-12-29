// SPDX-License-Identifier: GPL-3.0-only
#include "bakery_detail.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <memory>
#include <string_view>
#include <vector>

namespace bc98::detail {

namespace {

constexpr unsigned kTW = CardMetrics::kTableWidth;
constexpr unsigned kTH = CardMetrics::kTableHeight;
constexpr float kPi = 3.14159265358979323846f;

std::uint8_t clampByte(int v) noexcept {
    return static_cast<std::uint8_t>(std::clamp(v, 0, 255));
}

struct RgbF {
    float r;
    float g;
    float b;
};

std::vector<RgbF> toRgbFloat(const RgbaImage& img, RgbF& outMean) {
    const std::size_t n = static_cast<std::size_t>(img.width) * static_cast<std::size_t>(img.height);
    std::vector<RgbF> out(n);
    double sr = 0.0;
    double sg = 0.0;
    double sb = 0.0;
    for (std::size_t i = 0; i < n; ++i) {
        const float r = static_cast<float>(img.pixels[i * 4u + 0u]);
        const float g = static_cast<float>(img.pixels[i * 4u + 1u]);
        const float b = static_cast<float>(img.pixels[i * 4u + 2u]);
        out[i] = {r, g, b};
        sr += r;
        sg += g;
        sb += b;
    }
    const double inv = n > 0u ? (1.0 / static_cast<double>(n)) : 1.0;
    outMean = {static_cast<float>(sr * inv), static_cast<float>(sg * inv), static_cast<float>(sb * inv)};
    return out;
}

std::vector<RgbF> boxBlurHoriz(const std::vector<RgbF>& in, int w, int h, int radius) {
    std::vector<RgbF> out(in.size());
    const float inv = 1.0f / static_cast<float>(radius * 2 + 1);
    for (int y = 0; y < h; ++y) {
        const std::size_t row = static_cast<std::size_t>(y) * static_cast<std::size_t>(w);
        RgbF acc{0.0f, 0.0f, 0.0f};
        for (int k = -radius; k <= radius; ++k) {
            const RgbF& p = in[row + static_cast<std::size_t>(std::clamp(k, 0, w - 1))];
            acc.r += p.r;
            acc.g += p.g;
            acc.b += p.b;
        }
        for (int x = 0; x < w; ++x) {
            out[row + static_cast<std::size_t>(x)] = {acc.r * inv, acc.g * inv, acc.b * inv};
            const RgbF& sub = in[row + static_cast<std::size_t>(std::clamp(x - radius, 0, w - 1))];
            const RgbF& add = in[row + static_cast<std::size_t>(std::clamp(x + radius + 1, 0, w - 1))];
            acc.r += add.r - sub.r;
            acc.g += add.g - sub.g;
            acc.b += add.b - sub.b;
        }
    }
    return out;
}

std::vector<RgbF> boxBlurVert(const std::vector<RgbF>& in, int w, int h, int radius) {
    std::vector<RgbF> out(in.size());
    const float inv = 1.0f / static_cast<float>(radius * 2 + 1);
    for (int x = 0; x < w; ++x) {
        RgbF acc{0.0f, 0.0f, 0.0f};
        for (int k = -radius; k <= radius; ++k) {
            const std::size_t idx = static_cast<std::size_t>(std::clamp(k, 0, h - 1)) * static_cast<std::size_t>(w) +
                                    static_cast<std::size_t>(x);
            acc.r += in[idx].r;
            acc.g += in[idx].g;
            acc.b += in[idx].b;
        }
        for (int y = 0; y < h; ++y) {
            const std::size_t dst = static_cast<std::size_t>(y) * static_cast<std::size_t>(w) +
                                    static_cast<std::size_t>(x);
            out[dst] = {acc.r * inv, acc.g * inv, acc.b * inv};
            const std::size_t sub = static_cast<std::size_t>(std::clamp(y - radius, 0, h - 1)) *
                                        static_cast<std::size_t>(w) + static_cast<std::size_t>(x);
            const std::size_t add = static_cast<std::size_t>(std::clamp(y + radius + 1, 0, h - 1)) *
                                        static_cast<std::size_t>(w) + static_cast<std::size_t>(x);
            acc.r += in[add].r - in[sub].r;
            acc.g += in[add].g - in[sub].g;
            acc.b += in[add].b - in[sub].b;
        }
    }
    return out;
}

RgbF varianceBlend(RgbF a, RgbF b, RgbF mean, float t) noexcept {
    const float u = 1.0f - t;
    const float invNorm = 1.0f / std::sqrt(t * t + u * u);
    return {
        mean.r + ((a.r - mean.r) * t + (b.r - mean.r) * u) * invNorm,
        mean.g + ((a.g - mean.g) * t + (b.g - mean.g) * u) * invNorm,
        mean.b + ((a.b - mean.b) * t + (b.b - mean.b) * u) * invNorm,
    };
}

std::vector<RgbF> buildHighPassEqualized(const RgbaImage& src, float clampAmp, RgbF& outMean) {
    const int w = static_cast<int>(src.width);
    const int h = static_cast<int>(src.height);
    auto orig = toRgbFloat(src, outMean);
    const auto blur = boxBlurVert(boxBlurHoriz(orig, w, h, 24), w, h, 24);
    for (std::size_t i = 0; i < orig.size(); ++i) {
        orig[i] = {
            outMean.r + std::clamp(orig[i].r - blur[i].r, -clampAmp, clampAmp),
            outMean.g + std::clamp(orig[i].g - blur[i].g, -clampAmp, clampAmp),
            outMean.b + std::clamp(orig[i].b - blur[i].b, -clampAmp, clampAmp),
        };
    }
    return orig;
}

std::vector<RgbF> wrapTileHoriz(const std::vector<RgbF>& hp, int sw, int sh, int tw, RgbF mean) {
    const int ovX = sw - tw;
    std::vector<RgbF> hWrap(static_cast<std::size_t>(tw) * static_cast<std::size_t>(sh));
    for (int y = 0; y < sh; ++y) {
        const std::size_t sRow = static_cast<std::size_t>(y) * static_cast<std::size_t>(sw);
        const std::size_t dRow = static_cast<std::size_t>(y) * static_cast<std::size_t>(tw);
        for (int x = 0; x < tw; ++x) {
            if (x < ovX) {
                const float t = 0.5f - 0.5f * std::cos(kPi * (static_cast<float>(x) + 0.5f) / static_cast<float>(ovX));
                hWrap[dRow + static_cast<std::size_t>(x)] =
                    varianceBlend(hp[sRow + static_cast<std::size_t>(x)],
                                  hp[sRow + static_cast<std::size_t>(tw + x)], mean, t);
            } else {
                hWrap[dRow + static_cast<std::size_t>(x)] = hp[sRow + static_cast<std::size_t>(x)];
            }
        }
    }
    return hWrap;
}

RgbaImage wrapTileVert(const std::vector<RgbF>& hWrap, int tw, int sh, int th, RgbF mean) {
    const int ovY = sh - th;
    RgbaImage out = makeImage(static_cast<unsigned>(tw), static_cast<unsigned>(th), rgb(0, 0, 0));
    for (int y = 0; y < th; ++y) {
        const std::size_t topRow = static_cast<std::size_t>(y) * static_cast<std::size_t>(tw);
        const bool blendY = (y < ovY);
        const float ty = blendY
                             ? (0.5f - 0.5f * std::cos(kPi * (static_cast<float>(y) + 0.5f) / static_cast<float>(ovY)))
                             : 1.0f;
        const std::size_t botRow = blendY ? static_cast<std::size_t>(th + y) * static_cast<std::size_t>(tw) : 0u;
        for (int x = 0; x < tw; ++x) {
            const RgbF p = blendY
                               ? varianceBlend(hWrap[topRow + static_cast<std::size_t>(x)],
                                               hWrap[botRow + static_cast<std::size_t>(x)], mean, ty)
                               : hWrap[topRow + static_cast<std::size_t>(x)];
            setPixel(out, x, y,
                     rgb(clampByte(static_cast<int>(std::lround(p.r))),
                         clampByte(static_cast<int>(std::lround(p.g))),
                         clampByte(static_cast<int>(std::lround(p.b))), 255u));
        }
    }
    return out;
}

RgbaImage makeSeamlessPhotoTile(const RgbaImage& src, float clampAmp) {
    const int sw = static_cast<int>(src.width);
    const int sh = static_cast<int>(src.height);
    const int tw = static_cast<int>(kTW);
    const int th = static_cast<int>(kTH);
    if (sw < tw + 16 || sh < th + 16) {
        RgbaImage fallback = makeImage(kTW, kTH, rgb(20, 92, 58));
        blitImageResized(fallback, src, 0, 0, tw, th, {});
        return fallback;
    }
    RgbF mean{};
    const auto hp = buildHighPassEqualized(src, clampAmp, mean);
    const auto hWrap = wrapTileHoriz(hp, sw, sh, tw, mean);
    return wrapTileVert(hWrap, tw, sh, th, mean);
}

RgbaImage makeSeamlessMatteTile(Color base, std::uint32_t seed, float grainAmp) {
    RgbaImage img = makeImage(kTW, kTH, base);
    for (int y = 0; y < static_cast<int>(kTH); ++y) {
        for (int x = 0; x < static_cast<int>(kTW); ++x) {
            const float n = (hashFloat2D(x, y, seed) - 0.5f) * 2.0f * grainAmp;
            setPixel(img, x, y,
                     rgb(clampByte(static_cast<int>(std::lround(static_cast<float>(base.r) + n))),
                         clampByte(static_cast<int>(std::lround(static_cast<float>(base.g) + n))),
                         clampByte(static_cast<int>(std::lround(static_cast<float>(base.b) + n))), 255u));
        }
    }
    return img;
}

RgbaImage makeSeamlessWoodFallback(Color base, std::uint32_t seed) {
    RgbaImage img = makeImage(kTW, kTH, base);
    const float twoPiX = (2.0f * kPi) / static_cast<float>(kTW);
    const float twoPiY = (2.0f * kPi) / static_cast<float>(kTH);
    for (int y = 0; y < static_cast<int>(kTH); ++y) {
        for (int x = 0; x < static_cast<int>(kTW); ++x) {
            const float bend = 0.25f * std::sin(static_cast<float>(x) * twoPiX * 2.0f) +
                               0.12f * std::cos(static_cast<float>(x) * twoPiX * 5.0f);
            const float grain = std::sin(static_cast<float>(y) * twoPiY * 18.0f + bend) * 6.5f +
                                std::sin(static_cast<float>(y) * twoPiY * 43.0f + bend * 1.5f) * 3.0f;
            const float fine = (hashFloat2D(x, y, seed) - 0.5f) * 2.6f;
            const float d = grain + fine;
            setPixel(img, x, y,
                     rgb(clampByte(static_cast<int>(std::lround(static_cast<float>(base.r) + d))),
                         clampByte(static_cast<int>(std::lround(static_cast<float>(base.g) + d * 0.85f))),
                         clampByte(static_cast<int>(std::lround(static_cast<float>(base.b) + d * 0.70f))), 255u));
        }
    }
    return img;
}

struct PhotoTableDesc {
    std::string_view assetPath;
    Color fallbackBase;
    std::uint32_t seed;
    std::uint8_t kind; // 0 = baize/felt, 1 = wood, 2 = linen
};

constexpr std::array<PhotoTableDesc, 8> kPhotoTables{{
    {"tables/table_01_green_baize.png", rgb(20, 92, 58), 101u, 0u},
    {"tables/table_02_forest_felt.png", rgb(14, 59, 40), 102u, 0u},
    {"tables/table_03_navy_felt.png", rgb(24, 42, 72), 103u, 0u},
    {"tables/table_04_burgundy_felt.png", rgb(84, 27, 38), 104u, 0u},
    {"tables/table_05_charcoal_felt.png", rgb(47, 51, 56), 105u, 0u},
    {"tables/table_06_walnut_wood.png", rgb(74, 51, 36), 106u, 1u},
    {"tables/table_07_oak_wood.png", rgb(123, 93, 62), 107u, 1u},
    {"tables/table_08_taupe_linen.png", rgb(105, 96, 86), 108u, 2u},
}};

struct MatteTableDesc {
    Color base;
    std::uint32_t seed;
    float grainAmp;
};

constexpr std::array<MatteTableDesc, 6> kMatteTables{{
    {rgb(0, 128, 128), 201u, 0.8f},   // DesktopTeal98 (#008080)
    {rgb(58, 110, 165), 202u, 0.8f},  // DesktopBlueSlate (#3A6EA5)
    {rgb(110, 115, 120), 203u, 1.5f}, // NeutralGrayMatte (#6E7378)
    {rgb(22, 78, 80), 204u, 2.4f},    // MutedTealBaize (#164E50)
    {rgb(63, 90, 75), 205u, 2.4f},    // MutedSageCloth (#3F5A4B)
    {rgb(21, 35, 56), 206u, 2.4f},    // MidnightBlueFelt (#152338)
}};

// Short integer periods tile at 960 x 540. Keep the relief subtle behind ranks.
constexpr std::array<Color, 5> kDesktops{{
    rgb(26,100,166), rgb(86,89,128), rgb(10,82,64), rgb(83,53,96), rgb(103,38,48)
}};

int pattern(FeltStyle style, int x, int y) {
    switch (style) {
    case FeltStyle::PacificBlue: {
        const int u = (x + 6*(y/6%2)) % 12;
        if (u == 2 && y % 6 == 2) return -10;
        return u == 3 && y % 6 == 3 ? 10 : 0;
    }
    case FeltStyle::PlatinumWeave:
        return ((x/5+y/5) % 2 ? x : y) % 5 < 2 ? -5 : 4;
    case FeltStyle::Evergreen: {
        const int edge = std::min((x+y)%15,(x-y+540)%15);
        return edge == 0 ? -7 : edge == 1 ? 4 : 0;
    }
    case FeltStyle::Aubergine: {
        const int u = std::abs(x%30-15), v = std::abs(y%30-15);
        const int star = std::min(std::max(u,v)*2, (u+v)*3/2);
        if (star == 18 || star == 9) return 6;
        if (star == 16 || star == 8) return -6;
        return (u+v)%15 == 0 ? -3 : 0;
    }
    case FeltStyle::Claret: return (x+2*y)%6 < 3 ? 4 : -4;
    default: return 0;
    }
}

RgbaImage desktopTile(FeltStyle style, Color base) {
    auto tile = makeImage(kTW,kTH,base);
    for (unsigned y=0; y<kTH; ++y) {
        for (unsigned x=0; x<kTW; ++x) {
            const int d = pattern(style,x,y) + static_cast<int>(hashFloat2D(x,y,341u)*4)-2;
            setPixel(tile,x,y,rgb(clampByte(base.r+d),clampByte(base.g+d),clampByte(base.b+d)));
        }
    }
    return tile;
}

RgbaImage bakePhotoTable(std::size_t idx) {
    const PhotoTableDesc& desc = kPhotoTables[idx < kPhotoTables.size() ? idx : 0u];
    if (const auto raster = loadBakeryRaster(desc.assetPath)) {
        const float clampAmp = (desc.kind == 1u) ? 34.0f : 15.0f;
        auto tile = makeSeamlessPhotoTile(*raster, clampAmp);
        if (idx == static_cast<std::size_t>(FeltStyle::WarmTaupeLinen)) {
            // Soften the brightest fibres under small white pile labels.
            for (std::size_t i=0; i<tile.pixels.size(); i+=4) {
                auto* px=tile.pixels.data()+i;
                const int peak=std::max({px[0],px[1],px[2]});
                if (peak<=100) continue;
                const int limit=std::min(114,100+(peak-100)/2);
                for (int k=0;k<3;++k) px[k]=static_cast<std::uint8_t>(px[k]*limit/peak);
            }
        }
        return tile;
    }
    if (desc.kind == 1u) return makeSeamlessWoodFallback(desc.fallbackBase, desc.seed);
    return makeSeamlessMatteTile(desc.fallbackBase, desc.seed, desc.kind == 2u ? 3.2f : 2.8f);
}

} // namespace
} // namespace bc98::detail

namespace bc98 {

std::array<std::uint8_t, 3> feltSwatch(FeltStyle style) {
    if (style >= FeltStyle::PacificBlue && style < FeltStyle::Count) {
        const auto color = detail::kDesktops[static_cast<unsigned>(style) - static_cast<unsigned>(FeltStyle::PacificBlue)];
        return {color.r, color.g, color.b};
    }
    const auto i = static_cast<std::size_t>(style);
    constexpr auto n = detail::kPhotoTables.size();
    const auto base = i < n ? detail::kPhotoTables[i].fallbackBase
        : i - n < detail::kMatteTables.size() ? detail::kMatteTables[i - n].base
                                             : detail::kPhotoTables[0].fallbackBase;
    return {base.r, base.g, base.b};
}

RgbaImage bakeFeltTile(FeltStyle style) {
    if (style >= FeltStyle::PacificBlue && style < FeltStyle::Count) {
        const auto [r,g,b] = feltSwatch(style);
        return detail::desktopTile(style, detail::rgb(r,g,b));
    }
    const auto idx = static_cast<std::size_t>(style);
    if (idx < detail::kPhotoTables.size()) return detail::bakePhotoTable(idx);
    const std::size_t matteIdx = idx - detail::kPhotoTables.size();
    if (matteIdx < detail::kMatteTables.size()) {
        const auto& desc = detail::kMatteTables[matteIdx];
        return detail::makeSeamlessMatteTile(desc.base, desc.seed, desc.grainAmp);
    }
    return detail::bakePhotoTable(0u);
}

} // namespace bc98
