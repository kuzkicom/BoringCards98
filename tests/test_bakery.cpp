// SPDX-License-Identifier: GPL-3.0-only
#include "bc98/bakery.h"

#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <queue>
#include <unordered_set>
#include <utility>
#include <vector>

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
    for (std::size_t i = 0; i + 3u < img.pixels.size(); i += 4u) {
        const std::uint32_t px =
            static_cast<std::uint32_t>(img.pixels[i]) |
            (static_cast<std::uint32_t>(img.pixels[i + 1u]) << 8u) |
            (static_cast<std::uint32_t>(img.pixels[i + 2u]) << 16u) |
            (static_cast<std::uint32_t>(img.pixels[i + 3u]) << 24u);
        unique.insert(px);
        if (unique.size() >= 2u) return true;
    }
    return false;
}

bool cardInteriorOpaque(const bc98::RgbaImage& img) noexcept {
    for (unsigned y = 16u; y < img.height - 16u; ++y) {
        for (unsigned x = 16u; x < img.width - 16u; ++x) {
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
    check(img.pixels.size() == 200u * 280u * 4u, label);
    check(hasMultipleColors(img), label);
    check(cardInteriorOpaque(img), label);
    check(cardCornersTransparent(img), label);
}

int pixelLuma(const bc98::RgbaImage& img, unsigned x, unsigned y) noexcept {
    const std::size_t i = (static_cast<std::size_t>(y) * img.width + x) * 4u;
    return (static_cast<int>(img.pixels[i]) * 299 +
            static_cast<int>(img.pixels[i + 1u]) * 587 +
            static_cast<int>(img.pixels[i + 2u]) * 114) / 1000;
}

bool pixelsEqual(const bc98::RgbaImage& img, unsigned x0, unsigned y0, unsigned x1, unsigned y1) noexcept {
    const std::size_t a = (static_cast<std::size_t>(y0) * img.width + x0) * 4u;
    const std::size_t b = (static_cast<std::size_t>(y1) * img.width + x1) * 4u;
    return img.pixels[a + 0u] == img.pixels[b + 0u] &&
           img.pixels[a + 1u] == img.pixels[b + 1u] &&
           img.pixels[a + 2u] == img.pixels[b + 2u] &&
           img.pixels[a + 3u] == img.pixels[b + 3u];
}

void testBacks() {
    const std::array<bc98::BackStyle, 27> allBacks{{
        bc98::BackStyle::PlainWhite,
        bc98::BackStyle::SolidNavy,
        bc98::BackStyle::SolidBurgundy,
        bc98::BackStyle::SolidForest,
        bc98::BackStyle::SolidSlate,
        bc98::BackStyle::WarmCream,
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
        bc98::BackStyle::EngravedBlue,
        bc98::BackStyle::EngravedRed,
        bc98::BackStyle::SunburstTiles,
        bc98::BackStyle::RainbowFans,
        bc98::BackStyle::CobaltGears,
        bc98::BackStyle::PersianStar,
        bc98::BackStyle::GraphiteCubes,
        bc98::BackStyle::OrbitalBlue,
        bc98::BackStyle::ScarletDiamonds,
        bc98::BackStyle::OliveBranch,
        bc98::BackStyle::Sundial,
    }};
    check(allBacks.size() == static_cast<std::size_t>(bc98::BackStyle::Count), "BackStyle count == 27");
    std::unordered_set<std::uint64_t> hashes;
    for (std::size_t i = 0; i < allBacks.size(); ++i) {
        check(static_cast<std::size_t>(allBacks[i]) == i, "BackStyle enum index order");
        const auto img = bc98::bakeCardBack(allBacks[i]);
        verifyCardGeometry(img, "card back 200x280 geometry/alpha");
        check(hashes.insert(fnv1a(img)).second, "back hashes pairwise distinct");
    }
}

void testSingleFaceStyle(bc98::FaceStyle style) {
    std::unordered_set<std::uint64_t> perStyle;
    for (std::uint8_t su = 0; su < 4u; ++su) {
        for (std::uint8_t rv = 1u; rv <= 13u; ++rv) {
            const auto card = bc98::Card::make(static_cast<bc98::Suit>(su), static_cast<bc98::Rank>(rv), true);
            const auto img = bc98::bakeCardFace(card, style);
            verifyCardGeometry(img, "card face 200x280 geometry/alpha");
            check(perStyle.insert(fnv1a(img)).second, "face distinct across all 52 cards");
        }
    }
}

void testFaces() {
    const std::array<bc98::FaceStyle, 10> allFaces{{
        bc98::FaceStyle::StandardClassic,
        bc98::FaceStyle::PlainTextDeck,
        bc98::FaceStyle::WarmIvory,
        bc98::FaceStyle::MonochromePrint,
        bc98::FaceStyle::DraftHalftone,
        bc98::FaceStyle::ClassicCream,
        bc98::FaceStyle::HighContrast,
        bc98::FaceStyle::DarkSlateDeck,
        bc98::FaceStyle::FourColorDeck,
        bc98::FaceStyle::LargePrintDeck,
    }};
    check(allFaces.size() == static_cast<std::size_t>(bc98::FaceStyle::Count), "FaceStyle count == 10");
    std::unordered_set<std::uint64_t> crossPip;
    std::unordered_set<std::uint64_t> crossCourt;
    const auto pipCard = bc98::Card::make(bc98::Suit::Spades, bc98::Rank::Seven, true);
    const auto courtCard = bc98::Card::make(bc98::Suit::Hearts, bc98::Rank::King, true);

    for (std::size_t s = 0; s < allFaces.size(); ++s) {
        check(static_cast<std::size_t>(allFaces[s]) == s, "FaceStyle enum index order");
        testSingleFaceStyle(allFaces[s]);
        check(crossPip.insert(fnv1a(bc98::bakeCardFace(pipCard, allFaces[s]))).second,
              "pip card distinct across all 10 styles");
        check(crossCourt.insert(fnv1a(bc98::bakeCardFace(courtCard, allFaces[s]))).second,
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
        check(img.width == bc98::CardMetrics::kCardWidth, "slot width == 200");
        check(img.height == bc98::CardMetrics::kCardHeight, "slot height == 280");
        check(img.pixels.size() == 200u * 280u * 4u, "slot byte size");
        check(hasMultipleColors(img), "slot non-blank");
        check(hashes.insert(fnv1a(img)).second, "slot variants pairwise distinct");
    }
}

void checkMatteNonGridSmoothness(const bc98::RgbaImage& img) {
    int maxStep = 0;
    for (unsigned y = 1u; y < img.height; ++y) {
        for (unsigned x = 1u; x < img.width; ++x) {
            const int cur = pixelLuma(img, x, y);
            maxStep = std::max(maxStep, std::abs(cur - pixelLuma(img, x - 1u, y)));
            maxStep = std::max(maxStep, std::abs(cur - pixelLuma(img, x, y - 1u)));
        }
    }
    check(maxStep <= 4, "matte tabletop has zero grid lines or sharp seams");
}

void testFelts() {
    const std::array<bc98::FeltStyle, 19> allFelts{{
        bc98::FeltStyle::ClassicGreenBaize,
        bc98::FeltStyle::DeepForestFelt,
        bc98::FeltStyle::NavyClubFelt,
        bc98::FeltStyle::BurgundyParlorFelt,
        bc98::FeltStyle::CharcoalWoolFelt,
        bc98::FeltStyle::DarkWalnutWood,
        bc98::FeltStyle::NaturalOakWood,
        bc98::FeltStyle::WarmTaupeLinen,
        bc98::FeltStyle::DesktopTeal98,
        bc98::FeltStyle::DesktopBlueSlate,
        bc98::FeltStyle::NeutralGrayMatte,
        bc98::FeltStyle::MutedTealBaize,
        bc98::FeltStyle::MutedSageCloth,
        bc98::FeltStyle::MidnightBlueFelt,
        bc98::FeltStyle::PacificBlue,
        bc98::FeltStyle::PlatinumWeave,
        bc98::FeltStyle::Evergreen,
        bc98::FeltStyle::Aubergine,
        bc98::FeltStyle::Claret,
    }};
    check(allFelts.size() == static_cast<std::size_t>(bc98::FeltStyle::Count), "FeltStyle count == 19");
    std::unordered_set<std::uint64_t> hashes;
    for (std::size_t i = 0; i < allFelts.size(); ++i) {
        check(static_cast<std::size_t>(allFelts[i]) == i, "FeltStyle enum index order");
        const auto img = bc98::bakeFeltTile(allFelts[i]);
        check(img.width == bc98::CardMetrics::kTableWidth, "tabletop width == 960");
        check(img.height == bc98::CardMetrics::kTableHeight, "tabletop height == 540");
        check(img.pixels.size() == 960u * 540u * 4u, "tabletop byte size");
        check(hasMultipleColors(img), "tabletop non-blank");
        for (std::size_t p = 3u; p < img.pixels.size(); p += 4u) {
            check(img.pixels[p] == 255u, "tabletop fully opaque");
        }
        check(hashes.insert(fnv1a(img)).second, "tabletop hashes pairwise distinct");
        if (i >= 8u && i < 14u) checkMatteNonGridSmoothness(img);
        if (i >= 14u) {
            // Desktop patterns repeat with no change of phase at tile edges.
            for (unsigned y = 0; y < img.height; ++y)
                check(std::abs(pixelLuma(img, 0, y) - pixelLuma(img, img.width-1, y)) < 24,
                      "desktop pattern horizontal seam");
            for (unsigned x = 0; x < img.width; ++x)
                check(std::abs(pixelLuma(img, x, 0) - pixelLuma(img, x, img.height-1)) < 24,
                      "desktop pattern vertical seam");
        }
    }
}

void testCursors() {
    const std::array<bc98::CursorStyle, 10> allCursors{{
        bc98::CursorStyle::SystemDefault,
        bc98::CursorStyle::ClassicWhite98,
        bc98::CursorStyle::ClassicBlack98,
        bc98::CursorStyle::LargeHighVis,
        bc98::CursorStyle::InvertedClassic,
        bc98::CursorStyle::ClassicHand,
        bc98::CursorStyle::BallpointPen,
        bc98::CursorStyle::PencilNo2,
        bc98::CursorStyle::DraftingCross,
        bc98::CursorStyle::CompactArrow,
    }};
    check(allCursors.size() == static_cast<std::size_t>(bc98::CursorStyle::Count), "CursorStyle count == 10");

    int hx = -1;
    int hy = -1;
    const auto defImg = bc98::bakeCursorSprite(bc98::CursorStyle::SystemDefault, hx, hy);
    check(defImg.width == bc98::CardMetrics::kCursorSize && defImg.height == bc98::CardMetrics::kCursorSize,
          "SystemDefault cursor is 64x64");
    check(hx == 0 && hy == 0, "SystemDefault hotspot == (0,0)");
    for (std::size_t p = 3u; p < defImg.pixels.size(); p += 4u) {
        check(defImg.pixels[p] == 0u, "SystemDefault cursor is transparent");
    }

    std::unordered_set<std::uint64_t> hashes;
    for (std::size_t i = 1u; i < allCursors.size(); ++i) {
        check(static_cast<std::size_t>(allCursors[i]) == i, "CursorStyle enum index order");
        int hotX = -1;
        int hotY = -1;
        const auto img = bc98::bakeCursorSprite(allCursors[i], hotX, hotY);
        check(img.width == 64u && img.height == 64u, "custom cursor is 64x64");
        check(img.pixels.size() == 64u * 64u * 4u, "custom cursor byte size");
        check(hotX >= 0 && hotX < 64 && hotY >= 0 && hotY < 64, "cursor hotspot in bounds");
        const std::size_t hotIdx = (static_cast<std::size_t>(hotY) * 64u + static_cast<std::size_t>(hotX)) * 4u + 3u;
        check(img.pixels[hotIdx] >= 200u, "cursor hotspot pixel has opaque ink (alpha >= 200)");
        check(hasMultipleColors(img), "cursor sprite non-blank");
        check(hashes.insert(fnv1a(img)).second, "custom cursors 1..9 pairwise distinct");
    }
}

struct BfsRegion {
    int size{0};
    bool touchesBorder{false};
};

struct GridView {
    const std::vector<std::uint8_t>& cells;
    int w;
    int h;
    std::uint8_t target;
};

void enqueueNeighbors4(const GridView& gv, std::vector<std::uint8_t>& visited,
                       std::queue<std::pair<int, int>>& q, int cx, int cy) {
    static constexpr std::array<int, 4> kDx{{1, -1, 0, 0}};
    static constexpr std::array<int, 4> kDy{{0, 0, 1, -1}};
    for (std::size_t d = 0; d < 4u; ++d) {
        const int nx = cx + kDx[d];
        const int ny = cy + kDy[d];
        if (nx < 0 || ny < 0 || nx >= gv.w || ny >= gv.h) continue;
        const std::size_t ni = static_cast<std::size_t>(ny * gv.w + nx);
        if (visited[ni] || gv.cells[ni] != gv.target) continue;
        visited[ni] = 1u;
        q.push({nx, ny});
    }
}

BfsRegion floodFill4(const GridView& gv, std::vector<std::uint8_t>& visited, int startX, int startY) {
    BfsRegion res;
    std::queue<std::pair<int, int>> q;
    q.push({startX, startY});
    visited[static_cast<std::size_t>(startY * gv.w + startX)] = 1u;
    while (!q.empty()) {
        const auto [cx, cy] = q.front();
        q.pop();
        ++res.size;
        if (cx == 0 || cy == 0 || cx == gv.w - 1 || cy == gv.h - 1) res.touchesBorder = true;
        enqueueNeighbors4(gv, visited, q, cx, cy);
    }
    return res;
}

void verifyCornerReflectionSymmetry(const bc98::RgbaImage& img, unsigned x0, unsigned x1,
                                    unsigned y0, unsigned y1, const char* msg) {
    for (unsigned y = y0; y <= y1; ++y) {
        for (unsigned x = x0; x <= x1; ++x) {
            const unsigned rx = img.width - 1u - x;
            const unsigned ry = img.height - 1u - y;
            check(pixelsEqual(img, x, y, rx, ry), msg);
        }
    }
}

void testEightTopologyAndCornerSymmetry() {
    const auto eightSpades = bc98::Card::make(bc98::Suit::Spades, bc98::Rank::Eight, true);
    const auto img = bc98::bakeCardFace(eightSpades, bc98::FaceStyle::StandardClassic);

    // Top-left '8' ROI: strictly inside left margin, strictly above mini suit pip.
    constexpr int kX0 = 4;
    constexpr int kY0 = 8;
    constexpr int kW = 35; // x = 4..38
    constexpr int kH = 34; // y = 8..41
    std::vector<std::uint8_t> ink(static_cast<std::size_t>(kW * kH), 0u);
    int inkCount = 0;
    for (int ry = 0; ry < kH; ++ry) {
        for (int rx = 0; rx < kW; ++rx) {
            if (pixelLuma(img, static_cast<unsigned>(kX0 + rx), static_cast<unsigned>(kY0 + ry)) < 160) {
                ink[static_cast<std::size_t>(ry * kW + rx)] = 1u;
                ++inkCount;
            }
        }
    }
    check(inkCount >= 80, "top-left '8' has crisp solid ink coverage");

    std::vector<std::uint8_t> visited(ink.size(), 0u);
    int inkComponents = 0;
    int interiorHoles = 0;
    for (int ry = 0; ry < kH; ++ry) {
        for (int rx = 0; rx < kW; ++rx) {
            const std::size_t idx = static_cast<std::size_t>(ry * kW + rx);
            if (visited[idx]) continue;
            const std::uint8_t val = ink[idx];
            const BfsRegion reg = floodFill4(GridView{ink, kW, kH, val}, visited, rx, ry);
            if (val == 1u) {
                check(!reg.touchesBorder, "top-left '8' does not clip ROI boundary");
                ++inkComponents;
            } else if (!reg.touchesBorder) {
                check(reg.size >= 4, "interior '8' counter hole has real area");
                ++interiorHoles;
            }
        }
    }
    check(inkComponents == 1, "top-left '8' forms ONE single connected ink component");
    check(interiorHoles == 2, "top-left '8' encloses EXACTLY TWO interior light holes");

    // Exact 180-degree reflection symmetry for full top-left corner (rank + mini spade pip).
    verifyCornerReflectionSymmetry(img, 4u, 38u, 8u, 69u,
                                   "8 of Spades top-left and bottom-right corners match 180-deg pixel-for-pixel");

    // Also verify condensed "10" stays cleanly inside left margin and mirrors 180-deg exactly.
    const auto tenHearts = bc98::Card::make(bc98::Suit::Hearts, bc98::Rank::Ten, true);
    const auto tenImg = bc98::bakeCardFace(tenHearts, bc98::FaceStyle::StandardClassic);
    for (unsigned y = 8u; y <= 41u; ++y) {
        check(pixelLuma(tenImg, 4u, y) > 220, "10 left margin clear");
        check(pixelLuma(tenImg, 38u, y) > 220, "10 right margin clear of center frame");
    }
    verifyCornerReflectionSymmetry(tenImg, 4u, 38u, 8u, 69u,
                                   "10 of Hearts top-left and bottom-right corners match 180-deg pixel-for-pixel");
}

void testDevicePrints() {
    using namespace bc98;
    const auto king = Card::make(Suit::Hearts, Rank::King, true);
    for (const unsigned width : {56u, 109u, 161u, 320u}) {
        const unsigned h = std::lround(width * 1.4);
        const unsigned bandH = std::lround(width * .45);
        const auto face = printCardFace(king, FaceStyle::StandardClassic, width, h);
        const auto back = printCardBack(BackStyle::EngravedBlue, width, h);
        const auto band = printCardBand(king, FaceStyle::StandardClassic, width, bandH);
        for (const auto* plate : {&face,&back,&band}) {
            check(plate->width == width && plate->height == (plate == &band ? bandH : h),
                  "device plate exactly matches its destination");
            check(plate->pixels.size() == plate->width * plate->height * 4u, "plate is packed RGBA8");
            for (std::size_t i = 3; i < plate->pixels.size(); i += 4)
                check(plate->pixels[i] == 255, "card stock is opaque before clipping");
        }
        unsigned rank = 0, heart = 0;
        for (unsigned y = 0; y < bandH; ++y) {
            for (unsigned x = 0; x < width; ++x) {
                const auto* ink = &band.pixels[4u * (y*width+x)];
                if (ink[0] <= ink[1]+70) continue;
                if (x < width * .23f) ++rank;
                else if (x < width * .5f) ++heart;
                else check(false, "covered cards do not expose fragments of the court plate");
            }
        }
        check(rank > 10 && heart > 10, "red rank and heart stay readable on a covered card");
    }
    check(printCardBack(BackStyle::EngravedRed, 0, 10).pixels.empty(), "ignore zero width");
    check(printCardFace(king, FaceStyle::LargePrintDeck, 320, 3000).pixels.empty(), "reject invalid plate height");
}

void testDarkPrints() {
    using namespace bc98;
    std::unordered_set<std::uint64_t> backs;
    for (const auto& back : allBackStyles()) {
        auto style=static_cast<BackStyle>(back.index);
        auto print=printCardBack(style,80,112,true);
        check(backs.insert(fnv1a(print)).second,"night backs must retain their distinct designs");
        check(fnv1a(print)!=fnv1a(printCardBack(style,80,112)), "night backs must use separate ink");
    }
    for (const auto& face : allFaceStyles()) {
        const auto style=static_cast<FaceStyle>(face.index);
        std::unordered_set<std::uint64_t> prints;
        for (auto suit : {Suit::Spades,Suit::Hearts,Suit::Clubs,Suit::Diamonds}) {
            const auto ten=Card::make(suit,Rank::Ten,true);
            auto card=printCardFace(ten,style,100,140,true);
            check(prints.insert(fnv1a(card)).second,"suits distinct on dark stock");
            auto strip=printCardBand(ten,style,100,45,true);
            for (auto* img : {&card,&strip}) {
                int brightest=0;
                for (unsigned y=2;y<24;++y) for (unsigned x=2;x<24;++x) {
                    const auto* p=&img->pixels[4*(y*img->width+x)];
                    brightest=std::max(brightest,int(p[0]+p[1]+p[2]));
                }
                const auto* stock=&img->pixels[4*(img->width*4+50)];
                check(stock[0]+stock[1]+stock[2]<240,"dark stock on both full and stacked cards");
                check(brightest>420,"visible rank on both full and stacked cards");
            }
        }
    }
}

void testAssetsDirFontAndFallback() {
    const std::filesystem::path origDir = bc98::bakeryAssetsDir();
    check(!origDir.empty(), "default bakeryAssetsDir is non-empty");

    const std::filesystem::path origFont = bc98::bakeryFontPath();
    const std::filesystem::path probeFont("nonexistent_probe_font.ttf");
    bc98::setBakeryFontPath(probeFont);
    check(bc98::bakeryFontPath() == probeFont, "setBakeryFontPath round-trips");
    bc98::setBakeryFontPath(origFont);
    check(bc98::bakeryFontPath() == origFont, "restored bakeryFontPath");

    const std::filesystem::path missingDir("nonexistent_bc98_bakery_assets_dir");
    bc98::setBakeryAssetsDir(missingDir);
    check(bc98::bakeryAssetsDir() == missingDir, "setBakeryAssetsDir updates path");
    check(bc98::loadedBakeryRasterCount() == 0u, "cache cleared on setBakeryAssetsDir");

    const auto fbBack = bc98::bakeCardBack(bc98::BackStyle::CheapBluePlaid);
    const auto fbAceSpades = bc98::bakeCardFace(
        bc98::Card::make(bc98::Suit::Spades, bc98::Rank::Ace, true), bc98::FaceStyle::StandardClassic);
    const auto fbKingHearts = bc98::bakeCardFace(
        bc98::Card::make(bc98::Suit::Hearts, bc98::Rank::King, true), bc98::FaceStyle::StandardClassic);
    const auto fbBigJoker = bc98::bakeCardFace(
        bc98::Card::make(bc98::Suit::Hearts, bc98::Rank::BigJoker, true), bc98::FaceStyle::DarkSlateDeck);
    const auto fbTable = bc98::bakeFeltTile(bc98::FeltStyle::ClassicGreenBaize);
    verifyCardGeometry(fbBack, "fallback cheap back");
    verifyCardGeometry(fbAceSpades, "fallback Ace of Spades");
    verifyCardGeometry(fbKingHearts, "fallback King of Hearts");
    verifyCardGeometry(fbBigJoker, "fallback Big Joker");
    check(fbTable.width == 960u && fbTable.height == 540u, "fallback tabletop is 960x540");
    check(bc98::loadedBakeryRasterCount() == 0u, "missing dir loads 0 rasters");

    bc98::setBakeryAssetsDir(origDir);
    check(bc98::bakeryAssetsDir() == origDir, "restored bakeryAssetsDir");
}

} // namespace

int main() {
    testAssetsDirFontAndFallback();
    testBacks();
    testFaces();
    testJokers();
    testEmptySlots();
    testFelts();
    testCursors();
    testEightTopologyAndCornerSymmetry();
    testDevicePrints();
    testDarkPrints();
    const std::size_t loadedCount = bc98::loadedBakeryRasterCount();
#ifdef BC98_HAS_NUSKI_PNG
    check(loadedCount == 37u, "loaded all 37 raster PNG assets (4 suits + 15 courts + 10 backs + 8 tables)");
#endif
    if (loadedCount > 0u) {
        check(loadedCount == 37u, "when PNG rasters are enabled, all 37 PNG assets load");
    }
    std::printf("test_bakery PASS: 27 backs, 10 faces x 52 + 20 jokers, 5 slots, 19 tables (960x540), "
                "10 cursors (64x64), connected '8' + 180-deg symmetry, loadedRasters=%zu.\n",
                loadedCount);
    return 0;
}
