// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>

namespace bc98 {

enum class GameCategory : std::uint8_t {
    Patience = 0,
    Spatial = 1,
    Casino = 2,
    TrickTaking = 3,
    MeldAndParlor = 4,
    WorldClassics = 5,
};

enum class GameId : std::uint8_t {
    // Patience (0..13)
    KlondikeDraw1 = 0,
    KlondikeDraw3 = 1,
    FreeCell = 2,
    Spider1Suit = 3,
    Spider2Suit = 4,
    Spider4Suit = 5,
    Yukon = 6,
    TriPeaks = 7,
    Pyramid = 8,
    Golf = 9,
    FortyThieves = 10,
    Canfield = 11,
    AcesUp = 12,
    ClockPatience = 13,
    // Spatial (14..15)
    Concentration = 14,
    FiftyTwoPickup = 15,
    // Casino & Threshold (16..19)
    Blackjack = 16,
    VideoPoker = 17,
    Baccarat = 18,
    CasinoWar = 19,
    // Trick-Taking (20..23)
    Hearts = 20,
    Spades = 21,
    Euchre = 22,
    OhHell = 23,
    // Meld, Shedding, Fishing & Pegging (24..27)
    GinRummy = 24,
    CrazyEights = 25,
    GoFish = 26,
    Cribbage = 27,
    // World & International Classics (28..39)
    Durak = 28,
    Preferans = 29,
    DouDizhu = 30,
    BigTwo = 31,
    ZhengShangyou = 32,
    ShengJi = 33,
    Skat = 34,
    Belote = 35,
    Scopa = 36,
    Briscola = 37,
    Schnapsen = 38,
    Pinochle = 39,
    Count = 40,
};

enum class BackStyle : std::uint8_t {
    // 6 plain real-life classic backs
    PlainWhite = 0,
    SolidNavy = 1,
    SolidBurgundy = 2,
    SolidForest = 3,
    SolidSlate = 4,
    WarmCream = 5,
    // 10 lightly varied generic cheap playing-card backs
    CheapBluePlaid = 6,
    CheapRedPlaid = 7,
    CheapBlueDiamond = 8,
    CheapRedDiamond = 9,
    CheapGreenLattice = 10,
    CheapNavyFiligree = 11,
    CheapBurgundyFiligree = 12,
    CheapGrayChecker = 13,
    CheapTealGeometric = 14,
    CheapBrownHerringbone = 15,
    EngravedBlue = 16,
    EngravedRed = 17,
    SunburstTiles = 18,
    RainbowFans = 19,
    CobaltGears = 20,
    PersianStar = 21,
    GraphiteCubes = 22,
    OrbitalBlue = 23,
    ScarletDiamonds = 24,
    OliveBranch = 25,
    Sundial = 26,
    Count = 27,
};

enum class FaceStyle : std::uint8_t {
    StandardClassic = 0,
    PlainTextDeck = 1,
    WarmIvory = 2,
    MonochromePrint = 3,
    DraftHalftone = 4,
    ClassicCream = 5,
    HighContrast = 6,
    DarkSlateDeck = 7,
    FourColorDeck = 8,
    LargePrintDeck = 9,
    Count = 10,
};

enum class FeltStyle : std::uint8_t {
    // 8 real non-tiled tabletop surfaces (assets/tables/table_01..08_*.png)
    ClassicGreenBaize = 0,
    DeepForestFelt = 1,
    NavyClubFelt = 2,
    BurgundyParlorFelt = 3,
    CharcoalWoolFelt = 4,
    DarkWalnutWood = 5,
    NaturalOakWood = 6,
    WarmTaupeLinen = 7,
    // 6 smooth non-tiled matte & classic desktop surfaces
    DesktopTeal98 = 8,
    DesktopBlueSlate = 9,
    NeutralGrayMatte = 10,
    MutedTealBaize = 11,
    MutedSageCloth = 12,
    MidnightBlueFelt = 13,
    PacificBlue = 14,
    PlatinumWeave = 15,
    Evergreen = 16,
    Aubergine = 17,
    Claret = 18,
    Count = 19,
};

enum class CursorStyle : std::uint8_t {
    SystemDefault = 0,
    ClassicWhite98 = 1,
    ClassicBlack98 = 2,
    LargeHighVis = 3,
    InvertedClassic = 4,
    ClassicHand = 5,
    BallpointPen = 6,
    PencilNo2 = 7,
    DraftingCross = 8,
    CompactArrow = 9,
    Count = 10,
};

struct GameInfo {
    GameId id;
    GameCategory category;
    std::string_view code;
    std::string_view name;
    std::string_view subtitle;
    std::string_view summary;
    std::uint8_t decks;
    std::uint8_t seats;
};

struct StyleInfo {
    std::uint8_t index;
    std::string_view code;
    std::string_view name;
    std::string_view subtitle;
};

std::span<const GameInfo> allGames() noexcept;
const GameInfo& gameInfo(GameId id) noexcept;

std::span<const StyleInfo> allBackStyles() noexcept;
const StyleInfo& backStyleInfo(BackStyle style) noexcept;

std::span<const StyleInfo> allFaceStyles() noexcept;
const StyleInfo& faceStyleInfo(FaceStyle style) noexcept;

std::span<const StyleInfo> allFeltStyles() noexcept;
const StyleInfo& feltStyleInfo(FeltStyle style) noexcept;

std::span<const StyleInfo> allCursorStyles() noexcept;
const StyleInfo& cursorStyleInfo(CursorStyle style) noexcept;

std::string_view categoryName(GameCategory cat) noexcept;

} // namespace bc98
