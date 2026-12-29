// SPDX-License-Identifier: GPL-3.0-only
#include "bc98/catalog.h"

#include <array>

namespace bc98 {
namespace {

constexpr std::array<GameInfo, static_cast<std::size_t>(GameId::Count)> kGames{{
    {GameId::KlondikeDraw1, GameCategory::Patience, "PROC-01A", "Klondike (Draw 1)",
     "Procedure 01-A: Standard Single-Card Cascading Sort",
     "Build 4 foundations Ace-to-King by suit; alternate colors descending on 7 tableau columns.", 1, 1},
    {GameId::KlondikeDraw3, GameCategory::Patience, "PROC-01B", "Klondike (Draw 3)",
     "Procedure 01-B: Tri-Batch Cascading Sort",
     "Klondike with 3-card stock turnover per cycle for heightened clerical discipline.", 1, 1},
    {GameId::FreeCell, GameCategory::Patience, "PROC-02", "FreeCell",
     "Procedure 02: Four-Buffer Temporary Holding Protocol",
     "All 52 cards face-up; use 4 open holding buffers to collate all 4 suits Ace-to-King.", 1, 1},
    {GameId::Spider1Suit, GameCategory::Patience, "PROC-03A", "Spider (1-Suit)",
     "Procedure 03-A: Monochrome Eight-Run Collation",
     "Assemble 8 complete King-to-Ace runs of Spades across 10 double-deck columns.", 2, 1},
    {GameId::Spider2Suit, GameCategory::Patience, "PROC-03B", "Spider (2-Suit)",
     "Procedure 03-B: Dual-Ink Eight-Run Collation",
     "Assemble 8 suited King-to-Ace runs using Spades and Hearts across 10 columns.", 2, 1},
    {GameId::Spider4Suit, GameCategory::Patience, "PROC-03C", "Spider (4-Suit)",
     "Procedure 03-C: Full-Spectrum Eight-Run Collation",
     "Assemble 8 same-suit King-to-Ace runs using all 4 suits across 10 columns.", 2, 1},
    {GameId::Yukon, GameCategory::Patience, "PROC-04", "Yukon",
     "Procedure 04: Unrestricted Group Transfer Sort",
     "Move any face-up card plus all cards atop it onto an alternating-color card one rank higher.", 1, 1},
    {GameId::TriPeaks, GameCategory::Patience, "PROC-05", "TriPeaks",
     "Procedure 05: Triangular Inventory Clearance",
     "Clear 3 overlapping card peaks by selecting exposed cards 1 rank above or below waste.", 1, 1},
    {GameId::Pyramid, GameCategory::Patience, "PROC-06", "Pyramid",
     "Procedure 06: Base-13 Pair Reconciliation",
     "Remove exposed Kings alone or pairs of exposed cards summing to 13 until the pyramid clears.", 1, 1},
    {GameId::Golf, GameCategory::Patience, "PROC-07", "Golf",
     "Procedure 07: Sequential Deviation Ledger",
     "Clear 7 five-card columns onto the waste pile by moving cards 1 rank up or down.", 1, 1},
    {GameId::FortyThieves, GameCategory::Patience, "PROC-08", "Forty Thieves",
     "Procedure 08: Double-Deck Clerical Transfer",
     "Build 8 foundations Ace-to-King by suit; move single top cards descending in suit.", 2, 1},
    {GameId::Canfield, GameCategory::Patience, "PROC-09", "Canfield",
     "Procedure 09: Thirteen-Card Reserve Audit",
     "Build 4 foundations upward wrapping from the base rank while exhausting the 13-card reserve.", 1, 1},
    {GameId::AcesUp, GameCategory::Patience, "PROC-10", "Aces Up",
     "Procedure 10: Rank Elimination Filing",
     "Discard any top tableau card beaten by a higher top card of the same suit until 4 Aces remain.", 1, 1},
    {GameId::ClockPatience, GameCategory::Patience, "PROC-11", "Clock Patience",
     "Procedure 11: Twelve-Hour Shift Rotation",
     "Zero-decision clock face filing: place each flipped card under its matching hour pile before 4 Kings.", 1, 1},
    {GameId::Concentration, GameCategory::Spatial, "PROC-12", "Memory (Concentration)",
     "Procedure 12: Spatial Pair Verification Grid",
     "Flip two face-down cards per cycle to verify matching rank-and-color pairs across the grid.", 1, 1},
    {GameId::FiftyTwoPickup, GameCategory::Spatial, "PROC-13", "52-Card Pickup",
     "Procedure 13: Unstructured Floor Recovery",
     "Retrieve all 52 scattered cards individually from the table back into a compliant neat stack.", 1, 1},
    {GameId::Blackjack, GameCategory::Casino, "PROC-14", "Blackjack (21)",
     "Procedure 14: Bounded Sum Threshold Evaluation",
     "Approach 21 without exceeding it against the Stoic Compliance Dealer (stands on 17).", 1, 2},
    {GameId::VideoPoker, GameCategory::Casino, "PROC-15", "Video Poker",
     "Procedure 15: Jacks-or-Better Combinatorial Audit",
     "Hold desired cards from a 5-card draw and replace the rest to satisfy the paytable.", 1, 1},
    {GameId::Baccarat, GameCategory::Casino, "PROC-16", "Baccarat",
     "Procedure 16: Modulo-10 Punto Banco Ledger",
     "Allocate compliance credits to Player, Banker, or Tie under standard third-card draw rules.", 1, 2},
    {GameId::CasinoWar, GameCategory::Casino, "PROC-17", "War",
     "Procedure 17: Pairwise Magnitude Comparison",
     "Compare single card ranks against the dealer; on ties, escalate to formal War or Surrender.", 1, 2},
    {GameId::Hearts, GameCategory::TrickTaking, "PROC-18", "Hearts",
     "Procedure 18: Penalty Point Avoidance",
     "Pass 3 cards, follow suit, avoid Hearts (1 pt) and Queen of Spades (13 pts) against 3 colleagues.", 1, 4},
    {GameId::Spades, GameCategory::TrickTaking, "PROC-19", "Spades",
     "Procedure 19: Contracted Trick Quota",
     "Bid trick quotas with Brenda against Gary and Carl; Spades are permanently trump.", 1, 4},
    {GameId::Euchre, GameCategory::TrickTaking, "PROC-20", "Euchre",
     "Procedure 20: 24-Card Abbreviated Trump Allocation",
     "9-through-Ace deck with Right and Left Bowers; first partnership to 10 points concludes.", 1, 4},
    {GameId::OhHell, GameCategory::TrickTaking, "PROC-21", "Oh Hell",
     "Procedure 21: Exact Bid Compliance",
     "Declare your exact trick count each round; only exact fulfillment earns the 10-unit bonus.", 1, 4},
    {GameId::GinRummy, GameCategory::MeldAndParlor, "PROC-22", "Gin Rummy",
     "Procedure 22: Deadwood Minimization Protocol",
     "Draw and discard to assemble sets and runs; knock when unmelded deadwood reaches 10 or below.", 1, 2},
    {GameId::CrazyEights, GameCategory::MeldAndParlor, "PROC-23", "Crazy Eights",
     "Procedure 23: Hand Depletion (Wildcard Exception 8)",
     "Match the discard pile's suit or rank, or file an 8 to nominate the next active suit.", 1, 4},
    {GameId::GoFish, GameCategory::MeldAndParlor, "PROC-24", "Go Fish",
     "Procedure 24: Inter-Departmental Rank Requisition",
     "Requisition ranks from colleagues to assemble 4-of-a-kind books; otherwise draw from inventory.", 1, 4},
    {GameId::Cribbage, GameCategory::MeldAndParlor, "PROC-25", "Cribbage",
     "Procedure 25: 121-Point Sequential Peg Ledger",
     "Discard 2 to the crib, peg to 31, and tabulate 15s, pairs, runs, flushes, and nobs to 121.", 1, 2},
    {GameId::Durak, GameCategory::WorldClassics, "PROC-26", "Durak (Podkidnoy)",
     "Procedure 26: Durak Throw-In Burden Transfer (Russian 36-Card)",
     "36-card deck (6-A); attack with matching ranks, defend with higher suit or trump; do not finish last.", 1, 2},
    {GameId::Preferans, GameCategory::WorldClassics, "PROC-27", "Preferans",
     "Procedure 27: Preferans 32-Card Bullet & Mountain Contract",
     "3-player 32-card Russian classic with bidding (6-10 & Misere), 2-card Talon, and Bullet/Mountain ledger.", 1, 3},
    {GameId::DouDizhu, GameCategory::WorldClassics, "PROC-28", "Dou Dizhu (Fight the Landlord)",
     "Procedure 28: Dou Dizhu 54-Card Asymmetric Climbing (Chinese)",
     "3-player Chinese classic with Jokers: bid for Landlord (20 cards) vs 2 Peasants using combos, Bombs & Rockets.", 1, 3},
    {GameId::BigTwo, GameCategory::WorldClassics, "PROC-29", "Big Two (Chu Dai Di)",
     "Procedure 29: Big Two Cantonese Climbing Hierarchy",
     "4-player shedding game where 2s are highest (suit order D < C < H < S) using singles, pairs & 5-card poker hands.", 1, 4},
    {GameId::ZhengShangyou, GameCategory::WorldClassics, "PROC-30", "Zheng Shangyou / President",
     "Procedure 30: Zheng Shangyou Rank-Climbing Shedding",
     "4-player Chinese/Japanese climbing game: beat prior single/pair/triple/quad with higher rank; 2 is supreme.", 1, 4},
    {GameId::ShengJi, GameCategory::WorldClassics, "PROC-31", "Sheng Ji (Tractor)",
     "Procedure 31: Sheng Ji Level-Trump Point Trick Protocol",
     "4-player Chinese partnership point game: 5/10/K worth 5/10/10 pts, trump level rank (2s) plus suit, defenders seek 40+.", 1, 4},
    {GameId::Skat, GameCategory::WorldClassics, "PROC-32", "Skat",
     "Procedure 32: Skat 32-Card Bidding & 61-Point Audit (German)",
     "3-player German classic: 4 Jacks are top trumps (C>S>H>D), 2-card Skat talon, declarer needs 61 of 120 card points.", 1, 3},
    {GameId::Belote, GameCategory::WorldClassics, "PROC-33", "Belote",
     "Procedure 33: Belote 32-Card Trump & Belote-Rebelote (French)",
     "4-player French classic: trump order J(20)-9(14)-A(11)-10(10)-K(4)-Q(3), Belote K+Q bonus, Dix de Der last trick.", 1, 4},
    {GameId::Scopa, GameCategory::WorldClassics, "PROC-34", "Scopa",
     "Procedure 34: Scopa 40-Card Sum-Capture Ledger (Italian)",
     "2-player Italian fishing game: capture equal rank or subsets summing to played card; clear table for Scopa (+1).", 1, 2},
    {GameId::Briscola, GameCategory::WorldClassics, "PROC-35", "Briscola",
     "Procedure 35: Briscola 40-Card Open-Trump Capture (Italian)",
     "2-player Italian classic: 3-card hands, no follow-suit rule, capture A(11)/3(10)/K(4)/Q(3)/J(2) points to 61+.", 1, 2},
    {GameId::Schnapsen, GameCategory::WorldClassics, "PROC-36", "Schnapsen (66)",
     "Procedure 36: Schnapsen 20-Card Marriage & Talon Close (Austrian)",
     "2-player 20-card classic (10-A): score Marriages (20/40), swap trump Jack, close talon, first to 66 points wins.", 1, 2},
    {GameId::Pinochle, GameCategory::WorldClassics, "PROC-37", "Pinochle",
     "Procedure 37: Pinochle 48-Card Double-Deck Meld & Trick Audit",
     "2-player 48-card (double 9-A) classic: declare melds (Pinochle Q-S+J-D=40, Marriages, Runs) then win A/10/K tricks.", 2, 2},
}};

constexpr std::array<StyleInfo, static_cast<std::size_t>(BackStyle::Count)> kBacks{{
    {0, "BACK-01", "Manila Folder", "Standard 11pt buff filing stock"},
    {1, "BACK-02", "Drywall Eggshell", "Flat interior builder-grade off-white"},
    {2, "BACK-03", "Beige PC Case 98", "1998 putty gray tower with louver vents"},
    {3, "BACK-04", "Yellow Legal Pad", "Canary ruled stationery with red margin"},
    {4, "BACK-05", "DMV Ticket Stub", "Faded thermal slip (Now Serving B-042)"},
    {5, "BACK-06", "Plain White Back", "Unadorned white card labeled CARD BACK"},
    {6, "BACK-07", "Budget Blue Plaid", "Generic drugstore blue tartan pattern"},
    {7, "BACK-08", "Budget Red Plaid", "Generic drugstore red tartan pattern"},
    {8, "BACK-09", "Dollar Blue Diamond", "Cheap repeating blue diamond grid"},
    {9, "BACK-10", "Dollar Red Diamond", "Cheap repeating red diamond grid"},
    {10, "BACK-11", "Motel Green Lattice", "Faded green crosshatch basketweave"},
    {11, "BACK-12", "Generic Navy Filigree", "Mass-printed symmetrical navy border"},
    {12, "BACK-13", "Generic Burgundy Filigree", "Mass-printed symmetrical maroon border"},
    {13, "BACK-14", "Airline Gray Check", "Dull gray fine diagonal micro-check"},
    {14, "BACK-15", "1990s Teal Tile", "Plain muted teal repeating geometric tile"},
    {15, "BACK-16", "Economy Brown Weave", "Bulk tan herringbone with white border"},
}};

constexpr std::array<StyleInfo, static_cast<std::size_t>(FaceStyle::Count)> kFaces{{
    {0, "FACE-01", "Standard Generic", "Ordinary mass-printed playing card faces"},
    {1, "FACE-02", "Plain Text Memo", "Zero graphics: plain printed rank and suit"},
    {2, "FACE-03", "Accounting Ledger", "Ruled ledger paper with parenthetical red"},
    {3, "FACE-04", "Monochrome Photocopy", "Black-and-white office copier print"},
    {4, "FACE-05", "Newsprint Dither", "Low-ink monochrome dot-matrix stock"},
    {5, "FACE-06", "Budget Motel Cream", "Slightly yellowed cheap vinyl-coated deck"},
    {6, "FACE-07", "3x5 Index Card", "Ruled index stock with red top line"},
    {7, "FACE-08", "Archival Negative", "Muted dark slate-sepia microfiche tint"},
    {8, "FACE-09", "Four-Color Utility", "Distinct muted slate, crimson, green, ochre"},
    {9, "FACE-10", "Large-Print Deck", "Oversized high-legibility corner indices"},
}};

constexpr std::array<StyleInfo, static_cast<std::size_t>(FeltStyle::Count)> kFelts{{
    {0, "FELT-01", "Regulation Felt #005832", "Slightly faded 1998 standard institutional green"},
    {1, "FELT-02", "Cubicle Partition Gray", "Tight synthetic gray acoustic wall fabric"},
    {2, "FELT-03", "DMV Waiting Linoleum", "Beige commercial vinyl tile with muted flecks"},
    {3, "FELT-04", "Conference Laminate", "Washed-out faux-oak boardroom formica grain"},
    {4, "FELT-05", "Municipal Concrete", "Troweled gray slab with subtle expansion joint"},
    {5, "FELT-06", "1998 Desktop Teal", "Canonical matte #008080 workstation wallpaper"},
    {6, "FELT-07", "Office Carpet Tile", "Low-pile industrial blue-gray commercial weave"},
    {7, "FELT-08", "Cafeteria Tray Beige", "Pebbled molded fiberglass institutional surface"},
    {8, "FELT-09", "Folding Table Steel", "Powder-coated slate gray banquet surface"},
    {9, "FELT-10", "Tax Audit Blotter", "Dark institutional desk pad with ruled hairline"},
    {10, "FELT-11", "Empty Cork Board", "Fine natural cork with zero interesting notices"},
    {11, "FELT-12", "Faded Manila Mat", "Sun-bleached tan felt archival table cover"},
    {12, "FELT-13", "Drafting Vellum", "Cool off-white surface with faint 10mm grid"},
    {13, "FELT-14", "Drywall Primer Gray", "Flat matte interior primer coat, unsanded"},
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

std::string_view categoryName(GameCategory cat) noexcept {
    switch (cat) {
    case GameCategory::Patience: return "Patience & Solitaire";
    case GameCategory::Spatial: return "Spatial & Floor Recovery";
    case GameCategory::Casino: return "Casino & Threshold";
    case GameCategory::TrickTaking: return "Trick-Taking (w/ Colleagues)";
    case GameCategory::MeldAndParlor: return "Rummy, Fishing & Cribbage";
    case GameCategory::WorldClassics: return "World & International Classics";
    }
    return "Other";
}

} // namespace bc98
