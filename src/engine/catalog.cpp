// SPDX-License-Identifier: GPL-3.0-only
#include "bc98/catalog.h"

#include <array>

namespace bc98 {
namespace {

constexpr std::array<GameInfo, static_cast<std::size_t>(GameId::Count)> kGames{{
    {GameId::KlondikeDraw1, GameCategory::Patience, "G01", "Klondike (Draw 1)",
     "Classic single-card draw solitaire",
     "Build 4 foundations Ace-to-King by suit; alternate colors descending on 7 tableau columns.", 1, 1},
    {GameId::KlondikeDraw3, GameCategory::Patience, "G02", "Klondike (Draw 3)",
     "Classic three-card draw solitaire",
     "Klondike with 3-card stock draws for a tighter, more strategic deal.", 1, 1},
    {GameId::FreeCell, GameCategory::Patience, "G03", "FreeCell",
     "Four open cell patience",
     "All 52 cards face-up; use 4 open cells to build all 4 suits Ace-to-King.", 1, 1},
    {GameId::Spider1Suit, GameCategory::Patience, "G04", "Spider (1-Suit)",
     "Single-suit eight-run patience",
     "Assemble 8 complete King-to-Ace runs of Spades across 10 double-deck columns.", 2, 1},
    {GameId::Spider2Suit, GameCategory::Patience, "G05", "Spider (2-Suit)",
     "Two-suit eight-run patience",
     "Assemble 8 suited King-to-Ace runs using Spades and Hearts across 10 columns.", 2, 1},
    {GameId::Spider4Suit, GameCategory::Patience, "G06", "Spider (4-Suit)",
     "Four-suit eight-run patience",
     "Assemble 8 same-suit King-to-Ace runs using all 4 suits across 10 columns.", 2, 1},
    {GameId::Yukon, GameCategory::Patience, "G07", "Yukon",
     "Open-group solitaire with no stock",
     "Move any face-up card plus all cards atop it onto an alternating-color card one rank higher.", 1, 1},
    {GameId::TriPeaks, GameCategory::Patience, "G08", "TriPeaks",
     "Three-peak clearing solitaire",
     "Clear 3 overlapping card peaks by selecting exposed cards 1 rank above or below the waste card.", 1, 1},
    {GameId::Pyramid, GameCategory::Patience, "G09", "Pyramid",
     "Sum-to-13 pairing solitaire",
     "Remove exposed Kings alone or pairs of exposed cards summing to 13 until the pyramid clears.", 1, 1},
    {GameId::Golf, GameCategory::Patience, "G10", "Golf",
     "Adjacent-rank column clearing",
     "Clear 7 five-card columns onto the waste pile by moving cards 1 rank up or down.", 1, 1},
    {GameId::FortyThieves, GameCategory::Patience, "G11", "Forty Thieves",
     "Two-deck same-suit patience",
     "Build 8 foundations Ace-to-King by suit; move single top cards descending in suit.", 2, 1},
    {GameId::Canfield, GameCategory::Patience, "G12", "Canfield",
     "Thirteen-card reserve solitaire",
     "Build 4 foundations upward wrapping from the base rank while emptying the 13-card reserve.", 1, 1},
    {GameId::AcesUp, GameCategory::Patience, "G13", "Aces Up",
     "Four-column rank elimination",
     "Discard any top tableau card beaten by a higher top card of the same suit until 4 Aces remain.", 1, 1},
    {GameId::ClockPatience, GameCategory::Patience, "G14", "Clock Patience",
     "Twelve-hour clock face patience",
     "Deal each flipped card beneath its matching hour pile before all 4 Kings appear.", 1, 1},
    {GameId::Concentration, GameCategory::Spatial, "G15", "Memory (Concentration)",
     "Face-down pair matching game",
     "Flip two face-down cards per turn to find matching rank-and-color pairs across the grid.", 1, 1},
    {GameId::FiftyTwoPickup, GameCategory::Spatial, "G16", "52-Card Pickup",
     "Scattered deck recovery",
     "Pick up all 52 scattered cards from the table and return them to a neat stack.", 1, 1},
    {GameId::Blackjack, GameCategory::Casino, "G17", "Blackjack (21)",
     "Standard house-rules twenty-one",
     "Approach 21 without busting against the dealer, who stands on 17.", 1, 2},
    {GameId::VideoPoker, GameCategory::Casino, "G18", "Video Poker",
     "Jacks-or-Better five-card draw",
     "Hold selected cards from a 5-card hand and replace the rest against the paytable.", 1, 1},
    {GameId::Baccarat, GameCategory::Casino, "G19", "Baccarat",
     "Punto Banco modulo-9 table game",
     "Bet on Player, Banker, or Tie under standard third-card draw rules.", 1, 2},
    {GameId::CasinoWar, GameCategory::Casino, "G20", "War",
     "High-card comparison against dealer",
     "Compare single card ranks against the dealer; on ties, go to War or Surrender half.", 1, 2},
    {GameId::Hearts, GameCategory::TrickTaking, "G21", "Hearts",
     "Four-player penalty avoidance",
     "Pass 3 cards, follow suit, and avoid Hearts (1 pt) and Queen of Spades (13 pts) against 3 opponents.", 1, 4},
    {GameId::Spades, GameCategory::TrickTaking, "G22", "Spades",
     "Partnership bidding trick game",
     "Bid tricks with North against West and East; Spades are always trump.", 1, 4},
    {GameId::Euchre, GameCategory::TrickTaking, "G23", "Euchre",
     "24-card partnership trump game",
     "9-through-Ace deck with Right and Left Bowers; first partnership to 10 points wins.", 1, 4},
    {GameId::OhHell, GameCategory::TrickTaking, "G24", "Oh Hell",
     "Exact-bid trick-taking game",
     "Predict your exact trick count each round; only exact bids earn the 10-point bonus.", 1, 4},
    {GameId::GinRummy, GameCategory::MeldAndParlor, "G25", "Gin Rummy",
     "Two-player draw and meld classic",
     "Draw and discard to form sets and runs; knock when unmelded deadwood reaches 10 or below.", 1, 2},
    {GameId::CrazyEights, GameCategory::MeldAndParlor, "G26", "Crazy Eights",
     "Suit-matching shedding game",
     "Match the discard pile's suit or rank, or play an 8 to choose the next active suit.", 1, 4},
    {GameId::GoFish, GameCategory::MeldAndParlor, "G27", "Go Fish",
     "Four-player book collection game",
     "Ask opponents for matching ranks to form 4-of-a-kind books; otherwise draw from the deck.", 1, 4},
    {GameId::Cribbage, GameCategory::MeldAndParlor, "G28", "Cribbage",
     "Two-player 121-point pegging game",
     "Discard 2 to the crib, peg to 31, and score 15s, pairs, runs, flushes, and nobs to 121.", 1, 2},
    {GameId::Durak, GameCategory::WorldClassics, "G29", "Durak (Podkidnoy)",
     "Russian 36-card attack-and-defense",
     "36-card deck (6-A); attack with matching ranks, defend with higher suit or trump; do not finish last.", 1, 2},
    {GameId::Preferans, GameCategory::WorldClassics, "G30", "Preferans",
     "Russian 32-card contract classic",
     "3-player 32-card classic with bidding (6-10 & Misere), 2-card Talon, and Bullet/Mountain scoring.", 1, 3},
    {GameId::DouDizhu, GameCategory::WorldClassics, "G31", "Dou Dizhu (Fight the Landlord)",
     "Chinese 54-card climbing game",
     "3-player classic with Jokers: bid for Landlord (20 cards) vs 2 Peasants using combos, Bombs & Rockets.", 1, 3},
    {GameId::BigTwo, GameCategory::WorldClassics, "G32", "Big Two (Chu Dai Di)",
     "Cantonese 52-card climbing game",
     "4-player shedding game where 2s are highest (suit order D < C < H < S) using singles, pairs & 5-card poker hands.", 1, 4},
    {GameId::ZhengShangyou, GameCategory::WorldClassics, "G33", "Zheng Shangyou / President",
     "Four-player rank-climbing game",
     "Beat the prior single, pair, triple, or quad with a higher rank; 2 is highest.", 1, 4},
    {GameId::ShengJi, GameCategory::WorldClassics, "G34", "Sheng Ji (Tractor)",
     "Chinese partnership point-trick game",
     "4-player partnership game: 5/10/K worth 5/10/10 pts, level rank (2s) plus trump suit, defenders seek 40+.", 1, 4},
    {GameId::Skat, GameCategory::WorldClassics, "G35", "Skat",
     "German 32-card bidding classic",
     "3-player classic: 4 Jacks are top trumps (C>S>H>D), 2-card Skat talon, declarer needs 61 of 120 points.", 1, 3},
    {GameId::Belote, GameCategory::WorldClassics, "G36", "Belote",
     "French 32-card partnership classic",
     "4-player classic: trump order J(20)-9(14)-A(11)-10(10)-K(4)-Q(3), Belote K+Q bonus, Dix de Der last trick.", 1, 4},
    {GameId::Scopa, GameCategory::WorldClassics, "G37", "Scopa",
     "Italian 40-card capture classic",
     "2-player fishing game: capture equal rank or subsets summing to played card; clear table for Scopa (+1).", 1, 2},
    {GameId::Briscola, GameCategory::WorldClassics, "G38", "Briscola",
     "Italian 40-card open-trump classic",
     "2-player classic: 3-card hands, no follow-suit rule, capture A(11)/3(10)/K(4)/Q(3)/J(2) points to 61+.", 1, 2},
    {GameId::Schnapsen, GameCategory::WorldClassics, "G39", "Schnapsen (66)",
     "Austrian 20-card trick classic",
     "2-player 20-card classic (10-A): score Marriages (20/40), swap trump Jack, close talon, first to 66 points wins.", 1, 2},
    {GameId::Pinochle, GameCategory::WorldClassics, "G40", "Pinochle",
     "Double-deck meld and trick classic",
     "2-player 48-card (double 9-A) classic: declare melds (Pinochle Q-S+J-D=40, Marriages, Runs) then win A/10/K tricks.", 2, 2},
}};

constexpr std::array<StyleInfo, static_cast<std::size_t>(BackStyle::Count)> kBacks{{
    {0, "B01", "Plain White", "Clean white bordered playing-card back"},
    {1, "B02", "Classic Solid Navy", "Deep navy card back with crisp white margin"},
    {2, "B03", "Classic Solid Burgundy", "Rich burgundy solid parlor back"},
    {3, "B04", "Classic Solid Forest", "Traditional forest green solid back"},
    {4, "B05", "Classic Solid Slate", "Understated charcoal-slate solid back"},
    {5, "B06", "Warm Cream", "Soft ivory card stock with fine hairline frame"},
    {6, "B07", "Budget Blue Plaid", "Simple repeating blue tartan pattern"},
    {7, "B08", "Budget Red Plaid", "Simple repeating red tartan pattern"},
    {8, "B09", "Classic Blue Diamond", "Traditional blue diamond lattice back"},
    {9, "B10", "Classic Red Diamond", "Traditional red diamond lattice back"},
    {10, "B11", "Green Lattice", "Fine green crosshatch basketweave back"},
    {11, "B12", "Navy Filigree", "Symmetrical navy ornamental frame"},
    {12, "B13", "Burgundy Filigree", "Symmetrical burgundy ornamental frame"},
    {13, "B14", "Gray Micro-Check", "Subtle gray diagonal checkerboard weave"},
    {14, "B15", "Teal Geometric", "Muted teal repeating tile pattern"},
    {15, "B16", "Economy Brown Weave", "Warm tan herringbone with white border"},
    {16, "B17", "Engraved Blue", "Double rosette and diamond mesh in blue ink"},
    {17, "B18", "Engraved Red", "Double rosette and diamond mesh in red ink"},
    {18, "B19", "Sunburst Tiles", "Golden tiles and a pair of blue sunbursts"},
    {19, "B20", "Rainbow Fans", "Six-color fans on a field of indigo"},
    {20, "B21", "Cobalt Gears", "Twin silver gears on a cobalt gear train"},
    {21, "B22", "Persian Star", "Gold and turquoise stars with interlocking borders"},
    {22, "B23", "Graphite Cubes", "Three-tone isometric cubes in graphite and silver"},
    {23, "B24", "Orbital Blue", "Twin globes in orbit against a blue star field"},
    {24, "B25", "Scarlet Diamonds", "Red and white lozenges on a diamond lattice"},
    {25, "B26", "Olive Branch", "Gold stems and green leaves on deep spruce"},
    {26, "B27", "Sundial", "Copper rays and indigo compass points"},
}};

constexpr std::array<StyleInfo, static_cast<std::size_t>(FaceStyle::Count)> kFaces{{
    {0, "F01", "Standard Classic", "Clean traditional playing-card faces"},
    {1, "F02", "Plain Text Deck", "Minimal rank-and-suit text faces"},
    {2, "F03", "Warm Ivory", "Soft ivory stock with classic ink colors"},
    {3, "F04", "Monochrome Print", "Crisp black-and-white printed deck"},
    {4, "F05", "Draft Halftone", "Low-ink halftone patterned card faces"},
    {5, "F06", "Classic Cream", "Lightly aged cream playing-card stock"},
    {6, "F07", "High-Contrast White", "Stark white faces with bold rank indices"},
    {7, "F08", "Dark Slate Deck", "Low-glare dark slate faces with bright ink"},
    {8, "F09", "Four-Color Deck", "Distinct black, red, green, and blue suits"},
    {9, "F10", "Large-Print Deck", "Oversized high-legibility corner indices"},
}};

constexpr std::array<StyleInfo, static_cast<std::size_t>(FeltStyle::Count)> kFelts{{
    {0, "T01", "Classic Green Baize", "Traditional woven green card-table baize"},
    {1, "T02", "Deep Forest Felt", "Dark forest wool felt surface"},
    {2, "T03", "Navy Club Felt", "Deep navy parlor card-table cloth"},
    {3, "T04", "Burgundy Parlor Felt", "Rich burgundy woven tabletop felt"},
    {4, "T05", "Charcoal Wool Felt", "Matte charcoal wool card-table surface"},
    {5, "T06", "Dark Walnut Table", "Full-grain satin dark walnut tabletop"},
    {6, "T07", "Natural Oak Table", "Warm natural oak woodgrain tabletop"},
    {7, "T08", "Warm Taupe Linen", "Fine woven taupe parlor table linen"},
    {8, "T09", "Classic 1998 Teal", "Smooth matte #008080 classic desktop teal"},
    {9, "T10", "Classic Desktop Blue", "Smooth matte blue-slate tabletop surface"},
    {10, "T11", "Neutral Gray Matte", "Even neutral gray non-reflective matte"},
    {11, "T12", "Muted Teal Baize", "Soft muted teal smooth felt tone"},
    {12, "T13", "Muted Sage Cloth", "Calm sage green matte table surface"},
    {13, "T14", "Midnight Blue Felt", "Deep midnight blue smooth tabletop tone"},
    {14, "T15", "Pacific Blue", "Bright blue desktop with a fine stipple"},
    {15, "T16", "Platinum Weave", "Periwinkle desktop with a woven check"},
    {16, "T17", "Evergreen", "Deep green with a diamond pattern"},
    {17, "T18", "Aubergine", "Purple jacquard with a repeating star motif"},
    {18, "T19", "Claret", "Wine red with a diagonal twill"},
}};

constexpr std::array<StyleInfo, static_cast<std::size_t>(CursorStyle::Count)> kCursors{{
    {0, "C01", "System Default", "Native operating system pointer"},
    {1, "C02", "Classic 98 White Arrow", "Standard white bevel arrow with dark outline"},
    {2, "C03", "Classic 98 Black Arrow", "Solid black classic arrow with white edge"},
    {3, "C04", "Large High-Visibility Arrow", "Oversized arrow for quick pointer tracking"},
    {4, "C05", "Inverted Classic Arrow", "High-contrast dark-core inverted arrow"},
    {5, "C06", "Classic Pointing Hand", "Simple white gloved pointing hand"},
    {6, "C07", "Blue Ballpoint Pen", "Fine blue ballpoint pen tip pointer"},
    {7, "C08", "Yellow #2 Pencil", "Sharpened #2 graphite pencil pointer"},
    {8, "C09", "Drafting Crosshair", "Fine precision crosshairs with center dot"},
    {9, "C10", "Compact Precision Arrow", "Small sharp arrow for tight layouts"},
}};

} // namespace

std::span<const GameInfo> allGames() noexcept { return kGames; }

const GameInfo& gameInfo(GameId id) noexcept {
    const auto idx = static_cast<std::size_t>(id);
    return kGames[idx < kGames.size() ? idx : 0];
}

std::span<const StyleInfo> allBackStyles() noexcept { return kBacks; }

const StyleInfo& backStyleInfo(BackStyle style) noexcept {
    const auto idx = static_cast<std::size_t>(style);
    return kBacks[idx < kBacks.size() ? idx : 0];
}

std::span<const StyleInfo> allFaceStyles() noexcept { return kFaces; }

const StyleInfo& faceStyleInfo(FaceStyle style) noexcept {
    const auto idx = static_cast<std::size_t>(style);
    return kFaces[idx < kFaces.size() ? idx : 0];
}

std::span<const StyleInfo> allFeltStyles() noexcept { return kFelts; }

const StyleInfo& feltStyleInfo(FeltStyle style) noexcept {
    const auto idx = static_cast<std::size_t>(style);
    return kFelts[idx < kFelts.size() ? idx : 0];
}

std::span<const StyleInfo> allCursorStyles() noexcept { return kCursors; }

const StyleInfo& cursorStyleInfo(CursorStyle style) noexcept {
    const auto idx = static_cast<std::size_t>(style);
    return kCursors[idx < kCursors.size() ? idx : 0];
}

std::string_view categoryName(GameCategory cat) noexcept {
    switch (cat) {
    case GameCategory::Patience: return "Patience & Solitaire";
    case GameCategory::Spatial: return "Memory & Pickup";
    case GameCategory::Casino: return "Casino & Threshold";
    case GameCategory::TrickTaking: return "Trick-Taking";
    case GameCategory::MeldAndParlor: return "Rummy, Fishing & Cribbage";
    case GameCategory::WorldClassics: return "World & International Classics";
    }
    return "Other";
}

} // namespace bc98
