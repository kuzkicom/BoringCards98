// SPDX-License-Identifier: GPL-3.0-only
#include "bc98/bakery.h"

#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <unordered_set>

namespace {

std::uint64_t fnv1a(const bc98::RgbaImage& img) noexcept {
    std::uint64_t h = 14695981039346656037ull;
    for (std::uint8_t b : img.pixels) {
        h ^= b;
        h *= 1099511628211ull;
    }
    return h;
}

void check(bool cond, const char* msg) {
    if (!cond) {
        std::fprintf(stderr, "FAIL: %s\n", msg);
        std::exit(1);
    }
}

bool hasMultipleColors(const bc98::RgbaImage& img) noexcept {
    std::unordered_set<std::uint32_t> unique;
    for (std::size_t i = 0; i + 3 < img.pixels.size(); i += 4) {
        const std::uint32_t px =
            static_cast<std::uint32_t>(img.pixels[i]) |
            (static_cast<std::uint32_t>(img.pixels[i + 1]) << 8u) |
            (static_cast<std::uint32_t>(img.pixels[i + 2]) << 16u) |
            (static_cast<std::uint32_t>(img.pixels[i + 3]) << 24u);
        unique.insert(px);
        if (unique.size() >= 2u) return true;
    }
    return false;
}

bool cardInteriorOpaque(const bc98::RgbaImage& img) noexcept {
    for (unsigned y = 14; y < img.height - 14; ++y) {
        for (unsigned x = 14; x < img.width - 14; ++x) {
            const std::size_t idx = (static_cast<std::size_t>(y) * img.width + x) * 4u + 3u;
            if (img.pixels[idx] != 255u) return false;
        }
    }
    return true;
}

bool cardCornersTransparent(const bc98::RgbaImage& img) noexcept {
    const std::array<std::pair<unsigned, unsigned>, 4> corners{{
        {0u, 0u}, {img.width - 1u, 0u}, {0u, img.height - 1u}, {img.width - 1u, img.height - 1u}}};
    for (const auto& [x, y] : corners) {
        const std::size_t idx = (static_cast<std::size_t>(y) * img.width + x) * 4u + 3u;
        if (img.pixels[idx] != 0u) return false;
    }
    return true;
}

double avgEdgeDiff(const bc98::RgbaImage& img, bool horizontalWrap) noexcept {
    const unsigned n = horizontalWrap ? img.height : img.width;
    double sum = 0.0;
    for (unsigned i = 0; i < n; ++i) {
        const unsigned x0 = horizontalWrap ? 0u : i;
        const unsigned y0 = horizontalWrap ? i : 0u;
        const unsigned x1 = horizontalWrap ? (img.width - 1u) : i;
        const unsigned y1 = horizontalWrap ? i : (img.height - 1u);
        const std::size_t a = (static_cast<std::size_t>(y0) * img.width + x0) * 4u;
        const std::size_t b = (static_cast<std::size_t>(y1) * img.width + x1) * 4u;
        for (std::size_t c = 0; c < 3u; ++c) {
            sum += std::abs(static_cast<int>(img.pixels[a + c]) - static_cast<int>(img.pixels[b + c]));
        }
    }
    return sum / (static_cast<double>(n) * 3.0);
}

void testBacks() {
    std::unordered_set<std::uint64_t> hashes;
    const auto count = static_cast<std::size_t>(bc98::BackStyle::Count);
    for (std::size_t i = 0; i < count; ++i) {
        const auto img = bc98::bakeCardBack(static_cast<bc98::BackStyle>(i));
        check(img.width == bc98::CardMetrics::kCardWidth, "back width == 160");
        check(img.height == bc98::CardMetrics::kCardHeight, "back height == 224");
        check(img.pixels.size() == 160u * 224u * 4u, "back byte size");
        check(hasMultipleColors(img), "back non-blank");
        check(cardInteriorOpaque(img), "back interior opaque");
        check(cardCornersTransparent(img), "back corners transparent");
        check(hashes.insert(fnv1a(img)).second, "back hashes pairwise distinct");
    }
}

void testFaces() {
    const std::array<bc98::Rank, 6> ranks{
        bc98::Rank::Ace, bc98::Rank::Seven, bc98::Rank::Ten,
        bc98::Rank::Jack, bc98::Rank::Queen, bc98::Rank::King};
    const auto count = static_cast<std::size_t>(bc98::FaceStyle::Count);
    std::unordered_set<std::uint64_t> crossStyle;
    const auto sampleCard = bc98::Card::make(bc98::Suit::Spades, bc98::Rank::Seven, true);

    for (std::size_t s = 0; s < count; ++s) {
        const auto style = static_cast<bc98::FaceStyle>(s);
        std::unordered_set<std::uint64_t> perStyle;
        for (std::uint8_t su = 0; su < 4u; ++su) {
            for (bc98::Rank r : ranks) {
                const auto card = bc98::Card::make(static_cast<bc98::Suit>(su), r, true);
                const auto img = bc98::bakeCardFace(card, style);
                check(img.width == bc98::CardMetrics::kCardWidth, "face width == 160");
                check(img.height == bc98::CardMetrics::kCardHeight, "face height == 224");
                check(img.pixels.size() == 160u * 224u * 4u, "face byte size");
                check(hasMultipleColors(img), "face non-blank");
                check(cardInteriorOpaque(img), "face interior opaque");
                check(cardCornersTransparent(img), "face corners transparent");
                check(perStyle.insert(fnv1a(img)).second, "face distinct across rank/suit");
            }
        }
        check(crossStyle.insert(fnv1a(bc98::bakeCardFace(sampleCard, style))).second,
              "face distinct across all 10 styles");
    }
}

void testEmptySlots() {
    std::unordered_set<std::uint64_t> hashes;
    for (std::uint8_t v = 0; v < 5u; ++v) {
        const auto img = bc98::bakeEmptySlot(v);
        check(img.width == bc98::CardMetrics::kCardWidth, "slot width == 160");
        check(img.height == bc98::CardMetrics::kCardHeight, "slot height == 224");
        check(hasMultipleColors(img), "slot non-blank");
        check(hashes.insert(fnv1a(img)).second, "slot variants pairwise distinct");
    }
}

void testFelts() {
    std::unordered_set<std::uint64_t> hashes;
    const auto count = static_cast<std::size_t>(bc98::FeltStyle::Count);
    for (std::size_t i = 0; i < count; ++i) {
        const auto img = bc98::bakeFeltTile(static_cast<bc98::FeltStyle>(i));
        check(img.width == bc98::CardMetrics::kFeltTileSize, "felt width == 256");
        check(img.height == bc98::CardMetrics::kFeltTileSize, "felt height == 256");
        check(img.pixels.size() == 256u * 256u * 4u, "felt byte size");
        check(hasMultipleColors(img), "felt non-blank");
        for (std::size_t p = 3u; p < img.pixels.size(); p += 4u) {
            check(img.pixels[p] == 255u, "felt fully opaque");
        }
        check(hashes.insert(fnv1a(img)).second, "felt hashes pairwise distinct");
        const double hDiff = avgEdgeDiff(img, true);
        const double vDiff = avgEdgeDiff(img, false);
        check(hDiff <= 14.0, "felt horizontal wrap continuity");
        check(vDiff <= 14.0, "felt vertical wrap continuity");
    }
}

void testJokers() {
    const auto smallJ = bc98::Card::make(bc98::Suit::Spades, bc98::Rank::SmallJoker, true);
    const auto bigJ = bc98::Card::make(bc98::Suit::Hearts, bc98::Rank::BigJoker, true);
    const auto aceS = bc98::Card::make(bc98::Suit::Spades, bc98::Rank::Ace, true);
    const auto count = static_cast<std::size_t>(bc98::FaceStyle::Count);
    std::unordered_set<std::uint64_t> smallHashes;
    std::unordered_set<std::uint64_t> bigHashes;

    for (std::size_t s = 0; s < count; ++s) {
        const auto style = static_cast<bc98::FaceStyle>(s);
        const auto sj = bc98::bakeCardFace(smallJ, style);
        const auto bj = bc98::bakeCardFace(bigJ, style);
        const auto as = bc98::bakeCardFace(aceS, style);
        check(sj.width == bc98::CardMetrics::kCardWidth && sj.height == bc98::CardMetrics::kCardHeight, "small joker dims");
        check(bj.width == bc98::CardMetrics::kCardWidth && bj.height == bc98::CardMetrics::kCardHeight, "big joker dims");
        check(cardInteriorOpaque(sj) && cardCornersTransparent(sj), "small joker alpha silhouette");
        check(cardInteriorOpaque(bj) && cardCornersTransparent(bj), "big joker alpha silhouette");
        const auto hs = fnv1a(sj);
        const auto hb = fnv1a(bj);
        const auto ha = fnv1a(as);
        check(hs != hb, "small joker distinct from big joker");
        check(hs != ha && hb != ha, "jokers distinct from Ace of Spades");
        check(smallHashes.insert(hs).second, "small joker distinct across all 10 styles");
        check(bigHashes.insert(hb).second, "big joker distinct across all 10 styles");
    }
}

} // namespace

int main() {
    testBacks();
    testFaces();
    testJokers();
    testEmptySlots();
    testFelts();
    std::puts("test_bakery PASS: 16 backs, 10 faces x 24 cards + 20 jokers, 5 empty slots, 14 seamless felts.");
    return 0;
}
