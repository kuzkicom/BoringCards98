// SPDX-License-Identifier: GPL-3.0-only
#include "bc98/bakery.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdint>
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

constexpr float kPi = 3.14159265358979323846f;

enum class TextAlign : std::uint8_t { Left, Center, Right };
enum class PipMode : std::uint8_t { Solid, Outline, Dithered };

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
    auto mix = [k](std::uint8_t x, std::uint8_t y) {
        return clampU8(static_cast<int>(std::lround(static_cast<float>(x) + (static_cast<float>(y) - static_cast<float>(x)) * k)));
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
    const int x0 = std::max(0, x);
    const int y0 = std::max(0, y);
    const int x1 = std::min(static_cast<int>(img.width), x + w);
    const int y1 = std::min(static_cast<int>(img.height), y + h);
    for (int py = y0; py < y1; ++py) {
        for (int px = x0; px < x1; ++px) blendPixel(img, px, py, c);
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
    const int x0 = std::max(0, static_cast<int>(std::floor(x - 1.0f)));
    const int y0 = std::max(0, static_cast<int>(std::floor(y - 1.0f)));
    const int x1 = std::min(static_cast<int>(img.width), static_cast<int>(std::ceil(x + w + 1.0f)));
    const int y1 = std::min(static_cast<int>(img.height), static_cast<int>(std::ceil(y + h + 1.0f)));
    for (int py = y0; py < y1; ++py) {
        for (int px = x0; px < x1; ++px) {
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
    const int x0 = std::max(0, static_cast<int>(std::floor(x - t - 1.0f)));
    const int y0 = std::max(0, static_cast<int>(std::floor(y - t - 1.0f)));
    const int x1 = std::min(static_cast<int>(img.width), static_cast<int>(std::ceil(x + w + t + 1.0f)));
    const int y1 = std::min(static_cast<int>(img.height), static_cast<int>(std::ceil(y + h + t + 1.0f)));
    for (int py = y0; py < y1; ++py) {
        for (int px = x0; px < x1; ++px) {
            const float d = std::fabs(sdRoundedBox(px + 0.5f, py + 0.5f, cx, cy, hw, hh, r) + halfT) - halfT;
            if (d < 0.75f) blendPixelCov(img, px, py, c, 0.5f - d);
        }
    }
}

void fillCircle(RgbaImage& img, float cx, float cy, float r, Color c) noexcept {
    const int x0 = std::max(0, static_cast<int>(std::floor(cx - r - 1.5f)));
    const int y0 = std::max(0, static_cast<int>(std::floor(cy - r - 1.5f)));
    const int x1 = std::min(static_cast<int>(img.width), static_cast<int>(std::ceil(cx + r + 1.5f)));
    const int y1 = std::min(static_cast<int>(img.height), static_cast<int>(std::ceil(cy + r + 1.5f)));
    for (int py = y0; py < y1; ++py) {
        for (int px = x0; px < x1; ++px) {
            const float d = std::hypot(px + 0.5f - cx, py + 0.5f - cy) - r;
            if (d < 0.75f) blendPixelCov(img, px, py, c, 0.5f - d);
        }
    }
}

void strokeCircle(RgbaImage& img, float cx, float cy, float r, float t, Color c) noexcept {
    const float halfT = t * 0.5f;
    const int x0 = std::max(0, static_cast<int>(std::floor(cx - r - t - 1.5f)));
    const int y0 = std::max(0, static_cast<int>(std::floor(cy - r - t - 1.5f)));
    const int x1 = std::min(static_cast<int>(img.width), static_cast<int>(std::ceil(cx + r + t + 1.5f)));
    const int y1 = std::min(static_cast<int>(img.height), static_cast<int>(std::ceil(cy + r + t + 1.5f)));
    for (int py = y0; py < y1; ++py) {
        for (int px = x0; px < x1; ++px) {
            const float d = std::fabs(std::hypot(px + 0.5f - cx, py + 0.5f - cy) - r) - halfT;
            if (d < 0.75f) blendPixelCov(img, px, py, c, 0.5f - d);
        }
    }
}

static float sdSegment(float px, float py, float x0, float y0, float x1, float y1) noexcept {
    const float dx = x1 - x0;
    const float dy = y1 - y0;
    const float denom = dx * dx + dy * dy;
    const float h = denom > 1e-6f ? clamp01(((px - x0) * dx + (py - y0) * dy) / denom) : 0.0f;
    return std::hypot(px - (x0 + h * dx), py - (y0 + h * dy));
}

void drawLine(RgbaImage& img, float x0, float y0, float x1, float y1, float t, Color c) noexcept {
    const float halfT = t * 0.5f;
    const float pad = halfT + 1.5f;
    const int minX = std::max(0, static_cast<int>(std::floor(std::min(x0, x1) - pad)));
    const int minY = std::max(0, static_cast<int>(std::floor(std::min(y0, y1) - pad)));
    const int maxX = std::min(static_cast<int>(img.width), static_cast<int>(std::ceil(std::max(x0, x1) + pad)));
    const int maxY = std::min(static_cast<int>(img.height), static_cast<int>(std::ceil(std::max(y0, y1) + pad)));
    for (int py = minY; py < maxY; ++py) {
        for (int px = minX; px < maxX; ++px) {
            const float d = sdSegment(px + 0.5f, py + 0.5f, x0, y0, x1, y1) - halfT;
            if (d < 0.75f) blendPixelCov(img, px, py, c, 0.5f - d);
        }
    }
}

void drawDashedHLine(RgbaImage& img, int x0, int x1, int y, int dash, int gap, Color c) noexcept {
    const int step = std::max(1, dash + gap);
    for (int x = x0; x <= x1; ++x) {
        if ((x - x0) % step < dash) blendPixel(img, x, y, c);
    }
}

void drawDashedVLine(RgbaImage& img, int x, int y0, int y1, int dash, int gap, Color c) noexcept {
    const int step = std::max(1, dash + gap);
    for (int y = y0; y <= y1; ++y) {
        if ((y - y0) % step < dash) blendPixel(img, x, y, c);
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

static float sdHeartNorm(float x, float y) noexcept {
    const float ax = std::fabs(x);
    if (y + ax > 1.0f) {
        const float dx = ax - 0.25f;
        const float dy = y - 0.75f;
        return std::sqrt(dx * dx + dy * dy) - 0.35355339f;
    }
    const float d1x = ax;
    const float d1y = y - 1.0f;
    const float d1 = d1x * d1x + d1y * d1y;
    const float m = 0.5f * std::max(ax + y, 0.0f);
    const float d2x = ax - m;
    const float d2y = y - m;
    const float d2 = d2x * d2x + d2y * d2y;
    const float sgn = (ax - y) >= 0.0f ? 1.0f : -1.0f;
    return std::sqrt(std::min(d1, d2)) * sgn;
}

static float sdStem(float u, float v, float topY, float botY, float topW, float botW) noexcept {
    const float au = std::fabs(u);
    const float t = clamp01((v - topY) / std::max(0.01f, botY - topY));
    const float halfW = topW + (botW - topW) * (t * t);
    const float dx = au - halfW;
    const float dy = std::max(topY - v, v - botY);
    if (dy <= 0.0f) return dx;
    return dx > 0.0f ? std::hypot(dx, dy) : dy;
}

static float sdSuitNormalized(Suit suit, float u, float v) noexcept {
    if (suit == Suit::Hearts) {
        return sdHeartNorm(u * 0.65f, 0.55f - v * 0.60f) / 0.62f;
    }
    if (suit == Suit::Diamonds) {
        // Exact signed distance to a crisp playing-card rhombus.
        const float rx = 0.76f;
        const float ry = 0.96f;
        const float ax = std::fabs(u);
        const float ay = std::fabs(v);
        const float num = ax * ry + ay * rx - rx * ry;
        return num / std::hypot(rx, ry);
    }
    if (suit == Suit::Spades) {
        const float body = sdHeartNorm(u * 0.68f, (v + 0.90f) * 0.65f) / 0.66f;
        const float stem = sdStem(u, v, 0.14f, 0.92f, 0.09f, 0.36f);
        return std::min(body, stem);
    }
    const float cTop = std::hypot(u, v + 0.43f) - 0.39f;
    const float cL = std::hypot(u + 0.42f, v - 0.09f) - 0.39f;
    const float cR = std::hypot(u - 0.42f, v - 0.09f) - 0.39f;
    const float bridge = sdRoundedBox(u, v, 0.0f, -0.05f, 0.24f, 0.24f, 0.06f);
    const float stem = sdStem(u, v, 0.16f, 0.92f, 0.09f, 0.36f);
    return std::min({cTop, cL, cR, bridge, stem});
}

static float pipCoverage(float dPx, float radius, int px, int py, PipMode mode) noexcept {
    if (mode == PipMode::Outline) {
        const float stroke = std::max(1.15f, radius * 0.14f);
        const float ring = std::fabs(dPx + stroke * 0.5f) - stroke * 0.5f;
        return clamp01(0.5f - ring);
    }
    if (mode == PipMode::Dithered) {
        const float base = clamp01(0.5f - dPx);
        const bool dot = ((px & 1) == 0 && (py & 1) == 0) || (((px + py) & 1) == 0 && (py % 3 == 0));
        return dot ? base : base * 0.16f;
    }
    return clamp01(0.5f - dPx);
}

void drawSuitPip(RgbaImage& img, Suit suit, float cx, float cy, float radius, Color c, PipMode mode, bool flipY) noexcept {
    if (radius <= 0.5f) return;
    const int x0 = std::max(0, static_cast<int>(std::floor(cx - radius - 2.0f)));
    const int y0 = std::max(0, static_cast<int>(std::floor(cy - radius - 2.0f)));
    const int x1 = std::min(static_cast<int>(img.width), static_cast<int>(std::ceil(cx + radius + 2.0f)));
    const int y1 = std::min(static_cast<int>(img.height), static_cast<int>(std::ceil(cy + radius + 2.0f)));
    const float invR = 1.0f / radius;
    const float dirY = flipY ? -1.0f : 1.0f;
    for (int py = y0; py < y1; ++py) {
        for (int px = x0; px < x1; ++px) {
            const float u = (px + 0.5f - cx) * invR;
            const float v = (py + 0.5f - cy) * invR * dirY;
            const float dPx = sdSuitNormalized(suit, u, v) * radius;
            if (dPx < 1.2f) blendPixelCov(img, px, py, c, pipCoverage(dPx, radius, px, py, mode));
        }
    }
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

// Bold crisp 8x12 card-index & title font (selected uppercase/digits/symbols).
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
    const int x0 = alignedX(x, totalW, align);
    const int adv = 5 * scale + track;
    for (std::size_t i = 0; i < text.size(); ++i) {
        blitGlyph<5, 7>(img, kFont5x7[glyphIndex(text[i])],
                        x0 + static_cast<int>(i) * adv, y, x0, y, totalW, 7 * scale,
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
    const int x0 = alignedX(x, totalW, align);
    const int adv = 8 * scale + track;
    for (std::size_t i = 0; i < text.size(); ++i) {
        blitGlyph<8, 12>(img, kFont8x12[glyphIndex(text[i])],
                         x0 + static_cast<int>(i) * adv, y, x0, y, totalW, 12 * scale,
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
        "SEVEN", "EIGHT", "NINE", "TEN", "JACK", "QUEEN", "KING", "STD", "SNR"};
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

} // namespace bc98::detail

namespace bc98 {

RgbaImage bakeEmptySlot(std::uint8_t variant) {
    using namespace detail;
    RgbaImage img = makeImage(CardMetrics::kCardWidth, CardMetrics::kCardHeight, rgb(0, 0, 0, 0));
    fillRoundedRect(img, 3.0f, 3.0f, 154.0f, 218.0f, 9.0f, rgb(0, 0, 0, 26));
    const Color dashCol = rgb(232, 238, 234, 150);
    const Color accentCol = rgb(238, 242, 238, 175);
    const Color dimCol = rgb(225, 232, 228, 118);

    drawDashedHLine(img, 14, 145, 4, 8, 5, dashCol);
    drawDashedHLine(img, 14, 145, 219, 8, 5, dashCol);
    drawDashedVLine(img, 4, 14, 209, 8, 5, dashCol);
    drawDashedVLine(img, 155, 14, 209, 8, 5, dashCol);

    // Subtle 1998 corner registration marks.
    fillRect(img, 10, 10, 12, 2, accentCol);
    fillRect(img, 10, 10, 2, 12, accentCol);
    fillRect(img, 138, 10, 12, 2, accentCol);
    fillRect(img, 148, 10, 2, 12, accentCol);
    fillRect(img, 10, 212, 12, 2, accentCol);
    fillRect(img, 10, 202, 2, 12, accentCol);
    fillRect(img, 138, 212, 12, 2, accentCol);
    fillRect(img, 148, 202, 2, 12, accentCol);

    const std::uint8_t mode = static_cast<std::uint8_t>(variant % 5u);
    if (mode == 0u) {
        drawText8x12(img, 80, 100, "EMPTY", 2, dimCol, TextAlign::Center, false);
        drawText5x7(img, 80, 130, "SLOT 00", 1, dimCol, TextAlign::Center, false);
    } else if (mode == 1u) {
        strokeRoundedRect(img, 38.0f, 64.0f, 84.0f, 96.0f, 6.0f, 1.5f, dimCol);
        drawText8x12(img, 80, 88, "A", 4, accentCol, TextAlign::Center, false);
        drawText5x7(img, 80, 142, "FOUNDATION", 1, dimCol, TextAlign::Center, false);
    } else if (mode == 2u) {
        strokeRect(img, 30, 84, 100, 56, 2, dimCol);
        drawText8x12(img, 80, 100, "HOLD", 2, accentCol, TextAlign::Center, false);
        drawText5x7(img, 80, 126, "BUFFER", 1, dimCol, TextAlign::Center, false);
    } else if (mode == 3u) {
        strokeCircle(img, 80.0f, 98.0f, 28.0f, 4.0f, accentCol);
        drawText8x12(img, 80, 142, "DEAL", 2, dimCol, TextAlign::Center, false);
    } else {
        strokeRoundedRect(img, 38.0f, 64.0f, 84.0f, 96.0f, 6.0f, 1.5f, dimCol);
        drawText8x12(img, 80, 88, "K", 4, accentCol, TextAlign::Center, false);
        drawText5x7(img, 80, 142, "KING ONLY", 1, dimCol, TextAlign::Center, false);
    }
    return img;
}

} // namespace bc98
