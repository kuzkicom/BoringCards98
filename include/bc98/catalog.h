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
    // Spatial / Office Recovery (14..15)
    Concentration = 14,
    FiftyTwoPickup = 15,
    // Casino & Magnitude (16..19)
    Blackjack = 16,
    VideoPoker = 17,
    Baccarat = 18,
    CasinoWar = 19,
    // Trick-Taking vs Office Colleagues (20..23)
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
    // 6 mundane boring-object backs
    ManilaFolder = 0,
    DrywallEggshell = 1,
    BeigePcCase98 = 2,
    YellowLegalPad = 3,
    DmvTicketStub = 4,
    PlainBack = 5,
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
    Count = 16,
};

enum class FaceStyle : std::uint8_t {
    Standard98 = 0,
    PlainTextMemo = 1,
    AccountingLedger = 2,
    PhotocopyMono = 3,
    DotMatrixPrint = 4,
    IsoBlueprint = 5,
    ArchivalIndexCard = 6,
    DmvMicrofiche = 7,
    FourColorBinder = 8,
    LargePrintCompliance = 9,
    Count = 10,
};

enum class FeltStyle : std::uint8_t {
    RegulationGreen98 = 0,
    CubicleGrayFabric = 1,
    DmvBeigeLinoleum = 2,
    ConferenceLaminate = 3,
    MunicipalConcrete = 4,
    Win98TealDesktop = 5,
    OfficeCarpetBlueGray = 6,
    CafeteriaTrayBeige = 7,
    FoldingTableSteel = 8,
    AuditGreenBlotter = 9,
    EmptyCorkBoard = 10,
    ManilaDeskMat = 11,
    DraftingVellum = 12,
    DrywallPrimer = 13,
    Count = 14,
};

struct GameInfo {
    GameId id;
    GameCategory category;
    std::string_view code;
    std::string_view name;
    std::string_view bureaucraticTitle;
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

std::string_view categoryName(GameCategory cat) noexcept;

} // namespace bc98
