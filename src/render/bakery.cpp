// SPDX-License-Identifier: GPL-3.0-only
#include "bc98/bakery.h"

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
#include <nuski/gfx/image.h>
#endif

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

constexpr float kPi = 3.14159265358979323846f;

enum class TextAlign : std::uint8_t { Left, Center, Right };
enum class PipMode : std::uint8_t { Solid, Outline, Dithered };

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

struct FitRect {
    int x;
    int y;
    int w;
    int h;
};

float clamp01(float v) noexcept { return std::clamp(v, 0.0f, 1.0f); }

int posMod(int v, int period) noexcept {
    const int m = v % period;
    return m < 0 ? m + period : m;
}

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

std::uint32_t hash2DPeriodic(int x, int y, int px, int py, std::uint32_t seed) noexcept {
    return hash2D(posMod(x, px), posMod(y, py), seed);
}

float hashFloat2D(int x, int y, std::uint32_t seed) noexcept {
    return static_cast<float>(hash2D(x, y, seed) & 0x00FFFFFFu) / 16777215.0f;
}

static float smoothstep01(float t) noexcept { return t * t * (3.0f - 2.0f * t); }

float valueNoisePeriodic(float x, float y, int px, int py, std::uint32_t seed) noexcept {
    const int ix = static_cast<int>(std::floor(x));
    const int iy = static_cast<int>(std::floor(y));
    const float fx = smoothstep01(x - static_cast<float>(ix));
    const float fy = smoothstep01(y - static_cast<float>(iy));
    const float v00 = static_cast<float>(hash2DPeriodic(ix, iy, px, py, seed) & 0xFFFFu) / 65535.0f;
    const float v10 = static_cast<float>(hash2DPeriodic(ix + 1, iy, px, py, seed) & 0xFFFFu) / 65535.0f;
    const float v01 = static_cast<float>(hash2DPeriodic(ix, iy + 1, px, py, seed) & 0xFFFFu) / 65535.0f;
    const float v11 = static_cast<float>(hash2DPeriodic(ix + 1, iy + 1, px, py, seed) & 0xFFFFu) / 65535.0f;
    const float top = v00 + (v10 - v00) * fx;
    const float bot = v01 + (v11 - v01) * fx;
    return top + (bot - top) * fy;
}

float fbmPeriodic(float x, float y, int basePeriod, std::uint32_t seed, int octaves) noexcept {
    float sum = 0.0f;
    float amp = 0.5f;
    float norm = 0.0f;
    float freq = 1.0f;
    int period = basePeriod;
    for (int i = 0; i < octaves; ++i) {
        sum += amp * valueNoisePeriodic(x * freq, y * freq, period, period, seed + static_cast<std::uint32_t>(i * 97));
        norm += amp;
        amp *= 0.5f;
        freq *= 2.0f;
        period *= 2;
    }
    return norm > 0.0f ? sum / norm : 0.0f;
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
    if (!inBounds(img, x, y) || c.a == 0) return;
    const std::size_t idx = (static_cast<std::size_t>(y) * img.width + static_cast<std::size_t>(x)) * 4u;
    if (c.a == 255) {
        img.pixels[idx + 0u] = c.r;
        img.pixels[idx + 1u] = c.g;
        img.pixels[idx + 2u] = c.b;
        img.pixels[idx + 3u] = 255;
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

void drawDashedHLine(RgbaImage& img, int startX, int endX, int y, int dash, int gap, Color c) noexcept {
    const int step = std::max(1, dash + gap);
    for (int x = startX; x <= endX; ++x) {
        if ((x - startX) % step < dash) blendPixel(img, x, y, c);
    }
}

void drawDashedVLine(RgbaImage& img, int x, int startY, int endY, int dash, int gap, Color c) noexcept {
    const int step = std::max(1, dash + gap);
    for (int y = startY; y <= endY; ++y) {
        if ((y - startY) % step < dash) blendPixel(img, x, y, c);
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
    if (opts.filter == BlitFilter::PhotocopyMono) {
        const float stretched = std::clamp(0.50f + (luma - 0.52f) * 1.55f, 0.06f, 0.95f);
        const std::uint8_t g = clampU8(static_cast<int>(std::lround(stretched * 255.0f)));
        return {g, g, g, px.a};
    }
    if (opts.filter == BlitFilter::DotMatrixDither) {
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

// Compact crisp 5x7 uppercase/digit/symbol font (ASCII 32..95).
static constexpr std::array<std::array<std::uint8_t, 7>, 64> kFont5x7{{
    {{0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00}}, // ' '
    {{0x04, 0x04, 0x04, 0x04, 0x04, 0x00, 0x04}}, // '!'
    {{0x0A, 0x0A, 0x00, 0x00, 0x00, 0x00, 0x00}}, // '"'
    {{0x0A, 0x1F, 0x0A, 0x0A, 0x1F, 0x0A, 0x00}}, // '#'
    {{0x04, 0x0F, 0x14, 0x0E, 0x05, 0x1E, 0x04}}, // '$'
    {{0x19, 0x19, 0x02, 0x04, 0x08, 0x13, 0x13}}, // '%'
    {{0x0C, 0x12, 0x14, 0x08, 0x15, 0x12, 0x0D}}, // '&'
    {{0x04, 0x04, 0x08, 0x00, 0x00, 0x00, 0x00}}, // '\''
    {{0x02, 0x04, 0x08, 0x08, 0x08, 0x04, 0x02}}, // '('
    {{0x08, 0x04, 0x02, 0x02, 0x02, 0x04, 0x08}}, // ')'
    {{0x00, 0x04, 0x15, 0x0E, 0x15, 0x04, 0x00}}, // '*'
    {{0x00, 0x04, 0x04, 0x1F, 0x04, 0x04, 0x00}}, // '+'
    {{0x00, 0x00, 0x00, 0x00, 0x06, 0x04, 0x08}}, // ','
    {{0x00, 0x00, 0x00, 0x1F, 0x00, 0x00, 0x00}}, // '-'
    {{0x00, 0x00, 0x00, 0x00, 0x00, 0x0C, 0x0C}}, // '.'
    {{0x01, 0x01, 0x02, 0x04, 0x08, 0x10, 0x10}}, // '/'
    {{0x0E, 0x11, 0x13, 0x15, 0x19, 0x11, 0x0E}}, // '0'
    {{0x04, 0x0C, 0x04, 0x04, 0x04, 0x04, 0x0E}}, // '1'
    {{0x0E, 0x11, 0x01, 0x06, 0x08, 0x10, 0x1F}}, // '2'
    {{0x1E, 0x01, 0x01, 0x0E, 0x01, 0x01, 0x1E}}, // '3'
    {{0x02, 0x06, 0x0A, 0x12, 0x1F, 0x02, 0x02}}, // '4'
    {{0x1F, 0x10, 0x1E, 0x01, 0x01, 0x11, 0x0E}}, // '5'
    {{0x06, 0x08, 0x10, 0x1E, 0x11, 0x11, 0x0E}}, // '6'
    {{0x1F, 0x01, 0x02, 0x04, 0x08, 0x08, 0x08}}, // '7'
    {{0x0E, 0x11, 0x11, 0x0E, 0x11, 0x11, 0x0E}}, // '8'
    {{0x0E, 0x11, 0x11, 0x0F, 0x01, 0x02, 0x0C}}, // '9'
    {{0x00, 0x0C, 0x0C, 0x00, 0x0C, 0x0C, 0x00}}, // ':'
    {{0x00, 0x06, 0x06, 0x00, 0x06, 0x04, 0x08}}, // ';'
    {{0x02, 0x04, 0x08, 0x10, 0x08, 0x04, 0x02}}, // '<'
    {{0x00, 0x00, 0x1F, 0x00, 0x1F, 0x00, 0x00}}, // '='
    {{0x08, 0x04, 0x02, 0x01, 0x02, 0x04, 0x08}}, // '>'
    {{0x0E, 0x11, 0x01, 0x06, 0x04, 0x00, 0x04}}, // '?'
    {{0x0E, 0x11, 0x17, 0x15, 0x17, 0x10, 0x0E}}, // '@'
    {{0x0E, 0x11, 0x11, 0x1F, 0x11, 0x11, 0x11}}, // 'A'
    {{0x1E, 0x11, 0x11, 0x1E, 0x11, 0x11, 0x1E}}, // 'B'
    {{0x0E, 0x11, 0x10, 0x10, 0x10, 0x11, 0x0E}}, // 'C'
    {{0x1C, 0x12, 0x11, 0x11, 0x11, 0x12, 0x1C}}, // 'D'
    {{0x1F, 0x10, 0x10, 0x1E, 0x10, 0x10, 0x1F}}, // 'E'
    {{0x1F, 0x10, 0x10, 0x1E, 0x10, 0x10, 0x10}}, // 'F'
    {{0x0E, 0x11, 0x10, 0x17, 0x11, 0x11, 0x0F}}, // 'G'
    {{0x11, 0x11, 0x11, 0x1F, 0x11, 0x11, 0x11}}, // 'H'
    {{0x0E, 0x04, 0x04, 0x04, 0x04, 0x04, 0x0E}}, // 'I'
    {{0x07, 0x02, 0x02, 0x02, 0x12, 0x12, 0x0C}}, // 'J'
    {{0x11, 0x12, 0x14, 0x18, 0x14, 0x12, 0x11}}, // 'K'
    {{0x10, 0x10, 0x10, 0x10, 0x10, 0x10, 0x1F}}, // 'L'
    {{0x11, 0x1B, 0x15, 0x15, 0x11, 0x11, 0x11}}, // 'M'
    {{0x11, 0x19, 0x15, 0x13, 0x11, 0x11, 0x11}}, // 'N'
    {{0x0E, 0x11, 0x11, 0x11, 0x11, 0x11, 0x0E}}, // 'O'
    {{0x1E, 0x11, 0x11, 0x1E, 0x10, 0x10, 0x10}}, // 'P'
    {{0x0E, 0x11, 0x11, 0x11, 0x15, 0x12, 0x0D}}, // 'Q'
    {{0x1E, 0x11, 0x11, 0x1E, 0x14, 0x12, 0x11}}, // 'R'
    {{0x0F, 0x10, 0x10, 0x0E, 0x01, 0x01, 0x1E}}, // 'S'
    {{0x1F, 0x04, 0x04, 0x04, 0x04, 0x04, 0x04}}, // 'T'
    {{0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x0E}}, // 'U'
    {{0x11, 0x11, 0x11, 0x11, 0x11, 0x0A, 0x04}}, // 'V'
    {{0x11, 0x11, 0x11, 0x15, 0x15, 0x1B, 0x11}}, // 'W'
    {{0x11, 0x11, 0x0A, 0x04, 0x0A, 0x11, 0x11}}, // 'X'
    {{0x11, 0x11, 0x0A, 0x04, 0x04, 0x04, 0x04}}, // 'Y'
    {{0x1F, 0x01, 0x02, 0x04, 0x08, 0x10, 0x1F}}, // 'Z'
    {{0x0E, 0x08, 0x08, 0x08, 0x08, 0x08, 0x0E}}, // '['
    {{0x10, 0x10, 0x08, 0x04, 0x02, 0x01, 0x01}}, // '\\'
    {{0x0E, 0x02, 0x02, 0x02, 0x02, 0x02, 0x0E}}, // ']'
    {{0x04, 0x0A, 0x11, 0x00, 0x00, 0x00, 0x00}}, // '^'
    {{0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x1F}}, // '_'
}};

// Bold crisp 8x12 card-index & title font (ASCII 32..95).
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
    {{0x3C,0x7E,0x63,0x67,0x6B,0x73,0x63,0x63,0x7E,0x3C,0x00,0x00}}, // '0'
    {{0x18,0x38,0x78,0x18,0x18,0x18,0x18,0x18,0x7E,0x7E,0x00,0x00}}, // '1'
    {{0x3C,0x7E,0x63,0x03,0x06,0x1C,0x30,0x60,0x7F,0x7F,0x00,0x00}}, // '2'
    {{0x3C,0x7E,0x63,0x03,0x1E,0x1E,0x03,0x63,0x7E,0x3C,0x00,0x00}}, // '3'
    {{0x06,0x0E,0x1E,0x36,0x66,0x7F,0x7F,0x06,0x06,0x06,0x00,0x00}}, // '4'
    {{0x7F,0x7F,0x60,0x60,0x7E,0x63,0x03,0x63,0x7E,0x3C,0x00,0x00}}, // '5'
    {{0x1C,0x3E,0x60,0x60,0x7E,0x63,0x63,0x63,0x7E,0x3C,0x00,0x00}}, // '6'
    {{0x7F,0x7F,0x03,0x06,0x06,0x0C,0x0C,0x18,0x18,0x18,0x00,0x00}}, // '7'
    {{0x3C,0x7E,0x63,0x63,0x3C,0x3C,0x63,0x63,0x7E,0x3C,0x00,0x00}}, // '8'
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

static int alignedX(int x, int totalW, TextAlign align) noexcept {
    if (align == TextAlign::Center) return x - totalW / 2;
    if (align == TextAlign::Right) return x - totalW;
    return x;
}

template <std::size_t W, std::size_t H>
static void blitGlyph(RgbaImage& img, const std::array<std::uint8_t, H>& rows,
                      int gx, int gy, int boxX, int boxY, int boxW, int boxH,
                      int scale, Color c, bool rot180) noexcept {
    for (std::size_t row = 0; row < H; ++row) {
        for (std::size_t col = 0; col < W; ++col) {
            if (((rows[row] >> (W - 1u - col)) & 1u) == 0u) continue;
            for (int sy = 0; sy < scale; ++sy) {
                for (int sx = 0; sx < scale; ++sx) {
                    const int lx = gx + static_cast<int>(col) * scale + sx;
                    const int ly = gy + static_cast<int>(row) * scale + sy;
                    const int px = rot180 ? (boxX + boxW - 1 - (lx - boxX)) : lx;
                    const int py = rot180 ? (boxY + boxH - 1 - (ly - boxY)) : ly;
                    blendPixel(img, px, py, c);
                }
            }
        }
    }
}

int measureText5x7(std::string_view text, int scale, int tracking) noexcept {
    if (text.empty()) return 0;
    const int n = static_cast<int>(text.size());
    return n * (5 * scale) + (n - 1) * tracking;
}

void drawText5x7(RgbaImage& img, int x, int y, std::string_view text, int scale,
                 Color c, TextAlign align, bool rot180) noexcept {
    if (text.empty() || scale <= 0) return;
    const int track = std::max(1, scale);
    const int totalW = measureText5x7(text, scale, track);
    const int startX = alignedX(x, totalW, align);
    const int adv = 5 * scale + track;
    for (std::size_t i = 0; i < text.size(); ++i) {
        blitGlyph<5, 7>(img, kFont5x7[glyphIndex(text[i])],
                        startX + static_cast<int>(i) * adv, y, startX, y, totalW, 7 * scale,
                        scale, c, rot180);
    }
}

int measureText8x12(std::string_view text, int scale, int tracking) noexcept {
    if (text.empty()) return 0;
    const int n = static_cast<int>(text.size());
    return n * (8 * scale) + (n - 1) * tracking;
}

void drawText8x12(RgbaImage& img, int x, int y, std::string_view text, int scale,
                  Color c, TextAlign align, bool rot180) noexcept {
    if (text.empty() || scale <= 0) return;
    const int track = std::max(0, scale);
    const int totalW = measureText8x12(text, scale, track);
    const int startX = alignedX(x, totalW, align);
    const int adv = 8 * scale + track;
    for (std::size_t i = 0; i < text.size(); ++i) {
        blitGlyph<8, 12>(img, kFont8x12[glyphIndex(text[i])],
                         startX + static_cast<int>(i) * adv, y, startX, y, totalW, 12 * scale,
                         scale, c, rot180);
    }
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

static void drawSlotVariantMark(RgbaImage& img, std::uint8_t mode, Color markCol, Color subCol) noexcept {
    if (mode == 0u) {
        strokeRect(img, 8, 8, 144, 208, 1, subCol);
    } else if (mode == 1u) {
        strokeRect(img, 42, 70, 76, 84, 1, subCol);
        drawText8x12(img, 80, 92, "A", 3, markCol, TextAlign::Center, false);
    } else if (mode == 2u) {
        strokeRect(img, 36, 88, 88, 48, 1, subCol);
        drawText5x7(img, 80, 108, "FREE", 1, markCol, TextAlign::Center, false);
    } else if (mode == 3u) {
        strokeCircle(img, 80.0f, 112.0f, 26.0f, 3.0f, markCol);
    } else {
        strokeRect(img, 42, 70, 76, 84, 1, subCol);
        drawText8x12(img, 80, 92, "K", 3, markCol, TextAlign::Center, false);
    }
}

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
    // Classic 1998 recessed empty card well: sharp 0px corners, subtle 1px sunken bevel.
    fillRect(img, 2, 2, 156, 220, rgb(0, 0, 0, 30));
    fillRect(img, 2, 2, 156, 1, rgb(0, 0, 0, 108));
    fillRect(img, 2, 2, 1, 220, rgb(0, 0, 0, 108));
    fillRect(img, 2, 221, 156, 1, rgb(255, 255, 255, 76));
    fillRect(img, 157, 2, 1, 220, rgb(255, 255, 255, 76));

    const Color markCol = rgb(232, 238, 232, 128);
    const Color subCol = rgb(224, 232, 224, 68);
    drawSlotVariantMark(img, static_cast<std::uint8_t>(variant % 5u), markCol, subCol);
    return img;
}

} // namespace bc98
