// SPDX-License-Identifier: GPL-3.0-only
#include "bakery_detail.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>

namespace bc98::detail {
namespace {

// A bilinear texture lookup only sees four texels. At small table sizes a
// whole pen stroke can fall between samples. Integrate it once at upload
// time with a separable Lanczos filter, then draw settled cards 1:1.
struct Tap {
    unsigned index;
    float weight;
};
using Kernel = std::vector<std::vector<Tap>>;
using Channel = std::array<float, 3>;

float lanczos(float t) {
    if (std::abs(t) < 0.00001f) return 1.f;
    if (std::abs(t) >= 2.f) return 0.f;
    const float x = t * std::numbers::pi_v<float>;
    return 2.f * std::sin(x) * std::sin(0.5f * x) / (x * x);
}

Kernel makeKernel(unsigned src, unsigned dst, int bleed) {
    Kernel out(dst);
    const float pitch = static_cast<float>(src) / dst;
    const float radius = std::max(1.f, pitch);
    for (unsigned i = 0; i < dst; ++i) {
        const float center = (i + 0.5f) * pitch - 0.5f;
        float sum = 0;
        for (int j = static_cast<int>(std::ceil(center - 2 * radius)); j <= center + 2 * radius; ++j) {
            const auto sample = static_cast<unsigned>(std::clamp(j, bleed, static_cast<int>(src) - 1 - bleed));
            const float weight = lanczos((j - center) / radius);
            out[i].push_back({sample, weight});
            sum += weight;
        }
        for (auto& t : out[i]) t.weight /= sum;
    }
    return out;
}

} // namespace

RgbaImage filterPlate(const RgbaImage& source, unsigned width, unsigned height) {
    if (!width || !height || width > 1024 || height > 1536) return {};
    // Discard the standalone bitmap's transparent cut and keyline. Extend
    // unprinted stock all the way to the analytic edge of the sprite.
    const int bleed = static_cast<int>(std::ceil(source.width * 0.02f));
    const auto xFilter = makeKernel(source.width, width, bleed);
    const auto yFilter = makeKernel(source.height, height, bleed);
    std::vector<Channel> rows(width * source.height);
    for (unsigned y = 0; y < source.height; ++y) {
        const auto* row = source.pixels.data() + y * source.width * 4;
        for (unsigned x = 0; x < width; ++x) {
            Channel sum{};
            for (const auto& tap : xFilter[x]) {
                const auto* px = row + tap.index * 4;
                for (int k = 0; k < 3; ++k) sum[k] += px[k] * tap.weight;
            }
            rows[y * width + x] = sum;
        }
    }
    RgbaImage out{width, height, std::vector<std::uint8_t>(width * height * 4u, 255)};
    for (unsigned y = 0; y < height; ++y) {
        for (unsigned x = 0; x < width; ++x) {
            Channel sum{};
            for (const auto& tap : yFilter[y]) {
                const auto& px = rows[tap.index * width + x];
                for (int k = 0; k < 3; ++k) sum[k] += px[k] * tap.weight;
            }
            const float shade = 1.006f - .019f * y / height - .008f * x / width;
            auto* pixel = out.pixels.data() + (y * width + x) * 4;
            for (int k = 0; k < 3; ++k)
                pixel[k] = static_cast<std::uint8_t>(std::clamp(sum[k] * shade + 0.5f, 0.f, 255.f));
        }
    }
    return out;
}

} // namespace bc98::detail
