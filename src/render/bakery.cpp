// SPDX-License-Identifier: GPL-3.0-only
#include "bakery_detail.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <memory>
#include <mutex>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#ifdef BC98_HAS_NUSKI_PNG
#include <nuski/gfx/font.h>
#include <nuski/gfx/image.h>
#endif

namespace bc98::detail {

constexpr float kPi = 3.14159265358979323846f;
enum class TextAlign : std::uint8_t { Left, Center, Right };

float clamp01(float v) noexcept { return std::clamp(v, 0.0f, 1.0f); }

std::uint32_t hashU32(std::uint32_t x) noexcept {
    x ^= x >> 16u;
    x *= 0x7FEB352Du;
    x ^= x >> 15u;
    x *= 0x846CA68Bu;
    x ^= x >> 16u;
    return x;
}

std::uint32_t hash2D(int x, int y, std::uint32_t seed) noexcept {
    const std::uint32_t ux = static_cast<std::uint32_t>(x) * 374761393u;
    const std::uint32_t uy = static_cast<std::uint32_t>(y) * 668265263u;
    return hashU32(ux ^ uy ^ (seed * 2246822519u));
}

float hashFloat2D(int x, int y, std::uint32_t seed) noexcept {
    return static_cast<float>(hash2D(x, y, seed) & 0x00FFFFFFu) / 16777215.0f;
}

RgbaImage makeImage(unsigned w, unsigned h, Color fill) {
    RgbaImage img;
    img.width = w;
    img.height = h;
    img.pixels.resize(static_cast<std::size_t>(w) * static_cast<std::size_t>(h) * 4u);
    for (std::size_t i = 0; i < img.pixels.size(); i += 4u) {
        img.pixels[i + 0u] = fill.r;
        img.pixels[i + 1u] = fill.g;
        img.pixels[i + 2u] = fill.b;
        img.pixels[i + 3u] = fill.a;
    }
    return img;
}

static std::uint8_t clampU8(int v) noexcept {
    return static_cast<std::uint8_t>(std::clamp(v, 0, 255));
}

Color lerpColor(Color a, Color b, float t) noexcept {
    const float k = clamp01(t);
    auto mix = [k](std::uint8_t lo, std::uint8_t hi) {
        const float val = static_cast<float>(lo) + (static_cast<float>(hi) - static_cast<float>(lo)) * k;
        return clampU8(static_cast<int>(std::lround(val)));
    };
    return {mix(a.r, b.r), mix(a.g, b.g), mix(a.b, b.b), mix(a.a, b.a)};
}

Color shadeColor(Color c, int delta) noexcept {
    return {clampU8(c.r + delta), clampU8(c.g + delta), clampU8(c.b + delta), c.a};
}

static bool inBounds(const RgbaImage& img, int x, int y) noexcept {
    return x >= 0 && y >= 0 && static_cast<unsigned>(x) < img.width && static_cast<unsigned>(y) < img.height;
}

void setPixel(RgbaImage& img, int x, int y, Color c) noexcept {
    if (!inBounds(img, x, y)) return;
    const std::size_t idx = (static_cast<std::size_t>(y) * img.width + static_cast<std::size_t>(x)) * 4u;
    img.pixels[idx + 0u] = c.r;
    img.pixels[idx + 1u] = c.g;
    img.pixels[idx + 2u] = c.b;
    img.pixels[idx + 3u] = c.a;
}

Color getPixel(const RgbaImage& img, int x, int y) noexcept {
    if (!inBounds(img, x, y)) return {0, 0, 0, 0};
    const std::size_t idx = (static_cast<std::size_t>(y) * img.width + static_cast<std::size_t>(x)) * 4u;
    return {img.pixels[idx + 0u], img.pixels[idx + 1u], img.pixels[idx + 2u], img.pixels[idx + 3u]};
}

void blendPixel(RgbaImage& img, int x, int y, Color c) noexcept {
    if (!inBounds(img, x, y) || c.a == 0u) return;
    const std::size_t idx = (static_cast<std::size_t>(y) * img.width + static_cast<std::size_t>(x)) * 4u;
    if (c.a == 255u) {
        img.pixels[idx + 0u] = c.r;
        img.pixels[idx + 1u] = c.g;
        img.pixels[idx + 2u] = c.b;
        img.pixels[idx + 3u] = 255u;
        return;
    }
    const float sa = static_cast<float>(c.a) / 255.0f;
    const float da = static_cast<float>(img.pixels[idx + 3u]) / 255.0f;
    const float oa = sa + da * (1.0f - sa);
    if (oa <= 0.0f) return;
    auto comp = [sa, da, oa](std::uint8_t s, std::uint8_t d) {
        const float num = static_cast<float>(s) * sa + static_cast<float>(d) * da * (1.0f - sa);
        return clampU8(static_cast<int>(std::lround(num / oa)));
    };
    img.pixels[idx + 0u] = comp(c.r, img.pixels[idx + 0u]);
    img.pixels[idx + 1u] = comp(c.g, img.pixels[idx + 1u]);
    img.pixels[idx + 2u] = comp(c.b, img.pixels[idx + 2u]);
    img.pixels[idx + 3u] = clampU8(static_cast<int>(std::lround(oa * 255.0f)));
}

void blendPixelCov(RgbaImage& img, int x, int y, Color c, float cov) noexcept {
    if (cov <= 0.0f) return;
    const std::uint8_t alpha = clampU8(static_cast<int>(std::lround(static_cast<float>(c.a) * clamp01(cov))));
    blendPixel(img, x, y, {c.r, c.g, c.b, alpha});
}

float sdRoundedBox(float px, float py, float cx, float cy, float hw, float hh, float r) noexcept {
    const float qx = std::fabs(px - cx) - hw + r;
    const float qy = std::fabs(py - cy) - hh + r;
    const float mx = std::max(qx, 0.0f);
    const float my = std::max(qy, 0.0f);
    return std::sqrt(mx * mx + my * my) + std::min(std::max(qx, qy), 0.0f) - r;
}

void fillRect(RgbaImage& img, int x, int y, int w, int h, Color c) noexcept {
    const int minX = std::max(0, x);
    const int minY = std::max(0, y);
    const int maxX = std::min(static_cast<int>(img.width), x + w);
    const int maxY = std::min(static_cast<int>(img.height), y + h);
    for (int py = minY; py < maxY; ++py) {
        for (int px = minX; px < maxX; ++px) blendPixel(img, px, py, c);
    }
}

void strokeRect(RgbaImage& img, int x, int y, int w, int h, int t, Color c) noexcept {
    if (t <= 0 || w <= 0 || h <= 0) return;
    fillRect(img, x, y, w, t, c);
    fillRect(img, x, y + h - t, w, t, c);
    fillRect(img, x, y + t, t, h - 2 * t, c);
    fillRect(img, x + w - t, y + t, t, h - 2 * t, c);
}

void fillRoundedRect(RgbaImage& img, float x, float y, float w, float h, float r, Color c) noexcept {
    const float cx = x + w * 0.5f;
    const float cy = y + h * 0.5f;
    const float hw = w * 0.5f;
    const float hh = h * 0.5f;
    const int minX = std::max(0, static_cast<int>(std::floor(x - 1.0f)));
    const int minY = std::max(0, static_cast<int>(std::floor(y - 1.0f)));
    const int maxX = std::min(static_cast<int>(img.width), static_cast<int>(std::ceil(x + w + 1.0f)));
    const int maxY = std::min(static_cast<int>(img.height), static_cast<int>(std::ceil(y + h + 1.0f)));
    for (int py = minY; py < maxY; ++py) {
        for (int px = minX; px < maxX; ++px) {
            const float d = sdRoundedBox(px + 0.5f, py + 0.5f, cx, cy, hw, hh, r);
            if (d < 0.75f) blendPixelCov(img, px, py, c, 0.5f - d);
        }
    }
}

void strokeRoundedRect(RgbaImage& img, float x, float y, float w, float h, float r, float t, Color c) noexcept {
    const float cx = x + w * 0.5f;
    const float cy = y + h * 0.5f;
    const float hw = w * 0.5f;
    const float hh = h * 0.5f;
    const float halfT = t * 0.5f;
    const int minX = std::max(0, static_cast<int>(std::floor(x - t - 1.0f)));
    const int minY = std::max(0, static_cast<int>(std::floor(y - t - 1.0f)));
    const int maxX = std::min(static_cast<int>(img.width), static_cast<int>(std::ceil(x + w + t + 1.0f)));
    const int maxY = std::min(static_cast<int>(img.height), static_cast<int>(std::ceil(y + h + t + 1.0f)));
    for (int py = minY; py < maxY; ++py) {
        for (int px = minX; px < maxX; ++px) {
            const float d = std::fabs(sdRoundedBox(px + 0.5f, py + 0.5f, cx, cy, hw, hh, r) + halfT) - halfT;
            if (d < 0.75f) blendPixelCov(img, px, py, c, 0.5f - d);
        }
    }
}

void fillCircle(RgbaImage& img, float cx, float cy, float r, Color c) noexcept {
    const int minX = std::max(0, static_cast<int>(std::floor(cx - r - 1.5f)));
    const int minY = std::max(0, static_cast<int>(std::floor(cy - r - 1.5f)));
    const int maxX = std::min(static_cast<int>(img.width), static_cast<int>(std::ceil(cx + r + 1.5f)));
    const int maxY = std::min(static_cast<int>(img.height), static_cast<int>(std::ceil(cy + r + 1.5f)));
    for (int py = minY; py < maxY; ++py) {
        for (int px = minX; px < maxX; ++px) {
            const float d = std::hypot(px + 0.5f - cx, py + 0.5f - cy) - r;
            if (d < 0.75f) blendPixelCov(img, px, py, c, 0.5f - d);
        }
    }
}

void strokeCircle(RgbaImage& img, float cx, float cy, float r, float t, Color c) noexcept {
    const float halfT = t * 0.5f;
    const int minX = std::max(0, static_cast<int>(std::floor(cx - r - t - 1.5f)));
    const int minY = std::max(0, static_cast<int>(std::floor(cy - r - t - 1.5f)));
    const int maxX = std::min(static_cast<int>(img.width), static_cast<int>(std::ceil(cx + r + t + 1.5f)));
    const int maxY = std::min(static_cast<int>(img.height), static_cast<int>(std::ceil(cy + r + t + 1.5f)));
    for (int py = minY; py < maxY; ++py) {
        for (int px = minX; px < maxX; ++px) {
            const float d = std::fabs(std::hypot(px + 0.5f - cx, py + 0.5f - cy) - r) - halfT;
            if (d < 0.75f) blendPixelCov(img, px, py, c, 0.5f - d);
        }
    }
}

static float sdSegment(float px, float py, float ax, float ay, float bx, float by) noexcept {
    const float dx = bx - ax;
    const float dy = by - ay;
    const float denom = dx * dx + dy * dy;
    const float h = denom > 1e-6f ? clamp01(((px - ax) * dx + (py - ay) * dy) / denom) : 0.0f;
    return std::hypot(px - (ax + h * dx), py - (ay + h * dy));
}

void drawLine(RgbaImage& img, float ax, float ay, float bx, float by, float t, Color c) noexcept {
    const float halfT = t * 0.5f;
    const float pad = halfT + 1.5f;
    const int minX = std::max(0, static_cast<int>(std::floor(std::min(ax, bx) - pad)));
    const int minY = std::max(0, static_cast<int>(std::floor(std::min(ay, by) - pad)));
    const int maxX = std::min(static_cast<int>(img.width), static_cast<int>(std::ceil(std::max(ax, bx) + pad)));
    const int maxY = std::min(static_cast<int>(img.height), static_cast<int>(std::ceil(std::max(ay, by) + pad)));
    for (int py = minY; py < maxY; ++py) {
        for (int px = minX; px < maxX; ++px) {
            const float d = sdSegment(px + 0.5f, py + 0.5f, ax, ay, bx, by) - halfT;
            if (d < 0.75f) blendPixelCov(img, px, py, c, 0.5f - d);
        }
    }
}

void maskCardSilhouette(RgbaImage& img, float inset, float cornerR) noexcept {
    const float cx = static_cast<float>(img.width) * 0.5f;
    const float cy = static_cast<float>(img.height) * 0.5f;
    const float hw = cx - inset;
    const float hh = cy - inset;
    for (unsigned py = 0; py < img.height; ++py) {
        for (unsigned px = 0; px < img.width; ++px) {
            const float d = sdRoundedBox(px + 0.5f, py + 0.5f, cx, cy, hw, hh, cornerR);
            const float cov = clamp01(0.5f - d);
            const std::size_t idx = (static_cast<std::size_t>(py) * img.width + px) * 4u;
            img.pixels[idx + 3u] = clampU8(static_cast<int>(std::lround(static_cast<float>(img.pixels[idx + 3u]) * cov)));
        }
    }
}

void finalizeCardFrame(RgbaImage& img, Color border, float borderThick, float inset, float cornerR) noexcept {
    maskCardSilhouette(img, inset, cornerR);
    strokeRoundedRect(img, inset, inset,
                      static_cast<float>(img.width) - inset * 2.0f,
                      static_cast<float>(img.height) - inset * 2.0f,
                      cornerR, borderThick, border);
}

void compositeCornerMirrored(RgbaImage& dst, const RgbaImage& corner) noexcept {
    const int w = static_cast<int>(std::min(dst.width, corner.width));
    const int h = static_cast<int>(std::min(dst.height, corner.height));
    const int maxX = static_cast<int>(dst.width) - 1;
    const int maxY = static_cast<int>(dst.height) - 1;
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            const Color c = getPixel(corner, x, y);
            if (c.a == 0u) continue;
            blendPixel(dst, x, y, c);
            blendPixel(dst, maxX - x, maxY - y, c);
        }
    }
}

// ---------------------------------------------------------------------------
// Cached PNG raster loader + high-quality area-averaged resampling & grading
// ---------------------------------------------------------------------------

namespace {

std::filesystem::path defaultAssetsDir() {
#ifdef BC98_ASSETS_DIR
    return std::filesystem::path(BC98_ASSETS_DIR);
#else
    return std::filesystem::path("assets");
#endif
}

struct CachedRaster {
    RgbaImage image;
    bool whiteMatte{false};
    FitRect alphaBounds{0, 0, 0, 0};
};

struct RasterCacheState {
    std::mutex mutex;
    std::filesystem::path assetsDir{defaultAssetsDir()};
    std::unordered_map<std::string, std::shared_ptr<const CachedRaster>> rasters;
};

RasterCacheState& rasterCache() {
    static RasterCacheState state;
    return state;
}

#ifdef BC98_HAS_NUSKI_PNG
std::optional<std::vector<std::uint8_t>> readBinaryFile(const std::filesystem::path& filePath) {
    std::error_code ec;
    const auto fsize = std::filesystem::file_size(filePath, ec);
    if (ec || fsize == 0u || fsize > 32u * 1024u * 1024u) return std::nullopt;
    std::ifstream in(filePath, std::ios::binary);
    if (!in) return std::nullopt;
    std::vector<std::uint8_t> bytes(static_cast<std::size_t>(fsize));
    in.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    if (!in || static_cast<std::size_t>(in.gcount()) != bytes.size()) return std::nullopt;
    return bytes;
}

std::shared_ptr<CachedRaster> decodePngFromDisk(const std::filesystem::path& filePath) {
    const auto bytes = readBinaryFile(filePath);
    if (!bytes) return nullptr;
    auto decoded = nuski::gfx::decodePng(std::span<const std::uint8_t>(*bytes));
    if (!decoded || decoded->width == 0u || decoded->height == 0u) return nullptr;
    const std::size_t expected = static_cast<std::size_t>(decoded->width) * decoded->height * 4u;
    if (decoded->pixels.size() != expected) return nullptr;
    auto out = std::make_shared<CachedRaster>();
    out->image.width = decoded->width;
    out->image.height = decoded->height;
    out->image.pixels = std::move(decoded->pixels);
    return out;
}
#else
std::shared_ptr<CachedRaster> decodePngFromDisk(const std::filesystem::path& filePath) {
    (void)filePath;
    return nullptr;
}
#endif

constexpr std::array<std::uint8_t, 16> kBayer4x4{{
    0u, 8u, 2u, 10u,
    12u, 4u, 14u, 6u,
    3u, 11u, 1u, 9u,
    15u, 7u, 13u, 5u,
}};

float bayerThreshold(int x, int y) noexcept {
    const int idx = ((y & 3) << 2) | (x & 3);
    return (static_cast<float>(kBayer4x4[static_cast<std::size_t>(idx)]) + 0.5f) / 16.0f;
}

float pixelLuma(Color c) noexcept {
    return (0.299f * static_cast<float>(c.r) +
            0.587f * static_cast<float>(c.g) +
            0.114f * static_cast<float>(c.b)) / 255.0f;
}

Color sampleBoxArea(const RgbaImage& src, float sx0, float sy0, float sx1, float sy1) noexcept {
    const int ix0 = std::max(0, static_cast<int>(std::floor(sx0)));
    const int iy0 = std::max(0, static_cast<int>(std::floor(sy0)));
    const int ix1 = std::min(static_cast<int>(src.width) - 1, static_cast<int>(std::ceil(sx1)) - 1);
    const int iy1 = std::min(static_cast<int>(src.height) - 1, static_cast<int>(std::ceil(sy1)) - 1);
    float sumR = 0.0f;
    float sumG = 0.0f;
    float sumB = 0.0f;
    float sumA = 0.0f;
    float sumW = 0.0f;
    for (int iy = iy0; iy <= iy1; ++iy) {
        const float wy = std::min(sy1, static_cast<float>(iy + 1)) - std::max(sy0, static_cast<float>(iy));
        if (wy <= 0.0f) continue;
        for (int ix = ix0; ix <= ix1; ++ix) {
            const float wx = std::min(sx1, static_cast<float>(ix + 1)) - std::max(sx0, static_cast<float>(ix));
            if (wx <= 0.0f) continue;
            const std::size_t p = (static_cast<std::size_t>(iy) * src.width + static_cast<std::size_t>(ix)) * 4u;
            const float w = wx * wy;
            const float sa = static_cast<float>(src.pixels[p + 3u]) / 255.0f;
            sumR += static_cast<float>(src.pixels[p + 0u]) * sa * w;
            sumG += static_cast<float>(src.pixels[p + 1u]) * sa * w;
            sumB += static_cast<float>(src.pixels[p + 2u]) * sa * w;
            sumA += sa * w;
            sumW += w;
        }
    }
    if (sumW <= 1e-6f || sumA <= 1e-6f) return {0, 0, 0, 0};
    return {
        clampU8(static_cast<int>(std::lround(sumR / sumA))),
        clampU8(static_cast<int>(std::lround(sumG / sumA))),
        clampU8(static_cast<int>(std::lround(sumB / sumA))),
        clampU8(static_cast<int>(std::lround((sumA / sumW) * 255.0f))),
    };
}

Color sampleBilinear(const RgbaImage& src, float sx, float sy) noexcept {
    const float cx = std::clamp(sx - 0.5f, 0.0f, static_cast<float>(src.width - 1u));
    const float cy = std::clamp(sy - 0.5f, 0.0f, static_cast<float>(src.height - 1u));
    const int xA = static_cast<int>(std::floor(cx));
    const int yA = static_cast<int>(std::floor(cy));
    const int xB = std::min(static_cast<int>(src.width - 1u), xA + 1);
    const int yB = std::min(static_cast<int>(src.height - 1u), yA + 1);
    const float fx = cx - static_cast<float>(xA);
    const float fy = cy - static_cast<float>(yA);
    const Color top = lerpColor(getPixel(src, xA, yA), getPixel(src, xB, yA), fx);
    const Color bot = lerpColor(getPixel(src, xA, yB), getPixel(src, xB, yB), fx);
    return lerpColor(top, bot, fy);
}

Color sampleSourceRegion(const RgbaImage& src, float sx0, float sy0, float sx1, float sy1) noexcept {
    if ((sx1 - sx0) < 1.0f && (sy1 - sy0) < 1.0f) {
        return sampleBilinear(src, (sx0 + sx1) * 0.5f, (sy0 + sy1) * 0.5f);
    }
    return sampleBoxArea(src, sx0, sy0, sx1, sy1);
}

Color applyBlitFilter(Color px, int dstX, int dstY, const BlitOptions& opts) noexcept {
    if (opts.filter == BlitFilter::None) return px;
    if (opts.filter == BlitFilter::TintMultiply) {
        return {
            static_cast<std::uint8_t>((static_cast<int>(px.r) * opts.tint.r + 127) / 255),
            static_cast<std::uint8_t>((static_cast<int>(px.g) * opts.tint.g + 127) / 255),
            static_cast<std::uint8_t>((static_cast<int>(px.b) * opts.tint.b + 127) / 255),
            static_cast<std::uint8_t>((static_cast<int>(px.a) * opts.tint.a + 127) / 255),
        };
    }
    if (opts.filter == BlitFilter::RecolorMask) {
        return {
            opts.tint.r,
            opts.tint.g,
            opts.tint.b,
            static_cast<std::uint8_t>((static_cast<int>(px.a) * opts.tint.a + 127) / 255),
        };
    }
    const float luma = pixelLuma(px);
    if (opts.filter == BlitFilter::Monochrome) {
        const float stretched = std::clamp(0.50f + (luma - 0.52f) * 1.55f, 0.06f, 0.95f);
        const std::uint8_t g = clampU8(static_cast<int>(std::lround(stretched * 255.0f)));
        return {g, g, g, px.a};
    }
    if (opts.filter == BlitFilter::HalftoneDither) {
        const Color chosen = (luma < bayerThreshold(dstX, dstY)) ? opts.tint : opts.bgColor;
        return {chosen.r, chosen.g, chosen.b, px.a};
    }
    const float inv = clamp01((1.0f - luma) * 1.08f);
    const Color neg = lerpColor(opts.bgColor, opts.tint, inv);
    return {neg.r, neg.g, neg.b, px.a};
}

bool hasOpaqueWhiteCorners(const RgbaImage& img) noexcept {
    if (img.width < 2u || img.height < 2u) return false;
    const std::array<Color, 4> corners{{
        getPixel(img, 0, 0),
        getPixel(img, static_cast<int>(img.width - 1u), 0),
        getPixel(img, 0, static_cast<int>(img.height - 1u)),
        getPixel(img, static_cast<int>(img.width - 1u), static_cast<int>(img.height - 1u)),
    }};
    for (Color c : corners) {
        if (c.a < 250u || pixelLuma(c) < 0.92f) return false;
    }
    return true;
}

float suitPixelAlpha(const RgbaImage& img, int x, int y, bool whiteMatte) noexcept {
    const Color c = getPixel(img, x, y);
    if (!whiteMatte) return static_cast<float>(c.a) / 255.0f;
    return clamp01((1.0f - pixelLuma(c)) * 1.15f);
}

FitRect findSuitAlphaBounds(const RgbaImage& img, bool whiteMatte) noexcept {
    int minX = static_cast<int>(img.width);
    int minY = static_cast<int>(img.height);
    int maxX = -1;
    int maxY = -1;
    for (int y = 0; y < static_cast<int>(img.height); ++y) {
        for (int x = 0; x < static_cast<int>(img.width); ++x) {
            if (suitPixelAlpha(img, x, y, whiteMatte) > 0.08f) {
                minX = std::min(minX, x);
                minY = std::min(minY, y);
                maxX = std::max(maxX, x);
                maxY = std::max(maxY, y);
            }
        }
    }
    if (maxX < minX || maxY < minY) {
        return {0, 0, static_cast<int>(img.width), static_cast<int>(img.height)};
    }
    return {minX, minY, maxX - minX + 1, maxY - minY + 1};
}

float sampleSuitMaskBox(const RgbaImage& src, float sx0, float sy0, float sx1, float sy1, bool whiteMatte) noexcept {
    const int ix0 = std::max(0, static_cast<int>(std::floor(sx0)));
    const int iy0 = std::max(0, static_cast<int>(std::floor(sy0)));
    const int ix1 = std::min(static_cast<int>(src.width) - 1, static_cast<int>(std::ceil(sx1)) - 1);
    const int iy1 = std::min(static_cast<int>(src.height) - 1, static_cast<int>(std::ceil(sy1)) - 1);
    float sumA = 0.0f;
    float sumW = 0.0f;
    for (int iy = iy0; iy <= iy1; ++iy) {
        const float wy = std::min(sy1, static_cast<float>(iy + 1)) - std::max(sy0, static_cast<float>(iy));
        if (wy <= 0.0f) continue;
        for (int ix = ix0; ix <= ix1; ++ix) {
            const float wx = std::min(sx1, static_cast<float>(ix + 1)) - std::max(sx0, static_cast<float>(ix));
            if (wx <= 0.0f) continue;
            sumA += suitPixelAlpha(src, ix, iy, whiteMatte) * wx * wy;
            sumW += wx * wy;
        }
    }
    return sumW > 1e-6f ? clamp01(sumA / sumW) : 0.0f;
}

std::vector<float> buildOutlineMask(const std::vector<float>& mask, int w, int h, int strokePx) {
    std::vector<float> out(mask.size(), 0.0f);
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            const float a = mask[static_cast<std::size_t>(y) * static_cast<std::size_t>(w) + static_cast<std::size_t>(x)];
            if (a <= 0.02f) continue;
            float minNb = 1.0f;
            for (int dy = -strokePx; dy <= strokePx; ++dy) {
                for (int dx = -strokePx; dx <= strokePx; ++dx) {
                    const int nx = x + dx;
                    const int ny = y + dy;
                    const float na = (nx >= 0 && ny >= 0 && nx < w && ny < h)
                        ? mask[static_cast<std::size_t>(ny) * static_cast<std::size_t>(w) + static_cast<std::size_t>(nx)]
                        : 0.0f;
                    minNb = std::min(minNb, na);
                }
            }
            out[static_cast<std::size_t>(y) * static_cast<std::size_t>(w) + static_cast<std::size_t>(x)] =
                a * (1.0f - minNb);
        }
    }
    return out;
}

std::string_view suitAssetPath(Suit suit) noexcept {
    static constexpr std::array<std::string_view, 4> kPaths{{
        "cards/suits/spade.png",
        "cards/suits/heart.png",
        "cards/suits/club.png",
        "cards/suits/diamond.png",
    }};
    return kPaths[static_cast<std::size_t>(suit) & 3u];
}

std::vector<float> resampleSuitMask(const RgbaImage& src, const FitRect& bounds,
                                    int dstW, int dstH, bool whiteMatte, bool flipY) {
    std::vector<float> mask(static_cast<std::size_t>(dstW) * static_cast<std::size_t>(dstH), 0.0f);
    for (int dy = 0; dy < dstH; ++dy) {
        const int srcRow = flipY ? (dstH - 1 - dy) : dy;
        const float sy0 = static_cast<float>(bounds.y) + (static_cast<float>(srcRow) * bounds.h) / dstH;
        const float sy1 = static_cast<float>(bounds.y) + (static_cast<float>(srcRow + 1) * bounds.h) / dstH;
        for (int dx = 0; dx < dstW; ++dx) {
            const float sx0 = static_cast<float>(bounds.x) + (static_cast<float>(dx) * bounds.w) / dstW;
            const float sx1 = static_cast<float>(bounds.x) + (static_cast<float>(dx + 1) * bounds.w) / dstW;
            mask[static_cast<std::size_t>(dy) * static_cast<std::size_t>(dstW) + static_cast<std::size_t>(dx)] =
                sampleSuitMaskBox(src, sx0, sy0, sx1, sy1, whiteMatte);
        }
    }
    return mask;
}

void compositeSuitMask(RgbaImage& img, const std::vector<float>& mask, int ox, int oy,
                       int dstW, int dstH, Color c, PipMode mode) noexcept {
    for (int dy = 0; dy < dstH; ++dy) {
        for (int dx = 0; dx < dstW; ++dx) {
            float cov = mask[static_cast<std::size_t>(dy) * static_cast<std::size_t>(dstW) + static_cast<std::size_t>(dx)];
            if (mode == PipMode::Dithered && cov > 0.04f) {
                cov = (cov >= bayerThreshold(ox + dx, oy + dy)) ? cov : (cov * 0.14f);
            }
            if (cov > 0.0f) blendPixelCov(img, ox + dx, oy + dy, c, cov);
        }
    }
}

std::shared_ptr<const CachedRaster> loadCachedRasterEntry(std::string_view relativePath) {
    auto& state = rasterCache();
    std::filesystem::path fullPath;
    const std::string key(relativePath);
    {
        std::lock_guard<std::mutex> lock(state.mutex);
        const auto it = state.rasters.find(key);
        if (it != state.rasters.end()) return it->second;
        fullPath = state.assetsDir / relativePath;
    }
    auto loaded = decodePngFromDisk(fullPath);
    if (loaded != nullptr && relativePath.starts_with("cards/suits/")) {
        loaded->whiteMatte = hasOpaqueWhiteCorners(loaded->image);
        loaded->alphaBounds = findSuitAlphaBounds(loaded->image, loaded->whiteMatte);
    }
    {
        std::lock_guard<std::mutex> lock(state.mutex);
        auto [it, inserted] = state.rasters.emplace(key, std::move(loaded));
        return it->second;
    }
}

void drawSuitPipRaster(RgbaImage& img, const CachedRaster& entry, float cx, float cy,
                       float radius, Color c, PipMode mode, bool flipY) {
    const FitRect bounds = entry.alphaBounds;
    const float maxDim = static_cast<float>(std::max(bounds.w, bounds.h));
    const float scale = (radius * 1.92f) / std::max(1.0f, maxDim);
    const int dstW = std::max(1, static_cast<int>(std::lround(static_cast<float>(bounds.w) * scale)));
    const int dstH = std::max(1, static_cast<int>(std::lround(static_cast<float>(bounds.h) * scale)));
    const int ox = static_cast<int>(std::lround(cx - static_cast<float>(dstW) * 0.5f));
    const int oy = static_cast<int>(std::lround(cy - static_cast<float>(dstH) * 0.5f));
    const std::vector<float> mask = resampleSuitMask(entry.image, bounds, dstW, dstH, entry.whiteMatte, flipY);
    const int strokePx = std::max(1, static_cast<int>(std::lround(radius * 0.14f)));
    const std::vector<float> effective = (mode == PipMode::Outline) ? buildOutlineMask(mask, dstW, dstH, strokePx) : mask;
    compositeSuitMask(img, effective, ox, oy, dstW, dstH, c, mode);
}

} // namespace

std::shared_ptr<const RgbaImage> loadBakeryRaster(std::string_view relativePath) {
    const auto entry = loadCachedRasterEntry(relativePath);
    if (entry == nullptr) return nullptr;
    return std::shared_ptr<const RgbaImage>(entry, &entry->image);
}

FitRect computeFitRect(unsigned srcW, unsigned srcH, int frameX, int frameY, int frameW, int frameH) noexcept {
    if (srcW == 0u || srcH == 0u || frameW <= 0 || frameH <= 0) {
        return {frameX, frameY, std::max(0, frameW), std::max(0, frameH)};
    }
    const float sx = static_cast<float>(frameW) / static_cast<float>(srcW);
    const float sy = static_cast<float>(frameH) / static_cast<float>(srcH);
    const float sc = std::min(sx, sy);
    const int fitW = std::max(1, static_cast<int>(std::lround(static_cast<float>(srcW) * sc)));
    const int fitH = std::max(1, static_cast<int>(std::lround(static_cast<float>(srcH) * sc)));
    return {frameX + (frameW - fitW) / 2, frameY + (frameH - fitH) / 2, fitW, fitH};
}

static void blitResizedRow(RgbaImage& dst, const RgbaImage& src, int dstX, int py,
                           int dstW, int minDx, int maxDx, float scaleX,
                           float sy0, float sy1, const BlitOptions& opts) noexcept {
    for (int dx = minDx; dx < maxDx; ++dx) {
        const int sxIdx = opts.rot180 ? (dstW - 1 - dx) : dx;
        const float sx0 = static_cast<float>(sxIdx) * scaleX;
        const float sx1 = static_cast<float>(sxIdx + 1) * scaleX;
        const Color sampled = sampleSourceRegion(src, sx0, sy0, sx1, sy1);
        blendPixel(dst, dstX + dx, py, applyBlitFilter(sampled, dstX + dx, py, opts));
    }
}

void blitImageResized(RgbaImage& dst, const RgbaImage& src, int dstX, int dstY,
                      int dstW, int dstH, const BlitOptions& opts) noexcept {
    if (src.width == 0u || src.height == 0u || dstW <= 0 || dstH <= 0) return;
    const float scaleX = static_cast<float>(src.width) / static_cast<float>(dstW);
    const float scaleY = static_cast<float>(src.height) / static_cast<float>(dstH);
    const int minDx = std::max(0, -dstX);
    const int maxDx = std::min(dstW, static_cast<int>(dst.width) - dstX);
    const int minDy = std::max(0, -dstY);
    const int maxDy = std::min(dstH, static_cast<int>(dst.height) - dstY);
    for (int dy = minDy; dy < maxDy; ++dy) {
        const int syIdx = opts.rot180 ? (dstH - 1 - dy) : dy;
        const float sy0 = static_cast<float>(syIdx) * scaleY;
        const float sy1 = static_cast<float>(syIdx + 1) * scaleY;
        blitResizedRow(dst, src, dstX, dstY + dy, dstW, minDx, maxDx, scaleX, sy0, sy1, opts);
    }
}

FitRect blitImageFitted(RgbaImage& dst, const RgbaImage& src, int frameX, int frameY,
                        int frameW, int frameH, const BlitOptions& opts) noexcept {
    const FitRect fit = computeFitRect(src.width, src.height, frameX, frameY, frameW, frameH);
    blitImageResized(dst, src, fit.x, fit.y, fit.w, fit.h, opts);
    return fit;
}

// ---------------------------------------------------------------------------
// Procedural suit SDFs (used as clean fallback when PNG rasters are absent)
// ---------------------------------------------------------------------------

static float sdHeartNorm(float x, float y) noexcept {
    const float ax = std::fabs(x);
    if (y + ax > 1.0f) {
        const float dx = ax - 0.25f;
        const float dy = y - 0.75f;
        return std::sqrt(dx * dx + dy * dy) - 0.35355339f;
    }
    const float d1 = ax * ax + (y - 1.0f) * (y - 1.0f);
    const float m = 0.5f * std::max(ax + y, 0.0f);
    const float d2 = (ax - m) * (ax - m) + (y - m) * (y - m);
    const float sgn = (ax - y) >= 0.0f ? 1.0f : -1.0f;
    return std::sqrt(std::min(d1, d2)) * sgn;
}

static float sdStem(float u, float v, float topY, float botY, float topW, float botW, float power) noexcept {
    const float au = std::fabs(u);
    const float t = clamp01((v - topY) / std::max(0.01f, botY - topY));
    const float halfW = topW + (botW - topW) * std::pow(t, power);
    const float dx = au - halfW;
    const float dy = std::max(topY - v, v - botY);
    if (dy <= 0.0f) return dx;
    return dx > 0.0f ? std::hypot(dx, dy) : dy;
}

static float sdSpadeBlade(float ax, float v) noexcept {
    constexpr float kTipY = -0.95f;
    constexpr float kEqY = 0.18f;
    constexpr float kMaxW = 0.76f;
    if (v < kTipY) return std::hypot(ax, v - kTipY);
    if (v > kEqY) return std::hypot(std::max(ax - kMaxW, 0.0f), v - kEqY);
    const float span = kEqY - kTipY;
    const float t = (v - kTipY) / span;
    const float angle = t * (kPi * 0.5f);
    const float s = std::sin(angle);
    const float c = std::cos(angle);
    const float w = kMaxW * std::pow(std::max(s, 0.0f), 1.45f);
    const float dwDv = (s > 1e-4f) ? ((kMaxW / span) * 1.45f * (kPi * 0.5f) * std::pow(s, 0.45f) * c) : 0.0f;
    return (ax - w) / std::hypot(1.0f, dwDv);
}

static float sdSpadeNorm(float u, float v) noexcept {
    const float ax = std::fabs(u);
    const float blade = sdSpadeBlade(ax, v);
    const float lobe = std::hypot(ax - 0.39f, v - 0.18f) - 0.37f;
    const float center = std::hypot(ax, v - 0.08f) - 0.24f;
    const float stem = sdStem(u, v, 0.20f, 0.94f, 0.075f, 0.39f, 2.8f);
    return std::min({blade, lobe, center, stem});
}

static float sdClubNorm(float u, float v) noexcept {
    const float cTop = std::hypot(u, v + 0.43f) - 0.39f;
    const float cL = std::hypot(u + 0.42f, v - 0.09f) - 0.39f;
    const float cR = std::hypot(u - 0.42f, v - 0.09f) - 0.39f;
    const float bridge = sdRoundedBox(u, v, 0.0f, -0.05f, 0.24f, 0.24f, 0.06f);
    const float stem = sdStem(u, v, 0.16f, 0.92f, 0.085f, 0.36f, 2.2f);
    return std::min({cTop, cL, cR, bridge, stem});
}

static float sdSuitNormalized(Suit suit, float u, float v) noexcept {
    if (suit == Suit::Hearts) {
        return sdHeartNorm(u * 0.65f, 0.55f - v * 0.60f) / 0.62f;
    }
    if (suit == Suit::Diamonds) {
        const float rx = 0.76f;
        const float ry = 0.96f;
        const float num = std::fabs(u) * ry + std::fabs(v) * rx - rx * ry;
        return num / std::hypot(rx, ry);
    }
    if (suit == Suit::Spades) return sdSpadeNorm(u, v);
    return sdClubNorm(u, v);
}

static float pipCoverage(float dPx, float radius, int px, int py, PipMode mode) noexcept {
    if (mode == PipMode::Outline) {
        const float stroke = std::max(1.15f, radius * 0.14f);
        const float ring = std::fabs(dPx + stroke * 0.5f) - stroke * 0.5f;
        return clamp01(0.5f - ring);
    }
    if (mode == PipMode::Dithered) {
        const float base = clamp01(0.5f - dPx);
        return (base >= bayerThreshold(px, py)) ? base : base * 0.16f;
    }
    return clamp01(0.5f - dPx);
}

static void drawSuitPipProcedural(RgbaImage& img, Suit suit, float cx, float cy,
                                  float radius, Color c, PipMode mode, bool flipY) noexcept {
    const int minX = std::max(0, static_cast<int>(std::floor(cx - radius - 2.0f)));
    const int minY = std::max(0, static_cast<int>(std::floor(cy - radius - 2.0f)));
    const int maxX = std::min(static_cast<int>(img.width), static_cast<int>(std::ceil(cx + radius + 2.0f)));
    const int maxY = std::min(static_cast<int>(img.height), static_cast<int>(std::ceil(cy + radius + 2.0f)));
    const float invR = 1.0f / radius;
    const float dirY = flipY ? -1.0f : 1.0f;
    for (int py = minY; py < maxY; ++py) {
        for (int px = minX; px < maxX; ++px) {
            const float u = (px + 0.5f - cx) * invR;
            const float v = (py + 0.5f - cy) * invR * dirY;
            const float dPx = sdSuitNormalized(suit, u, v) * radius;
            if (dPx < 1.2f) blendPixelCov(img, px, py, c, pipCoverage(dPx, radius, px, py, mode));
        }
    }
}

void drawSuitPip(RgbaImage& img, Suit suit, float cx, float cy, float radius,
                 Color c, PipMode mode, bool flipY) {
    if (radius <= 0.5f) return;
    if (const auto entry = loadCachedRasterEntry(suitAssetPath(suit))) {
        drawSuitPipRaster(img, *entry, cx, cy, radius, c, mode, flipY);
        return;
    }
    drawSuitPipProcedural(img, suit, cx, cy, radius, c, mode, flipY);
}

// ---------------------------------------------------------------------------
// Fallback bitmap font (used ONLY when BC98_ENGINE_ONLY=ON or no TTF exists)
// ---------------------------------------------------------------------------

// Bold crisp 8x12 card-index & title font (ASCII 32..95). Note: '8' properly closed!
static constexpr std::array<std::array<std::uint8_t, 12>, 64> kFont8x12{{
    {{0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00}}, // ' '
    {{0x18,0x18,0x18,0x18,0x18,0x18,0x18,0x00,0x00,0x18,0x18,0x00}}, // '!'
    {{0x36,0x36,0x24,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00}}, // '"'
    {{0x24,0x24,0x7E,0x7E,0x24,0x24,0x7E,0x7E,0x24,0x24,0x00,0x00}}, // '#'
    {{0x18,0x3E,0x63,0x60,0x3C,0x0E,0x03,0x63,0x3E,0x18,0x00,0x00}}, // '$'
    {{0x62,0x66,0x0C,0x0C,0x18,0x30,0x30,0x66,0x46,0x00,0x00,0x00}}, // '%'
    {{0x1C,0x36,0x36,0x1C,0x38,0x6E,0x66,0x66,0x3B,0x00,0x00,0x00}}, // '&'
    {{0x18,0x18,0x30,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00}}, // '\''
    {{0x0C,0x18,0x30,0x30,0x30,0x30,0x30,0x30,0x18,0x0C,0x00,0x00}}, // '('
    {{0x30,0x18,0x0C,0x0C,0x0C,0x0C,0x0C,0x0C,0x18,0x30,0x00,0x00}}, // ')'
    {{0x00,0x18,0x5A,0x3C,0x7E,0x3C,0x5A,0x18,0x00,0x00,0x00,0x00}}, // '*'
    {{0x00,0x00,0x18,0x18,0x7E,0x7E,0x18,0x18,0x00,0x00,0x00,0x00}}, // '+'
    {{0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x18,0x18,0x18,0x30,0x00}}, // ','
    {{0x00,0x00,0x00,0x00,0x00,0x7E,0x7E,0x00,0x00,0x00,0x00,0x00}}, // '-'
    {{0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x18,0x18,0x00,0x00}}, // '.'
    {{0x03,0x03,0x06,0x06,0x0C,0x18,0x30,0x30,0x60,0x60,0x00,0x00}}, // '/'
    {{0x3C,0x7E,0x66,0x66,0x66,0x66,0x66,0x66,0x7E,0x3C,0x00,0x00}}, // '0'
    {{0x18,0x38,0x78,0x18,0x18,0x18,0x18,0x18,0x7E,0x7E,0x00,0x00}}, // '1'
    {{0x3C,0x7E,0x63,0x03,0x06,0x1C,0x30,0x60,0x7F,0x7F,0x00,0x00}}, // '2'
    {{0x3C,0x7E,0x63,0x03,0x1E,0x1E,0x03,0x63,0x7E,0x3C,0x00,0x00}}, // '3'
    {{0x06,0x0E,0x1E,0x36,0x66,0x7F,0x7F,0x06,0x06,0x06,0x00,0x00}}, // '4'
    {{0x7F,0x7F,0x60,0x60,0x7E,0x63,0x03,0x63,0x7E,0x3C,0x00,0x00}}, // '5'
    {{0x1C,0x3E,0x60,0x60,0x7E,0x63,0x63,0x63,0x7E,0x3C,0x00,0x00}}, // '6'
    {{0x7F,0x7F,0x03,0x06,0x06,0x0C,0x0C,0x18,0x18,0x18,0x00,0x00}}, // '7'
    {{0x3C,0x7E,0x66,0x66,0x3C,0x3C,0x66,0x66,0x7E,0x3C,0x00,0x00}}, // '8'
    {{0x3C,0x7E,0x63,0x63,0x7F,0x3F,0x03,0x03,0x7E,0x3C,0x00,0x00}}, // '9'
    {{0x00,0x00,0x18,0x18,0x00,0x00,0x00,0x18,0x18,0x00,0x00,0x00}}, // ':'
    {{0x00,0x00,0x18,0x18,0x00,0x00,0x00,0x18,0x18,0x30,0x00,0x00}}, // ';'
    {{0x06,0x0C,0x18,0x30,0x60,0x60,0x30,0x18,0x0C,0x06,0x00,0x00}}, // '<'
    {{0x00,0x00,0x00,0x7E,0x7E,0x00,0x7E,0x7E,0x00,0x00,0x00,0x00}}, // '='
    {{0x60,0x30,0x18,0x0C,0x06,0x06,0x0C,0x18,0x30,0x60,0x00,0x00}}, // '>'
    {{0x3C,0x7E,0x63,0x06,0x0C,0x18,0x18,0x00,0x18,0x18,0x00,0x00}}, // '?'
    {{0x3C,0x7E,0x63,0x6F,0x6B,0x6B,0x6F,0x60,0x7E,0x3C,0x00,0x00}}, // '@'
    {{0x18,0x3C,0x66,0x66,0x66,0x7E,0x7E,0x66,0x66,0x66,0x00,0x00}}, // 'A'
    {{0x7C,0x7E,0x63,0x63,0x7E,0x7E,0x63,0x63,0x7E,0x7C,0x00,0x00}}, // 'B'
    {{0x3C,0x7E,0x63,0x60,0x60,0x60,0x60,0x63,0x7E,0x3C,0x00,0x00}}, // 'C'
    {{0x78,0x7C,0x66,0x63,0x63,0x63,0x63,0x66,0x7C,0x78,0x00,0x00}}, // 'D'
    {{0x7F,0x7F,0x60,0x60,0x7C,0x7C,0x60,0x60,0x7F,0x7F,0x00,0x00}}, // 'E'
    {{0x7F,0x7F,0x60,0x60,0x7C,0x7C,0x60,0x60,0x60,0x60,0x00,0x00}}, // 'F'
    {{0x3C,0x7E,0x63,0x60,0x6F,0x6F,0x63,0x63,0x7E,0x3F,0x00,0x00}}, // 'G'
    {{0x63,0x63,0x63,0x63,0x7F,0x7F,0x63,0x63,0x63,0x63,0x00,0x00}}, // 'H'
    {{0x7E,0x7E,0x18,0x18,0x18,0x18,0x18,0x18,0x7E,0x7E,0x00,0x00}}, // 'I'
    {{0x0F,0x0F,0x06,0x06,0x06,0x06,0x66,0x66,0x7E,0x3C,0x00,0x00}}, // 'J'
    {{0x63,0x66,0x6C,0x78,0x70,0x78,0x6C,0x66,0x63,0x63,0x00,0x00}}, // 'K'
    {{0x60,0x60,0x60,0x60,0x60,0x60,0x60,0x60,0x7F,0x7F,0x00,0x00}}, // 'L'
    {{0x63,0x77,0x7F,0x6B,0x6B,0x63,0x63,0x63,0x63,0x63,0x00,0x00}}, // 'M'
    {{0x63,0x73,0x7B,0x6F,0x67,0x63,0x63,0x63,0x63,0x63,0x00,0x00}}, // 'N'
    {{0x3C,0x7E,0x63,0x63,0x63,0x63,0x63,0x63,0x7E,0x3C,0x00,0x00}}, // 'O'
    {{0x7C,0x7E,0x63,0x63,0x7E,0x7C,0x60,0x60,0x60,0x60,0x00,0x00}}, // 'P'
    {{0x3C,0x7E,0x63,0x63,0x63,0x63,0x6B,0x6E,0x7C,0x36,0x00,0x00}}, // 'Q'
    {{0x7C,0x7E,0x63,0x63,0x7E,0x78,0x6C,0x66,0x63,0x63,0x00,0x00}}, // 'R'
    {{0x3E,0x7F,0x60,0x60,0x3C,0x1E,0x03,0x03,0x7F,0x3E,0x00,0x00}}, // 'S'
    {{0x7E,0x7E,0x18,0x18,0x18,0x18,0x18,0x18,0x18,0x18,0x00,0x00}}, // 'T'
    {{0x63,0x63,0x63,0x63,0x63,0x63,0x63,0x63,0x7E,0x3C,0x00,0x00}}, // 'U'
    {{0x63,0x63,0x63,0x63,0x63,0x36,0x36,0x1C,0x1C,0x08,0x00,0x00}}, // 'V'
    {{0x63,0x63,0x63,0x63,0x6B,0x6B,0x7F,0x77,0x63,0x63,0x00,0x00}}, // 'W'
    {{0x63,0x63,0x36,0x1C,0x18,0x1C,0x36,0x63,0x63,0x63,0x00,0x00}}, // 'X'
    {{0x66,0x66,0x66,0x3C,0x18,0x18,0x18,0x18,0x18,0x18,0x00,0x00}}, // 'Y'
    {{0x7F,0x7F,0x03,0x06,0x0C,0x18,0x30,0x60,0x7F,0x7F,0x00,0x00}}, // 'Z'
    {{0x3C,0x3C,0x30,0x30,0x30,0x30,0x30,0x30,0x3C,0x3C,0x00,0x00}}, // '['
    {{0x60,0x60,0x30,0x30,0x18,0x0C,0x06,0x06,0x03,0x03,0x00,0x00}}, // '\\'
    {{0x3C,0x3C,0x0C,0x0C,0x0C,0x0C,0x0C,0x0C,0x3C,0x3C,0x00,0x00}}, // ']'
    {{0x08,0x1C,0x36,0x63,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00}}, // '^'
    {{0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x7F,0x7F,0x00}}, // '_'
}};

static std::size_t glyphIndex(char ch) noexcept {
    const unsigned char u = static_cast<unsigned char>(std::toupper(static_cast<unsigned char>(ch)));
    if (u < 32u || u > 95u) return 0u;
    return static_cast<std::size_t>(u - 32u);
}

static void drawFallback8x12Centered(RgbaImage& img, float cx, float cy, std::string_view text,
                                     float pxSize, Color c) noexcept {
    if (text.empty()) return;
    const int scale = std::clamp(static_cast<int>(std::lround(pxSize / 11.0f)), 1, 5);
    const int track = std::max(1, scale);
    const int n = static_cast<int>(text.size());
    const int totalW = n * (8 * scale) + (n - 1) * track;
    const int totalH = 10 * scale;
    const int startX = static_cast<int>(std::lround(cx - static_cast<float>(totalW) * 0.5f));
    const int startY = static_cast<int>(std::lround(cy - static_cast<float>(totalH) * 0.5f));
    const int adv = 8 * scale + track;
    for (std::size_t i = 0; i < text.size(); ++i) {
        const auto& rows = kFont8x12[glyphIndex(text[i])];
        const int gx = startX + static_cast<int>(i) * adv;
        for (int row = 0; row < 10; ++row) {
            for (int col = 0; col < 8; ++col) {
                if (((rows[static_cast<std::size_t>(row)] >> (7 - col)) & 1u) == 0u) continue;
                fillRect(img, gx + col * scale, startY + row * scale, scale, scale, c);
            }
        }
    }
}

static void drawFallbackCondensedTen(RgbaImage& img, float cx, float cy, float pxSize, Color c) noexcept {
    static constexpr std::array<std::uint16_t, 10> kRows{{
        0x19E, 0x1BF, 0x0B3, 0x0B3, 0x0B3,
        0x0B3, 0x0B3, 0x0B3, 0x1BF, 0x19E,
    }};
    const int scale = std::clamp(static_cast<int>(std::lround(pxSize / 11.0f)), 1, 4);
    const int boxW = 9 * scale;
    const int boxH = 10 * scale;
    const int ox = static_cast<int>(std::lround(cx - static_cast<float>(boxW) * 0.5f));
    const int oy = static_cast<int>(std::lround(cy - static_cast<float>(boxH) * 0.5f));
    for (int row = 0; row < 10; ++row) {
        for (int col = 0; col < 9; ++col) {
            if (((kRows[static_cast<std::size_t>(row)] >> (8 - col)) & 1u) == 0u) continue;
            fillRect(img, ox + col * scale, oy + row * scale, scale, scale, c);
        }
    }
}

// ---------------------------------------------------------------------------
// Thread-safe cached TrueType Bold FontFace + antialiased glyph rasterization
// ---------------------------------------------------------------------------

namespace {

struct AlphaMask {
    int width{0};
    int height{0};
    std::vector<std::uint8_t> alpha;
};

struct FontCacheState {
    std::mutex mutex;
    std::filesystem::path fontPath;
#ifdef BC98_HAS_NUSKI_PNG
    bool resolved{false};
    std::shared_ptr<const nuski::gfx::FontFace> face;
    std::unordered_map<std::uint64_t, std::shared_ptr<const nuski::gfx::GlyphBitmap>> glyphs;
#endif
};

FontCacheState& fontCache() {
    static FontCacheState state;
    return state;
}

#ifdef BC98_HAS_NUSKI_PNG

bool hasCardGlyphs(const nuski::gfx::FontFace& face) {
    return face.glyphId('8') != 0u && face.glyphId('0') != 0u &&
           face.glyphId('1') != 0u && face.glyphId('A') != 0u &&
           face.glyphId('K') != 0u;
}

std::optional<nuski::gfx::FontFace> tryLoadValidFace(const std::filesystem::path& path, std::uint32_t idx = 0u) {
    if (path.empty()) return std::nullopt;
    std::error_code ec;
    if (!std::filesystem::exists(path, ec) || ec) return std::nullopt;
    auto loaded = nuski::gfx::FontFace::loadFile(path, idx);
    if (!loaded || !hasCardGlyphs(*loaded)) return std::nullopt;
    return loaded;
}

std::optional<nuski::gfx::FontFace> tryDirectBoldPaths() {
    static constexpr std::array<std::string_view, 9> kPaths{{
        "/usr/share/fonts/TTF/LiberationSans-Bold.ttf",
        "/usr/share/fonts/liberation/LiberationSans-Bold.ttf",
        "/usr/share/fonts/truetype/liberation/LiberationSans-Bold.ttf",
        "/usr/share/fonts/truetype/liberation2/LiberationSans-Bold.ttf",
        "/usr/share/fonts/TTF/DejaVuSans-Bold.ttf",
        "/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf",
        "/usr/share/fonts/dejavu/DejaVuSans-Bold.ttf",
        "/usr/share/fonts/gsfonts/NimbusSans-Bold.otf",
        "/usr/share/fonts/opentype/urw-base35/NimbusSans-Bold.otf",
    }};
    for (std::string_view p : kPaths) {
        if (auto face = tryLoadValidFace(std::filesystem::path(p))) return face;
    }
    return std::nullopt;
}

bool isPreferredBoldFile(const std::filesystem::path& p) {
    const std::string name = p.filename().string();
    return name == "LiberationSans-Bold.ttf" ||
           name == "DejaVuSans-Bold.ttf" ||
           name == "NimbusSans-Bold.otf";
}

bool isCleanSansFamily(std::string_view fam) {
    static constexpr std::array<std::string_view, 8> kSans{{
        "Liberation Sans", "DejaVu Sans", "Nimbus Sans", "Noto Sans",
        "Arial", "Helvetica", "Cantarell", "Roboto",
    }};
    for (std::string_view k : kSans) {
        if (fam == k) return true;
    }
    return false;
}

template <typename Pred>
std::optional<nuski::gfx::FontFace> findSystemFontMatch(const std::vector<nuski::gfx::SystemFont>& fonts, Pred&& pred) {
    for (const auto& sf : fonts) {
        if (!pred(sf)) continue;
        if (auto f = tryLoadValidFace(sf.path, sf.face_index)) return f;
    }
    return std::nullopt;
}

bool isBoldUpright(const nuski::gfx::SystemFont& sf) noexcept {
    return sf.names.weight >= 600u && !sf.names.italic;
}

std::optional<nuski::gfx::FontFace> pickFromSystemFonts(const std::vector<nuski::gfx::SystemFont>& fonts,
                                                        std::string_view preferredFamily) {
    if (auto f = findSystemFontMatch(fonts, [](const auto& sf) { return isPreferredBoldFile(sf.path); })) return f;
    if (!preferredFamily.empty()) {
        if (auto f = findSystemFontMatch(fonts, [preferredFamily](const auto& sf) {
                return isBoldUpright(sf) && sf.names.family == preferredFamily;
            })) {
            return f;
        }
    }
    if (auto f = findSystemFontMatch(fonts, [](const auto& sf) {
            return isBoldUpright(sf) && isCleanSansFamily(sf.names.family);
        })) {
        return f;
    }
    return findSystemFontMatch(fonts, [](const auto& sf) { return isBoldUpright(sf); });
}

std::shared_ptr<const nuski::gfx::FontFace> resolveBakeryFont(const std::filesystem::path& explicitPath) {
    std::optional<nuski::gfx::FontFace> explicitFace = tryLoadValidFace(explicitPath);
    if (explicitFace && explicitFace->names().weight >= 600u) {
        return std::make_shared<nuski::gfx::FontFace>(std::move(*explicitFace));
    }
    if (auto directBold = tryDirectBoldPaths()) {
        return std::make_shared<nuski::gfx::FontFace>(std::move(*directBold));
    }
    const std::string prefFam = explicitFace ? explicitFace->names().family : std::string{};
    const auto sysFonts = nuski::gfx::discoverSystemFonts();
    if (auto sysBold = pickFromSystemFonts(sysFonts, prefFam)) {
        return std::make_shared<nuski::gfx::FontFace>(std::move(*sysBold));
    }
    if (explicitFace) {
        return std::make_shared<nuski::gfx::FontFace>(std::move(*explicitFace));
    }
    if (auto def = nuski::gfx::defaultSystemFont()) {
        if (auto f = tryLoadValidFace(def->path, def->face_index)) {
            return std::make_shared<nuski::gfx::FontFace>(std::move(*f));
        }
    }
    return nullptr;
}

std::shared_ptr<const nuski::gfx::FontFace> getCachedFontFace() {
    auto& state = fontCache();
    std::filesystem::path pathCopy;
    {
        std::lock_guard<std::mutex> lock(state.mutex);
        if (state.resolved) return state.face;
        pathCopy = state.fontPath;
    }
    auto loaded = resolveBakeryFont(pathCopy);
    {
        std::lock_guard<std::mutex> lock(state.mutex);
        if (!state.resolved) {
            state.face = loaded;
            state.resolved = true;
        }
        return state.face;
    }
}

std::shared_ptr<const nuski::gfx::GlyphBitmap> getCachedGlyph(const nuski::gfx::FontFace& face,
                                                              std::uint16_t gid, float pxSize) {
    const int tenths = std::clamp(static_cast<int>(std::lround(pxSize * 10.0f)), 40, 2000);
    const std::uint64_t key =
        (static_cast<std::uint64_t>(gid) << 32u) | static_cast<std::uint64_t>(static_cast<std::uint32_t>(tenths));
    auto& state = fontCache();
    {
        std::lock_guard<std::mutex> lock(state.mutex);
        const auto it = state.glyphs.find(key);
        if (it != state.glyphs.end()) return it->second;
    }
    auto bmp = std::make_shared<nuski::gfx::GlyphBitmap>(face.rasterize(gid, static_cast<double>(tenths) * 0.1));
    {
        std::lock_guard<std::mutex> lock(state.mutex);
        auto [it, inserted] = state.glyphs.emplace(key, std::move(bmp));
        return it->second;
    }
}

struct PlacedGlyph {
    int x;
    int y;
    std::shared_ptr<const nuski::gfx::GlyphBitmap> bmp;
};

void stampGlyphIntoMask(AlphaMask& mask, const PlacedGlyph& pg, int minX, int minY) noexcept {
    const int ox = pg.x - minX;
    const int oy = pg.y - minY;
    const auto& src = *pg.bmp;
    for (int gy = 0; gy < src.height; ++gy) {
        for (int gx = 0; gx < src.width; ++gx) {
            const std::uint8_t sa = src.alpha[static_cast<std::size_t>(gy) * static_cast<std::size_t>(src.width) +
                                              static_cast<std::size_t>(gx)];
            if (sa == 0u) continue;
            const std::size_t di = static_cast<std::size_t>(oy + gy) * static_cast<std::size_t>(mask.width) +
                                   static_cast<std::size_t>(ox + gx);
            const std::uint8_t da = mask.alpha[di];
            const int blended = static_cast<int>(sa) + static_cast<int>(da) - (static_cast<int>(sa) * static_cast<int>(da)) / 255;
            mask.alpha[di] = clampU8(blended);
        }
    }
}

AlphaMask rasterizeStringMask(const nuski::gfx::FontFace& face, std::string_view text, float pxSize) {
    const double scale = static_cast<double>(pxSize) / std::max<double>(1.0, face.metrics().units_per_em);
    std::vector<PlacedGlyph> placed;
    placed.reserve(text.size());
    double penX = 0.0;
    std::uint16_t prevGid = 0u;
    int minX = 1000000, minY = 1000000, maxX = -1000000, maxY = -1000000;
    for (std::size_t i = 0; i < text.size(); ++i) {
        const std::uint16_t gid = face.glyphId(static_cast<char32_t>(static_cast<unsigned char>(text[i])));
        if (i > 0u) penX += static_cast<double>(face.kerning(prevGid, gid)) * scale;
        const auto bmp = getCachedGlyph(face, gid, pxSize);
        if (bmp->width > 0 && bmp->height > 0) {
            const int gx = static_cast<int>(std::lround(penX)) + bmp->bearing_x;
            const int gy = -bmp->bearing_y;
            minX = std::min(minX, gx);
            minY = std::min(minY, gy);
            maxX = std::max(maxX, gx + bmp->width);
            maxY = std::max(maxY, gy + bmp->height);
            placed.push_back({gx, gy, bmp});
        }
        penX += bmp->advance;
        prevGid = gid;
    }
    if (placed.empty() || maxX <= minX || maxY <= minY) return {};
    AlphaMask mask{maxX - minX, maxY - minY,
                   std::vector<std::uint8_t>(static_cast<std::size_t>(maxX - minX) * static_cast<std::size_t>(maxY - minY), 0u)};
    for (const auto& pg : placed) stampGlyphIntoMask(mask, pg, minX, minY);
    return mask;
}

FitRect tightAlphaBoundsX(const nuski::gfx::GlyphBitmap& bmp) noexcept {
    int minX = bmp.width;
    int maxX = -1;
    for (int y = 0; y < bmp.height; ++y) {
        for (int x = 0; x < bmp.width; ++x) {
            if (bmp.alpha[static_cast<std::size_t>(y) * static_cast<std::size_t>(bmp.width) +
                          static_cast<std::size_t>(x)] > 4u) {
                minX = std::min(minX, x);
                maxX = std::max(maxX, x);
            }
        }
    }
    if (maxX < minX) return {0, 0, bmp.width, bmp.height};
    return {minX, 0, maxX - minX + 1, bmp.height};
}

AlphaMask condenseMaskHoriz(const AlphaMask& src, int dstW) {
    if (src.width <= 0 || src.height <= 0 || dstW <= 0) return {};
    if (dstW >= src.width) return src;
    AlphaMask dst{dstW, src.height,
                  std::vector<std::uint8_t>(static_cast<std::size_t>(dstW) * static_cast<std::size_t>(src.height), 0u)};
    const float ratio = static_cast<float>(src.width) / static_cast<float>(dstW);
    for (int y = 0; y < src.height; ++y) {
        for (int dx = 0; dx < dstW; ++dx) {
            const float sx0 = static_cast<float>(dx) * ratio;
            const float sx1 = static_cast<float>(dx + 1) * ratio;
            const int ix0 = std::max(0, static_cast<int>(std::floor(sx0)));
            const int ix1 = std::min(src.width - 1, static_cast<int>(std::ceil(sx1)) - 1);
            float sum = 0.0f;
            float wSum = 0.0f;
            for (int ix = ix0; ix <= ix1; ++ix) {
                const float w = std::min(sx1, static_cast<float>(ix + 1)) - std::max(sx0, static_cast<float>(ix));
                if (w <= 0.0f) continue;
                sum += static_cast<float>(src.alpha[static_cast<std::size_t>(y) * static_cast<std::size_t>(src.width) +
                                                    static_cast<std::size_t>(ix)]) * w;
                wSum += w;
            }
            dst.alpha[static_cast<std::size_t>(y) * static_cast<std::size_t>(dstW) + static_cast<std::size_t>(dx)] =
                wSum > 1e-6f ? clampU8(static_cast<int>(std::lround(sum / wSum))) : 0u;
        }
    }
    return dst;
}

void copyGlyphCrop(AlphaMask& dst, const nuski::gfx::GlyphBitmap& bmp,
                   const FitRect& cropX, int dstX, int dstY) noexcept {
    for (int gy = 0; gy < bmp.height; ++gy) {
        for (int gx = 0; gx < cropX.w; ++gx) {
            const std::uint8_t a = bmp.alpha[static_cast<std::size_t>(gy) * static_cast<std::size_t>(bmp.width) +
                                             static_cast<std::size_t>(cropX.x + gx)];
            if (a == 0u) continue;
            const std::size_t di = static_cast<std::size_t>(dstY + gy) * static_cast<std::size_t>(dst.width) +
                                   static_cast<std::size_t>(dstX + gx);
            dst.alpha[di] = std::max(dst.alpha[di], a);
        }
    }
}

AlphaMask rasterizeCondensedTenMask(const nuski::gfx::FontFace& face, float pxSize,
                                    float condenseX, int maxWidth) {
    const auto b1 = getCachedGlyph(face, face.glyphId('1'), pxSize);
    const auto b0 = getCachedGlyph(face, face.glyphId('0'), pxSize);
    if (b1->width <= 0 || b1->height <= 0 || b0->width <= 0 || b0->height <= 0) return {};
    const FitRect c1 = tightAlphaBoundsX(*b1);
    const FitRect c0 = tightAlphaBoundsX(*b0);
    const int minY = std::min(-b1->bearing_y, -b0->bearing_y);
    const int maxY = std::max(-b1->bearing_y + b1->height, -b0->bearing_y + b0->height);
    const int gap = std::max(2, static_cast<int>(std::lround(pxSize * 0.08f)));
    const int rawW = c1.w + gap + c0.w;
    const int rawH = maxY - minY;
    AlphaMask raw{rawW, rawH,
                  std::vector<std::uint8_t>(static_cast<std::size_t>(rawW) * static_cast<std::size_t>(rawH), 0u)};
    copyGlyphCrop(raw, *b1, c1, 0, -b1->bearing_y - minY);
    copyGlyphCrop(raw, *b0, c0, c1.w + gap, -b0->bearing_y - minY);
    int dstW = std::max(4, static_cast<int>(std::lround(static_cast<float>(rawW) * condenseX)));
    if (maxWidth > 0) dstW = std::min(dstW, maxWidth);
    return condenseMaskHoriz(raw, dstW);
}

void blendAlphaMask(RgbaImage& img, const AlphaMask& mask, int ox, int oy, Color c) noexcept {
    for (int y = 0; y < mask.height; ++y) {
        for (int x = 0; x < mask.width; ++x) {
            const std::uint8_t a = mask.alpha[static_cast<std::size_t>(y) * static_cast<std::size_t>(mask.width) +
                                              static_cast<std::size_t>(x)];
            if (a == 0u) continue;
            const std::uint8_t effA = static_cast<std::uint8_t>((static_cast<int>(a) * static_cast<int>(c.a) + 127) / 255);
            blendPixel(img, ox + x, oy + y, {c.r, c.g, c.b, effA});
        }
    }
}

#endif

} // namespace

void drawTextCentered(RgbaImage& img, float cx, float cy, std::string_view text,
                      float pxSize, Color c, int maxWidth) {
    if (text.empty()) return;
#ifdef BC98_HAS_NUSKI_PNG
    if (const auto face = getCachedFontFace()) {
        AlphaMask mask = rasterizeStringMask(*face, text, pxSize);
        if (mask.width > 0 && mask.height > 0) {
            if (maxWidth > 0 && mask.width > maxWidth) mask = condenseMaskHoriz(mask, maxWidth);
            const int ox = static_cast<int>(std::lround(cx - static_cast<float>(mask.width) * 0.5f));
            const int oy = static_cast<int>(std::lround(cy - static_cast<float>(mask.height) * 0.5f));
            blendAlphaMask(img, mask, ox, oy, c);
            return;
        }
    }
#endif
    if (maxWidth > 0)
        pxSize = std::min(pxSize, 11.f * (maxWidth / (9 * static_cast<int>(text.size()) - 1)));
    drawFallback8x12Centered(img, cx, cy, text, pxSize, c);
}

void drawCondensedTen(RgbaImage& img, float cx, float cy, float pxSize,
                      float condenseX, int maxWidth, Color c) {
#ifdef BC98_HAS_NUSKI_PNG
    if (const auto face = getCachedFontFace()) {
        const AlphaMask mask = rasterizeCondensedTenMask(*face, pxSize, condenseX, maxWidth);
        if (mask.width > 0 && mask.height > 0) {
            const int ox = static_cast<int>(std::lround(cx - static_cast<float>(mask.width) * 0.5f));
            const int oy = static_cast<int>(std::lround(cy - static_cast<float>(mask.height) * 0.5f));
            blendAlphaMask(img, mask, ox, oy, c);
            return;
        }
    }
#endif
    (void)condenseX;
    if (maxWidth > 0) pxSize = std::min(pxSize, 11.f * (maxWidth / 9));
    drawFallbackCondensedTen(img, cx, cy, pxSize, c);
}

std::string_view rankLabel(std::uint8_t rank) noexcept {
    static constexpr std::array<std::string_view, 16> kLabels{
        "?", "A", "2", "3", "4", "5", "6", "7", "8", "9", "10", "J", "Q", "K", "SJ", "BJ"};
    return kLabels[rank <= 15u ? rank : 0u];
}

std::string_view rankWord(std::uint8_t rank) noexcept {
    static constexpr std::array<std::string_view, 16> kWords{
        "UNKNOWN", "ACE", "TWO", "THREE", "FOUR", "FIVE", "SIX",
        "SEVEN", "EIGHT", "NINE", "TEN", "JACK", "QUEEN", "KING", "SMALL", "BIG"};
    return kWords[rank <= 15u ? rank : 0u];
}

std::string_view suitWord(Suit suit) noexcept {
    static constexpr std::array<std::string_view, 4> kWords{
        "SPADES", "HEARTS", "CLUBS", "DIAMONDS"};
    return kWords[static_cast<std::size_t>(suit) & 3u];
}

std::string_view suitLetter(Suit suit) noexcept {
    static constexpr std::array<std::string_view, 4> kLetters{"S", "H", "C", "D"};
    return kLetters[static_cast<std::size_t>(suit) & 3u];
}

static void drawSlotVariantMark(RgbaImage& img, std::uint8_t mode, Color markCol, Color subCol) {
    if (mode == 0u) {
        // A small register mark in the otherwise unassigned well.
        for (float x : {88.f, 100.f, 112.f}) fillCircle(img, x, 140, 2.5f, subCol);
    } else if (mode == 1u || mode == 4u) {
        drawTextCentered(img, 100.f, 125.f, mode == 1u ? "A" : "K", 78.f, markCol, 80);
        for (unsigned i = 0; i < 4; ++i)
            drawSuitPip(img, static_cast<Suit>(i), 61.f + 26.f * i, 178.f, 10.f, subCol, PipMode::Solid, false);
    } else if (mode == 2u) {
        drawTextCentered(img, 100.f, 140.f, "FREE", 34.f, markCol, 118);
    } else {
        strokeCircle(img, 100.f, 140.f, 29.f, 5.f, markCol);
        drawLine(img, 118, 101, 118, 118, 5, markCol);
        drawLine(img, 118, 118, 135, 118, 5, markCol);
    }
}

// ---------------------------------------------------------------------------
// 10 Boring Real-Life Mouse Cursors (SVG via Nuski + clean procedural fallback)
// ---------------------------------------------------------------------------

namespace {

struct CursorFallbackPt {
    float x;
    float y;
};

void fillConvexPoly(RgbaImage& img, std::span<const CursorFallbackPt> pts, Color c) noexcept {
    if (pts.size() < 3u) return;
    float minX = pts[0].x, maxX = pts[0].x, minY = pts[0].y, maxY = pts[0].y;
    for (const auto& pt : pts) {
        minX = std::min(minX, pt.x);
        maxX = std::max(maxX, pt.x);
        minY = std::min(minY, pt.y);
        maxY = std::max(maxY, pt.y);
    }
    const int x0 = std::max(0, static_cast<int>(std::floor(minX)));
    const int y0 = std::max(0, static_cast<int>(std::floor(minY)));
    const int x1 = std::min(static_cast<int>(img.width) - 1, static_cast<int>(std::ceil(maxX)));
    const int y1 = std::min(static_cast<int>(img.height) - 1, static_cast<int>(std::ceil(maxY)));
    for (int py = y0; py <= y1; ++py) {
        for (int px = x0; px <= x1; ++px) {
            const float fx = static_cast<float>(px) + 0.5f;
            const float fy = static_cast<float>(py) + 0.5f;
            bool inside = false;
            for (std::size_t i = 0, j = pts.size() - 1u; i < pts.size(); j = i++) {
                const bool crossY = (pts[i].y > fy) != (pts[j].y > fy);
                if (crossY && fx < (pts[j].x - pts[i].x) * (fy - pts[i].y) / (pts[j].y - pts[i].y) + pts[i].x) {
                    inside = !inside;
                }
            }
            if (inside) blendPixel(img, px, py, c);
        }
    }
}

void strokePolyOutline(RgbaImage& img, std::span<const CursorFallbackPt> pts, float thick, Color c) noexcept {
    for (std::size_t i = 0; i < pts.size(); ++i) {
        const auto& a = pts[i];
        const auto& b = pts[(i + 1u) % pts.size()];
        drawLine(img, a.x, a.y, b.x, b.y, thick, c);
    }
}

RgbaImage makeArrowFallback(std::span<const CursorFallbackPt> pts, Color fill, Color stroke,
                            float strokeW, Color outerStroke = rgb(0, 0, 0, 0)) {
    RgbaImage img = makeImage(CardMetrics::kCursorSize, CardMetrics::kCursorSize, rgb(0, 0, 0, 0));
    if (outerStroke.a > 0u) strokePolyOutline(img, pts, strokeW + 2.4f, outerStroke);
    fillConvexPoly(img, pts, fill);
    strokePolyOutline(img, pts, strokeW, stroke);
    return img;
}

RgbaImage fbCursorClassicWhite() {
    static constexpr std::array<CursorFallbackPt, 7> kPts{{{5, 4}, {5, 45}, {15, 35}, {22, 50}, {28, 47}, {21, 32}, {35, 32}}};
    return makeArrowFallback(kPts, rgb(255, 255, 255), rgb(16, 18, 20), 3.0f);
}

RgbaImage fbCursorClassicBlack() {
    static constexpr std::array<CursorFallbackPt, 7> kPts{{{5, 4}, {5, 45}, {15, 35}, {22, 50}, {28, 47}, {21, 32}, {35, 32}}};
    return makeArrowFallback(kPts, rgb(20, 24, 30), rgb(255, 255, 255), 3.2f);
}

RgbaImage fbCursorLargeHighVis() {
    static constexpr std::array<CursorFallbackPt, 7> kPts{{{5, 4}, {5, 56}, {18, 44}, {27, 60}, {35, 56}, {26, 40}, {44, 40}}};
    return makeArrowFallback(kPts, rgb(255, 230, 59), rgb(12, 14, 16), 4.0f);
}

RgbaImage fbCursorInverted() {
    static constexpr std::array<CursorFallbackPt, 7> kPts{{{5, 4}, {5, 46}, {15, 36}, {23, 52}, {29, 49}, {21, 33}, {36, 33}}};
    return makeArrowFallback(kPts, rgb(38, 44, 52), rgb(238, 242, 246), 2.4f, rgb(10, 12, 14));
}

RgbaImage fbCursorHand() {
    RgbaImage img = makeImage(CardMetrics::kCursorSize, CardMetrics::kCursorSize, rgb(0, 0, 0, 0));
    const Color dark = rgb(16, 18, 20);
    const Color white = rgb(255, 255, 255);
    fillRoundedRect(img, 18, 5, 8, 26, 4, white);
    strokeRoundedRect(img, 18, 5, 8, 26, 4, 2.4f, dark);
    fillRoundedRect(img, 26, 17, 7, 16, 3.5f, white);
    strokeRoundedRect(img, 26, 17, 7, 16, 3.5f, 2.2f, dark);
    fillRoundedRect(img, 33, 19, 7, 15, 3.5f, white);
    strokeRoundedRect(img, 33, 19, 7, 15, 3.5f, 2.2f, dark);
    fillRoundedRect(img, 40, 22, 7, 13, 3.5f, white);
    strokeRoundedRect(img, 40, 22, 7, 13, 3.5f, 2.2f, dark);
    fillRoundedRect(img, 16, 25, 31, 21, 6, white);
    strokeRoundedRect(img, 16, 25, 31, 21, 6, 2.4f, dark);
    fillRoundedRect(img, 18, 45, 24, 10, 2, rgb(232, 236, 239));
    strokeRoundedRect(img, 18, 45, 24, 10, 2, 2.4f, dark);
    return img;
}

RgbaImage fbCursorBallpointPen() {
    RgbaImage img = makeImage(CardMetrics::kCursorSize, CardMetrics::kCursorSize, rgb(0, 0, 0, 0));
    static constexpr std::array<CursorFallbackPt, 3> kCone{{{6, 6}, {17, 10}, {10, 17}}};
    static constexpr std::array<CursorFallbackPt, 4> kBody{{{15, 10}, {50, 45}, {45, 50}, {10, 15}}};
    static constexpr std::array<CursorFallbackPt, 4> kCap{{{48, 43}, {56, 51}, {51, 56}, {43, 48}}};
    fillConvexPoly(img, kCone, rgb(212, 216, 222));
    strokePolyOutline(img, kCone, 2.0f, rgb(16, 18, 20));
    fillConvexPoly(img, kBody, rgb(35, 84, 154));
    strokePolyOutline(img, kBody, 2.2f, rgb(16, 18, 20));
    fillConvexPoly(img, kCap, rgb(220, 224, 230));
    strokePolyOutline(img, kCap, 2.0f, rgb(16, 18, 20));
    fillCircle(img, 6.5f, 6.5f, 2.2f, rgb(16, 18, 20));
    return img;
}

RgbaImage fbCursorPencilNo2() {
    RgbaImage img = makeImage(CardMetrics::kCursorSize, CardMetrics::kCursorSize, rgb(0, 0, 0, 0));
    static constexpr std::array<CursorFallbackPt, 3> kCone{{{6, 6}, {19, 10}, {10, 19}}};
    static constexpr std::array<CursorFallbackPt, 4> kBody{{{17, 10}, {47, 40}, {40, 47}, {10, 17}}};
    static constexpr std::array<CursorFallbackPt, 4> kFerrule{{{45, 38}, {51, 44}, {44, 51}, {38, 45}}};
    static constexpr std::array<CursorFallbackPt, 4> kEraser{{{50, 43}, {57, 50}, {50, 57}, {43, 50}}};
    fillConvexPoly(img, kCone, rgb(227, 193, 141));
    strokePolyOutline(img, kCone, 2.0f, rgb(16, 18, 20));
    fillConvexPoly(img, kBody, rgb(232, 185, 46));
    strokePolyOutline(img, kBody, 2.2f, rgb(16, 18, 20));
    fillConvexPoly(img, kFerrule, rgb(188, 194, 202));
    strokePolyOutline(img, kFerrule, 2.0f, rgb(16, 18, 20));
    fillConvexPoly(img, kEraser, rgb(220, 142, 150));
    strokePolyOutline(img, kEraser, 2.0f, rgb(16, 18, 20));
    fillCircle(img, 6.5f, 6.5f, 2.2f, rgb(24, 26, 30));
    return img;
}

RgbaImage fbCursorDraftingCross() {
    RgbaImage img = makeImage(CardMetrics::kCursorSize, CardMetrics::kCursorSize, rgb(0, 0, 0, 0));
    drawLine(img, 10.0f, 32.5f, 55.0f, 32.5f, 5.0f, rgb(255, 255, 255));
    drawLine(img, 32.5f, 10.0f, 32.5f, 55.0f, 5.0f, rgb(255, 255, 255));
    strokeCircle(img, 32.5f, 32.5f, 11.0f, 3.6f, rgb(255, 255, 255));
    drawLine(img, 10.0f, 32.5f, 55.0f, 32.5f, 2.2f, rgb(16, 18, 20));
    drawLine(img, 32.5f, 10.0f, 32.5f, 55.0f, 2.2f, rgb(16, 18, 20));
    strokeCircle(img, 32.5f, 32.5f, 11.0f, 1.6f, rgb(16, 18, 20));
    fillCircle(img, 32.5f, 32.5f, 2.6f, rgb(16, 18, 20));
    return img;
}

RgbaImage fbCursorCompactArrow() {
    static constexpr std::array<CursorFallbackPt, 7> kPts{{{5, 4}, {5, 31}, {12, 24}, {17, 35}, {21, 33}, {16, 22}, {26, 22}}};
    return makeArrowFallback(kPts, rgb(244, 246, 248), rgb(16, 18, 20), 2.5f);
}

using CursorFallbackFn = RgbaImage (*)();

struct CursorSpec {
    int hotX;
    int hotY;
    std::string_view svg;
    CursorFallbackFn fallback;
};

constexpr std::string_view kSvgClassicWhite98 =
    R"(<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 64 64">)"
    R"(<polygon points="5,4 5,45 15,35 22,50 28,47 21,32 35,32" fill="#FFFFFF" stroke="#101214" stroke-width="3.2" stroke-linejoin="miter"/>)"
    R"(</svg>)";

constexpr std::string_view kSvgClassicBlack98 =
    R"(<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 64 64">)"
    R"(<polygon points="5,4 5,45 15,35 22,50 28,47 21,32 35,32" fill="#14181E" stroke="#FFFFFF" stroke-width="3.4" stroke-linejoin="miter"/>)"
    R"(</svg>)";

constexpr std::string_view kSvgLargeHighVis =
    R"(<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 64 64">)"
    R"(<polygon points="5,4 5,56 18,44 27,60 35,56 26,40 44,40" fill="#FFE63B" stroke="#0C0E10" stroke-width="4.2" stroke-linejoin="miter"/>)"
    R"(</svg>)";

constexpr std::string_view kSvgInvertedClassic =
    R"(<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 64 64">)"
    R"(<polygon points="5,4 5,46 15,36 23,52 29,49 21,33 36,33" fill="none" stroke="#0A0C0E" stroke-width="5.6" stroke-linejoin="miter"/>)"
    R"(<polygon points="5,4 5,46 15,36 23,52 29,49 21,33 36,33" fill="#262C34" stroke="#EEF2F6" stroke-width="2.4" stroke-linejoin="miter"/>)"
    R"(<line x1="11" y1="16" x2="11" y2="33" stroke="#C8D0DA" stroke-width="1.8" stroke-linecap="round"/>)"
    R"(</svg>)";

constexpr std::string_view kSvgClassicHand =
    R"(<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 64 64">)"
    R"(<path d="M18 28 L10 25 C7 25 6 30 9 33 L18 40 Z" fill="#FFFFFF" stroke="#101214" stroke-width="2.6" stroke-linejoin="round"/>)"
    R"(<rect x="16" y="24" width="31" height="22" rx="6" fill="#FFFFFF" stroke="#101214" stroke-width="2.6"/>)"
    R"(<rect x="18" y="5" width="8" height="24" rx="4" fill="#FFFFFF" stroke="#101214" stroke-width="2.6"/>)"
    R"(<rect x="26" y="16" width="7" height="16" rx="3.5" fill="#FFFFFF" stroke="#101214" stroke-width="2.4"/>)"
    R"(<rect x="33" y="18" width="7" height="15" rx="3.5" fill="#FFFFFF" stroke="#101214" stroke-width="2.4"/>)"
    R"(<rect x="40" y="21" width="7" height="13" rx="3.5" fill="#FFFFFF" stroke="#101214" stroke-width="2.4"/>)"
    R"(<rect x="18" y="24" width="27" height="18" rx="4" fill="#FFFFFF"/>)"
    R"(<rect x="18" y="45" width="24" height="10" rx="2" fill="#E8ECEF" stroke="#101214" stroke-width="2.6"/>)"
    R"(<line x1="26" y1="31" x2="26" y2="41" stroke="#5A6068" stroke-width="1.6" stroke-linecap="round"/>)"
    R"(<line x1="33" y1="31" x2="33" y2="41" stroke="#5A6068" stroke-width="1.6" stroke-linecap="round"/>)"
    R"(</svg>)";

constexpr std::string_view kSvgBallpointPen =
    R"(<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 64 64">)"
    R"(<polygon points="6,6 17,10 10,17" fill="#D4D8DE" stroke="#101214" stroke-width="2.0" stroke-linejoin="round"/>)"
    R"(<polygon points="15,10 50,45 45,50 10,15" fill="#23549A" stroke="#101214" stroke-width="2.2" stroke-linejoin="round"/>)"
    R"(<line x1="16" y1="13" x2="46" y2="43" stroke="#5B8AD0" stroke-width="2.0"/>)"
    R"(<line x1="34" y1="22" x2="48" y2="36" stroke="#122C54" stroke-width="3.0" stroke-linecap="round"/>)"
    R"(<polygon points="48,43 56,51 51,56 43,48" fill="#DCE0E6" stroke="#101214" stroke-width="2.2" stroke-linejoin="round"/>)"
    R"(<circle cx="6.5" cy="6.5" r="2.2" fill="#101214"/>)"
    R"(</svg>)";

constexpr std::string_view kSvgPencilNo2 =
    R"(<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 64 64">)"
    R"(<polygon points="6,6 19,10 10,19" fill="#E3C18D" stroke="#101214" stroke-width="2.0" stroke-linejoin="round"/>)"
    R"(<polygon points="6,6 11,8 8,11" fill="#22252A"/>)"
    R"(<polygon points="17,10 47,40 40,47 10,17" fill="#E8B92E" stroke="#101214" stroke-width="2.2" stroke-linejoin="round"/>)"
    R"(<line x1="14" y1="14" x2="43" y2="43" stroke="#C8961A" stroke-width="2.4"/>)"
    R"(<polygon points="45,38 51,44 44,51 38,45" fill="#BCC2CA" stroke="#101214" stroke-width="2.0" stroke-linejoin="round"/>)"
    R"(<polygon points="50,43 57,50 50,57 43,50" fill="#DC8E96" stroke="#101214" stroke-width="2.2" stroke-linejoin="round"/>)"
    R"(<circle cx="6.5" cy="6.5" r="2.0" fill="#1A1C20"/>)"
    R"(</svg>)";

constexpr std::string_view kSvgDraftingCross =
    R"(<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 64 64">)"
    R"(<line x1="10" y1="32.5" x2="55" y2="32.5" stroke="#FFFFFF" stroke-width="5.2" stroke-linecap="butt"/>)"
    R"(<line x1="32.5" y1="10" x2="32.5" y2="55" stroke="#FFFFFF" stroke-width="5.2" stroke-linecap="butt"/>)"
    R"(<circle cx="32.5" cy="32.5" r="11" fill="none" stroke="#FFFFFF" stroke-width="3.6"/>)"
    R"(<line x1="10" y1="32.5" x2="55" y2="32.5" stroke="#101214" stroke-width="2.2" stroke-linecap="butt"/>)"
    R"(<line x1="32.5" y1="10" x2="32.5" y2="55" stroke="#101214" stroke-width="2.2" stroke-linecap="butt"/>)"
    R"(<circle cx="32.5" cy="32.5" r="11" fill="none" stroke="#101214" stroke-width="1.6"/>)"
    R"(<circle cx="32.5" cy="32.5" r="2.6" fill="#101214"/>)"
    R"(</svg>)";

constexpr std::string_view kSvgCompactArrow =
    R"(<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 64 64">)"
    R"(<polygon points="5,4 5,31 12,24 17,35 21,33 16,22 26,22" fill="#F4F6F8" stroke="#101214" stroke-width="2.6" stroke-linejoin="miter"/>)"
    R"(</svg>)";

constexpr std::array<CursorSpec, 9> kCursorSpecs{{
    {5, 5, kSvgClassicWhite98, fbCursorClassicWhite},
    {5, 5, kSvgClassicBlack98, fbCursorClassicBlack},
    {5, 5, kSvgLargeHighVis, fbCursorLargeHighVis},
    {5, 5, kSvgInvertedClassic, fbCursorInverted},
    {22, 7, kSvgClassicHand, fbCursorHand},
    {6, 6, kSvgBallpointPen, fbCursorBallpointPen},
    {6, 6, kSvgPencilNo2, fbCursorPencilNo2},
    {32, 32, kSvgDraftingCross, fbCursorDraftingCross},
    {5, 5, kSvgCompactArrow, fbCursorCompactArrow},
}};

} // namespace

} // namespace bc98::detail

namespace bc98 {

void setBakeryAssetsDir(const std::filesystem::path& assetsDir) {
    auto& state = detail::rasterCache();
    std::lock_guard<std::mutex> lock(state.mutex);
    state.assetsDir = assetsDir;
    state.rasters.clear();
}

std::filesystem::path bakeryAssetsDir() {
    auto& state = detail::rasterCache();
    std::lock_guard<std::mutex> lock(state.mutex);
    return state.assetsDir;
}

void setBakeryFontPath(const std::filesystem::path& fontPath) {
    auto& state = detail::fontCache();
    std::lock_guard<std::mutex> lock(state.mutex);
    state.fontPath = fontPath;
#ifdef BC98_HAS_NUSKI_PNG
    state.resolved = false;
    state.face.reset();
    state.glyphs.clear();
#endif
}

std::filesystem::path bakeryFontPath() {
    auto& state = detail::fontCache();
    std::lock_guard<std::mutex> lock(state.mutex);
    return state.fontPath;
}

std::size_t loadedBakeryRasterCount() {
    auto& state = detail::rasterCache();
    std::lock_guard<std::mutex> lock(state.mutex);
    std::size_t count = 0u;
    for (const auto& [pathKey, imgPtr] : state.rasters) {
        (void)pathKey;
        if (imgPtr != nullptr) ++count;
    }
    return count;
}

RgbaImage bakeEmptySlot(std::uint8_t variant) {
    using namespace detail;
    RgbaImage img = makeImage(CardMetrics::kCardWidth, CardMetrics::kCardHeight, rgb(0, 0, 0, 0));
    const Color markCol = rgb(236, 246, 230, 122);
    const Color subCol = rgb(228, 242, 224, 108);
    drawSlotVariantMark(img, static_cast<std::uint8_t>(variant % 5u), markCol, subCol);
    return img;
}

RgbaImage bakeCursorSprite(CursorStyle style, int& outHotspotX, int& outHotspotY) {
    using namespace detail;
    const auto idx = static_cast<std::size_t>(style);
    if (idx == 0u || idx > kCursorSpecs.size()) {
        outHotspotX = 0;
        outHotspotY = 0;
        return makeImage(CardMetrics::kCursorSize, CardMetrics::kCursorSize, rgb(0, 0, 0, 0));
    }
    const CursorSpec& spec = kCursorSpecs[idx - 1u];
    outHotspotX = spec.hotX;
    outHotspotY = spec.hotY;
#ifdef BC98_HAS_NUSKI_PNG
    if (auto raster = nuski::gfx::rasterizeSvg(spec.svg, CardMetrics::kCursorSize, CardMetrics::kCursorSize)) {
        if (raster->width == CardMetrics::kCursorSize && raster->height == CardMetrics::kCursorSize &&
            raster->pixels.size() == static_cast<std::size_t>(CardMetrics::kCursorSize) * CardMetrics::kCursorSize * 4u) {
            RgbaImage out;
            out.width = raster->width;
            out.height = raster->height;
            out.pixels = std::move(raster->pixels);
            return out;
        }
    }
#endif
    return spec.fallback();
}

} // namespace bc98
