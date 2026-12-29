// SPDX-License-Identifier: GPL-3.0-only
#include "bc98/bakery.h"

#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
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
    for (const auto& [cx, cy] : corners) {
        const std::size_t idx = (static_cast<std::size_t>(cy) * img.width + cx) * 4u + 3u;
        if (img.pixels[idx] != 0u) return false;
    }
    return true;
}

void verifyCardGeometry(const bc98::RgbaImage& img, const char* label) {
    check(img.width == bc98::CardMetrics::kCardWidth, label);
    check(img.height == bc98::CardMetrics::kCardHeight, label);
    check(img.pixels.size() == 160u * 224u * 4u, label);
    check(hasMultipleColors(img), label);
    check(cardInteriorOpaque(img), label);
    check(cardCornersTransparent(img), label);
}

double avgEdgeDiff(const bc98::RgbaImage& img, bool horizontalWrap) noexcept {
    const unsigned n = horizontalWrap ? img.height : img.width;
    double sum = 0.0;
    for (unsigned i = 0; i < n; ++i) {
        const unsigned xA = horizontalWrap ? 0u : i;
        const unsigned yA = horizontalWrap ? i : 0u;
        const unsigned xB = horizontalWrap ? (img.width - 1u) : i;
        const unsigned yB = horizontalWrap ? i : (img.height - 1u);
        const std::size_t a = (static_cast<std::size_t>(yA) * img.width + xA) * 4u;
        const std::size_t b = (static_cast<std::size_t>(yB) * img.width + xB) * 4u;
        for (std::size_t c = 0; c < 3u; ++c) {
            sum += std::abs(static_cast<int>(img.pixels[a + c]) - static_cast<int>(img.pixels[b + c]));
        }
    }
    return sum / (static_cast<double>(n) * 3.0);
}

void testBacks() {
    const std::array<bc98::BackStyle, 16> allBacks{{
        bc98::BackStyle::ManilaFolder,
        bc98::BackStyle::DrywallEggshell,
        bc98::BackStyle::BeigePcCase98,
        bc98::BackStyle::YellowLegalPad,
        bc98::BackStyle::DmvTicketStub,
        bc98::BackStyle::PlainBack,
        bc98::BackStyle::CheapBluePlaid,
        bc98::BackStyle::CheapRedPlaid,
        bc98::BackStyle::CheapBlueDiamond,
        bc98::BackStyle::CheapRedDiamond,
        bc98::BackStyle::CheapGreenLattice,
        bc98::BackStyle::CheapNavyFiligree,
        bc98::BackStyle::CheapBurgundyFiligree,
        bc98::BackStyle::CheapGrayChecker,
        bc98::BackStyle::CheapTealGeometric,
        bc98::BackStyle::CheapBrownHerringbone,
    }};
    check(allBacks.size() == static_cast<std::size_t>(bc98::BackStyle::Count), "BackStyle count == 16");
    std::unordered_set<std::uint64_t> hashes;
    for (std::size_t i = 0; i < allBacks.size(); ++i) {
        check(static_cast<std::size_t>(allBacks[i]) == i, "BackStyle enum index order");
        const auto img = bc98::bakeCardBack(allBacks[i]);
        verifyCardGeometry(img, "card back geometry/alpha");
        check(hashes.insert(fnv1a(img)).second, "back hashes pairwise distinct");
    }
}

void testSingleFaceStyle(bc98::FaceStyle style) {
    std::unordered_set<std::uint64_t> perStyle;
    for (std::uint8_t su = 0; su < 4u; ++su) {
        for (std::uint8_t rv = 1u; rv <= 13u; ++rv) {
            const auto card = bc98::Card::make(static_cast<bc98::Suit>(su), static_cast<bc98::Rank>(rv), true);
            const auto img = bc98::bakeCardFace(card, style);
            verifyCardGeometry(img, "card face geometry/alpha");
            check(perStyle.insert(fnv1a(img)).second, "face distinct across all 52 cards");
        }
    }
}

void testFaces() {
    const auto count = static_cast<std::size_t>(bc98::FaceStyle::Count);
    std::unordered_set<std::uint64_t> crossPip;
    std::unordered_set<std::uint64_t> crossCourt;
    const auto pipCard = bc98::Card::make(bc98::Suit::Spades, bc98::Rank::Seven, true);
    const auto courtCard = bc98::Card::make(bc98::Suit::Hearts, bc98::Rank::King, true);

    for (std::size_t s = 0; s < count; ++s) {
        const auto style = static_cast<bc98::FaceStyle>(s);
        testSingleFaceStyle(style);
        check(crossPip.insert(fnv1a(bc98::bakeCardFace(pipCard, style))).second,
              "pip card distinct across all 10 styles");
        check(crossCourt.insert(fnv1a(bc98::bakeCardFace(courtCard, style))).second,
              "court card distinct across all 10 styles");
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
        verifyCardGeometry(sj, "small joker geometry/alpha");
        verifyCardGeometry(bj, "big joker geometry/alpha");
        const auto hs = fnv1a(sj);
        const auto hb = fnv1a(bj);
        const auto ha = fnv1a(as);
        check(hs != hb, "small joker distinct from big joker");
        check(hs != ha && hb != ha, "jokers distinct from Ace of Spades");
        check(smallHashes.insert(hs).second, "small joker distinct across all 10 styles");
        check(bigHashes.insert(hb).second, "big joker distinct across all 10 styles");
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
        check(avgEdgeDiff(img, true) <= 14.0, "felt horizontal wrap continuity");
        check(avgEdgeDiff(img, false) <= 14.0, "felt vertical wrap continuity");
    }
}

void testAssetsDirAndFallback() {
    const std::filesystem::path origDir = bc98::bakeryAssetsDir();
    check(!origDir.empty(), "default bakeryAssetsDir is non-empty");

    const std::filesystem::path missingDir = std::filesystem::path("nonexistent_bc98_bakery_assets_dir");
    bc98::setBakeryAssetsDir(missingDir);
    check(bc98::bakeryAssetsDir() == missingDir, "setBakeryAssetsDir updates path");
    check(bc98::loadedBakeryRasterCount() == 0u, "cache cleared on setBakeryAssetsDir");

    const auto fbBack = bc98::bakeCardBack(bc98::BackStyle::CheapBluePlaid);
    const auto fbAceSpades = bc98::bakeCardFace(
        bc98::Card::make(bc98::Suit::Spades, bc98::Rank::Ace, true), bc98::FaceStyle::Standard98);
    const auto fbKingHearts = bc98::bakeCardFace(
        bc98::Card::make(bc98::Suit::Hearts, bc98::Rank::King, true), bc98::FaceStyle::Standard98);
    const auto fbBigJoker = bc98::bakeCardFace(
        bc98::Card::make(bc98::Suit::Hearts, bc98::Rank::BigJoker, true), bc98::FaceStyle::DmvMicrofiche);
    verifyCardGeometry(fbBack, "fallback cheap back");
    verifyCardGeometry(fbAceSpades, "fallback Ace of Spades");
    verifyCardGeometry(fbKingHearts, "fallback King of Hearts");
    verifyCardGeometry(fbBigJoker, "fallback Big Joker");
    check(bc98::loadedBakeryRasterCount() == 0u, "missing dir loads 0 rasters");

    bc98::setBakeryAssetsDir(origDir);
    check(bc98::bakeryAssetsDir() == origDir, "restored bakeryAssetsDir");
}

} // namespace

int main() {
    testAssetsDirAndFallback();
    testBacks();
    testFaces();
    testJokers();
    testEmptySlots();
    testFelts();
#ifdef BC98_HAS_NUSKI_PNG
    check(bc98::loadedBakeryRasterCount() == 29u, "loaded all 29 raster card PNG assets");
#endif
    std::puts("test_bakery PASS: 16 backs, 10 faces x 52 cards + 20 jokers, 5 empty slots, 14 seamless felts.");
    return 0;
}
