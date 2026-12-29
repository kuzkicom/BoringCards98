// SPDX-License-Identifier: GPL-3.0-only
#include "bc98/engine_families.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdlib>
#include <string>
#include <utility>
#include <vector>

namespace bc98 {
namespace detail {

const FamilyHandler& concentrationSubHandler() noexcept;
const FamilyHandler& fiftyTwoPickupSubHandler() noexcept;

int freeCellMaxSupermove(int emptyFreeCells, int emptyTableauCols, bool dstIsEmptyTableau) noexcept {
    const int usableEmpty = std::max(0, emptyTableauCols - (dstIsEmptyTableau ? 1 : 0));
    const int shift = std::min(usableEmpty, 8);
    return (1 + std::max(0, emptyFreeCells)) * (1 << shift);
}

} // namespace detail

namespace {

// -----------------------------------------------------------------------------
// Shared Patience Utilities
// -----------------------------------------------------------------------------

Pile makePile(PileRole role, PileFan fan, float x, float y, float sx, float sy, std::string label) {
    Pile p;
    p.role = role;
    p.fan = fan;
    p.normX = x;
    p.normY = y;
    p.spacingX = sx;
    p.spacingY = sy;
    p.label = std::move(label);
    return p;
}

void resetPatienceState(GameState& s, GameId id, std::uint32_t seed, const char* phase, std::string note) {
    s = GameState{};
    s.id = id;
    s.seed = seed;
    s.rng = Rng(seed ? seed : 1u);
    s.outcome = GameOutcome::InProgress;
    s.phaseLabel = phase;
    s.statusNote = std::move(note);
}

bool rejectMove(std::vector<GameEvent>& ev, const Move& m, const char* note) {
    ev.push_back({GameEventKind::InvalidAction, 255, m.srcPile, m.dstPile, 0.5f, 0, note});
    return false;
}

bool noAiStep(GameState&, std::vector<GameEvent>&) { return false; }
bool noAutoComplete(const GameState&) { return false; }
bool noAutoStep(GameState&, std::vector<GameEvent>&) { return false; }

bool canPlaceOnStdFoundation(const Pile& found, Card c) noexcept {
    if (found.cards.empty()) return c.rankValue() == 1;
    const Card top = found.cards.back();
    return top.suit() == c.suit() && c.rankValue() == top.rankValue() + 1;
}

bool isAltColorDesc(Card lower, Card upper) noexcept {
    return lower.isRed() != upper.isRed() && lower.rankValue() + 1 == upper.rankValue();
}

bool isAltColorRun(const std::vector<Card>& cards, std::size_t start) noexcept {
    if (start >= cards.size() || !cards[start].faceUp()) return false;
    for (std::size_t i = start + 1; i < cards.size(); ++i) {
        if (!cards[i].faceUp() || !isAltColorDesc(cards[i], cards[i - 1])) return false;
    }
    return true;
}

bool isAdjacentWrapRank(std::uint8_t a, std::uint8_t b) noexcept {
    const int d = std::abs(static_cast<int>(a) - static_cast<int>(b));
    return d == 1 || d == 12;
}

std::uint8_t wrapRankUp(std::uint8_t r) noexcept { return static_cast<std::uint8_t>((r % 13u) + 1u); }

std::uint8_t wrapRankDown(std::uint8_t r) noexcept {
    return static_cast<std::uint8_t>(r <= 1u ? 13u : r - 1u);
}

void flipTopIfFaceDown(GameState& s, int pileIdx, std::vector<GameEvent>& ev, int bonusScore = 0) {
    auto& pile = s.piles[static_cast<std::size_t>(pileIdx)];
    if (pile.cards.empty() || pile.cards.back().faceUp()) return;
    pile.cards.back().setFaceUp(true);
    s.score += bonusScore;
    ev.push_back({GameEventKind::CardFlipped, pile.cards.back().uid(), pileIdx, pileIdx, pile.normX, bonusScore, ""});
}

void transferSlice(GameState& s, int srcIdx, std::size_t start, int dstIdx, std::vector<GameEvent>& ev) {
    auto& src = s.piles[static_cast<std::size_t>(srcIdx)];
    auto& dst = s.piles[static_cast<std::size_t>(dstIdx)];
    const Card lead = src.cards[start];
    dst.cards.insert(dst.cards.end(), src.cards.begin() + static_cast<std::ptrdiff_t>(start), src.cards.end());
    src.cards.erase(src.cards.begin() + static_cast<std::ptrdiff_t>(start), src.cards.end());
    ev.push_back({GameEventKind::CardMoved, lead.uid(), srcIdx, dstIdx, dst.normX, 0, ""});
}

void markVictory(GameState& s, int dstPile, const std::string& note, std::vector<GameEvent>& ev) {
    s.outcome = GameOutcome::Won;
    s.phaseLabel = "Filing Complete";
    s.statusNote = note;
    const float nx = (dstPile >= 0 && dstPile < static_cast<int>(s.piles.size()))
                         ? s.piles[static_cast<std::size_t>(dstPile)].normX
                         : 0.5f;
    ev.push_back({GameEventKind::StampApproved, 255, -1, dstPile, nx, s.score, note});
    ev.push_back({GameEventKind::Victory, 255, -1, dstPile, nx, s.score, note});
}

void markDefeat(GameState& s, const std::string& note, std::vector<GameEvent>& ev) {
    s.outcome = GameOutcome::Lost;
    s.phaseLabel = "Filing Stalled";
    s.statusNote = note;
    ev.push_back({GameEventKind::Defeat, 255, -1, -1, 0.5f, s.score, note});
}

std::size_t totalCardsInRange(const GameState& s, int firstPile, int lastPile) noexcept {
    std::size_t total = 0;
    for (int i = firstPile; i <= lastPile; ++i) {
        total += s.piles[static_cast<std::size_t>(i)].cards.size();
    }
    return total;
}

bool allFaceUpInRange(const GameState& s, int firstPile, int lastPile) noexcept {
    for (int i = firstPile; i <= lastPile; ++i) {
        for (Card c : s.piles[static_cast<std::size_t>(i)].cards) {
            if (!c.faceUp()) return false;
        }
    }
    return true;
}

bool allNonIncreasingRankInRange(const GameState& s, int firstPile, int lastPile) noexcept {
    for (int i = firstPile; i <= lastPile; ++i) {
        const auto& cards = s.piles[static_cast<std::size_t>(i)].cards;
        for (std::size_t k = 1; k < cards.size(); ++k) {
            if (cards[k].rankValue() > cards[k - 1].rankValue()) return false;
        }
    }
    return true;
}

int minOppositeFoundationRank(const GameState& s, int fStart, int fEnd, bool cardIsRed) noexcept {
    int minRank = 13;
    int seenOpp = 0;
    for (int f = fStart; f <= fEnd; ++f) {
        const auto& cards = s.piles[static_cast<std::size_t>(f)].cards;
        if (cards.empty()) continue;
        if (cards.back().isRed() != cardIsRed) {
            minRank = std::min(minRank, static_cast<int>(cards.back().rankValue()));
            ++seenOpp;
        }
    }
    return (seenOpp < 2) ? 0 : minRank;
}

bool isSafeFoundationDeposit(const GameState& s, int fStart, int fEnd, Card c) noexcept {
    if (c.rankValue() <= 2) return true;
    return static_cast<int>(c.rankValue()) <= minOppositeFoundationRank(s, fStart, fEnd, c.isRed()) + 2;
}

void drawStockToWaste(GameState& s, int stockIdx, int wasteIdx, int count, std::vector<GameEvent>& ev) {
    auto& stock = s.piles[static_cast<std::size_t>(stockIdx)];
    auto& waste = s.piles[static_cast<std::size_t>(wasteIdx)];
    const int n = std::min(count, static_cast<int>(stock.cards.size()));
    for (int i = 0; i < n; ++i) {
        Card c = stock.cards.back();
        stock.cards.pop_back();
        c.setFaceUp(true);
        waste.cards.push_back(c);
        ev.push_back({GameEventKind::CardMoved, c.uid(), stockIdx, wasteIdx, waste.normX, 0, ""});
        ev.push_back({GameEventKind::CardFlipped, c.uid(), wasteIdx, wasteIdx, waste.normX, 0, ""});
    }
}

void recycleWasteToStock(GameState& s, int stockIdx, int wasteIdx, std::vector<GameEvent>& ev) {
    auto& stock = s.piles[static_cast<std::size_t>(stockIdx)];
    auto& waste = s.piles[static_cast<std::size_t>(wasteIdx)];
    while (!waste.cards.empty()) {
        Card c = waste.cards.back();
        waste.cards.pop_back();
        c.setFaceUp(false);
        stock.cards.push_back(c);
    }
    ev.push_back({GameEventKind::Shuffled, 255, wasteIdx, stockIdx, stock.normX, 0, "Stock recycled."});
}

int findStdFoundationTarget(const GameState& s, int fStart, int fEnd, Card c) noexcept {
    for (int f = fStart; f <= fEnd; ++f) {
        if (canPlaceOnStdFoundation(s.piles[static_cast<std::size_t>(f)], c)) return f;
    }
    return -1;
}

std::optional<Move> findLowestStdAutoMove(const GameState& s, int srcStart, int srcEnd, int fStart, int fEnd) {
    std::optional<Move> best;
    int bestRank = 99;
    for (int p = srcStart; p <= srcEnd; ++p) {
        const auto& cards = s.piles[static_cast<std::size_t>(p)].cards;
        if (cards.empty() || !cards.back().faceUp()) continue;
        const int f = findStdFoundationTarget(s, fStart, fEnd, cards.back());
        if (f >= 0 && static_cast<int>(cards.back().rankValue()) < bestRank) {
            bestRank = cards.back().rankValue();
            best = Move{Move::Kind::Transfer, p, static_cast<int>(cards.size()) - 1, f, 0};
        }
    }
    return best;
}

// -----------------------------------------------------------------------------
// GameId 0 & 1: Klondike (Draw 1 & Draw 3)
// Piles: 0 Stock, 1 Waste, 2..5 Foundations, 6..12 Tableau
// -----------------------------------------------------------------------------

constexpr int kKlStock = 0;
constexpr int kKlWaste = 1;
constexpr int kKlFoundStart = 2;
constexpr int kKlFoundEnd = 5;
constexpr int kKlTabStart = 6;
constexpr int kKlTabEnd = 12;

int klondikeDrawCount(GameId id) noexcept { return (id == GameId::KlondikeDraw3) ? 3 : 1; }

void dealKlondike(GameState& s, GameId id, std::uint32_t seed) {
    const int draw = klondikeDrawCount(id);
    resetPatienceState(s, id, seed, "Cascading Sort",
                       draw == 3 ? "Klondike Draw-3 initialized. Alternate colors descending; file Aces to foundations."
                                 : "Klondike Draw-1 initialized. Alternate colors descending; file Aces to foundations.");
    auto deck = makeStandardDeck(false, 0);
    s.rng.shuffle(deck);
    s.piles.reserve(13);
    s.piles.push_back(makePile(PileRole::Stock, PileFan::Stacked, 0.10f, 0.14f, 0.0f, 0.0f, "Stock"));
    s.piles.push_back(makePile(PileRole::Waste, PileFan::Right, 0.22f, 0.14f,
                               draw == 3 ? 0.025f : 0.012f, 0.0f, "Waste"));
    for (int f = 0; f < 4; ++f) {
        s.piles.push_back(makePile(PileRole::Foundation, PileFan::Stacked,
                                   0.50f + static_cast<float>(f) * 0.12f, 0.14f, 0.0f, 0.0f,
                                   "Found. " + std::to_string(f + 1)));
    }
    std::size_t cursor = 0;
    for (int c = 0; c < 7; ++c) {
        Pile col = makePile(PileRole::Tableau, PileFan::Down,
                            0.10f + static_cast<float>(c) * 0.1266f, 0.35f, 0.0f, 0.032f,
                            "Col " + std::to_string(c + 1));
        for (int k = 0; k <= c; ++k) {
            Card card = deck[cursor++];
            card.setFaceUp(k == c);
            col.cards.push_back(card);
        }
        s.piles.push_back(std::move(col));
    }
    while (cursor < deck.size()) s.piles[kKlStock].cards.push_back(deck[cursor++]);
}

bool canKlondikePlaceOnTab(const Pile& dst, Card lead) noexcept {
    if (dst.cards.empty()) return lead.rankValue() == 13;
    return dst.cards.back().faceUp() && isAltColorDesc(lead, dst.cards.back());
}

bool isValidKlondikeBounds(const Move& m) noexcept {
    if (m.srcPile < kKlWaste || m.srcPile > kKlTabEnd || m.dstPile < kKlFoundStart || m.dstPile > kKlTabEnd) {
        return false;
    }
    if (m.srcPile == m.dstPile) return false;
    return !(m.srcPile >= kKlFoundStart && m.srcPile <= kKlFoundEnd && m.dstPile <= kKlFoundEnd);
}

bool isValidKlondikeTransfer(const GameState& s, const Move& m) noexcept {
    if (!isValidKlondikeBounds(m)) return false;
    const auto& src = s.piles[static_cast<std::size_t>(m.srcPile)].cards;
    const int topIdx = static_cast<int>(src.size()) - 1;
    if (m.cardIndex < 0 || m.cardIndex > topIdx) return false;
    if ((m.srcPile <= kKlFoundEnd || m.dstPile <= kKlFoundEnd) && m.cardIndex != topIdx) return false;
    if (!isAltColorRun(src, static_cast<std::size_t>(m.cardIndex))) return false;
    const Card lead = src[static_cast<std::size_t>(m.cardIndex)];
    if (m.dstPile <= kKlFoundEnd) return canPlaceOnStdFoundation(s.piles[static_cast<std::size_t>(m.dstPile)], lead);
    return canKlondikePlaceOnTab(s.piles[static_cast<std::size_t>(m.dstPile)], lead);
}

bool applyKlondikeStockClick(GameState& s, std::vector<GameEvent>& ev) {
    if (!s.piles[kKlStock].cards.empty()) {
        drawStockToWaste(s, kKlStock, kKlWaste, klondikeDrawCount(s.id), ev);
        ++s.moves;
        s.statusNote = "Inventory drawn from stock.";
        return true;
    }
    if (s.piles[kKlWaste].cards.empty()) return false;
    recycleWasteToStock(s, kKlStock, kKlWaste, ev);
    ++s.extra[0];
    if (s.extra[0] > 1) s.score = std::max(0, s.score - 20);
    ++s.moves;
    s.statusNote = "Waste tray recycled back to stock (pass " + std::to_string(s.extra[0] + 1) + ").";
    return true;
}

void scoreKlondikeTransfer(GameState& s, int src, int dst, Card lead, std::vector<GameEvent>& ev) {
    if (dst >= kKlFoundStart && dst <= kKlFoundEnd) {
        s.score += 10;
        ev.push_back({GameEventKind::FoundationDeposit, lead.uid(), src, dst,
                      s.piles[static_cast<std::size_t>(dst)].normX, 10, ""});
        s.statusNote = "Filed " + lead.shortName() + " onto foundation.";
    } else if (src == kKlWaste) {
        s.score += 5;
        s.statusNote = "Allocated " + lead.shortName() + " from waste to tableau.";
    } else if (src >= kKlFoundStart && src <= kKlFoundEnd) {
        s.score = std::max(0, s.score - 15);
        s.statusNote = "Requisitioned " + lead.shortName() + " back from foundation.";
    } else {
        s.statusNote = "Relocated " + lead.shortName() + " across tableau.";
    }
}

bool applyKlondike(GameState& s, const Move& m, std::vector<GameEvent>& ev) {
    if (s.outcome != GameOutcome::InProgress) return rejectMove(ev, m, "Notice: Filing already complete.");
    if (m.kind == Move::Kind::ClickPile && m.srcPile == kKlStock) {
        if (applyKlondikeStockClick(s, ev)) return true;
        return rejectMove(ev, m, "Notice: Stock and waste trays are both exhausted.");
    }
    if (m.kind != Move::Kind::Transfer || !isValidKlondikeTransfer(s, m)) {
        return rejectMove(ev, m, "Notice: Placement violates Klondike sorting rules.");
    }
    const Card lead = s.piles[static_cast<std::size_t>(m.srcPile)].cards[static_cast<std::size_t>(m.cardIndex)];
    transferSlice(s, m.srcPile, static_cast<std::size_t>(m.cardIndex), m.dstPile, ev);
    scoreKlondikeTransfer(s, m.srcPile, m.dstPile, lead, ev);
    if (m.srcPile >= kKlTabStart) flipTopIfFaceDown(s, m.srcPile, ev, 5);
    ++s.moves;
    if (totalCardsInRange(s, kKlFoundStart, kKlFoundEnd) == 52u) {
        markVictory(s, m.dstPile, "All 52 items filed in compliant Klondike order.", ev);
    }
    return true;
}

void collectKlondikeSingleMoves(const GameState& s, int src, std::vector<Move>& out) {
    const auto& cards = s.piles[static_cast<std::size_t>(src)].cards;
    if (cards.empty()) return;
    const int topIdx = static_cast<int>(cards.size()) - 1;
    const int dstStart = (src >= kKlFoundStart && src <= kKlFoundEnd) ? kKlTabStart : kKlFoundStart;
    for (int dst = dstStart; dst <= kKlTabEnd; ++dst) {
        const Move m{Move::Kind::Transfer, src, topIdx, dst, 0};
        if (isValidKlondikeTransfer(s, m)) out.push_back(m);
    }
}

void collectKlondikeTabMoves(const GameState& s, int src, std::vector<Move>& out) {
    const auto& cards = s.piles[static_cast<std::size_t>(src)].cards;
    const int n = static_cast<int>(cards.size());
    for (int idx = 0; idx < n; ++idx) {
        if (!cards[static_cast<std::size_t>(idx)].faceUp()) continue;
        const int dstStart = (idx == n - 1) ? kKlFoundStart : kKlTabStart;
        for (int dst = dstStart; dst <= kKlTabEnd; ++dst) {
            const Move m{Move::Kind::Transfer, src, idx, dst, 0};
            if (isValidKlondikeTransfer(s, m)) out.push_back(m);
        }
    }
}

std::vector<Move> legalKlondike(const GameState& s) {
    std::vector<Move> out;
    if (s.outcome != GameOutcome::InProgress) return out;
    if (!s.piles[kKlStock].cards.empty() || !s.piles[kKlWaste].cards.empty()) {
        out.push_back({Move::Kind::ClickPile, kKlStock, -1, -1, 0});
    }
    collectKlondikeSingleMoves(s, kKlWaste, out);
    for (int c = kKlTabStart; c <= kKlTabEnd; ++c) collectKlondikeTabMoves(s, c, out);
    for (int f = kKlFoundStart; f <= kKlFoundEnd; ++f) collectKlondikeSingleMoves(s, f, out);
    return out;
}

int scoreKlondikeTabHint(const GameState& s, const Move& m) noexcept {
    if (m.srcPile == kKlWaste) return 60;
    const auto& src = s.piles[static_cast<std::size_t>(m.srcPile)].cards;
    if (m.cardIndex == 0 && s.piles[static_cast<std::size_t>(m.dstPile)].cards.empty()) return -50;
    if (m.cardIndex > 0 && !src[static_cast<std::size_t>(m.cardIndex - 1)].faceUp()) return 85;
    return (m.cardIndex == 0) ? 55 : 10;
}

int scoreKlondikeHint(const GameState& s, const Move& m) noexcept {
    if (m.kind == Move::Kind::ClickPile) return 20;
    if (m.srcPile >= kKlFoundStart && m.srcPile <= kKlFoundEnd) return -100;
    if (m.dstPile <= kKlFoundEnd) {
        const Card lead = s.piles[static_cast<std::size_t>(m.srcPile)].cards[static_cast<std::size_t>(m.cardIndex)];
        return isSafeFoundationDeposit(s, kKlFoundStart, kKlFoundEnd, lead) ? 100 : 45;
    }
    return scoreKlondikeTabHint(s, m);
}

std::optional<Move> hintKlondike(const GameState& s) {
    const auto moves = legalKlondike(s);
    std::optional<Move> best;
    int bestScore = -1000;
    for (const Move& m : moves) {
        const int sc = scoreKlondikeHint(s, m);
        if (sc > bestScore) {
            bestScore = sc;
            best = m;
        }
    }
    return best;
}

std::optional<Move> findKlondikeAutoMove(const GameState& s) {
    auto best = findLowestStdAutoMove(s, kKlTabStart, kKlTabEnd, kKlFoundStart, kKlFoundEnd);
    auto wasteMove = findLowestStdAutoMove(s, kKlWaste, kKlWaste, kKlFoundStart, kKlFoundEnd);
    if (!wasteMove.has_value()) return best;
    if (!best.has_value()) return wasteMove;
    const int rw = s.piles[kKlWaste].cards.back().rankValue();
    const int rt = s.piles[static_cast<std::size_t>(best->srcPile)].cards.back().rankValue();
    return (rw <= rt) ? wasteMove : best;
}

bool canAutoKlondike(const GameState& s) {
    if (s.outcome != GameOutcome::InProgress) return false;
    if (!s.piles[kKlStock].cards.empty() || s.piles[kKlWaste].cards.size() > 1u) return false;
    if (!allFaceUpInRange(s, kKlTabStart, kKlTabEnd)) return false;
    return findKlondikeAutoMove(s).has_value();
}

bool stepAutoKlondike(GameState& s, std::vector<GameEvent>& ev) {
    if (!canAutoKlondike(s)) return false;
    const auto m = findKlondikeAutoMove(s);
    return m.has_value() && applyKlondike(s, *m, ev);
}

// -----------------------------------------------------------------------------
// GameId 2: FreeCell (Classic Microsoft Deal #seed + Authentic Supermoves)
// Piles: 0..3 FreeCells, 4..7 Foundations, 8..15 Tableau
// -----------------------------------------------------------------------------

constexpr int kFcFreeStart = 0;
constexpr int kFcFreeEnd = 3;
constexpr int kFcFoundStart = 4;
constexpr int kFcFoundEnd = 7;
constexpr int kFcTabStart = 8;
constexpr int kFcTabEnd = 15;

void dealFreeCell(GameState& s, GameId id, std::uint32_t seed) {
    resetPatienceState(s, id, seed, "Four-Buffer Holding",
                       "FreeCell Deal #" + std::to_string(seed) + " issued. Use 4 holding buffers to collate suits A-K.");
    const auto deck = dealFreeCellClassic(seed);
    s.piles.reserve(16);
    for (int i = 0; i < 4; ++i) {
        s.piles.push_back(makePile(PileRole::FreeCell, PileFan::Stacked,
                                   0.08f + static_cast<float>(i) * 0.11f, 0.14f, 0.0f, 0.0f,
                                   "Cell " + std::to_string(i + 1)));
    }
    for (int i = 0; i < 4; ++i) {
        s.piles.push_back(makePile(PileRole::Foundation, PileFan::Stacked,
                                   0.59f + static_cast<float>(i) * 0.11f, 0.14f, 0.0f, 0.0f,
                                   "Found. " + std::to_string(i + 1)));
    }
    for (int c = 0; c < 8; ++c) {
        s.piles.push_back(makePile(PileRole::Tableau, PileFan::Down,
                                   0.08f + static_cast<float>(c) * 0.12f, 0.34f, 0.0f, 0.032f,
                                   "Col " + std::to_string(c + 1)));
    }
    for (std::size_t i = 0; i < deck.size(); ++i) {
        s.piles[static_cast<std::size_t>(kFcTabStart) + (i % 8u)].cards.push_back(deck[i]);
    }
}

int countEmptyPiles(const GameState& s, int start, int end) noexcept {
    int count = 0;
    for (int i = start; i <= end; ++i) {
        if (s.piles[static_cast<std::size_t>(i)].cards.empty()) ++count;
    }
    return count;
}

bool isValidFreeCellToTab(const GameState& s, int src, int cardIdx, int dst) noexcept {
    const auto& srcCards = s.piles[static_cast<std::size_t>(src)].cards;
    const auto& dstCards = s.piles[static_cast<std::size_t>(dst)].cards;
    const int count = static_cast<int>(srcCards.size()) - cardIdx;
    if (count < 1 || !isAltColorRun(srcCards, static_cast<std::size_t>(cardIdx))) return false;
    const int emptyFree = countEmptyPiles(s, kFcFreeStart, kFcFreeEnd);
    const int emptyTab = countEmptyPiles(s, kFcTabStart, kFcTabEnd);
    const int maxMove = detail::freeCellMaxSupermove(emptyFree, emptyTab, dstCards.empty());
    if (count > maxMove) return false;
    return dstCards.empty() || isAltColorDesc(srcCards[static_cast<std::size_t>(cardIdx)], dstCards.back());
}

bool isFreeCellMoveBoundsValid(const Move& m) noexcept {
    if (m.kind != Move::Kind::Transfer || m.srcPile == m.dstPile) return false;
    if (m.srcPile < 0 || m.srcPile > kFcTabEnd || m.dstPile < 0 || m.dstPile > kFcTabEnd) return false;
    return !(m.srcPile >= kFcFoundStart && m.srcPile <= kFcFoundEnd);
}

bool isValidFreeCellMove(const GameState& s, const Move& m) noexcept {
    if (!isFreeCellMoveBoundsValid(m)) return false;
    const auto& srcCards = s.piles[static_cast<std::size_t>(m.srcPile)].cards;
    const int topIdx = static_cast<int>(srcCards.size()) - 1;
    if (m.cardIndex < 0 || m.cardIndex > topIdx) return false;
    const bool isTop = (m.cardIndex == topIdx);
    if (m.dstPile <= kFcFreeEnd) return isTop && s.piles[static_cast<std::size_t>(m.dstPile)].cards.empty();
    if (m.dstPile <= kFcFoundEnd) {
        return isTop && canPlaceOnStdFoundation(s.piles[static_cast<std::size_t>(m.dstPile)], srcCards.back());
    }
    return isValidFreeCellToTab(s, m.srcPile, m.cardIndex, m.dstPile);
}

bool applyFreeCell(GameState& s, const Move& m, std::vector<GameEvent>& ev) {
    if (s.outcome != GameOutcome::InProgress) return rejectMove(ev, m, "Notice: FreeCell filing already concluded.");
    if (!isValidFreeCellMove(s, m)) return rejectMove(ev, m, "Notice: Exceeds FreeCell buffer capacity or rank order.");
    const Card lead = s.piles[static_cast<std::size_t>(m.srcPile)].cards[static_cast<std::size_t>(m.cardIndex)];
    transferSlice(s, m.srcPile, static_cast<std::size_t>(m.cardIndex), m.dstPile, ev);
    ++s.moves;
    if (m.dstPile >= kFcFoundStart && m.dstPile <= kFcFoundEnd) {
        s.score += 10;
        ev.push_back({GameEventKind::FoundationDeposit, lead.uid(), m.srcPile, m.dstPile,
                      s.piles[static_cast<std::size_t>(m.dstPile)].normX, 10, ""});
        s.statusNote = "Archived " + lead.shortName() + " onto foundation.";
    } else if (m.dstPile <= kFcFreeEnd) {
        s.statusNote = "Placed " + lead.shortName() + " into temporary holding buffer.";
    } else {
        s.statusNote = "Transferred stack led by " + lead.shortName() + ".";
    }
    if (totalCardsInRange(s, kFcFoundStart, kFcFoundEnd) == 52u) {
        markVictory(s, m.dstPile, "All 52 items collated via FreeCell holding protocol.", ev);
    }
    return true;
}

void collectFreeCellFromPile(const GameState& s, int src, std::vector<Move>& out) {
    const auto& cards = s.piles[static_cast<std::size_t>(src)].cards;
    const int n = static_cast<int>(cards.size());
    const int startIdx = (src <= kFcFreeEnd) ? (n - 1) : 0;
    for (int idx = std::max(0, startIdx); idx < n; ++idx) {
        for (int dst = 0; dst <= kFcTabEnd; ++dst) {
            const Move m{Move::Kind::Transfer, src, idx, dst, 0};
            if (isValidFreeCellMove(s, m)) out.push_back(m);
        }
    }
}

std::vector<Move> legalFreeCell(const GameState& s) {
    std::vector<Move> out;
    if (s.outcome != GameOutcome::InProgress) return out;
    for (int p = kFcFreeStart; p <= kFcFreeEnd; ++p) collectFreeCellFromPile(s, p, out);
    for (int p = kFcTabStart; p <= kFcTabEnd; ++p) collectFreeCellFromPile(s, p, out);
    return out;
}

int scoreFreeCellTabHint(const GameState& s, const Move& m) noexcept {
    const bool dstEmpty = s.piles[static_cast<std::size_t>(m.dstPile)].cards.empty();
    if (m.srcPile <= kFcFreeEnd) return dstEmpty ? 35 : 75;
    if (dstEmpty) return (m.cardIndex == 0) ? -50 : 30;
    const auto& src = s.piles[static_cast<std::size_t>(m.srcPile)].cards;
    const Card lead = src[static_cast<std::size_t>(m.cardIndex)];
    if (m.cardIndex > 0 && isAltColorDesc(lead, src[static_cast<std::size_t>(m.cardIndex - 1)])) return 15;
    return 65;
}

int scoreFreeCellHint(const GameState& s, const Move& m) noexcept {
    if (m.dstPile >= kFcFoundStart && m.dstPile <= kFcFoundEnd) {
        const Card lead = s.piles[static_cast<std::size_t>(m.srcPile)].cards[static_cast<std::size_t>(m.cardIndex)];
        return isSafeFoundationDeposit(s, kFcFoundStart, kFcFoundEnd, lead) ? 100 : 55;
    }
    if (m.dstPile <= kFcFreeEnd) return (m.srcPile <= kFcFreeEnd) ? -100 : 5;
    return scoreFreeCellTabHint(s, m);
}

std::optional<Move> hintFreeCell(const GameState& s) {
    const auto moves = legalFreeCell(s);
    std::optional<Move> best;
    int bestScore = -1000;
    for (const Move& m : moves) {
        const int sc = scoreFreeCellHint(s, m);
        if (sc > bestScore) {
            bestScore = sc;
            best = m;
        }
    }
    return best;
}

bool canAutoFreeCell(const GameState& s) {
    if (s.outcome != GameOutcome::InProgress) return false;
    if (!allNonIncreasingRankInRange(s, kFcTabStart, kFcTabEnd)) return false;
    if (findLowestStdAutoMove(s, kFcFreeStart, kFcFreeEnd, kFcFoundStart, kFcFoundEnd).has_value()) return true;
    return findLowestStdAutoMove(s, kFcTabStart, kFcTabEnd, kFcFoundStart, kFcFoundEnd).has_value();
}

bool stepAutoFreeCell(GameState& s, std::vector<GameEvent>& ev) {
    if (!canAutoFreeCell(s)) return false;
    auto m1 = findLowestStdAutoMove(s, kFcFreeStart, kFcFreeEnd, kFcFoundStart, kFcFoundEnd);
    auto m2 = findLowestStdAutoMove(s, kFcTabStart, kFcTabEnd, kFcFoundStart, kFcFoundEnd);
    std::optional<Move> chosen = m2;
    if (m1.has_value()) {
        const int r1 = s.piles[static_cast<std::size_t>(m1->srcPile)].cards.back().rankValue();
        const int r2 = m2.has_value() ? s.piles[static_cast<std::size_t>(m2->srcPile)].cards.back().rankValue() : 99;
        if (r1 <= r2) chosen = m1;
    }
    return chosen.has_value() && applyFreeCell(s, *chosen, ev);
}

// -----------------------------------------------------------------------------
// GameId 3, 4, 5: Spider (1-Suit, 2-Suit, 4-Suit)
// Piles: 0 Stock, 1..8 Foundations (Completed Runs), 9..18 Tableau (10 cols)
// -----------------------------------------------------------------------------

constexpr int kSpStock = 0;
constexpr int kSpFoundStart = 1;
constexpr int kSpFoundEnd = 8;
constexpr int kSpTabStart = 9;
constexpr int kSpTabEnd = 18;

std::vector<Card> buildSpiderDeck(GameId id, Rng& rng) {
    std::vector<Card> deck;
    deck.reserve(104);
    const int suitCount = (id == GameId::Spider1Suit) ? 1 : (id == GameId::Spider2Suit ? 2 : 4);
    const int copiesPerSuit = 8 / suitCount;
    for (int sIdx = 0; sIdx < suitCount; ++sIdx) {
        for (int copy = 0; copy < copiesPerSuit; ++copy) {
            const auto deckBit = static_cast<std::uint8_t>(copy & 1);
            for (std::uint8_t r = 1; r <= 13; ++r) {
                deck.push_back(Card::make(static_cast<Suit>(sIdx), static_cast<Rank>(r), false, deckBit));
            }
        }
    }
    rng.shuffle(deck);
    return deck;
}

void dealSpider(GameState& s, GameId id, std::uint32_t seed) {
    resetPatienceState(s, id, seed, "Eight-Run Collation",
                       "Spider initialized (104 items). Assemble 8 same-suit K-to-A runs.");
    s.score = 500;
    auto deck = buildSpiderDeck(id, s.rng);
    s.piles.reserve(19);
    s.piles.push_back(makePile(PileRole::Stock, PileFan::Stacked, 0.08f, 0.13f, 0.0f, 0.0f, "Stock"));
    for (int f = 0; f < 8; ++f) {
        s.piles.push_back(makePile(PileRole::Foundation, PileFan::Stacked,
                                   0.24f + static_cast<float>(f) * 0.095f, 0.13f, 0.0f, 0.0f,
                                   "Run " + std::to_string(f + 1)));
    }
    std::size_t cursor = 0;
    for (int c = 0; c < 10; ++c) {
        Pile col = makePile(PileRole::Tableau, PileFan::Down,
                            0.08f + static_cast<float>(c) * 0.0933f, 0.31f, 0.0f, 0.024f,
                            "Col " + std::to_string(c + 1));
        const int count = (c < 4) ? 6 : 5;
        for (int k = 0; k < count; ++k) {
            Card card = deck[cursor++];
            card.setFaceUp(k == count - 1);
            col.cards.push_back(card);
        }
        s.piles.push_back(std::move(col));
    }
    while (cursor < deck.size()) s.piles[kSpStock].cards.push_back(deck[cursor++]);
}

bool isSameSuitDescRun(const std::vector<Card>& cards, std::size_t start) noexcept {
    if (start >= cards.size() || !cards[start].faceUp()) return false;
    const Suit suit = cards[start].suit();
    for (std::size_t i = start + 1; i < cards.size(); ++i) {
        if (!cards[i].faceUp() || cards[i].suit() != suit ||
            cards[i].rankValue() + 1 != cards[i - 1].rankValue()) {
            return false;
        }
    }
    return true;
}

bool hasCompletedSpiderRun(const std::vector<Card>& cards) noexcept {
    if (cards.size() < 13u) return false;
    const std::size_t base = cards.size() - 13u;
    return cards[base].rankValue() == 13 && isSameSuitDescRun(cards, base);
}

int findEmptySpiderFoundation(const GameState& s) noexcept {
    for (int f = kSpFoundStart; f <= kSpFoundEnd; ++f) {
        if (s.piles[static_cast<std::size_t>(f)].cards.empty()) return f;
    }
    return -1;
}

void collectCompletedSpiderRun(GameState& s, int colIdx, std::vector<GameEvent>& ev) {
    while (hasCompletedSpiderRun(s.piles[static_cast<std::size_t>(colIdx)].cards)) {
        const int dst = findEmptySpiderFoundation(s);
        if (dst < 0) break;
        const std::size_t start = s.piles[static_cast<std::size_t>(colIdx)].cards.size() - 13u;
        const Card king = s.piles[static_cast<std::size_t>(colIdx)].cards[start];
        transferSlice(s, colIdx, start, dst, ev);
        s.score += 100;
        ev.push_back({GameEventKind::FoundationDeposit, king.uid(), colIdx, dst,
                      s.piles[static_cast<std::size_t>(dst)].normX, 100, "Complete K-to-A run archived."});
        flipTopIfFaceDown(s, colIdx, ev, 0);
        s.statusNote = "Completed same-suit K-to-A run archived (+100).";
        if (totalCardsInRange(s, kSpFoundStart, kSpFoundEnd) == 104u) {
            markVictory(s, dst, "All 8 same-suit runs archived. Spider collation complete.", ev);
        }
    }
}

bool canSpiderDealStock(const GameState& s) noexcept {
    if (s.piles[kSpStock].cards.empty()) return false;
    if (totalCardsInRange(s, kSpTabStart, kSpTabEnd) < 10u) return true;
    return countEmptyPiles(s, kSpTabStart, kSpTabEnd) == 0;
}

bool isSpiderTabBounds(const Move& m) noexcept {
    if (m.kind != Move::Kind::Transfer || m.srcPile == m.dstPile) return false;
    return m.srcPile >= kSpTabStart && m.srcPile <= kSpTabEnd &&
           m.dstPile >= kSpTabStart && m.dstPile <= kSpTabEnd;
}

bool isValidSpiderTransfer(const GameState& s, const Move& m) noexcept {
    if (!isSpiderTabBounds(m)) return false;
    const auto& src = s.piles[static_cast<std::size_t>(m.srcPile)].cards;
    if (m.cardIndex < 0 || m.cardIndex >= static_cast<int>(src.size())) return false;
    if (!isSameSuitDescRun(src, static_cast<std::size_t>(m.cardIndex))) return false;
    const auto& dst = s.piles[static_cast<std::size_t>(m.dstPile)].cards;
    if (dst.empty()) return true;
    return dst.back().faceUp() && src[static_cast<std::size_t>(m.cardIndex)].rankValue() + 1 == dst.back().rankValue();
}

bool applySpiderStock(GameState& s, std::vector<GameEvent>& ev) {
    if (!canSpiderDealStock(s)) return false;
    auto& stock = s.piles[kSpStock];
    for (int c = kSpTabStart; c <= kSpTabEnd && !stock.cards.empty(); ++c) {
        Card card = stock.cards.back();
        stock.cards.pop_back();
        card.setFaceUp(true);
        s.piles[static_cast<std::size_t>(c)].cards.push_back(card);
        ev.push_back({GameEventKind::CardMoved, card.uid(), kSpStock, c,
                      s.piles[static_cast<std::size_t>(c)].normX, 0, ""});
    }
    ++s.moves;
    s.score = std::max(0, s.score - 1);
    s.statusNote = "Issued 10 stock items across tableau columns.";
    for (int c = kSpTabStart; c <= kSpTabEnd; ++c) collectCompletedSpiderRun(s, c, ev);
    return true;
}

bool applySpider(GameState& s, const Move& m, std::vector<GameEvent>& ev) {
    if (s.outcome != GameOutcome::InProgress) return rejectMove(ev, m, "Notice: Spider collation already complete.");
    if (m.kind == Move::Kind::ClickPile && m.srcPile == kSpStock) {
        if (applySpiderStock(s, ev)) return true;
        return rejectMove(ev, m, "Notice: Fill all empty columns before dealing from stock.");
    }
    if (!isValidSpiderTransfer(s, m)) {
        return rejectMove(ev, m, "Notice: Spider requires same-suit movable runs onto rank+1.");
    }
    const Card lead = s.piles[static_cast<std::size_t>(m.srcPile)].cards[static_cast<std::size_t>(m.cardIndex)];
    transferSlice(s, m.srcPile, static_cast<std::size_t>(m.cardIndex), m.dstPile, ev);
    flipTopIfFaceDown(s, m.srcPile, ev, 0);
    ++s.moves;
    s.score = std::max(0, s.score - 1);
    s.statusNote = "Shifted run led by " + lead.shortName() + ".";
    collectCompletedSpiderRun(s, m.dstPile, ev);
    return true;
}

void collectSpiderMovesFromCol(const GameState& s, int src, std::vector<Move>& out) {
    const auto& cards = s.piles[static_cast<std::size_t>(src)].cards;
    const int n = static_cast<int>(cards.size());
    for (int idx = 0; idx < n; ++idx) {
        if (!isSameSuitDescRun(cards, static_cast<std::size_t>(idx))) continue;
        for (int dst = kSpTabStart; dst <= kSpTabEnd; ++dst) {
            const Move m{Move::Kind::Transfer, src, idx, dst, 0};
            if (isValidSpiderTransfer(s, m)) out.push_back(m);
        }
    }
}

std::vector<Move> legalSpider(const GameState& s) {
    std::vector<Move> out;
    if (s.outcome != GameOutcome::InProgress) return out;
    if (canSpiderDealStock(s)) out.push_back({Move::Kind::ClickPile, kSpStock, -1, -1, 0});
    for (int c = kSpTabStart; c <= kSpTabEnd; ++c) collectSpiderMovesFromCol(s, c, out);
    return out;
}

bool splitsSameSuitPair(const std::vector<Card>& cards, int idx) noexcept {
    if (idx <= 0) return false;
    const Card prev = cards[static_cast<std::size_t>(idx - 1)];
    const Card cur = cards[static_cast<std::size_t>(idx)];
    return prev.faceUp() && prev.suit() == cur.suit() && prev.rankValue() == cur.rankValue() + 1;
}

int scoreSpiderHint(const GameState& s, const Move& m) noexcept {
    if (m.kind == Move::Kind::ClickPile) return 15;
    const auto& src = s.piles[static_cast<std::size_t>(m.srcPile)].cards;
    const auto& dst = s.piles[static_cast<std::size_t>(m.dstPile)].cards;
    const Card lead = src[static_cast<std::size_t>(m.cardIndex)];
    const bool splits = splitsSameSuitPair(src, m.cardIndex);
    if (dst.empty()) return (m.cardIndex == 0 || splits) ? -40 : 40;
    const bool sameSuitDst = (dst.back().suit() == lead.suit());
    if (sameSuitDst && !splits) return 90;
    if (m.cardIndex > 0 && !src[static_cast<std::size_t>(m.cardIndex - 1)].faceUp()) return 70;
    return splits ? -20 : 30;
}

std::optional<Move> hintSpider(const GameState& s) {
    const auto moves = legalSpider(s);
    std::optional<Move> best;
    int bestScore = -1000;
    for (const Move& m : moves) {
        const int sc = scoreSpiderHint(s, m);
        if (sc > bestScore) {
            bestScore = sc;
            best = m;
        }
    }
    return best;
}

std::optional<Move> findSpiderAutoMerge(const GameState& s) {
    for (int src = kSpTabStart; src <= kSpTabEnd; ++src) {
        const auto& sc = s.piles[static_cast<std::size_t>(src)].cards;
        if (sc.empty() || !isSameSuitDescRun(sc, 0)) continue;
        for (int dst = kSpTabStart; dst <= kSpTabEnd; ++dst) {
            if (src == dst) continue;
            const auto& dc = s.piles[static_cast<std::size_t>(dst)].cards;
            if (dc.empty()) continue;
            if (dc.back().suit() == sc[0].suit() && sc[0].rankValue() + 1 == dc.back().rankValue()) {
                return Move{Move::Kind::Transfer, src, 0, dst, 0};
            }
        }
    }
    return std::nullopt;
}

bool canAutoSpider(const GameState& s) {
    if (s.outcome != GameOutcome::InProgress || !s.piles[kSpStock].cards.empty()) return false;
    for (int c = kSpTabStart; c <= kSpTabEnd; ++c) {
        const auto& cards = s.piles[static_cast<std::size_t>(c)].cards;
        if (!cards.empty() && !isSameSuitDescRun(cards, 0)) return false;
    }
    return findSpiderAutoMerge(s).has_value();
}

bool stepAutoSpider(GameState& s, std::vector<GameEvent>& ev) {
    if (!canAutoSpider(s)) return false;
    const auto m = findSpiderAutoMerge(s);
    return m.has_value() && applySpider(s, *m, ev);
}

// -----------------------------------------------------------------------------
// GameId 6: Yukon (All 52 dealt; move any face-up card + stack atop it)
// Piles: 0..3 Foundations, 4..10 Tableau
// -----------------------------------------------------------------------------

constexpr int kYkFoundStart = 0;
constexpr int kYkFoundEnd = 3;
constexpr int kYkTabStart = 4;
constexpr int kYkTabEnd = 10;

void dealYukon(GameState& s, GameId id, std::uint32_t seed) {
    resetPatienceState(s, id, seed, "Unrestricted Group Sort",
                       "Yukon initialized. Move any face-up card plus all cards atop it onto alternating-color rank+1.");
    auto deck = makeStandardDeck(false, 0);
    s.rng.shuffle(deck);
    s.piles.reserve(11);
    for (int f = 0; f < 4; ++f) {
        s.piles.push_back(makePile(PileRole::Foundation, PileFan::Stacked,
                                   0.26f + static_cast<float>(f) * 0.16f, 0.13f, 0.0f, 0.0f,
                                   "Found. " + std::to_string(f + 1)));
    }
    std::size_t cursor = 0;
    for (int c = 0; c < 7; ++c) {
        Pile col = makePile(PileRole::Tableau, PileFan::Down,
                            0.10f + static_cast<float>(c) * 0.1333f, 0.31f, 0.0f, 0.028f,
                            "Col " + std::to_string(c + 1));
        const int faceDownCount = c;
        const int faceUpCount = (c == 0) ? 1 : 5;
        for (int k = 0; k < faceDownCount; ++k) col.cards.push_back(deck[cursor++].flipped(false));
        for (int k = 0; k < faceUpCount; ++k) col.cards.push_back(deck[cursor++].flipped(true));
        s.piles.push_back(std::move(col));
    }
}

bool isYukonMoveBounds(const Move& m) noexcept {
    if (m.kind != Move::Kind::Transfer || m.srcPile == m.dstPile) return false;
    return m.srcPile >= kYkTabStart && m.srcPile <= kYkTabEnd && m.dstPile >= 0 && m.dstPile <= kYkTabEnd;
}

bool isValidYukonMove(const GameState& s, const Move& m) noexcept {
    if (!isYukonMoveBounds(m)) return false;
    const auto& src = s.piles[static_cast<std::size_t>(m.srcPile)].cards;
    if (m.cardIndex < 0 || m.cardIndex >= static_cast<int>(src.size())) return false;
    const Card lead = src[static_cast<std::size_t>(m.cardIndex)];
    if (!lead.faceUp()) return false;
    if (m.dstPile <= kYkFoundEnd) {
        return (m.cardIndex == static_cast<int>(src.size()) - 1) &&
               canPlaceOnStdFoundation(s.piles[static_cast<std::size_t>(m.dstPile)], lead);
    }
    return canKlondikePlaceOnTab(s.piles[static_cast<std::size_t>(m.dstPile)], lead);
}

bool applyYukon(GameState& s, const Move& m, std::vector<GameEvent>& ev) {
    if (s.outcome != GameOutcome::InProgress) return rejectMove(ev, m, "Notice: Yukon procedure already complete.");
    if (!isValidYukonMove(s, m)) return rejectMove(ev, m, "Notice: Invalid Yukon transfer.");
    const Card lead = s.piles[static_cast<std::size_t>(m.srcPile)].cards[static_cast<std::size_t>(m.cardIndex)];
    transferSlice(s, m.srcPile, static_cast<std::size_t>(m.cardIndex), m.dstPile, ev);
    flipTopIfFaceDown(s, m.srcPile, ev, 5);
    ++s.moves;
    if (m.dstPile <= kYkFoundEnd) {
        s.score += 10;
        ev.push_back({GameEventKind::FoundationDeposit, lead.uid(), m.srcPile, m.dstPile,
                      s.piles[static_cast<std::size_t>(m.dstPile)].normX, 10, ""});
        s.statusNote = "Filed " + lead.shortName() + " onto Yukon foundation.";
    } else {
        s.statusNote = "Transferred group led by " + lead.shortName() + ".";
    }
    if (totalCardsInRange(s, kYkFoundStart, kYkFoundEnd) == 52u) {
        markVictory(s, m.dstPile, "All 52 Yukon items collated onto foundations.", ev);
    }
    return true;
}

void collectYukonMovesFromCol(const GameState& s, int src, std::vector<Move>& out) {
    const auto& cards = s.piles[static_cast<std::size_t>(src)].cards;
    const int n = static_cast<int>(cards.size());
    for (int idx = 0; idx < n; ++idx) {
        if (!cards[static_cast<std::size_t>(idx)].faceUp()) continue;
        for (int dst = 0; dst <= kYkTabEnd; ++dst) {
            const Move m{Move::Kind::Transfer, src, idx, dst, 0};
            if (isValidYukonMove(s, m)) out.push_back(m);
        }
    }
}

std::vector<Move> legalYukon(const GameState& s) {
    std::vector<Move> out;
    if (s.outcome != GameOutcome::InProgress) return out;
    for (int c = kYkTabStart; c <= kYkTabEnd; ++c) collectYukonMovesFromCol(s, c, out);
    return out;
}

int scoreYukonHint(const GameState& s, const Move& m) noexcept {
    const auto& src = s.piles[static_cast<std::size_t>(m.srcPile)].cards;
    const Card lead = src[static_cast<std::size_t>(m.cardIndex)];
    if (m.dstPile <= kYkFoundEnd) {
        return isSafeFoundationDeposit(s, kYkFoundStart, kYkFoundEnd, lead) ? 100 : 50;
    }
    if (m.cardIndex == 0 && s.piles[static_cast<std::size_t>(m.dstPile)].cards.empty()) return -60;
    if (m.cardIndex > 0 && !src[static_cast<std::size_t>(m.cardIndex - 1)].faceUp()) return 85;
    if (m.cardIndex > 0 && isAltColorDesc(lead, src[static_cast<std::size_t>(m.cardIndex - 1)])) return 10;
    return 45;
}

std::optional<Move> hintYukon(const GameState& s) {
    const auto moves = legalYukon(s);
    std::optional<Move> best;
    int bestScore = -1000;
    for (const Move& m : moves) {
        const int sc = scoreYukonHint(s, m);
        if (sc > bestScore) {
            bestScore = sc;
            best = m;
        }
    }
    return best;
}

bool canAutoYukon(const GameState& s) {
    if (s.outcome != GameOutcome::InProgress) return false;
    if (!allFaceUpInRange(s, kYkTabStart, kYkTabEnd)) return false;
    if (!allNonIncreasingRankInRange(s, kYkTabStart, kYkTabEnd)) return false;
    return findLowestStdAutoMove(s, kYkTabStart, kYkTabEnd, kYkFoundStart, kYkFoundEnd).has_value();
}

bool stepAutoYukon(GameState& s, std::vector<GameEvent>& ev) {
    if (!canAutoYukon(s)) return false;
    const auto m = findLowestStdAutoMove(s, kYkTabStart, kYkTabEnd, kYkFoundStart, kYkFoundEnd);
    return m.has_value() && applyYukon(s, *m, ev);
}

// -----------------------------------------------------------------------------
// GameId 7: TriPeaks (28-card 3-peak overlapping layout + Stock + Waste)
// Piles: 0..27 Peak Slots, 28 Stock, 29 Waste
// -----------------------------------------------------------------------------

constexpr int kTpPeaks = 28;
constexpr int kTpStock = 28;
constexpr int kTpWaste = 29;

constexpr std::array<std::pair<int, int>, 28> kTpChildren{{
    {3, 4},   {5, 6},   {7, 8},
    {9, 10},  {10, 11}, {12, 13}, {13, 14}, {15, 16}, {16, 17},
    {18, 19}, {19, 20}, {20, 21}, {21, 22}, {22, 23}, {23, 24}, {24, 25}, {25, 26}, {26, 27},
    {-1, -1}, {-1, -1}, {-1, -1}, {-1, -1}, {-1, -1},
    {-1, -1}, {-1, -1}, {-1, -1}, {-1, -1}, {-1, -1},
}};

constexpr std::array<std::pair<float, float>, 28> kTpCoords{{
    {0.230f, 0.17f}, {0.500f, 0.17f}, {0.770f, 0.17f},
    {0.185f, 0.28f}, {0.275f, 0.28f}, {0.455f, 0.28f}, {0.545f, 0.28f}, {0.725f, 0.28f}, {0.815f, 0.28f},
    {0.140f, 0.39f}, {0.230f, 0.39f}, {0.320f, 0.39f}, {0.410f, 0.39f}, {0.500f, 0.39f},
    {0.590f, 0.39f}, {0.680f, 0.39f}, {0.770f, 0.39f}, {0.860f, 0.39f},
    {0.095f, 0.50f}, {0.185f, 0.50f}, {0.275f, 0.50f}, {0.365f, 0.50f}, {0.455f, 0.50f},
    {0.545f, 0.50f}, {0.635f, 0.50f}, {0.725f, 0.50f}, {0.815f, 0.50f}, {0.905f, 0.50f},
}};

void dealTriPeaks(GameState& s, GameId id, std::uint32_t seed) {
    resetPatienceState(s, id, seed, "Triangular Clearance",
                       "TriPeaks initialized. Click exposed peak cards +/-1 rank (K<->A wrap) from Waste.");
    auto deck = makeStandardDeck(false, 0);
    s.rng.shuffle(deck);
    s.piles.reserve(30);
    for (int i = 0; i < kTpPeaks; ++i) {
        const auto [x, y] = kTpCoords[static_cast<std::size_t>(i)];
        Pile p = makePile(PileRole::Tableau, PileFan::Pyramid, x, y, 0.0f, 0.0f, "Peak " + std::to_string(i + 1));
        p.cards.push_back(deck[static_cast<std::size_t>(i)].flipped(i >= 18));
        s.piles.push_back(std::move(p));
    }
    Pile stock = makePile(PileRole::Stock, PileFan::Stacked, 0.38f, 0.78f, 0.0f, 0.0f, "Stock");
    for (std::size_t i = 28; i < 51; ++i) stock.cards.push_back(deck[i].flipped(false));
    s.piles.push_back(std::move(stock));
    Pile waste = makePile(PileRole::Waste, PileFan::Stacked, 0.62f, 0.78f, 0.0f, 0.0f, "Waste");
    waste.cards.push_back(deck[51].flipped(true));
    s.piles.push_back(std::move(waste));
}

bool isTriPeaksExposed(const GameState& s, int p) noexcept {
    if (p < 0 || p >= kTpPeaks || s.piles[static_cast<std::size_t>(p)].cards.empty()) return false;
    const auto [c0, c1] = kTpChildren[static_cast<std::size_t>(p)];
    const bool leftClear = (c0 < 0) || s.piles[static_cast<std::size_t>(c0)].cards.empty();
    const bool rightClear = (c1 < 0) || s.piles[static_cast<std::size_t>(c1)].cards.empty();
    return leftClear && rightClear;
}

void revealTriPeaksParents(GameState& s, std::vector<GameEvent>& ev) {
    for (int i = 0; i < 18; ++i) {
        auto& cards = s.piles[static_cast<std::size_t>(i)].cards;
        if (!cards.empty() && !cards.back().faceUp() && isTriPeaksExposed(s, i)) {
            flipTopIfFaceDown(s, i, ev, 0);
        }
    }
}

bool hasTriPeaksMove(const GameState& s) noexcept {
    if (!s.piles[kTpStock].cards.empty()) return true;
    const Card top = s.piles[kTpWaste].cards.back();
    for (int i = 0; i < kTpPeaks; ++i) {
        if (isTriPeaksExposed(s, i) && isAdjacentWrapRank(s.piles[static_cast<std::size_t>(i)].cards.back().rankValue(), top.rankValue())) {
            return true;
        }
    }
    return false;
}

void updateTriPeaksOutcome(GameState& s, std::vector<GameEvent>& ev) {
    if (totalCardsInRange(s, 0, kTpPeaks - 1) == 0u) {
        markVictory(s, kTpWaste, "All three inventory peaks cleared.", ev);
    } else if (!hasTriPeaksMove(s)) {
        markDefeat(s, "Stock depleted with no adjacent peak items remaining.", ev);
    }
}

int extractTriPeaksPeakIndex(const Move& m) noexcept {
    if (m.srcPile < 0 || m.srcPile >= kTpPeaks) return -1;
    if (m.cardIndex != -1 && m.cardIndex != 0) return -1;
    if (m.kind == Move::Kind::ClickPile || m.kind == Move::Kind::SelectCard) return m.srcPile;
    if (m.kind == Move::Kind::Transfer && m.dstPile == kTpWaste) return m.srcPile;
    return -1;
}

bool applyTriPeaks(GameState& s, const Move& m, std::vector<GameEvent>& ev) {
    if (s.outcome != GameOutcome::InProgress) return rejectMove(ev, m, "Notice: TriPeaks procedure concluded.");
    if (m.kind == Move::Kind::ClickPile && m.srcPile == kTpStock) {
        if (s.piles[kTpStock].cards.empty()) return rejectMove(ev, m, "Notice: Stock tray is empty.");
        drawStockToWaste(s, kTpStock, kTpWaste, 1, ev);
        s.extra[0] = 0;
        ++s.moves;
        s.statusNote = "Turned next stock item onto waste.";
        updateTriPeaksOutcome(s, ev);
        return true;
    }
    const int p = extractTriPeaksPeakIndex(m);
    if (p < 0 || !isTriPeaksExposed(s, p)) return rejectMove(ev, m, "Notice: Target card is covered or unavailable.");
    const Card c = s.piles[static_cast<std::size_t>(p)].cards.back();
    const Card w = s.piles[kTpWaste].cards.back();
    if (!isAdjacentWrapRank(c.rankValue(), w.rankValue())) {
        return rejectMove(ev, m, "Notice: Card must differ by +/-1 rank from Waste top.");
    }
    transferSlice(s, p, 0, kTpWaste, ev);
    ++s.extra[0];
    const int peakBonus = (p < 3) ? 100 : 0;
    s.score += 10 * s.extra[0] + peakBonus;
    ev.push_back({GameEventKind::FoundationDeposit, c.uid(), p, kTpWaste, s.piles[kTpWaste].normX, 10 * s.extra[0], ""});
    revealTriPeaksParents(s, ev);
    ++s.moves;
    s.statusNote = "Cleared " + c.shortName() + " (streak " + std::to_string(s.extra[0]) + ").";
    updateTriPeaksOutcome(s, ev);
    return true;
}

std::vector<Move> legalTriPeaks(const GameState& s) {
    std::vector<Move> out;
    if (s.outcome != GameOutcome::InProgress) return out;
    const Card w = s.piles[kTpWaste].cards.back();
    for (int i = 0; i < kTpPeaks; ++i) {
        if (!isTriPeaksExposed(s, i)) continue;
        const Card c = s.piles[static_cast<std::size_t>(i)].cards.back();
        if (isAdjacentWrapRank(c.rankValue(), w.rankValue())) {
            out.push_back({Move::Kind::Transfer, i, 0, kTpWaste, 0});
        }
    }
    if (!s.piles[kTpStock].cards.empty()) out.push_back({Move::Kind::ClickPile, kTpStock, -1, -1, 0});
    return out;
}

std::optional<Move> hintTriPeaks(const GameState& s) {
    const auto moves = legalTriPeaks(s);
    if (moves.empty()) return std::nullopt;
    return moves.front();
}

// -----------------------------------------------------------------------------
// GameId 8: Pyramid (28-card 7-row pyramid + Stock + Waste + Cleared Foundation)
// Piles: 0..27 Pyramid Slots, 28 Stock, 29 Waste, 30 Cleared Foundation
// -----------------------------------------------------------------------------

constexpr int kPySlots = 28;
constexpr int kPyStock = 28;
constexpr int kPyWaste = 29;
constexpr int kPyFound = 30;
constexpr int kPyMaxRecycles = 2;

constexpr std::array<std::pair<int, int>, 28> kPyChildren{{
    {1, 2},
    {3, 4},   {4, 5},
    {6, 7},   {7, 8},   {8, 9},
    {10, 11}, {11, 12}, {12, 13}, {13, 14},
    {15, 16}, {16, 17}, {17, 18}, {18, 19}, {19, 20},
    {21, 22}, {22, 23}, {23, 24}, {24, 25}, {25, 26}, {26, 27},
    {-1, -1}, {-1, -1}, {-1, -1}, {-1, -1}, {-1, -1}, {-1, -1}, {-1, -1},
}};

void dealPyramid(GameState& s, GameId id, std::uint32_t seed) {
    resetPatienceState(s, id, seed, "Base-13 Reconciliation",
                       "Pyramid initialized. Clear exposed Kings alone or pairs summing to 13.");
    s.extra[0] = -1;
    s.extra[1] = 0;
    auto deck = makeStandardDeck(false, 0);
    s.rng.shuffle(deck);
    s.piles.reserve(31);
    std::size_t idx = 0;
    for (int r = 0; r < 7; ++r) {
        for (int c = 0; c <= r; ++c) {
            const float x = 0.50f + (static_cast<float>(c) - static_cast<float>(r) * 0.5f) * 0.105f;
            const float y = 0.13f + static_cast<float>(r) * 0.088f;
            Pile p = makePile(PileRole::Tableau, PileFan::Pyramid, x, y, 0.0f, 0.0f, "Pyr " + std::to_string(idx + 1));
            p.cards.push_back(deck[idx++].flipped(true));
            s.piles.push_back(std::move(p));
        }
    }
    Pile stock = makePile(PileRole::Stock, PileFan::Stacked, 0.22f, 0.83f, 0.0f, 0.0f, "Stock");
    while (idx < deck.size()) stock.cards.push_back(deck[idx++].flipped(false));
    s.piles.push_back(std::move(stock));
    s.piles.push_back(makePile(PileRole::Waste, PileFan::Stacked, 0.38f, 0.83f, 0.0f, 0.0f, "Waste"));
    s.piles.push_back(makePile(PileRole::Foundation, PileFan::Stacked, 0.78f, 0.83f, 0.0f, 0.0f, "Cleared (13)"));
}

bool isPyramidExposed(const GameState& s, int p) noexcept {
    if (p == kPyWaste) return !s.piles[kPyWaste].cards.empty();
    if (p < 0 || p >= kPySlots || s.piles[static_cast<std::size_t>(p)].cards.empty()) return false;
    const auto [c0, c1] = kPyChildren[static_cast<std::size_t>(p)];
    const bool leftClear = (c0 < 0) || s.piles[static_cast<std::size_t>(c0)].cards.empty();
    const bool rightClear = (c1 < 0) || s.piles[static_cast<std::size_t>(c1)].cards.empty();
    return leftClear && rightClear;
}

bool canPyramidStockAdvance(const GameState& s) noexcept {
    if (!s.piles[kPyStock].cards.empty()) return true;
    return !s.piles[kPyWaste].cards.empty() && s.extra[1] < kPyMaxRecycles;
}

int findPyramidPartner(const GameState& s, int pileIdx) noexcept {
    const std::uint8_t r = s.piles[static_cast<std::size_t>(pileIdx)].cards.back().rankValue();
    for (int q = 0; q <= kPyWaste; ++q) {
        if (q == kPyStock || q == pileIdx || !isPyramidExposed(s, q)) continue;
        if (r + s.piles[static_cast<std::size_t>(q)].cards.back().rankValue() == 13u) return q;
    }
    return -1;
}

bool hasAnyPyramidAction(const GameState& s) noexcept {
    if (canPyramidStockAdvance(s)) return true;
    for (int p = 0; p <= kPyWaste; ++p) {
        if (p == kPyStock || !isPyramidExposed(s, p)) continue;
        if (s.piles[static_cast<std::size_t>(p)].cards.back().rankValue() == 13u) return true;
        if (findPyramidPartner(s, p) >= 0) return true;
    }
    return false;
}

void updatePyramidOutcome(GameState& s, std::vector<GameEvent>& ev) {
    if (totalCardsInRange(s, 0, kPySlots - 1) == 0u) {
        markVictory(s, kPyFound, "All 28 pyramid entries reconciled to Base-13.", ev);
    } else if (s.extra[0] < 0 && !hasAnyPyramidAction(s)) {
        markDefeat(s, "No remaining Base-13 pairs or stock passes.", ev);
    }
}

void clearPyramidSelection(GameState& s) noexcept {
    s.selected.fill(0);
    s.extra[0] = -1;
}

void depositPyramidCard(GameState& s, int p, int pts, std::vector<GameEvent>& ev) {
    auto& src = s.piles[static_cast<std::size_t>(p)];
    const Card c = src.cards.back();
    src.cards.pop_back();
    s.piles[kPyFound].cards.push_back(c);
    ev.push_back({GameEventKind::FoundationDeposit, c.uid(), p, kPyFound, s.piles[kPyFound].normX, pts, ""});
}

bool applyPyramidKing(GameState& s, int p, std::vector<GameEvent>& ev) {
    clearPyramidSelection(s);
    const Card c = s.piles[static_cast<std::size_t>(p)].cards.back();
    depositPyramidCard(s, p, 20, ev);
    s.score += 20;
    ++s.moves;
    s.statusNote = "Cleared King " + c.shortName() + " (Base-13 direct filing).";
    updatePyramidOutcome(s, ev);
    return true;
}

bool applyPyramidPair(GameState& s, int p1, int p2, std::vector<GameEvent>& ev) {
    const Card c1 = s.piles[static_cast<std::size_t>(p1)].cards.back();
    const Card c2 = s.piles[static_cast<std::size_t>(p2)].cards.back();
    clearPyramidSelection(s);
    depositPyramidCard(s, p1, 15, ev);
    depositPyramidCard(s, p2, 15, ev);
    s.score += 30;
    ++s.moves;
    s.statusNote = "Reconciled pair " + c1.shortName() + " + " + c2.shortName() + " = 13.";
    updatePyramidOutcome(s, ev);
    return true;
}

bool applyPyramidStock(GameState& s, std::vector<GameEvent>& ev) {
    if (!canPyramidStockAdvance(s)) return false;
    clearPyramidSelection(s);
    if (!s.piles[kPyStock].cards.empty()) {
        drawStockToWaste(s, kPyStock, kPyWaste, 1, ev);
        s.statusNote = "Turned stock card to Waste.";
    } else {
        recycleWasteToStock(s, kPyStock, kPyWaste, ev);
        ++s.extra[1];
        s.statusNote = "Recycled Waste to Stock (pass " + std::to_string(s.extra[1] + 1) + "/3).";
    }
    ++s.moves;
    updatePyramidOutcome(s, ev);
    return true;
}

bool applyPyramidClick(GameState& s, int p, std::vector<GameEvent>& ev) {
    if (!isPyramidExposed(s, p)) return false;
    const Card c = s.piles[static_cast<std::size_t>(p)].cards.back();
    if (s.extra[0] < 0) {
        if (c.rankValue() == 13u) return applyPyramidKing(s, p, ev);
        s.selected.fill(0);
        s.selected[c.uid()] = 1;
        s.extra[0] = p;
        s.statusNote = "Selected " + c.shortName() + ". Pick an exposed rank-" +
                       std::to_string(13 - c.rankValue()) + " partner.";
        ev.push_back({GameEventKind::PhaseChanged, c.uid(), p, p,
                      s.piles[static_cast<std::size_t>(p)].normX, 0, s.statusNote});
        return true;
    }
    if (p == s.extra[0]) {
        clearPyramidSelection(s);
        s.statusNote = "Selection cancelled.";
        ev.push_back({GameEventKind::PhaseChanged, c.uid(), p, p,
                      s.piles[static_cast<std::size_t>(p)].normX, 0, s.statusNote});
        return true;
    }
    const Card sel = s.piles[static_cast<std::size_t>(s.extra[0])].cards.back();
    if (sel.rankValue() + c.rankValue() != 13u) return false;
    return applyPyramidPair(s, s.extra[0], p, ev);
}

bool applyPyramidTransfer(GameState& s, const Move& m, std::vector<GameEvent>& ev) {
    if (!isPyramidExposed(s, m.srcPile)) return false;
    const Card c1 = s.piles[static_cast<std::size_t>(m.srcPile)].cards.back();
    if (m.dstPile == kPyFound && c1.rankValue() == 13u) return applyPyramidKing(s, m.srcPile, ev);
    if (m.dstPile == m.srcPile || !isPyramidExposed(s, m.dstPile)) return false;
    const Card c2 = s.piles[static_cast<std::size_t>(m.dstPile)].cards.back();
    if (c1.rankValue() + c2.rankValue() != 13u) return false;
    return applyPyramidPair(s, m.srcPile, m.dstPile, ev);
}

bool applyPyramid(GameState& s, const Move& m, std::vector<GameEvent>& ev) {
    if (s.outcome != GameOutcome::InProgress) return rejectMove(ev, m, "Notice: Pyramid audit concluded.");
    if (m.kind == Move::Kind::ClickPile && m.srcPile == kPyStock) {
        if (applyPyramidStock(s, ev)) return true;
        return rejectMove(ev, m, "Notice: Stock passes exhausted.");
    }
    if (m.kind == Move::Kind::ClickPile || m.kind == Move::Kind::SelectCard) {
        if (applyPyramidClick(s, m.srcPile, ev)) return true;
        return rejectMove(ev, m, "Notice: Cards must be exposed and sum to 13.");
    }
    if (m.kind == Move::Kind::Transfer && applyPyramidTransfer(s, m, ev)) return true;
    return rejectMove(ev, m, "Notice: Invalid Pyramid pair or King filing.");
}

std::vector<Move> legalPyramidSelected(const GameState& s, int sel) {
    std::vector<Move> out;
    const std::uint8_t r = s.piles[static_cast<std::size_t>(sel)].cards.back().rankValue();
    for (int q = 0; q <= kPyWaste; ++q) {
        if (q == kPyStock || q == sel || !isPyramidExposed(s, q)) continue;
        const auto& cards = s.piles[static_cast<std::size_t>(q)].cards;
        if (r + cards.back().rankValue() == 13u) {
            out.push_back({Move::Kind::ClickPile, q, static_cast<int>(cards.size()) - 1, -1, 0});
        }
    }
    if (out.empty()) {
        const int topIdx = static_cast<int>(s.piles[static_cast<std::size_t>(sel)].cards.size()) - 1;
        out.push_back({Move::Kind::ClickPile, sel, topIdx, -1, 0});
    }
    return out;
}

std::vector<Move> legalPyramid(const GameState& s) {
    std::vector<Move> out;
    if (s.outcome != GameOutcome::InProgress) return out;
    if (s.extra[0] >= 0) return legalPyramidSelected(s, s.extra[0]);
    for (int p = 0; p <= kPyWaste; ++p) {
        if (p == kPyStock || !isPyramidExposed(s, p)) continue;
        const auto& cards = s.piles[static_cast<std::size_t>(p)].cards;
        if (cards.back().rankValue() == 13u || findPyramidPartner(s, p) >= 0) {
            out.push_back({Move::Kind::ClickPile, p, static_cast<int>(cards.size()) - 1, -1, 0});
        }
    }
    if (canPyramidStockAdvance(s)) out.push_back({Move::Kind::ClickPile, kPyStock, -1, -1, 0});
    return out;
}

std::optional<Move> hintPyramid(const GameState& s) {
    const auto moves = legalPyramid(s);
    if (moves.empty()) return std::nullopt;
    return moves.front();
}

// -----------------------------------------------------------------------------
// GameId 9: Golf (7 cols x 5 face-up + Stock + Waste, +/-1 rank wrap)
// Piles: 0..6 Tableau Columns, 7 Stock, 8 Waste
// -----------------------------------------------------------------------------

constexpr int kGfCols = 7;
constexpr int kGfStock = 7;
constexpr int kGfWaste = 8;

void dealGolf(GameState& s, GameId id, std::uint32_t seed) {
    resetPatienceState(s, id, seed, "Deviation Ledger",
                       "Golf initialized. Move bottom column cards +/-1 rank (K<->A wrap) onto Waste.");
    auto deck = makeStandardDeck(false, 0);
    s.rng.shuffle(deck);
    s.piles.reserve(9);
    std::size_t cursor = 0;
    for (int c = 0; c < kGfCols; ++c) {
        Pile col = makePile(PileRole::Tableau, PileFan::Down,
                            0.11f + static_cast<float>(c) * 0.13f, 0.14f, 0.0f, 0.048f,
                            "Col " + std::to_string(c + 1));
        for (int k = 0; k < 5; ++k) col.cards.push_back(deck[cursor++].flipped(true));
        s.piles.push_back(std::move(col));
    }
    Pile stock = makePile(PileRole::Stock, PileFan::Stacked, 0.38f, 0.78f, 0.0f, 0.0f, "Stock");
    while (cursor < 51u) stock.cards.push_back(deck[cursor++].flipped(false));
    s.piles.push_back(std::move(stock));
    Pile waste = makePile(PileRole::Waste, PileFan::Stacked, 0.62f, 0.78f, 0.0f, 0.0f, "Waste");
    waste.cards.push_back(deck[51].flipped(true));
    s.piles.push_back(std::move(waste));
}

bool hasGolfMove(const GameState& s) noexcept {
    if (!s.piles[kGfStock].cards.empty()) return true;
    const Card w = s.piles[kGfWaste].cards.back();
    for (int c = 0; c < kGfCols; ++c) {
        const auto& cards = s.piles[static_cast<std::size_t>(c)].cards;
        if (!cards.empty() && isAdjacentWrapRank(cards.back().rankValue(), w.rankValue())) return true;
    }
    return false;
}

void updateGolfOutcome(GameState& s, std::vector<GameEvent>& ev) {
    if (totalCardsInRange(s, 0, kGfCols - 1) == 0u) {
        markVictory(s, kGfWaste, "All 35 Golf column entries cleared.", ev);
    } else if (!hasGolfMove(s)) {
        markDefeat(s, "Golf stock depleted with remaining column items.", ev);
    }
}

int extractGolfCol(const GameState& s, const Move& m) noexcept {
    if (m.srcPile < 0 || m.srcPile >= kGfCols) return -1;
    const auto& cards = s.piles[static_cast<std::size_t>(m.srcPile)].cards;
    if (cards.empty()) return -1;
    const int topIdx = static_cast<int>(cards.size()) - 1;
    if (m.cardIndex != -1 && m.cardIndex != topIdx) return -1;
    if (m.kind == Move::Kind::ClickPile || m.kind == Move::Kind::SelectCard) return m.srcPile;
    return (m.kind == Move::Kind::Transfer && m.dstPile == kGfWaste) ? m.srcPile : -1;
}

bool applyGolf(GameState& s, const Move& m, std::vector<GameEvent>& ev) {
    if (s.outcome != GameOutcome::InProgress) return rejectMove(ev, m, "Notice: Golf ledger concluded.");
    if (m.kind == Move::Kind::ClickPile && m.srcPile == kGfStock) {
        if (s.piles[kGfStock].cards.empty()) return rejectMove(ev, m, "Notice: Stock is empty.");
        drawStockToWaste(s, kGfStock, kGfWaste, 1, ev);
        s.extra[0] = 0;
        ++s.moves;
        s.statusNote = "Turned next Golf stock card onto Waste.";
        updateGolfOutcome(s, ev);
        return true;
    }
    const int col = extractGolfCol(s, m);
    if (col < 0) return rejectMove(ev, m, "Notice: Select the bottom card of a non-empty column.");
    auto& src = s.piles[static_cast<std::size_t>(col)].cards;
    const Card c = src.back();
    const Card w = s.piles[kGfWaste].cards.back();
    if (!isAdjacentWrapRank(c.rankValue(), w.rankValue())) {
        return rejectMove(ev, m, "Notice: Card must be +/-1 rank from Waste top.");
    }
    transferSlice(s, col, src.size() - 1u, kGfWaste, ev);
    ++s.extra[0];
    s.score += 10 + 5 * (s.extra[0] - 1);
    ev.push_back({GameEventKind::FoundationDeposit, c.uid(), col, kGfWaste, s.piles[kGfWaste].normX, 10, ""});
    ++s.moves;
    s.statusNote = "Cleared " + c.shortName() + " from Col " + std::to_string(col + 1) + ".";
    updateGolfOutcome(s, ev);
    return true;
}

std::vector<Move> legalGolf(const GameState& s) {
    std::vector<Move> out;
    if (s.outcome != GameOutcome::InProgress) return out;
    const Card w = s.piles[kGfWaste].cards.back();
    for (int c = 0; c < kGfCols; ++c) {
        const auto& cards = s.piles[static_cast<std::size_t>(c)].cards;
        if (!cards.empty() && isAdjacentWrapRank(cards.back().rankValue(), w.rankValue())) {
            out.push_back({Move::Kind::Transfer, c, static_cast<int>(cards.size()) - 1, kGfWaste, 0});
        }
    }
    if (!s.piles[kGfStock].cards.empty()) out.push_back({Move::Kind::ClickPile, kGfStock, -1, -1, 0});
    return out;
}

std::optional<Move> hintGolf(const GameState& s) {
    const auto moves = legalGolf(s);
    std::optional<Move> best;
    std::size_t bestSize = 0;
    for (const Move& m : moves) {
        if (m.kind == Move::Kind::Transfer) {
            const std::size_t sz = s.piles[static_cast<std::size_t>(m.srcPile)].cards.size();
            if (sz > bestSize) {
                bestSize = sz;
                best = m;
            }
        } else if (!best.has_value()) {
            best = m;
        }
    }
    return best;
}

// -----------------------------------------------------------------------------
// GameId 10: Forty Thieves (104 cards, 10x4 face-up, 8 Foundations, single-card same-suit)
// Piles: 0 Stock, 1 Waste, 2..9 Foundations, 10..19 Tableau
// -----------------------------------------------------------------------------

constexpr int kFtStock = 0;
constexpr int kFtWaste = 1;
constexpr int kFtFoundStart = 2;
constexpr int kFtFoundEnd = 9;
constexpr int kFtTabStart = 10;
constexpr int kFtTabEnd = 19;

void dealFortyThieves(GameState& s, GameId id, std::uint32_t seed) {
    resetPatienceState(s, id, seed, "Double-Deck Clerical Transfer",
                       "Forty Thieves initialized (104 items). Move single top cards descending in suit; any card on empty column.");
    auto deck = makeStandardDeck(false, 0);
    auto deck2 = makeStandardDeck(false, 1);
    deck.insert(deck.end(), deck2.begin(), deck2.end());
    s.rng.shuffle(deck);
    s.piles.reserve(20);
    s.piles.push_back(makePile(PileRole::Stock, PileFan::Stacked, 0.07f, 0.13f, 0.0f, 0.0f, "Stock"));
    s.piles.push_back(makePile(PileRole::Waste, PileFan::Stacked, 0.16f, 0.13f, 0.0f, 0.0f, "Waste"));
    for (int f = 0; f < 8; ++f) {
        s.piles.push_back(makePile(PileRole::Foundation, PileFan::Stacked,
                                   0.27f + static_cast<float>(f) * 0.092f, 0.13f, 0.0f, 0.0f,
                                   "F" + std::to_string(f + 1)));
    }
    std::size_t cursor = 0;
    for (int c = 0; c < 10; ++c) {
        Pile col = makePile(PileRole::Tableau, PileFan::Down,
                            0.07f + static_cast<float>(c) * 0.0955f, 0.31f, 0.0f, 0.026f,
                            "Col " + std::to_string(c + 1));
        for (int k = 0; k < 4; ++k) col.cards.push_back(deck[cursor++].flipped(true));
        s.piles.push_back(std::move(col));
    }
    while (cursor < deck.size()) s.piles[kFtStock].cards.push_back(deck[cursor++].flipped(false));
}

bool isFortyThievesBounds(const Move& m) noexcept {
    if (m.kind != Move::Kind::Transfer || m.srcPile == m.dstPile) return false;
    const bool validSrc = (m.srcPile == kFtWaste) || (m.srcPile >= kFtTabStart && m.srcPile <= kFtTabEnd);
    return validSrc && m.dstPile >= kFtFoundStart && m.dstPile <= kFtTabEnd;
}

bool isValidFortyThievesMove(const GameState& s, const Move& m) noexcept {
    if (!isFortyThievesBounds(m)) return false;
    const auto& src = s.piles[static_cast<std::size_t>(m.srcPile)].cards;
    if (src.empty() || m.cardIndex != static_cast<int>(src.size()) - 1) return false;
    const Card c = src.back();
    if (m.dstPile <= kFtFoundEnd) return canPlaceOnStdFoundation(s.piles[static_cast<std::size_t>(m.dstPile)], c);
    const auto& dst = s.piles[static_cast<std::size_t>(m.dstPile)].cards;
    return dst.empty() || (dst.back().suit() == c.suit() && c.rankValue() + 1 == dst.back().rankValue());
}

bool applyFortyThieves(GameState& s, const Move& m, std::vector<GameEvent>& ev) {
    if (s.outcome != GameOutcome::InProgress) return rejectMove(ev, m, "Notice: Forty Thieves already concluded.");
    if (m.kind == Move::Kind::ClickPile && m.srcPile == kFtStock) {
        if (s.piles[kFtStock].cards.empty()) return rejectMove(ev, m, "Notice: Forty Thieves allows a single stock pass.");
        drawStockToWaste(s, kFtStock, kFtWaste, 1, ev);
        ++s.moves;
        s.statusNote = "Drew next card from double-deck stock.";
        return true;
    }
    if (!isValidFortyThievesMove(s, m)) {
        return rejectMove(ev, m, "Notice: Move single top cards descending in suit (or any card to empty column).");
    }
    const Card c = s.piles[static_cast<std::size_t>(m.srcPile)].cards.back();
    transferSlice(s, m.srcPile, static_cast<std::size_t>(m.cardIndex), m.dstPile, ev);
    ++s.moves;
    if (m.dstPile <= kFtFoundEnd) {
        s.score += 10;
        ev.push_back({GameEventKind::FoundationDeposit, c.uid(), m.srcPile, m.dstPile,
                      s.piles[static_cast<std::size_t>(m.dstPile)].normX, 10, ""});
        s.statusNote = "Filed " + c.shortName() + " onto foundation.";
    } else {
        s.statusNote = "Transferred " + c.shortName() + " to tableau.";
    }
    if (totalCardsInRange(s, kFtFoundStart, kFtFoundEnd) == 104u) {
        markVictory(s, m.dstPile, "All 104 Forty Thieves items archived.", ev);
    }
    return true;
}

void collectFtFromPile(const GameState& s, int src, std::vector<Move>& out) {
    const auto& cards = s.piles[static_cast<std::size_t>(src)].cards;
    if (cards.empty()) return;
    const int topIdx = static_cast<int>(cards.size()) - 1;
    for (int dst = kFtFoundStart; dst <= kFtTabEnd; ++dst) {
        const Move m{Move::Kind::Transfer, src, topIdx, dst, 0};
        if (isValidFortyThievesMove(s, m)) out.push_back(m);
    }
}

std::vector<Move> legalFortyThieves(const GameState& s) {
    std::vector<Move> out;
    if (s.outcome != GameOutcome::InProgress) return out;
    if (!s.piles[kFtStock].cards.empty()) out.push_back({Move::Kind::ClickPile, kFtStock, -1, -1, 0});
    collectFtFromPile(s, kFtWaste, out);
    for (int c = kFtTabStart; c <= kFtTabEnd; ++c) collectFtFromPile(s, c, out);
    return out;
}

int scoreFtHint(const GameState& s, const Move& m) noexcept {
    if (m.kind == Move::Kind::ClickPile) return 20;
    if (m.dstPile <= kFtFoundEnd) return 100;
    const auto& src = s.piles[static_cast<std::size_t>(m.srcPile)].cards;
    const auto& dst = s.piles[static_cast<std::size_t>(m.dstPile)].cards;
    if (dst.empty()) return (m.srcPile == kFtWaste) ? 45 : (src.size() > 1u ? 15 : -50);
    if (m.srcPile == kFtWaste) return 70;
    if (src.size() >= 2u && src[src.size() - 2u].suit() == src.back().suit() &&
        src.back().rankValue() + 1 == src[src.size() - 2u].rankValue()) {
        return 5;
    }
    return 60;
}

std::optional<Move> hintFortyThieves(const GameState& s) {
    const auto moves = legalFortyThieves(s);
    std::optional<Move> best;
    int bestScore = -1000;
    for (const Move& m : moves) {
        const int sc = scoreFtHint(s, m);
        if (sc > bestScore) {
            bestScore = sc;
            best = m;
        }
    }
    return best;
}

bool canAutoFortyThieves(const GameState& s) {
    if (s.outcome != GameOutcome::InProgress) return false;
    if (!s.piles[kFtStock].cards.empty() || !s.piles[kFtWaste].cards.empty()) return false;
    if (!allNonIncreasingRankInRange(s, kFtTabStart, kFtTabEnd)) return false;
    return findLowestStdAutoMove(s, kFtTabStart, kFtTabEnd, kFtFoundStart, kFtFoundEnd).has_value();
}

bool stepAutoFortyThieves(GameState& s, std::vector<GameEvent>& ev) {
    if (!canAutoFortyThieves(s)) return false;
    const auto m = findLowestStdAutoMove(s, kFtTabStart, kFtTabEnd, kFtFoundStart, kFtFoundEnd);
    return m.has_value() && applyFortyThieves(s, *m, ev);
}

// -----------------------------------------------------------------------------
// GameId 11: Canfield (13-card Reserve auto-fill, 4 wrapping Tableau, 4 base-rank Foundations, Draw 3)
// Piles: 0 Reserve, 1 Stock, 2 Waste, 3..6 Foundations, 7..10 Tableau
// -----------------------------------------------------------------------------

constexpr int kCfReserve = 0;
constexpr int kCfStock = 1;
constexpr int kCfWaste = 2;
constexpr int kCfFoundStart = 3;
constexpr int kCfFoundEnd = 6;
constexpr int kCfTabStart = 7;
constexpr int kCfTabEnd = 10;

void dealCanfield(GameState& s, GameId id, std::uint32_t seed) {
    resetPatienceState(s, id, seed, "Reserve Audit", "");
    auto deck = makeStandardDeck(false, 0);
    s.rng.shuffle(deck);
    s.piles.reserve(11);
    Pile reserve = makePile(PileRole::Reserve, PileFan::Stacked, 0.10f, 0.36f, 0.0f, 0.0f, "Reserve (13)");
    std::size_t cursor = 0;
    for (int i = 0; i < 13; ++i) reserve.cards.push_back(deck[cursor++].flipped(i == 12));
    s.piles.push_back(std::move(reserve));
    s.piles.push_back(makePile(PileRole::Stock, PileFan::Stacked, 0.10f, 0.14f, 0.0f, 0.0f, "Stock"));
    s.piles.push_back(makePile(PileRole::Waste, PileFan::Right, 0.23f, 0.14f, 0.025f, 0.0f, "Waste"));
    const Card baseCard = deck[cursor++].flipped(true);
    s.extra[0] = baseCard.rankValue();
    for (int f = 0; f < 4; ++f) {
        Pile fp = makePile(PileRole::Foundation, PileFan::Stacked,
                           0.48f + static_cast<float>(f) * 0.13f, 0.14f, 0.0f, 0.0f,
                           "Found. " + std::to_string(f + 1));
        if (f == 0) fp.cards.push_back(baseCard);
        s.piles.push_back(std::move(fp));
    }
    for (int c = 0; c < 4; ++c) {
        Pile col = makePile(PileRole::Tableau, PileFan::Down,
                            0.48f + static_cast<float>(c) * 0.13f, 0.36f, 0.0f, 0.032f,
                            "Col " + std::to_string(c + 1));
        col.cards.push_back(deck[cursor++].flipped(true));
        s.piles.push_back(std::move(col));
    }
    while (cursor < deck.size()) s.piles[kCfStock].cards.push_back(deck[cursor++].flipped(false));
    s.statusNote = "Canfield initialized. Base foundation rank: " + baseCard.shortName() +
                   ". Build foundations up wrapping; exhaust the 13-card reserve.";
}

bool canPlaceCanfieldFoundation(const GameState& s, const Pile& found, Card c) noexcept {
    if (found.cards.empty()) return c.rankValue() == static_cast<std::uint8_t>(s.extra[0]);
    if (found.cards.size() >= 13u) return false;
    const Card top = found.cards.back();
    return top.suit() == c.suit() && c.rankValue() == wrapRankUp(top.rankValue());
}

bool isCanfieldWrapDesc(Card lower, Card upper) noexcept {
    return lower.isRed() != upper.isRed() && lower.rankValue() == wrapRankDown(upper.rankValue());
}

bool isCanfieldWrapRun(const std::vector<Card>& cards, std::size_t start) noexcept {
    if (start >= cards.size() || !cards[start].faceUp()) return false;
    for (std::size_t i = start + 1; i < cards.size(); ++i) {
        if (!cards[i].faceUp() || !isCanfieldWrapDesc(cards[i], cards[i - 1])) return false;
    }
    return true;
}

bool isCanfieldBoundsValid(const Move& m) noexcept {
    if (m.kind != Move::Kind::Transfer || m.srcPile == m.dstPile) return false;
    const bool validSrc = (m.srcPile == kCfReserve) || (m.srcPile == kCfWaste) ||
                          (m.srcPile >= kCfTabStart && m.srcPile <= kCfTabEnd);
    return validSrc && m.dstPile >= kCfFoundStart && m.dstPile <= kCfTabEnd;
}

bool isCanfieldSrcSliceValid(const GameState& s, const Move& m) noexcept {
    const auto& src = s.piles[static_cast<std::size_t>(m.srcPile)].cards;
    const int topIdx = static_cast<int>(src.size()) - 1;
    if (m.cardIndex < 0 || m.cardIndex > topIdx) return false;
    if ((m.srcPile < kCfTabStart || m.dstPile <= kCfFoundEnd) && m.cardIndex != topIdx) return false;
    return isCanfieldWrapRun(src, static_cast<std::size_t>(m.cardIndex));
}

bool isValidCanfieldMove(const GameState& s, const Move& m) noexcept {
    if (!isCanfieldBoundsValid(m) || !isCanfieldSrcSliceValid(s, m)) return false;
    const Card lead = s.piles[static_cast<std::size_t>(m.srcPile)].cards[static_cast<std::size_t>(m.cardIndex)];
    if (m.dstPile <= kCfFoundEnd) return canPlaceCanfieldFoundation(s, s.piles[static_cast<std::size_t>(m.dstPile)], lead);
    const auto& dst = s.piles[static_cast<std::size_t>(m.dstPile)].cards;
    return dst.empty() ? s.piles[kCfReserve].cards.empty() : isCanfieldWrapDesc(lead, dst.back());
}

void autoFillCanfieldFromReserve(GameState& s, std::vector<GameEvent>& ev) {
    for (int c = kCfTabStart; c <= kCfTabEnd; ++c) {
        if (!s.piles[static_cast<std::size_t>(c)].cards.empty()) continue;
        if (s.piles[kCfReserve].cards.empty()) break;
        const std::size_t topIdx = s.piles[kCfReserve].cards.size() - 1u;
        transferSlice(s, kCfReserve, topIdx, c, ev);
        flipTopIfFaceDown(s, kCfReserve, ev, 0);
    }
}

bool applyCanfieldStock(GameState& s, std::vector<GameEvent>& ev) {
    if (!s.piles[kCfStock].cards.empty()) {
        drawStockToWaste(s, kCfStock, kCfWaste, 3, ev);
        ++s.moves;
        s.statusNote = "Drew up to 3 items from Canfield stock.";
        return true;
    }
    if (s.piles[kCfWaste].cards.empty()) return false;
    recycleWasteToStock(s, kCfStock, kCfWaste, ev);
    ++s.moves;
    s.statusNote = "Recycled Canfield waste tray to stock.";
    return true;
}

bool applyCanfield(GameState& s, const Move& m, std::vector<GameEvent>& ev) {
    if (s.outcome != GameOutcome::InProgress) return rejectMove(ev, m, "Notice: Canfield audit concluded.");
    if (m.kind == Move::Kind::ClickPile && m.srcPile == kCfStock) {
        if (applyCanfieldStock(s, ev)) return true;
        return rejectMove(ev, m, "Notice: Stock and waste are empty.");
    }
    if (!isValidCanfieldMove(s, m)) return rejectMove(ev, m, "Notice: Placement violates Canfield wrapping rules.");
    const Card lead = s.piles[static_cast<std::size_t>(m.srcPile)].cards[static_cast<std::size_t>(m.cardIndex)];
    transferSlice(s, m.srcPile, static_cast<std::size_t>(m.cardIndex), m.dstPile, ev);
    if (m.srcPile == kCfReserve) flipTopIfFaceDown(s, kCfReserve, ev, 0);
    autoFillCanfieldFromReserve(s, ev);
    ++s.moves;
    if (m.dstPile <= kCfFoundEnd) {
        s.score += 10;
        ev.push_back({GameEventKind::FoundationDeposit, lead.uid(), m.srcPile, m.dstPile,
                      s.piles[static_cast<std::size_t>(m.dstPile)].normX, 10, ""});
        s.statusNote = "Filed " + lead.shortName() + " onto Canfield foundation.";
    } else {
        s.statusNote = "Moved " + lead.shortName() + " in Canfield tableau.";
    }
    if (totalCardsInRange(s, kCfFoundStart, kCfFoundEnd) == 52u) {
        markVictory(s, m.dstPile, "All 52 Canfield entries reconciled from reserve and stock.", ev);
    }
    return true;
}

void collectCanfieldSingle(const GameState& s, int src, std::vector<Move>& out) {
    const auto& cards = s.piles[static_cast<std::size_t>(src)].cards;
    if (cards.empty()) return;
    const int topIdx = static_cast<int>(cards.size()) - 1;
    for (int dst = kCfFoundStart; dst <= kCfTabEnd; ++dst) {
        const Move m{Move::Kind::Transfer, src, topIdx, dst, 0};
        if (isValidCanfieldMove(s, m)) out.push_back(m);
    }
}

void collectCanfieldTab(const GameState& s, int src, std::vector<Move>& out) {
    const auto& cards = s.piles[static_cast<std::size_t>(src)].cards;
    const int n = static_cast<int>(cards.size());
    for (int idx = 0; idx < n; ++idx) {
        for (int dst = kCfFoundStart; dst <= kCfTabEnd; ++dst) {
            const Move m{Move::Kind::Transfer, src, idx, dst, 0};
            if (isValidCanfieldMove(s, m)) out.push_back(m);
        }
    }
}

std::vector<Move> legalCanfield(const GameState& s) {
    std::vector<Move> out;
    if (s.outcome != GameOutcome::InProgress) return out;
    if (!s.piles[kCfStock].cards.empty() || !s.piles[kCfWaste].cards.empty()) {
        out.push_back({Move::Kind::ClickPile, kCfStock, -1, -1, 0});
    }
    collectCanfieldSingle(s, kCfReserve, out);
    collectCanfieldSingle(s, kCfWaste, out);
    for (int c = kCfTabStart; c <= kCfTabEnd; ++c) collectCanfieldTab(s, c, out);
    return out;
}

int scoreCanfieldHint(const GameState& s, const Move& m) noexcept {
    if (m.kind == Move::Kind::ClickPile) return 20;
    if (m.dstPile <= kCfFoundEnd) return (m.srcPile == kCfReserve) ? 110 : 95;
    if (m.srcPile == kCfReserve) return 85;
    if (m.srcPile == kCfWaste) return 60;
    if (m.cardIndex == 0 && !s.piles[static_cast<std::size_t>(m.dstPile)].cards.empty()) return 75;
    return 15;
}

std::optional<Move> hintCanfield(const GameState& s) {
    const auto moves = legalCanfield(s);
    std::optional<Move> best;
    int bestScore = -1000;
    for (const Move& m : moves) {
        const int sc = scoreCanfieldHint(s, m);
        if (sc > bestScore) {
            bestScore = sc;
            best = m;
        }
    }
    return best;
}

int canfieldWrapDist(const GameState& s, Card c) noexcept {
    return (static_cast<int>(c.rankValue()) - s.extra[0] + 13) % 13;
}

std::optional<Move> findLowestCanfieldAutoMove(const GameState& s) {
    std::optional<Move> best;
    int bestDist = 99;
    for (int c = kCfTabStart; c <= kCfTabEnd; ++c) {
        const auto& cards = s.piles[static_cast<std::size_t>(c)].cards;
        if (cards.empty()) continue;
        for (int f = kCfFoundStart; f <= kCfFoundEnd; ++f) {
            if (!canPlaceCanfieldFoundation(s, s.piles[static_cast<std::size_t>(f)], cards.back())) continue;
            const int d = canfieldWrapDist(s, cards.back());
            if (d < bestDist) {
                bestDist = d;
                best = Move{Move::Kind::Transfer, c, static_cast<int>(cards.size()) - 1, f, 0};
            }
        }
    }
    return best;
}

bool canAutoCanfield(const GameState& s) {
    if (s.outcome != GameOutcome::InProgress) return false;
    if (!s.piles[kCfReserve].cards.empty() || !s.piles[kCfStock].cards.empty() || !s.piles[kCfWaste].cards.empty()) {
        return false;
    }
    for (int c = kCfTabStart; c <= kCfTabEnd; ++c) {
        const auto& cards = s.piles[static_cast<std::size_t>(c)].cards;
        for (std::size_t k = 1; k < cards.size(); ++k) {
            if (canfieldWrapDist(s, cards[k]) > canfieldWrapDist(s, cards[k - 1])) return false;
        }
    }
    return findLowestCanfieldAutoMove(s).has_value();
}

bool stepAutoCanfield(GameState& s, std::vector<GameEvent>& ev) {
    if (!canAutoCanfield(s)) return false;
    const auto m = findLowestCanfieldAutoMove(s);
    return m.has_value() && applyCanfield(s, *m, ev);
}

// -----------------------------------------------------------------------------
// GameId 12: Aces Up (4 Tableau + Stock deals 4 + Discard; Ace High)
// Piles: 0 Stock, 1..4 Tableau, 5 Discard
// -----------------------------------------------------------------------------

constexpr int kAuStock = 0;
constexpr int kAuTabStart = 1;
constexpr int kAuTabEnd = 4;
constexpr int kAuDiscard = 5;

int acesUpRank(Card c) noexcept { return (c.rankValue() == 1u) ? 14 : static_cast<int>(c.rankValue()); }

void dealAcesUp(GameState& s, GameId id, std::uint32_t seed) {
    resetPatienceState(s, id, seed, "Rank Elimination",
                       "Aces Up initialized. Discard any top card beaten by a higher same-suit top card (Ace high).");
    auto deck = makeStandardDeck(false, 0);
    s.rng.shuffle(deck);
    s.piles.reserve(6);
    s.piles.push_back(makePile(PileRole::Stock, PileFan::Stacked, 0.14f, 0.22f, 0.0f, 0.0f, "Stock"));
    for (int c = 0; c < 4; ++c) {
        Pile col = makePile(PileRole::Tableau, PileFan::Down,
                            0.34f + static_cast<float>(c) * 0.14f, 0.22f, 0.0f, 0.036f,
                            "Col " + std::to_string(c + 1));
        col.cards.push_back(deck[static_cast<std::size_t>(c)].flipped(true));
        s.piles.push_back(std::move(col));
    }
    s.piles.push_back(makePile(PileRole::Discard, PileFan::Stacked, 0.88f, 0.22f, 0.0f, 0.0f, "Discard"));
    for (std::size_t i = 4; i < deck.size(); ++i) s.piles[kAuStock].cards.push_back(deck[i].flipped(false));
}

bool isAcesUpBeaten(const GameState& s, int col) noexcept {
    if (col < kAuTabStart || col > kAuTabEnd) return false;
    const auto& cards = s.piles[static_cast<std::size_t>(col)].cards;
    if (cards.empty()) return false;
    const Card c = cards.back();
    for (int other = kAuTabStart; other <= kAuTabEnd; ++other) {
        if (other == col) continue;
        const auto& oc = s.piles[static_cast<std::size_t>(other)].cards;
        if (!oc.empty() && oc.back().suit() == c.suit() && acesUpRank(oc.back()) > acesUpRank(c)) return true;
    }
    return false;
}

bool isAcesUpWon(const GameState& s) noexcept {
    if (!s.piles[kAuStock].cards.empty()) return false;
    for (int c = kAuTabStart; c <= kAuTabEnd; ++c) {
        const auto& cards = s.piles[static_cast<std::size_t>(c)].cards;
        if (cards.size() != 1u || cards[0].rankValue() != 1u) return false;
    }
    return true;
}

bool hasAcesUpProgress(const GameState& s) noexcept {
    if (!s.piles[kAuStock].cards.empty()) return true;
    bool hasEmpty = false;
    bool hasStacked = false;
    for (int c = kAuTabStart; c <= kAuTabEnd; ++c) {
        if (isAcesUpBeaten(s, c)) return true;
        const std::size_t sz = s.piles[static_cast<std::size_t>(c)].cards.size();
        if (sz == 0u) hasEmpty = true;
        if (sz >= 2u) hasStacked = true;
    }
    return hasEmpty && hasStacked;
}

void updateAcesUpOutcome(GameState& s, std::vector<GameEvent>& ev) {
    if (isAcesUpWon(s)) {
        markVictory(s, kAuDiscard, "Only the 4 Aces remain. Aces Up elimination complete.", ev);
    } else if (!hasAcesUpProgress(s)) {
        markDefeat(s, "Stock exhausted with non-Ace items remaining.", ev);
    }
}

bool applyAcesUpStock(GameState& s, std::vector<GameEvent>& ev) {
    auto& stock = s.piles[kAuStock];
    if (stock.cards.empty()) return false;
    for (int c = kAuTabStart; c <= kAuTabEnd && !stock.cards.empty(); ++c) {
        Card card = stock.cards.back();
        stock.cards.pop_back();
        card.setFaceUp(true);
        s.piles[static_cast<std::size_t>(c)].cards.push_back(card);
        ev.push_back({GameEventKind::CardMoved, card.uid(), kAuStock, c,
                      s.piles[static_cast<std::size_t>(c)].normX, 0, ""});
    }
    ++s.moves;
    s.statusNote = "Dealt 4 cards across Aces Up columns.";
    updateAcesUpOutcome(s, ev);
    return true;
}

bool applyAcesUpDiscard(GameState& s, int col, std::vector<GameEvent>& ev) {
    if (!isAcesUpBeaten(s, col)) return false;
    auto& cards = s.piles[static_cast<std::size_t>(col)].cards;
    const Card c = cards.back();
    transferSlice(s, col, cards.size() - 1u, kAuDiscard, ev);
    s.score += 10;
    ++s.moves;
    ev.push_back({GameEventKind::FoundationDeposit, c.uid(), col, kAuDiscard, s.piles[kAuDiscard].normX, 10, ""});
    s.statusNote = "Discarded outranked " + c.shortName() + ".";
    updateAcesUpOutcome(s, ev);
    return true;
}

bool applyAcesUpToEmpty(GameState& s, const Move& m, std::vector<GameEvent>& ev) {
    if (m.srcPile < kAuTabStart || m.srcPile > kAuTabEnd || m.dstPile < kAuTabStart || m.dstPile > kAuTabEnd) {
        return false;
    }
    if (m.srcPile == m.dstPile) return false;
    const auto& src = s.piles[static_cast<std::size_t>(m.srcPile)].cards;
    if (src.empty() || !s.piles[static_cast<std::size_t>(m.dstPile)].cards.empty()) return false;
    if (m.cardIndex != static_cast<int>(src.size()) - 1) return false;
    const Card c = src.back();
    transferSlice(s, m.srcPile, src.size() - 1u, m.dstPile, ev);
    ++s.moves;
    s.statusNote = "Moved " + c.shortName() + " into vacant column.";
    updateAcesUpOutcome(s, ev);
    return true;
}

bool applyAcesUpTransferDiscard(GameState& s, const Move& m, std::vector<GameEvent>& ev) {
    if (m.srcPile < kAuTabStart || m.srcPile > kAuTabEnd) return false;
    const auto& src = s.piles[static_cast<std::size_t>(m.srcPile)].cards;
    if (src.empty() || m.cardIndex != static_cast<int>(src.size()) - 1) return false;
    return applyAcesUpDiscard(s, m.srcPile, ev);
}

bool applyAcesUpTransfer(GameState& s, const Move& m, std::vector<GameEvent>& ev) {
    if (m.dstPile == kAuDiscard) {
        return applyAcesUpTransferDiscard(s, m, ev) ? true
                                                    : rejectMove(ev, m, "Notice: Only beaten top cards may be discarded.");
    }
    return applyAcesUpToEmpty(s, m, ev) ? true : rejectMove(ev, m, "Notice: Invalid Aces Up maneuver.");
}

bool applyAcesUp(GameState& s, const Move& m, std::vector<GameEvent>& ev) {
    if (s.outcome != GameOutcome::InProgress) return rejectMove(ev, m, "Notice: Aces Up procedure concluded.");
    if (m.kind == Move::Kind::ClickPile && m.srcPile == kAuStock) {
        return applyAcesUpStock(s, ev) ? true : rejectMove(ev, m, "Notice: Stock is exhausted.");
    }
    if (m.kind == Move::Kind::ClickPile || m.kind == Move::Kind::SelectCard) {
        return applyAcesUpDiscard(s, m.srcPile, ev)
                   ? true
                   : rejectMove(ev, m, "Notice: Top card is not outranked by a higher same-suit top card.");
    }
    if (m.kind == Move::Kind::Transfer) return applyAcesUpTransfer(s, m, ev);
    return rejectMove(ev, m, "Notice: Invalid Aces Up maneuver.");
}

std::vector<Move> legalAcesUp(const GameState& s) {
    std::vector<Move> out;
    if (s.outcome != GameOutcome::InProgress) return out;
    for (int c = kAuTabStart; c <= kAuTabEnd; ++c) {
        const auto& cards = s.piles[static_cast<std::size_t>(c)].cards;
        if (cards.empty()) continue;
        const int topIdx = static_cast<int>(cards.size()) - 1;
        if (isAcesUpBeaten(s, c)) out.push_back({Move::Kind::Transfer, c, topIdx, kAuDiscard, 0});
        for (int dst = kAuTabStart; dst <= kAuTabEnd; ++dst) {
            if (dst != c && s.piles[static_cast<std::size_t>(dst)].cards.empty()) {
                out.push_back({Move::Kind::Transfer, c, topIdx, dst, 0});
            }
        }
    }
    if (!s.piles[kAuStock].cards.empty()) out.push_back({Move::Kind::ClickPile, kAuStock, -1, -1, 0});
    return out;
}

int scoreAcesUpHint(const GameState& s, const Move& m) noexcept {
    if (m.kind == Move::Kind::ClickPile) return 20;
    if (m.dstPile == kAuDiscard) return 100;
    const auto& src = s.piles[static_cast<std::size_t>(m.srcPile)].cards;
    if (src.size() <= 1u) return -50;
    return (src.back().rankValue() == 1u) ? 75 : 50 + static_cast<int>(src.size());
}

std::optional<Move> hintAcesUp(const GameState& s) {
    const auto moves = legalAcesUp(s);
    std::optional<Move> best;
    int bestScore = -1000;
    for (const Move& m : moves) {
        const int sc = scoreAcesUpHint(s, m);
        if (sc > bestScore) {
            bestScore = sc;
            best = m;
        }
    }
    return best;
}

// -----------------------------------------------------------------------------
// GameId 13: Clock Patience (13 clock piles: 0..11 hours 1..12 + 12 Center K)
// ActionButtons: "Step Next Card" (code 1), "Auto-Step" (code 2)
// -----------------------------------------------------------------------------

constexpr int kCkPiles = 13;
constexpr int kCkCenter = 12;
constexpr int kCkActStep = 1;
constexpr int kCkActAuto = 2;

void refreshClockActions(GameState& s) {
    const bool active = (s.outcome == GameOutcome::InProgress);
    s.actions.clear();
    s.actions.push_back({"clock_step", "Step Next Card", kCkActStep, active, true});
    s.actions.push_back({"clock_auto", "Auto-Step", kCkActAuto, active, false});
}

void dealClockPatience(GameState& s, GameId id, std::uint32_t seed) {
    static constexpr std::array<const char*, 13> kLabels{
        "1 (A)", "2", "3", "4", "5", "6", "7", "8", "9", "10", "11 (J)", "12 (Q)", "Center (K)"};
    static constexpr float kPi = 3.14159265f;
    resetPatienceState(s, id, seed, "Twelve-Hour Shift",
                       "Clock Patience initialized. Click active pile or Step Next Card to file each card under its hour.");
    auto deck = makeStandardDeck(false, 0);
    s.rng.shuffle(deck);
    s.piles.reserve(kCkPiles);
    for (int h = 1; h <= 12; ++h) {
        const float angle = -kPi * 0.5f + static_cast<float>(h % 12) * (kPi / 6.0f);
        const float x = 0.50f + 0.36f * std::cos(angle);
        const float y = 0.50f + 0.36f * std::sin(angle);
        s.piles.push_back(makePile(PileRole::Tableau, PileFan::Stacked, x, y, 0.0f, 0.0f,
                                   kLabels[static_cast<std::size_t>(h - 1)]));
    }
    s.piles.push_back(makePile(PileRole::Tableau, PileFan::Stacked, 0.50f, 0.50f, 0.0f, 0.0f, kLabels[kCkCenter]));
    std::size_t cursor = 0;
    for (int p = 0; p < kCkPiles; ++p) {
        for (int k = 0; k < 4; ++k) s.piles[static_cast<std::size_t>(p)].cards.push_back(deck[cursor++].flipped(false));
    }
    s.piles[kCkCenter].cards.back().setFaceUp(true);
    s.extra[0] = kCkCenter;
    s.extra[1] = 0;
    refreshClockActions(s);
}

int countClockFaceUp(const GameState& s) noexcept {
    int count = 0;
    for (int p = 0; p < kCkPiles; ++p) {
        for (Card c : s.piles[static_cast<std::size_t>(p)].cards) {
            if (c.faceUp()) ++count;
        }
    }
    return count;
}

bool stepClockOnce(GameState& s, std::vector<GameEvent>& ev) {
    if (s.outcome != GameOutcome::InProgress) return false;
    const int active = s.extra[0];
    if (active < 0 || active >= kCkPiles) return false;
    auto& src = s.piles[static_cast<std::size_t>(active)];
    if (src.cards.empty() || !src.cards.back().faceUp()) return false;
    const Card c = src.cards.back();
    src.cards.pop_back();
    const int dstIdx = static_cast<int>(c.rankValue()) - 1;
    auto& dst = s.piles[static_cast<std::size_t>(dstIdx)];
    dst.cards.insert(dst.cards.begin(), c);
    ++s.moves;
    ++s.extra[1];
    s.score += 5;
    ev.push_back({GameEventKind::CardMoved, c.uid(), active, dstIdx, dst.normX, 0, ""});
    ev.push_back({GameEventKind::FoundationDeposit, c.uid(), active, dstIdx, dst.normX, 5, ""});
    if (!dst.cards.back().faceUp()) {
        dst.cards.back().setFaceUp(true);
        s.extra[0] = dstIdx;
        const Card next = dst.cards.back();
        ev.push_back({GameEventKind::CardFlipped, next.uid(), dstIdx, dstIdx, dst.normX, 0, ""});
        s.statusNote = "Filed " + c.shortName() + " under " + dst.label + "; revealed " + next.shortName() + ".";
    } else {
        const int revealed = countClockFaceUp(s);
        if (revealed == 52) {
            markVictory(s, kCkCenter, "All 52 shift cards filed before the fourth King.", ev);
        } else {
            markDefeat(s, "Fourth King archived with " + std::to_string(52 - revealed) +
                              " unfiled shift cards remaining.",
                       ev);
        }
    }
    refreshClockActions(s);
    return true;
}

bool isClockStepMove(const GameState& s, const Move& m) noexcept {
    const int active = s.extra[0];
    if (m.kind == Move::Kind::Action && m.actionCode == kCkActStep) return true;
    if ((m.kind == Move::Kind::ClickPile || m.kind == Move::Kind::SelectCard) && m.srcPile == active) return true;
    if (m.kind == Move::Kind::Transfer && m.srcPile == active) {
        const auto& cards = s.piles[static_cast<std::size_t>(active)].cards;
        if (cards.empty()) return false;
        const int topIdx = static_cast<int>(cards.size()) - 1;
        return m.cardIndex == topIdx && m.dstPile == static_cast<int>(cards.back().rankValue()) - 1;
    }
    return false;
}

bool applyClockPatience(GameState& s, const Move& m, std::vector<GameEvent>& ev) {
    if (s.outcome != GameOutcome::InProgress) return rejectMove(ev, m, "Notice: Clock shift already concluded.");
    if (m.kind == Move::Kind::Action && m.actionCode == kCkActAuto) {
        int guard = 0;
        while (s.outcome == GameOutcome::InProgress && guard++ < 60) {
            if (!stepClockOnce(s, ev)) break;
        }
        return true;
    }
    if (isClockStepMove(s, m)) return stepClockOnce(s, ev);
    return rejectMove(ev, m, "Notice: Click the active clock pile or press Step Next Card.");
}

std::vector<Move> legalClockPatience(const GameState& s) {
    std::vector<Move> out;
    if (s.outcome != GameOutcome::InProgress) return out;
    const int active = s.extra[0];
    const int topIdx = static_cast<int>(s.piles[static_cast<std::size_t>(active)].cards.size()) - 1;
    out.push_back({Move::Kind::ClickPile, active, topIdx, -1, 0});
    out.push_back({Move::Kind::Action, -1, -1, -1, kCkActStep});
    out.push_back({Move::Kind::Action, -1, -1, -1, kCkActAuto});
    return out;
}

std::optional<Move> hintClockPatience(const GameState& s) {
    if (s.outcome != GameOutcome::InProgress) return std::nullopt;
    const int active = s.extra[0];
    const int topIdx = static_cast<int>(s.piles[static_cast<std::size_t>(active)].cards.size()) - 1;
    return Move{Move::Kind::ClickPile, active, topIdx, -1, 0};
}

// -----------------------------------------------------------------------------
// Patience & Spatial Family Dispatch Table (GameId 0..15)
// -----------------------------------------------------------------------------

const FamilyHandler& subHandlerFor(GameId id) noexcept {
    static const std::array<FamilyHandler, 16> kSubHandlers{{
        /*  0 KlondikeDraw1  */ {dealKlondike, applyKlondike, noAiStep, legalKlondike, hintKlondike, canAutoKlondike, stepAutoKlondike},
        /*  1 KlondikeDraw3  */ {dealKlondike, applyKlondike, noAiStep, legalKlondike, hintKlondike, canAutoKlondike, stepAutoKlondike},
        /*  2 FreeCell       */ {dealFreeCell, applyFreeCell, noAiStep, legalFreeCell, hintFreeCell, canAutoFreeCell, stepAutoFreeCell},
        /*  3 Spider1Suit    */ {dealSpider, applySpider, noAiStep, legalSpider, hintSpider, canAutoSpider, stepAutoSpider},
        /*  4 Spider2Suit    */ {dealSpider, applySpider, noAiStep, legalSpider, hintSpider, canAutoSpider, stepAutoSpider},
        /*  5 Spider4Suit    */ {dealSpider, applySpider, noAiStep, legalSpider, hintSpider, canAutoSpider, stepAutoSpider},
        /*  6 Yukon          */ {dealYukon, applyYukon, noAiStep, legalYukon, hintYukon, canAutoYukon, stepAutoYukon},
        /*  7 TriPeaks       */ {dealTriPeaks, applyTriPeaks, noAiStep, legalTriPeaks, hintTriPeaks, noAutoComplete, noAutoStep},
        /*  8 Pyramid        */ {dealPyramid, applyPyramid, noAiStep, legalPyramid, hintPyramid, noAutoComplete, noAutoStep},
        /*  9 Golf           */ {dealGolf, applyGolf, noAiStep, legalGolf, hintGolf, noAutoComplete, noAutoStep},
        /* 10 FortyThieves   */ {dealFortyThieves, applyFortyThieves, noAiStep, legalFortyThieves, hintFortyThieves, canAutoFortyThieves, stepAutoFortyThieves},
        /* 11 Canfield       */ {dealCanfield, applyCanfield, noAiStep, legalCanfield, hintCanfield, canAutoCanfield, stepAutoCanfield},
        /* 12 AcesUp         */ {dealAcesUp, applyAcesUp, noAiStep, legalAcesUp, hintAcesUp, noAutoComplete, noAutoStep},
        /* 13 ClockPatience  */ {dealClockPatience, applyClockPatience, noAiStep, legalClockPatience, hintClockPatience, noAutoComplete, noAutoStep},
        /* 14 Concentration  */ detail::concentrationSubHandler(),
        /* 15 FiftyTwoPickup */ detail::fiftyTwoPickupSubHandler(),
    }};
    const auto idx = static_cast<std::size_t>(id);
    return kSubHandlers[idx < kSubHandlers.size() ? idx : 0u];
}

void dispatchDeal(GameState& s, GameId id, std::uint32_t seed) { subHandlerFor(id).deal(s, id, seed); }
bool dispatchApply(GameState& s, const Move& m, std::vector<GameEvent>& ev) {
    return subHandlerFor(s.id).apply(s, m, ev);
}
bool dispatchAi(GameState& s, std::vector<GameEvent>& ev) { return subHandlerFor(s.id).stepAi(s, ev); }
std::vector<Move> dispatchLegal(const GameState& s) { return subHandlerFor(s.id).legal(s); }
std::optional<Move> dispatchHint(const GameState& s) { return subHandlerFor(s.id).hint(s); }
bool dispatchCanAuto(const GameState& s) { return subHandlerFor(s.id).canAutoComplete(s); }
bool dispatchStepAuto(GameState& s, std::vector<GameEvent>& ev) {
    return subHandlerFor(s.id).stepAutoComplete(s, ev);
}

constexpr FamilyHandler kPatienceSpatialHandler{
    dispatchDeal, dispatchApply, dispatchAi, dispatchLegal,
    dispatchHint, dispatchCanAuto, dispatchStepAuto};

} // namespace

const FamilyHandler& patienceSpatialHandler() noexcept { return kPatienceSpatialHandler; }

} // namespace bc98
