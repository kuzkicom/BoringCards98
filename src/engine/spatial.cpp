// SPDX-License-Identifier: GPL-3.0-only
#include "bc98/engine_families.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <string>
#include <utility>
#include <vector>

namespace bc98 {
namespace {

constexpr int kConcCols = 6;
constexpr int kConcRows = 4;
constexpr int kConcCells = kConcCols * kConcRows;
constexpr int kConcFoundPile = kConcCells;
constexpr int kConcActFlipDown = 1;

constexpr int kPickupFloorPile = 0;
constexpr int kPickupFoundPile = 1;

Pile makePile(PileRole role, PileFan fan, float x, float y, const char* label) {
    Pile p;
    p.role = role;
    p.fan = fan;
    p.normX = x;
    p.normY = y;
    p.label = label;
    return p;
}

void resetSpatialState(GameState& s, GameId id, std::uint32_t seed, const char* phase, const char* note) {
    s = GameState{};
    s.id = id;
    s.seed = seed;
    s.rng = Rng(seed ? seed : 1u);
    s.outcome = GameOutcome::InProgress;
    s.phaseLabel = phase;
    s.statusNote = note;
}

bool rejectMove(std::vector<GameEvent>& ev, const Move& m, const char* note) {
    ev.push_back({GameEventKind::InvalidAction, 255, m.srcPile, m.dstPile, 0.5f, 0, note});
    return false;
}

bool noAiStep(GameState&, std::vector<GameEvent>&) { return false; }
bool noAutoComplete(const GameState&) { return false; }
bool noAutoStep(GameState&, std::vector<GameEvent>&) { return false; }

// -----------------------------------------------------------------------------
// GameId 14: Concentration (Memory — 6x4 Spatial Pair Verification Grid)
// -----------------------------------------------------------------------------

std::vector<Card> buildConcentrationDeck(Rng& rng) {
    std::vector<std::pair<Card, Card>> allPairs;
    allPairs.reserve(26);
    for (std::uint8_t r = 1; r <= 13; ++r) {
        const auto rank = static_cast<Rank>(r);
        allPairs.emplace_back(Card::make(Suit::Spades, rank, false, 0),
                              Card::make(Suit::Clubs, rank, false, 0));
        allPairs.emplace_back(Card::make(Suit::Hearts, rank, false, 0),
                              Card::make(Suit::Diamonds, rank, false, 0));
    }
    rng.shuffle(allPairs);
    std::vector<Card> deck;
    deck.reserve(kConcCells);
    for (int i = 0; i < kConcCells / 2; ++i) {
        deck.push_back(allPairs[static_cast<std::size_t>(i)].first);
        deck.push_back(allPairs[static_cast<std::size_t>(i)].second);
    }
    rng.shuffle(deck);
    return deck;
}

void refreshConcentrationActions(GameState& s) {
    const bool hasMismatch = (s.outcome == GameOutcome::InProgress) && (s.extra[1] >= 0);
    s.actions.clear();
    s.actions.push_back({"conc_flip_down", "Flip Mismatch Down", kConcActFlipDown, hasMismatch, true});
}

void dealConcentration(GameState& s, GameId id, std::uint32_t seed) {
    resetSpatialState(s, id, seed, "Grid Audit",
                      "24-cell verification grid prepared. Flip two face-down cells to verify matching rank-and-color pairs.");
    s.extra[0] = -1;
    s.extra[1] = -1;
    s.extra[2] = 0;
    s.piles.reserve(kConcCells + 1);
    auto deck = buildConcentrationDeck(s.rng);
    for (int i = 0; i < kConcCells; ++i) {
        const int col = i % kConcCols;
        const int row = i / kConcCols;
        const float x = 0.12f + static_cast<float>(col) * 0.128f;
        const float y = 0.18f + static_cast<float>(row) * 0.205f;
        Pile cell = makePile(PileRole::GridCell, PileFan::Stacked, x, y, "");
        cell.label = "Cell " + std::to_string(i + 1);
        cell.cards.push_back(deck[static_cast<std::size_t>(i)]);
        s.piles.push_back(std::move(cell));
    }
    s.piles.push_back(makePile(PileRole::Foundation, PileFan::Stacked, 0.90f, 0.50f, "Verified Pairs"));
    refreshConcentrationActions(s);
}

void flipCellDown(GameState& s, int idx, std::vector<GameEvent>& ev) {
    if (idx < 0 || idx >= kConcCells) return;
    auto& cards = s.piles[static_cast<std::size_t>(idx)].cards;
    if (cards.empty() || !cards.back().faceUp()) return;
    cards.back().setFaceUp(false);
    ev.push_back({GameEventKind::CardFlipped, cards.back().uid(), idx, idx,
                  s.piles[static_cast<std::size_t>(idx)].normX, 0, ""});
}

void clearDisplayedMismatch(GameState& s, std::vector<GameEvent>& ev) {
    flipCellDown(s, s.extra[0], ev);
    flipCellDown(s, s.extra[1], ev);
    s.selected.fill(0);
    s.extra[0] = -1;
    s.extra[1] = -1;
}

bool allConcentrationMatched(const GameState& s) noexcept {
    for (int i = 0; i < kConcCells; ++i) {
        if (!s.piles[static_cast<std::size_t>(i)].cards.empty()) return false;
    }
    return true;
}

void depositMatchedPair(GameState& s, int p0, int p1, std::vector<GameEvent>& ev) {
    auto& dst = s.piles[kConcFoundPile];
    const std::array<int, 2> srcs{p0, p1};
    for (int idx : srcs) {
        auto& src = s.piles[static_cast<std::size_t>(idx)];
        const Card c = src.cards.back();
        src.cards.pop_back();
        dst.cards.push_back(c);
        ev.push_back({GameEventKind::FoundationDeposit, c.uid(), idx, kConcFoundPile, dst.normX, 25, ""});
    }
    s.selected.fill(0);
    s.extra[0] = -1;
    s.extra[1] = -1;
    s.score += 25;
    const std::size_t pairs = dst.cards.size() / 2u;
    if (allConcentrationMatched(s)) {
        s.outcome = GameOutcome::Won;
        s.phaseLabel = "Grid Reconciled";
        s.statusNote = "All 12 rank-and-color pairs verified with " +
                       std::to_string(s.extra[2]) + " discrepancy notices.";
        ev.push_back({GameEventKind::StampApproved, 255, -1, kConcFoundPile, dst.normX, s.score, s.statusNote});
        ev.push_back({GameEventKind::Victory, 255, -1, kConcFoundPile, dst.normX, s.score, s.statusNote});
    } else {
        s.statusNote = "Pair verified (" + std::to_string(pairs) + "/12 pairs filed).";
    }
}

void recordMismatch(GameState& s, int p0, int p1, std::vector<GameEvent>& ev) {
    const Card c0 = s.piles[static_cast<std::size_t>(p0)].cards.back();
    const Card c1 = s.piles[static_cast<std::size_t>(p1)].cards.back();
    s.extra[1] = p1;
    ++s.extra[2];
    s.selected[c1.uid()] = 1;
    s.statusNote = "Discrepancy noted (" + c0.shortName() + " vs " + c1.shortName() +
                   "). Click another cell or press Flip Mismatch Down.";
    ev.push_back({GameEventKind::PhaseChanged, c1.uid(), p0, p1,
                  s.piles[static_cast<std::size_t>(p1)].normX, 0, s.statusNote});
}

void flipFirstCell(GameState& s, int p, std::vector<GameEvent>& ev) {
    auto& pile = s.piles[static_cast<std::size_t>(p)];
    pile.cards.back().setFaceUp(true);
    const Card c = pile.cards.back();
    s.extra[0] = p;
    s.extra[1] = -1;
    s.selected.fill(0);
    s.selected[c.uid()] = 1;
    s.statusNote = "Revealed " + c.shortName() + ". Select a second face-down cell.";
    ev.push_back({GameEventKind::CardFlipped, c.uid(), p, p, pile.normX, 0, ""});
}

void flipSecondCellAndEvaluate(GameState& s, int p, std::vector<GameEvent>& ev) {
    auto& secondPile = s.piles[static_cast<std::size_t>(p)];
    secondPile.cards.back().setFaceUp(true);
    const Card c0 = s.piles[static_cast<std::size_t>(s.extra[0])].cards.back();
    const Card c1 = secondPile.cards.back();
    ev.push_back({GameEventKind::CardFlipped, c1.uid(), p, p, secondPile.normX, 0, ""});
    if (c0.rankValue() == c1.rankValue() && c0.isRed() == c1.isRed()) {
        depositMatchedPair(s, s.extra[0], p, ev);
    } else {
        recordMismatch(s, s.extra[0], p, ev);
    }
}

bool prepareConcentrationClick(GameState& s, int p, std::vector<GameEvent>& ev, bool& done) {
    done = false;
    if (p < 0 || p >= kConcCells) return false;
    const auto& pile = s.piles[static_cast<std::size_t>(p)];
    if (pile.cards.empty()) return false;
    if (s.extra[1] >= 0) {
        const bool sameOpen = (p == s.extra[0] || p == s.extra[1]);
        clearDisplayedMismatch(s, ev);
        if (sameOpen) {
            s.statusNote = "Mismatched cells returned face-down. Proceed with next inspection.";
            ++s.moves;
            refreshConcentrationActions(s);
            done = true;
        }
        return true;
    }
    return !pile.cards.back().faceUp() && p != s.extra[0];
}

bool applyConcentrationCellClick(GameState& s, int p, std::vector<GameEvent>& ev) {
    bool done = false;
    if (!prepareConcentrationClick(s, p, ev, done)) return false;
    if (done) return true;
    ++s.moves;
    if (s.extra[0] < 0) {
        flipFirstCell(s, p, ev);
    } else {
        flipSecondCellAndEvaluate(s, p, ev);
    }
    refreshConcentrationActions(s);
    return true;
}

bool applyConcentration(GameState& s, const Move& m, std::vector<GameEvent>& ev) {
    if (s.outcome != GameOutcome::InProgress) {
        return rejectMove(ev, m, "Notice: Procedure has already concluded.");
    }
    if (m.kind == Move::Kind::Action && m.actionCode == kConcActFlipDown) {
        if (s.extra[1] < 0) return rejectMove(ev, m, "Notice: No displayed mismatch to return.");
        clearDisplayedMismatch(s, ev);
        ++s.moves;
        s.statusNote = "Mismatched cells returned face-down.";
        refreshConcentrationActions(s);
        return true;
    }
    if (m.kind == Move::Kind::ClickPile || m.kind == Move::Kind::SelectCard) {
        if (applyConcentrationCellClick(s, m.srcPile, ev)) return true;
        return rejectMove(ev, m, "Notice: Select an occupied face-down grid cell.");
    }
    return rejectMove(ev, m, "Notice: Unsupported action for grid verification.");
}

std::vector<Move> legalConcentration(const GameState& s) {
    std::vector<Move> out;
    if (s.outcome != GameOutcome::InProgress) return out;
    if (s.extra[1] >= 0) {
        out.push_back({Move::Kind::Action, -1, -1, -1, kConcActFlipDown});
    }
    for (int i = 0; i < kConcCells; ++i) {
        const auto& cards = s.piles[static_cast<std::size_t>(i)].cards;
        if (cards.empty() || cards.back().faceUp()) continue;
        out.push_back({Move::Kind::ClickPile, i, 0, -1, 0});
    }
    return out;
}

int findMatchingPartnerCell(const GameState& s, int openIdx) noexcept {
    const Card c0 = s.piles[static_cast<std::size_t>(openIdx)].cards.back();
    for (int i = 0; i < kConcCells; ++i) {
        if (i == openIdx) continue;
        const auto& cards = s.piles[static_cast<std::size_t>(i)].cards;
        if (cards.empty()) continue;
        const Card c1 = cards.back();
        if (c1.rankValue() == c0.rankValue() && c1.isRed() == c0.isRed()) return i;
    }
    return -1;
}

std::optional<Move> hintConcentration(const GameState& s) {
    if (s.outcome != GameOutcome::InProgress) return std::nullopt;
    if (s.extra[1] >= 0) return Move{Move::Kind::Action, -1, -1, -1, kConcActFlipDown};
    if (s.extra[0] >= 0) {
        const int partner = findMatchingPartnerCell(s, s.extra[0]);
        if (partner >= 0) return Move{Move::Kind::ClickPile, partner, 0, -1, 0};
    }
    for (int i = 0; i < kConcCells; ++i) {
        const auto& cards = s.piles[static_cast<std::size_t>(i)].cards;
        if (!cards.empty() && !cards.back().faceUp()) {
            return Move{Move::Kind::ClickPile, i, 0, -1, 0};
        }
    }
    return std::nullopt;
}

// -----------------------------------------------------------------------------
// GameId 15: 52-Card Pickup (Unstructured Floor Recovery)
// -----------------------------------------------------------------------------

float nextUnitFloat(Rng& rng) noexcept {
    return static_cast<float>(rng.nextU32() & 0xFFFFu) / 65535.0f;
}

void dealFiftyTwoPickup(GameState& s, GameId id, std::uint32_t seed) {
    resetSpatialState(s, id, seed, "Floor Recovery",
                      "Incident logged: 52 items dispersed on floor. Click any card to file onto the Compliant Recovered Stack.");
    auto deck = makeStandardDeck(true, 0);
    s.rng.shuffle(deck);
    for (Card c : deck) {
        const std::size_t u = c.uid();
        s.scatterX[u] = 0.10f + nextUnitFloat(s.rng) * 0.80f;
        s.scatterY[u] = 0.14f + nextUnitFloat(s.rng) * 0.70f;
        s.scatterRot[u] = -2.8f + nextUnitFloat(s.rng) * 5.6f;
    }
    Pile floorPile = makePile(PileRole::ScatterFloor, PileFan::Scattered, 0.45f, 0.50f, "Unstructured Floor");
    floorPile.cards = std::move(deck);
    s.piles.push_back(std::move(floorPile));
    s.piles.push_back(makePile(PileRole::Foundation, PileFan::Stacked, 0.90f, 0.16f, "Compliant Recovered Stack"));
}

int resolvePickupCardIndex(const GameState& s, const Move& m) noexcept {
    const auto& floorCards = s.piles[kPickupFloorPile].cards;
    if (floorCards.empty() || m.srcPile != kPickupFloorPile) return -1;
    const bool validKind = (m.kind == Move::Kind::ClickPile) ||
                           (m.kind == Move::Kind::SelectCard) ||
                           (m.kind == Move::Kind::Transfer && m.dstPile == kPickupFoundPile);
    if (!validKind) return -1;
    const int n = static_cast<int>(floorCards.size());
    if (m.cardIndex == -1) return n - 1;
    if (m.cardIndex >= 0 && m.cardIndex < n) return m.cardIndex;
    return -1;
}

bool applyFiftyTwoPickup(GameState& s, const Move& m, std::vector<GameEvent>& ev) {
    if (s.outcome != GameOutcome::InProgress) {
        return rejectMove(ev, m, "Notice: Floor recovery is already complete.");
    }
    const int idx = resolvePickupCardIndex(s, m);
    if (idx < 0) return rejectMove(ev, m, "Notice: Click an unrecovered card on the floor.");
    auto& floorPile = s.piles[kPickupFloorPile];
    auto& foundPile = s.piles[kPickupFoundPile];
    const Card c = floorPile.cards[static_cast<std::size_t>(idx)];
    floorPile.cards.erase(floorPile.cards.begin() + idx);
    foundPile.cards.push_back(c);
    ++s.moves;
    s.score += 10;
    const std::size_t recovered = foundPile.cards.size();
    ev.push_back({GameEventKind::CardMoved, c.uid(), kPickupFloorPile, kPickupFoundPile, foundPile.normX, 0, ""});
    ev.push_back({GameEventKind::FoundationDeposit, c.uid(), kPickupFloorPile, kPickupFoundPile, foundPile.normX, 10, ""});
    if (floorPile.cards.empty()) {
        s.outcome = GameOutcome::Won;
        s.phaseLabel = "Floor Reconciled";
        s.statusNote = "Recovered 52/52 items from floor. Compliance restored; avoid dropping inventory.";
        ev.push_back({GameEventKind::StampApproved, c.uid(), kPickupFloorPile, kPickupFoundPile, foundPile.normX, s.score, s.statusNote});
        ev.push_back({GameEventKind::Victory, c.uid(), kPickupFloorPile, kPickupFoundPile, foundPile.normX, s.score, s.statusNote});
    } else {
        s.statusNote = "Recovered " + std::to_string(recovered) + "/52 items from floor.";
    }
    return true;
}

std::vector<Move> legalFiftyTwoPickup(const GameState& s) {
    std::vector<Move> out;
    if (s.outcome != GameOutcome::InProgress) return out;
    const int n = static_cast<int>(s.piles[kPickupFloorPile].cards.size());
    out.reserve(static_cast<std::size_t>(n));
    for (int i = 0; i < n; ++i) {
        out.push_back({Move::Kind::Transfer, kPickupFloorPile, i, kPickupFoundPile, 0});
    }
    return out;
}

std::optional<Move> hintFiftyTwoPickup(const GameState& s) {
    if (s.outcome != GameOutcome::InProgress) return std::nullopt;
    const int n = static_cast<int>(s.piles[kPickupFloorPile].cards.size());
    if (n <= 0) return std::nullopt;
    return Move{Move::Kind::Transfer, kPickupFloorPile, n - 1, kPickupFoundPile, 0};
}

constexpr FamilyHandler kConcentrationHandler{
    dealConcentration, applyConcentration, noAiStep, legalConcentration,
    hintConcentration, noAutoComplete, noAutoStep};

constexpr FamilyHandler kFiftyTwoPickupHandler{
    dealFiftyTwoPickup, applyFiftyTwoPickup, noAiStep, legalFiftyTwoPickup,
    hintFiftyTwoPickup, noAutoComplete, noAutoStep};

} // namespace

namespace detail {

const FamilyHandler& concentrationSubHandler() noexcept { return kConcentrationHandler; }
const FamilyHandler& fiftyTwoPickupSubHandler() noexcept { return kFiftyTwoPickupHandler; }

} // namespace detail
} // namespace bc98
