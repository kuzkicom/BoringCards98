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
}};

constexpr std::array<StyleInfo, static_cast<std::size_t>(BackStyle::Count)> kBacks{{
    {0, "BACK-01", "Manila Folder Tab", "Standard 11pt buff filing stock, unremarkable"},
    {1, "BACK-02", "5mm Graph Paper", "Non-repro engineering grid on matte white"},
    {2, "BACK-03", "ISO 216 Plain Gray", "Pantone Cool Gray 7 with corner crop marks"},
    {3, "BACK-04", "Tax Form 1040-EZ", "Line 1: Enter 0. Do not attach correspondence."},
    {4, "BACK-05", "Drywall Eggshell", "Single coat interior builder-grade off-white"},
    {5, "BACK-06", "Drop Ceiling Tile", "2x4 perforated acoustic mineral fiber board"},
    {6, "BACK-07", "Beige PC Case 98", "Ventilation louvers with unlit TURBO indicator"},
    {7, "BACK-08", "Chain-Link Mesh", "Galvanized utilitarian diamond perimeter fence"},
    {8, "BACK-09", "Inventory Barcode", "Asset tag ITEM-CARD-0001, Code 128 bars"},
    {9, "BACK-10", "Yellow Legal Pad", "Canary ruled stationery with double red margin"},
    {10, "BACK-11", "Green-Bar Tractor", "1998 continuous-feed mainframe printout"},
    {11, "BACK-12", "Corrugated Box", "Recycled kraft board with THIS SIDE UP mark"},
    {12, "BACK-13", "DMV Ticket Stub", "NOW SERVING B-042 on faded thermal stock"},
    {13, "BACK-14", "Cubicle Tweed", "Muted gray-taupe acoustic partition fabric"},
    {14, "BACK-15", "Plain Arial 'BACK'", "Centered 9pt label certifying reverse face"},
    {15, "BACK-16", "Spreadsheet A1:D12", "Empty 1997 workbook grid with one #N/A cell"},
}};

constexpr std::array<StyleInfo, static_cast<std::size_t>(FaceStyle::Count)> kFaces{{
    {0, "FACE-01", "Standard 1998 Utility", "Clean sensible pips with understated court frames"},
    {1, "FACE-02", "Plain Text Memo", "Zero whimsy: explicit text specification only"},
    {2, "FACE-03", "Accounting Ledger", "Red parenthetical debits and ruled entry rows"},
    {3, "FACE-04", "Office Photocopy", "High-contrast monochrome toner aesthetic"},
    {4, "FACE-05", "Dot-Matrix Printout", "9-pin charcoal dither on recycled pulp stock"},
    {5, "FACE-06", "ISO-7010 Technical", "Engineering dimension ticks and spec borders"},
    {6, "FACE-07", "3x5 Index Card", "Ruled archival card with red top header line"},
    {7, "FACE-08", "DMV Microfiche", "Inverted slate-sepia archival film negative"},
    {8, "FACE-09", "Four-Color Binder", "Distinct muted slate, burgundy, olive, ochre suits"},
    {9, "FACE-10", "Large-Print Audit", "Oversized high-legibility regulatory typography"},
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
    }
    return "Other";
}

} // namespace bc98
