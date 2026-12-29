// SPDX-License-Identifier: GPL-3.0-only
#include "bc98/bakery.h"

#include <array>
#include <cmath>
#include <cstdint>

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

RgbaImage makeImage(unsigned w, unsigned h, Color fill);
Color shadeColor(Color c, int delta) noexcept;
void setPixel(RgbaImage& img, int x, int y, Color c) noexcept;
std::uint32_t hash2DPeriodic(int x, int y, int px, int py, std::uint32_t seed) noexcept;
float fbmPeriodic(float x, float y, int basePeriod, std::uint32_t seed, int octaves) noexcept;

namespace {

constexpr int kS = static_cast<int>(CardMetrics::kFeltTileSize);
constexpr float kTwoPiOverS = (2.0f * kPi) / static_cast<float>(kS);

int signedNoise(int x, int y, int amp, std::uint32_t seed) noexcept {
    return static_cast<int>(hash2DPeriodic(x, y, kS, kS, seed) % static_cast<std::uint32_t>(amp * 2 + 1)) - amp;
}

RgbaImage feltRegulationGreen98() {
    RgbaImage img = makeImage(kS, kS, rgb(0, 88, 50));
    for (int y = 0; y < kS; ++y) {
        for (int x = 0; x < kS; ++x) {
            const float n = fbmPeriodic(x / 16.0f, y / 16.0f, 16, 11, 3) - 0.5f;
            const int fiber = ((x + y) & 1) ? 1 : -1;
            const int d = static_cast<int>(std::lround(n * 18.0f)) + fiber + signedNoise(x, y, 4, 17);
            setPixel(img, x, y, shadeColor(rgb(0, 88, 50), d));
        }
    }
    return img;
}

RgbaImage feltCubicleGrayFabric() {
    RgbaImage img = makeImage(kS, kS, rgb(122, 126, 128));
    for (int y = 0; y < kS; ++y) {
        for (int x = 0; x < kS; ++x) {
            const int cell = ((x / 4) + (y / 4)) & 1;
            const int rib = cell ? ((x & 3) == 0 ? -8 : 4) : ((y & 3) == 0 ? -8 : 3);
            setPixel(img, x, y, shadeColor(rgb(122, 126, 128), rib + signedNoise(x, y, 4, 29)));
        }
    }
    return img;
}

RgbaImage feltDmvBeigeLinoleum() {
    RgbaImage img = makeImage(kS, kS, rgb(184, 176, 158));
    for (int y = 0; y < kS; ++y) {
        for (int x = 0; x < kS; ++x) {
            const bool grout = (x == 128 || y == 128);
            const std::uint32_t h = hash2DPeriodic(x / 2, y / 2, kS / 2, kS / 2, 41) % 32u;
            int d = signedNoise(x, y, 3, 43);
            if (h == 0u) d -= 26;
            else if (h == 1u) d += 18;
            else if (h == 2u) d -= 12;
            setPixel(img, x, y, grout ? rgb(146, 138, 122) : shadeColor(rgb(184, 176, 158), d));
        }
    }
    return img;
}

RgbaImage feltConferenceLaminate() {
    RgbaImage img = makeImage(kS, kS, rgb(182, 164, 138));
    for (int y = 0; y < kS; ++y) {
        for (int x = 0; x < kS; ++x) {
            const float wobble = std::sin(y * kTwoPiOverS * 2.0f) * 2.2f + std::sin(y * kTwoPiOverS * 5.0f) * 0.7f;
            const float grain = std::sin(x * kTwoPiOverS * 12.0f + wobble) * 6.0f +
                                std::sin(x * kTwoPiOverS * 28.0f + wobble * 1.5f) * 3.0f;
            const float plank = std::sin(y * kTwoPiOverS * 4.0f) * 2.0f;
            setPixel(img, x, y, shadeColor(rgb(182, 164, 138), static_cast<int>(std::lround(grain + plank)) + signedNoise(x, y, 2, 53)));
        }
    }
    return img;
}

RgbaImage feltMunicipalConcrete() {
    RgbaImage img = makeImage(kS, kS, rgb(145, 149, 152));
    for (int y = 0; y < kS; ++y) {
        for (int x = 0; x < kS; ++x) {
            const float macro = fbmPeriodic(x / 32.0f, y / 32.0f, 8, 67, 4) - 0.5f;
            const bool joint = (x == 128 || y == 128);
            const int d = static_cast<int>(std::lround(macro * 26.0f)) + signedNoise(x, y, 5, 71);
            setPixel(img, x, y, joint ? rgb(110, 114, 118) : shadeColor(rgb(145, 149, 152), d));
        }
    }
    return img;
}

RgbaImage feltWin98TealDesktop() {
    RgbaImage img = makeImage(kS, kS, rgb(0, 128, 128));
    for (int y = 0; y < kS; ++y) {
        for (int x = 0; x < kS; ++x) {
            const int d = ((x + y) & 1) ? 1 : -1;
            setPixel(img, x, y, shadeColor(rgb(0, 128, 128), d));
        }
    }
    return img;
}

RgbaImage feltOfficeCarpetBlueGray() {
    RgbaImage img = makeImage(kS, kS, rgb(78, 91, 105));
    for (int y = 0; y < kS; ++y) {
        for (int x = 0; x < kS; ++x) {
            const int loop = ((x & 3) == 0) ? -7 : (((y & 3) == 0) ? 5 : 0);
            const int heather = static_cast<int>(hash2DPeriodic(x, y, kS, kS, 89) % 15u) - 7;
            setPixel(img, x, y, shadeColor(rgb(78, 91, 105), loop + heather));
        }
    }
    return img;
}

RgbaImage feltCafeteriaTrayBeige() {
    RgbaImage img = makeImage(kS, kS, rgb(200, 192, 174));
    for (int y = 0; y < kS; ++y) {
        for (int x = 0; x < kS; ++x) {
            const float pebble = std::sin(x * kTwoPiOverS * 32.0f) * std::sin(y * kTwoPiOverS * 32.0f) * 4.0f;
            const std::uint32_t sp = hash2DPeriodic(x, y, kS, kS, 101) % 64u;
            const int d = static_cast<int>(std::lround(pebble)) + (sp == 0u ? -18 : signedNoise(x, y, 2, 103));
            setPixel(img, x, y, shadeColor(rgb(200, 192, 174), d));
        }
    }
    return img;
}

RgbaImage feltFoldingTableSteel() {
    RgbaImage img = makeImage(kS, kS, rgb(98, 105, 112));
    for (int y = 0; y < kS; ++y) {
        for (int x = 0; x < kS; ++x) {
            const float streak = fbmPeriodic(x / 64.0f, y / 4.0f, 4, 113, 2) - 0.5f;
            const int row = static_cast<int>(hash2DPeriodic(0, y, 1, kS, 117) % 7u) - 3;
            setPixel(img, x, y, shadeColor(rgb(98, 105, 112), static_cast<int>(std::lround(streak * 14.0f)) + row + signedNoise(x, y, 2, 127)));
        }
    }
    return img;
}

RgbaImage feltAuditGreenBlotter() {
    RgbaImage img = makeImage(kS, kS, rgb(30, 64, 53));
    for (int y = 0; y < kS; ++y) {
        for (int x = 0; x < kS; ++x) {
            const bool rule = (x % 64 == 32) || (y % 64 == 32);
            const float leather = fbmPeriodic(x / 8.0f, y / 8.0f, 32, 137, 2) - 0.5f;
            const int d = static_cast<int>(std::lround(leather * 14.0f)) + signedNoise(x, y, 3, 139);
            setPixel(img, x, y, rule ? rgb(56, 98, 82) : shadeColor(rgb(30, 64, 53), d));
        }
    }
    return img;
}

RgbaImage feltEmptyCorkBoard() {
    RgbaImage img = makeImage(kS, kS, rgb(169, 132, 91));
    for (int y = 0; y < kS; ++y) {
        for (int x = 0; x < kS; ++x) {
            const float m = fbmPeriodic(x / 8.0f, y / 8.0f, 32, 149, 3) - 0.5f;
            const int gran = static_cast<int>(hash2DPeriodic(x / 2, y / 2, kS / 2, kS / 2, 151) % 21u) - 10;
            setPixel(img, x, y, shadeColor(rgb(169, 132, 91), static_cast<int>(std::lround(m * 28.0f)) + gran));
        }
    }
    return img;
}

RgbaImage feltManilaDeskMat() {
    RgbaImage img = makeImage(kS, kS, rgb(191, 169, 130));
    for (int y = 0; y < kS; ++y) {
        for (int x = 0; x < kS; ++x) {
            const float weave = ((x & 3) == 0 ? 3.0f : 0.0f) + ((y & 3) == 0 ? -3.0f : 0.0f);
            const float drift = (fbmPeriodic(x / 32.0f, y / 32.0f, 8, 163, 2) - 0.5f) * 14.0f;
            setPixel(img, x, y, shadeColor(rgb(191, 169, 130), static_cast<int>(std::lround(weave + drift)) + signedNoise(x, y, 3, 167)));
        }
    }
    return img;
}

RgbaImage feltDraftingVellum() {
    RgbaImage img = makeImage(kS, kS, rgb(232, 236, 235));
    for (int y = 0; y < kS; ++y) {
        for (int x = 0; x < kS; ++x) {
            const bool major = ((x + 8) % 64 == 0) || ((y + 8) % 64 == 0);
            const bool minor = ((x + 8) % 16 == 0) || ((y + 8) % 16 == 0);
            Color base = major ? rgb(186, 204, 214) : (minor ? rgb(212, 224, 230) : rgb(232, 236, 235));
            setPixel(img, x, y, shadeColor(base, signedNoise(x, y, 2, 179)));
        }
    }
    return img;
}

RgbaImage feltDrywallPrimer() {
    RgbaImage img = makeImage(kS, kS, rgb(214, 215, 212));
    for (int y = 0; y < kS; ++y) {
        for (int x = 0; x < kS; ++x) {
            const float nap = fbmPeriodic(x / 16.0f, y / 16.0f, 16, 191, 3) - 0.5f;
            setPixel(img, x, y, shadeColor(rgb(214, 215, 212), static_cast<int>(std::lround(nap * 10.0f)) + signedNoise(x, y, 2, 193)));
        }
    }
    return img;
}

using FeltFn = RgbaImage (*)();

constexpr std::array<FeltFn, static_cast<std::size_t>(FeltStyle::Count)> kFeltBuilders{{
    feltRegulationGreen98,
    feltCubicleGrayFabric,
    feltDmvBeigeLinoleum,
    feltConferenceLaminate,
    feltMunicipalConcrete,
    feltWin98TealDesktop,
    feltOfficeCarpetBlueGray,
    feltCafeteriaTrayBeige,
    feltFoldingTableSteel,
    feltAuditGreenBlotter,
    feltEmptyCorkBoard,
    feltManilaDeskMat,
    feltDraftingVellum,
    feltDrywallPrimer,
}};

} // namespace
} // namespace bc98::detail

namespace bc98 {

RgbaImage bakeFeltTile(FeltStyle style) {
    const auto idx = static_cast<std::size_t>(style);
    const auto fn = detail::kFeltBuilders[idx < detail::kFeltBuilders.size() ? idx : 0u];
    return fn();
}

} // namespace bc98
