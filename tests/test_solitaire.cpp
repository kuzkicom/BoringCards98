// SPDX-License-Identifier: GPL-3.0-only
#include "bc98/engine_families.h"

#include <algorithm>
#include <array>
#undef NDEBUG
#include <cassert>
#include <cstddef>
#include <iostream>
#include <string>
#include <vector>

namespace bc98::detail {
int freeCellMaxSupermove(int emptyFreeCells, int emptyTableauCols, bool dstIsEmptyTableau) noexcept;
} // namespace bc98::detail

namespace {

using namespace bc98;

bool isSpiderSubset(GameId id) noexcept {
    return id == GameId::Spider1Suit || id == GameId::Spider2Suit;
}

std::size_t expectedCardCount(GameId id) noexcept {
    if (id == GameId::Concentration) return 24u;
    if (id == GameId::Spider1Suit || id == GameId::Spider2Suit ||
        id == GameId::Spider4Suit || id == GameId::FortyThieves) {
        return 104u;
    }
    return 52u;
}

void assertNormalizedCoords(const GameState& s) {
    assert(!s.piles.empty());
    for (const Pile& p : s.piles) {
        assert(p.normX >= 0.06f && p.normX <= 0.94f);
        assert(p.normY >= 0.10f && p.normY <= 0.88f);
    }
}

void assertSpiderMultiplicity(const GameState& s, GameId id) {
    std::array<std::array<int, 14>, 4> counts{};
    std::size_t total = 0;
    for (const Pile& p : s.piles) {
        for (Card c : p.cards) {
            assert(c.valid() && !c.isJoker());
            ++counts[static_cast<std::size_t>(c.suit())][c.rankValue()];
            ++total;
        }
    }
    assert(total == 104u);
    const int suits = (id == GameId::Spider1Suit) ? 1 : 2;
    const int expectedPerRank = 8 / suits;
    for (int su = 0; su < 4; ++su) {
        for (int r = 1; r <= 13; ++r) {
            assert(counts[static_cast<std::size_t>(su)][static_cast<std::size_t>(r)] ==
                   (su < suits ? expectedPerRank : 0));
        }
    }
}

void assertUniqueCardConservation(const GameState& s, std::size_t expected) {
    std::array<bool, 104> seen{};
    std::size_t total = 0;
    for (const Pile& p : s.piles) {
        for (Card c : p.cards) {
            assert(c.valid() && !c.isJoker());
            const std::uint8_t u = c.uid();
            assert(u < 104u && !seen[u]);
            seen[u] = true;
            ++total;
        }
    }
    assert(total == expected);
}

void assertCardConservation(const GameState& s) {
    assertNormalizedCoords(s);
    if (isSpiderSubset(s.id)) {
        assertSpiderMultiplicity(s, s.id);
    } else {
        assertUniqueCardConservation(s, expectedCardCount(s.id));
    }
}

void assertStatesEqual(const GameState& a, const GameState& b) {
    assert(a.id == b.id && a.seed == b.seed && a.moves == b.moves && a.score == b.score);
    assert(a.outcome == b.outcome && a.extra == b.extra && a.selected == b.selected);
    assert(a.piles.size() == b.piles.size());
    for (std::size_t i = 0; i < a.piles.size(); ++i) {
        assert(a.piles[i].cards == b.piles[i].cards);
    }
}

void testAllDealsDeterminismAndInvalidPreservation() {
    const auto& h = patienceSpatialHandler();
    std::vector<GameEvent> ev;
    for (std::uint8_t raw = 0; raw <= static_cast<std::uint8_t>(GameId::FiftyTwoPickup); ++raw) {
        const auto id = static_cast<GameId>(raw);
        GameState s1;
        GameState s2;
        h.deal(s1, id, 123u);
        h.deal(s2, id, 123u);
        assertCardConservation(s1);
        assertStatesEqual(s1, s2);
        assert(s1.outcome == GameOutcome::InProgress);
        assert(!s1.statusNote.empty());
        assert(!h.stepAi(s1, ev));
    }
}

void testInvalidMovePreservesState() {
    const auto& h = patienceSpatialHandler();
    std::vector<GameEvent> ev;
    for (std::uint8_t raw = 0; raw <= static_cast<std::uint8_t>(GameId::FiftyTwoPickup); ++raw) {
        const auto id = static_cast<GameId>(raw);
        GameState s;
        h.deal(s, id, 77u);
        const GameState before = s;
        const Move bogus{Move::Kind::Transfer, 99, 99, 98, 0};
        ev.clear();
        assert(!h.apply(s, bogus, ev));
        assertStatesEqual(s, before);
        assert(!h.stepAi(s, ev));
    }
}

void testKlondikeDrawAndRecycle() {
    const auto& h = patienceSpatialHandler();
    std::vector<GameEvent> ev;
    GameState s1;
    h.deal(s1, GameId::KlondikeDraw1, 5u);
    assert(s1.piles[0].cards.size() == 24u);
    const Card topStock = s1.piles[0].cards.back();
    assert(h.apply(s1, {Move::Kind::ClickPile, 0, -1, -1, 0}, ev));
    assert(s1.piles[1].cards.size() == 1u && s1.piles[1].cards.back().sameIdentity(topStock));
    assert(s1.piles[1].cards.back().faceUp());

    GameState s3;
    h.deal(s3, GameId::KlondikeDraw3, 5u);
    assert(h.apply(s3, {Move::Kind::ClickPile, 0, -1, -1, 0}, ev));
    assert(s3.piles[1].cards.size() == 3u && s3.piles[0].cards.size() == 21u);
    for (int i = 0; i < 7; ++i) assert(h.apply(s3, {Move::Kind::ClickPile, 0, -1, -1, 0}, ev));
    assert(s3.piles[0].cards.empty() && s3.piles[1].cards.size() == 24u);
    assert(h.apply(s3, {Move::Kind::ClickPile, 0, -1, -1, 0}, ev));
    assert(s3.piles[0].cards.size() == 24u && s3.piles[1].cards.empty());
    assert(s3.piles[0].cards.back().sameIdentity(topStock));
}

void testKlondikeAutoComplete() {
    const auto& h = patienceSpatialHandler();
    std::vector<GameEvent> ev;
    GameState s1;
    h.deal(s1, GameId::KlondikeDraw1, 5u);
    for (auto& p : s1.piles) p.cards.clear();
    // Place 11 cards on 3 foundations, leave 4th foundation empty with Ace in Waste to test waste + empty foundation!
    for (std::uint8_t su = 0; su < 3; ++su) {
        for (std::uint8_t r = 1; r <= 11; ++r) {
            s1.piles[2u + su].cards.push_back(Card::make(static_cast<Suit>(su), static_cast<Rank>(r), true, 0));
        }
        s1.piles[6u + su].cards.push_back(Card::make(static_cast<Suit>(su), Rank::King, true, 0));
        s1.piles[6u + su].cards.push_back(Card::make(static_cast<Suit>(su), Rank::Queen, true, 0));
    }
    s1.piles[1].cards.push_back(Card::make(Suit::Diamonds, Rank::Ace, true, 0));
    for (int r = 13; r >= 2; --r) {
        s1.piles[9].cards.push_back(Card::make(Suit::Diamonds, static_cast<Rank>(r), true, 0));
    }
    assertCardConservation(s1);
    assert(h.canAutoComplete(s1));
    int steps = 0;
    while (h.canAutoComplete(s1) && steps++ < 25) assert(h.stepAutoComplete(s1, ev));
    assert(s1.outcome == GameOutcome::Won);
    assertCardConservation(s1);
}

void testKlondikeFlipAndKingEmpty() {
    const auto& h = patienceSpatialHandler();
    std::vector<GameEvent> ev;
    GameState s;
    h.deal(s, GameId::KlondikeDraw1, 10u);
    for (auto& p : s.piles) p.cards.clear();
    auto deck = makeStandardDeck(true, 0);
    s.piles[6].cards.push_back(Card::make(Suit::Clubs, Rank::Five, false, 0));
    s.piles[6].cards.push_back(Card::make(Suit::Hearts, Rank::King, true, 0));
    s.piles[7].cards.push_back(Card::make(Suit::Spades, Rank::Queen, true, 0));
    // Non-king to empty col 8 must fail.
    assert(!h.apply(s, {Move::Kind::Transfer, 7, 0, 8, 0}, ev));
    // King to empty col 8 succeeds and auto-flips 5C underneath!
    assert(h.apply(s, {Move::Kind::Transfer, 6, 1, 8, 0}, ev));
    assert(s.piles[6].cards.size() == 1u && s.piles[6].cards[0].faceUp());
    assert(s.piles[8].cards.size() == 1u && s.piles[8].cards[0].rank() == Rank::King);
    // Black Queen onto Red King succeeds.
    assert(h.apply(s, {Move::Kind::Transfer, 7, 0, 8, 0}, ev));
    assert(s.piles[8].cards.size() == 2u);
}

void testFreeCellMsDeal1AndSupermove() {
    const auto& h = patienceSpatialHandler();
    GameState s;
    h.deal(s, GameId::FreeCell, 1u);
    assertCardConservation(s);
    // Verify classic Microsoft FreeCell Deal #1 first row across 8 columns!
    const std::array<Card, 8> expectedRow0{
        Card::make(Suit::Diamonds, Rank::Jack, true),
        Card::make(Suit::Diamonds, Rank::Two, true),
        Card::make(Suit::Hearts, Rank::Nine, true),
        Card::make(Suit::Clubs, Rank::Jack, true),
        Card::make(Suit::Diamonds, Rank::Five, true),
        Card::make(Suit::Hearts, Rank::Seven, true),
        Card::make(Suit::Clubs, Rank::Seven, true),
        Card::make(Suit::Hearts, Rank::Five, true),
    };
    for (int c = 0; c < 8; ++c) {
        const std::size_t expectedLen = (c < 4) ? 7u : 6u;
        assert(s.piles[8u + static_cast<std::size_t>(c)].cards.size() == expectedLen);
        assert(s.piles[8u + static_cast<std::size_t>(c)].cards[0].sameIdentity(expectedRow0[static_cast<std::size_t>(c)]));
    }
    // Verify supermove formula directly.
    assert(detail::freeCellMaxSupermove(4, 0, false) == 5);
    assert(detail::freeCellMaxSupermove(4, 1, false) == 10);
    assert(detail::freeCellMaxSupermove(4, 1, true) == 5);
    assert(detail::freeCellMaxSupermove(2, 2, true) == 6);
    assert(detail::freeCellMaxSupermove(0, 0, false) == 1);

    // Verify supermove enforcement through apply(): 4 empty cells + 1 empty col (col 15).
    for (auto& p : s.piles) p.cards.clear();
    // Build 6-card alt-color run on col 8: 8S, 7H, 6C, 5D, 4S, 3H.
    s.piles[8].cards = {
        Card::make(Suit::Spades, Rank::Eight, true),
        Card::make(Suit::Hearts, Rank::Seven, true),
        Card::make(Suit::Clubs, Rank::Six, true),
        Card::make(Suit::Diamonds, Rank::Five, true),
        Card::make(Suit::Spades, Rank::Four, true),
        Card::make(Suit::Hearts, Rank::Three, true),
    };
    s.piles[9].cards = {Card::make(Suit::Diamonds, Rank::Nine, true)};
    for (int c = 10; c <= 14; ++c) s.piles[static_cast<std::size_t>(c)].cards = {Card::make(Suit::Clubs, Rank::King, true)};
    // Col 15 is empty -> emptyFree=4, emptyTab=1.
    // Moving 6 cards to empty col 15 requires usableEmpty=0 -> max=5 -> MUST FAIL!
    std::vector<GameEvent> ev;
    assert(!h.apply(s, {Move::Kind::Transfer, 8, 0, 15, 0}, ev));
    // Moving 5 cards (index 1..5) to empty col 15 -> max=5 -> SUCCEEDS!
    // First test moving all 6 cards onto non-empty col 9 (9D) -> usableEmpty=1 -> max=10 -> SUCCEEDS!
    assert(h.apply(s, {Move::Kind::Transfer, 8, 0, 9, 0}, ev));
    assert(s.piles[9].cards.size() == 7u && s.piles[8].cards.empty());
}

void testSpiderRunCompletionAndStockRule() {
    const auto& h = patienceSpatialHandler();
    std::vector<GameEvent> ev;
    GameState s;
    h.deal(s, GameId::Spider2Suit, 9u);
    assertCardConservation(s);
    assert(s.piles[0].cards.size() == 50u);
    // Setup K..2 of Spades on col 9 (with a face-down card beneath), and Ace of Spades on col 10.
    s.piles[9].cards.clear();
    s.piles[9].cards.push_back(Card::make(Suit::Hearts, Rank::Four, false, 0));
    for (int r = 13; r >= 2; --r) {
        s.piles[9].cards.push_back(Card::make(Suit::Spades, static_cast<Rank>(r), true, 0));
    }
    s.piles[10].cards = {Card::make(Suit::Spades, Rank::Ace, true, 0)};
    const int scoreBefore = s.score;
    assert(h.apply(s, {Move::Kind::Transfer, 10, 0, 9, 0}, ev));
    // Completed run auto-removed to Foundation 1, score +100 - 1, hidden 4H flipped face-up!
    assert(s.piles[1].cards.size() == 13u);
    assert(s.piles[9].cards.size() == 1u && s.piles[9].cards[0].faceUp());
    assert(s.score == scoreBefore + 99);
    // Col 10 is now empty and >=10 cards on tableau -> Stock click must be rejected!
    assert(!h.apply(s, {Move::Kind::ClickPile, 0, -1, -1, 0}, ev));
}

void testYukonGroupTransfer() {
    const auto& h = patienceSpatialHandler();
    std::vector<GameEvent> ev;
    GameState s;
    h.deal(s, GameId::Yukon, 11u);
    assertCardConservation(s);
    assert(s.piles[4].cards.size() == 1u && s.piles[10].cards.size() == 11u);
    for (auto& p : s.piles) p.cards.clear();
    // Unsorted group on col 4: face-down 2C, face-up 7H, face-up KS, face-up 3C.
    s.piles[4].cards = {
        Card::make(Suit::Clubs, Rank::Two, false),
        Card::make(Suit::Hearts, Rank::Seven, true),
        Card::make(Suit::Spades, Rank::King, true),
        Card::make(Suit::Clubs, Rank::Three, true),
    };
    s.piles[5].cards = {Card::make(Suit::Spades, Rank::Eight, true)};
    // Move 7H + KS + 3C onto 8S -> valid Yukon group move!
    assert(h.apply(s, {Move::Kind::Transfer, 4, 1, 5, 0}, ev));
    assert(s.piles[5].cards.size() == 4u);
    assert(s.piles[4].cards.size() == 1u && s.piles[4].cards[0].faceUp());
}

void testTriPeaksExposureAndWrap() {
    const auto& h = patienceSpatialHandler();
    std::vector<GameEvent> ev;
    GameState s;
    h.deal(s, GameId::TriPeaks, 14u);
    assertCardConservation(s);
    assert(!s.piles[9].cards[0].faceUp());
    assert(s.piles[18].cards[0].faceUp() && s.piles[19].cards[0].faceUp());
    // Force cards at slots 18 (King), 19 (Queen), and Waste (Ace) so K<->A wrap clears 18, then Q clears 19, exposing 9!
    s.piles[18].cards[0] = Card::make(Suit::Spades, Rank::King, true);
    s.piles[19].cards[0] = Card::make(Suit::Hearts, Rank::Queen, true);
    s.piles[29].cards[0] = Card::make(Suit::Clubs, Rank::Ace, true);
    // Covered slot 9 must fail even if we click it!
    assert(!h.apply(s, {Move::Kind::ClickPile, 9, 0, -1, 0}, ev));
    // Clear slot 18 (K on A wrap) via ClickPile.
    assert(h.apply(s, {Move::Kind::ClickPile, 18, 0, -1, 0}, ev));
    assert(s.piles[18].cards.empty() && !s.piles[9].cards[0].faceUp());
    // Clear slot 19 (Q on K) via Transfer -> parent slot 9 flips face-up!
    assert(h.apply(s, {Move::Kind::Transfer, 19, 0, 29, 0}, ev));
    assert(s.piles[19].cards.empty() && s.piles[9].cards[0].faceUp());
}

void testPyramidBase13AndSelection() {
    const auto& h = patienceSpatialHandler();
    std::vector<GameEvent> ev;
    GameState s;
    h.deal(s, GameId::Pyramid, 21u);
    assertCardConservation(s);
    // Set bottom exposed slots: 21 = King, 22 = 8H, 23 = 5S, 24 = 4C.
    s.piles[21].cards[0] = Card::make(Suit::Spades, Rank::King, true);
    s.piles[22].cards[0] = Card::make(Suit::Hearts, Rank::Eight, true);
    s.piles[23].cards[0] = Card::make(Suit::Spades, Rank::Five, true);
    s.piles[24].cards[0] = Card::make(Suit::Clubs, Rank::Four, true);
    // Covered slot 0 cannot be clicked.
    assert(!h.apply(s, {Move::Kind::ClickPile, 0, 0, -1, 0}, ev));
    // Exposed King clears immediately.
    assert(h.apply(s, {Move::Kind::ClickPile, 21, 0, -1, 0}, ev));
    assert(s.piles[21].cards.empty() && s.piles[30].cards.size() == 1u);
    // Click 8H -> marks state.selected[uid].
    const std::uint8_t uid8 = s.piles[22].cards[0].uid();
    assert(h.apply(s, {Move::Kind::ClickPile, 22, 0, -1, 0}, ev));
    assert(s.selected[uid8] == 1u);
    // Click 4C (8+4=12 != 13) -> rejected, state preserved!
    const GameState mid = s;
    assert(!h.apply(s, {Move::Kind::ClickPile, 24, 0, -1, 0}, ev));
    assertStatesEqual(s, mid);
    // Click 5S (8+5=13) -> clears BOTH to foundation and clears selection!
    assert(h.apply(s, {Move::Kind::ClickPile, 23, 0, -1, 0}, ev));
    assert(s.piles[22].cards.empty() && s.piles[23].cards.empty());
    assert(s.piles[30].cards.size() == 3u && s.selected[uid8] == 0u);
}

void testGolfFortyThievesCanfield() {
    const auto& h = patienceSpatialHandler();
    std::vector<GameEvent> ev;
    // Golf: wrap A<->K.
    GameState g;
    h.deal(g, GameId::Golf, 3u);
    assertCardConservation(g);
    g.piles[0].cards.back() = Card::make(Suit::Diamonds, Rank::Ace, true);
    g.piles[8].cards.back() = Card::make(Suit::Spades, Rank::King, true);
    assert(h.apply(g, {Move::Kind::ClickPile, 0, -1, -1, 0}, ev));
    assert(g.piles[0].cards.size() == 4u && g.piles[8].cards.size() == 2u);

    // Forty Thieves: single card same-suit & any card to empty col.
    GameState ft;
    h.deal(ft, GameId::FortyThieves, 4u);
    assertCardConservation(ft);
    ft.piles[10].cards = {Card::make(Suit::Spades, Rank::Nine, true)};
    ft.piles[11].cards = {Card::make(Suit::Spades, Rank::Ten, true)};
    ft.piles[12].cards.clear();
    assert(h.apply(ft, {Move::Kind::Transfer, 10, 0, 11, 0}, ev));
    assert(ft.piles[11].cards.size() == 2u);
    // Multi-card move must fail.
    assert(!h.apply(ft, {Move::Kind::Transfer, 11, 0, 12, 0}, ev));
    // Single top card onto empty col 12 succeeds.
    assert(h.apply(ft, {Move::Kind::Transfer, 11, 1, 12, 0}, ev));

    // Canfield: Reserve auto-fill & wrapping tableau K on A.
    GameState cf;
    h.deal(cf, GameId::Canfield, 6u);
    assertCardConservation(cf);
    assert(cf.piles[0].cards.size() == 13u && cf.piles[0].cards.back().faceUp());
    cf.piles[7].cards = {Card::make(Suit::Hearts, Rank::King, true)};
    cf.piles[8].cards = {Card::make(Suit::Spades, Rank::Ace, true)};
    assert(h.apply(cf, {Move::Kind::Transfer, 7, 0, 8, 0}, ev));
    // Col 7 was emptied -> auto-filled from Reserve (now 12 left in Reserve, top face-up)!
    assert(cf.piles[8].cards.size() == 2u);
    assert(cf.piles[7].cards.size() == 1u);
    assert(cf.piles[0].cards.size() == 12u && cf.piles[0].cards.back().faceUp());
}

void testAcesUpAndClockPatience() {
    const auto& h = patienceSpatialHandler();
    std::vector<GameEvent> ev;
    // Aces Up: Ace beats King of same suit!
    GameState au;
    h.deal(au, GameId::AcesUp, 12u);
    assertCardConservation(au);
    au.piles[1].cards = {Card::make(Suit::Spades, Rank::Ace, true)};
    au.piles[2].cards = {Card::make(Suit::Spades, Rank::King, true)};
    au.piles[3].cards = {Card::make(Suit::Hearts, Rank::Two, true)};
    au.piles[4].cards = {Card::make(Suit::Clubs, Rank::Three, true)};
    // Ace of Spades cannot be discarded; King of Spades CAN be discarded!
    assert(!h.apply(au, {Move::Kind::ClickPile, 1, -1, -1, 0}, ev));
    assert(h.apply(au, {Move::Kind::ClickPile, 2, -1, -1, 0}, ev));
    assert(au.piles[2].cards.empty() && au.piles[5].cards.size() == 1u);
    // Move 3C into empty col 2.
    assert(h.apply(au, {Move::Kind::Transfer, 4, 0, 2, 0}, ev));
    assert(au.piles[2].cards.size() == 1u && au.piles[4].cards.empty());

    // Clock Patience: step & auto-step with 52-card conservation.
    GameState ck;
    h.deal(ck, GameId::ClockPatience, 19u);
    assertCardConservation(ck);
    assert(ck.actions.size() == 2u);
    assert(ck.piles[12].cards.back().faceUp());
    const Card activeCard = ck.piles[12].cards.back();
    const int targetPile = static_cast<int>(activeCard.rankValue()) - 1;
    assert(h.apply(ck, {Move::Kind::Action, -1, -1, -1, 1}, ev));
    assert(ck.piles[static_cast<std::size_t>(targetPile)].cards.front().sameIdentity(activeCard));
    assertCardConservation(ck);
    // Auto-step finishes the shift cleanly to Won or Lost.
    assert(h.apply(ck, {Move::Kind::Action, -1, -1, -1, 2}, ev));
    assert(ck.outcome == GameOutcome::Won || ck.outcome == GameOutcome::Lost);
    assertCardConservation(ck);
}

std::pair<int, int> findConcentrationMatchAndMismatch(const GameState& co) {
    const Card c0 = co.piles[0].cards[0];
    int matchIdx = -1;
    int misIdx = -1;
    for (int i = 1; i < 24; ++i) {
        const Card ci = co.piles[static_cast<std::size_t>(i)].cards[0];
        if (ci.rankValue() == c0.rankValue() && ci.isRed() == c0.isRed()) matchIdx = i;
        else if (misIdx < 0) misIdx = i;
    }
    return {matchIdx, misIdx};
}

void testConcentrationMechanics() {
    const auto& h = patienceSpatialHandler();
    std::vector<GameEvent> ev;
    GameState co;
    h.deal(co, GameId::Concentration, 8u);
    assertCardConservation(co);
    const auto [matchIdx, misIdx] = findConcentrationMatchAndMismatch(co);
    assert(matchIdx > 0 && misIdx > 0);
    assert(h.apply(co, {Move::Kind::ClickPile, 0, 0, -1, 0}, ev));
    assert(h.apply(co, {Move::Kind::ClickPile, misIdx, 0, -1, 0}, ev));
    assert(co.piles[0].cards[0].faceUp() && co.piles[static_cast<std::size_t>(misIdx)].cards[0].faceUp());
    assert(co.actions[0].enabled);
    assert(h.apply(co, {Move::Kind::Action, -1, -1, -1, 1}, ev));
    assert(!co.piles[0].cards[0].faceUp() && !co.piles[static_cast<std::size_t>(misIdx)].cards[0].faceUp());
    assert(h.apply(co, {Move::Kind::ClickPile, 0, 0, -1, 0}, ev));
    assert(h.apply(co, {Move::Kind::ClickPile, matchIdx, 0, -1, 0}, ev));
    assert(co.piles[0].cards.empty() && co.piles[static_cast<std::size_t>(matchIdx)].cards.empty());
    assert(co.piles[24].cards.size() == 2u && co.score == 25);
    for (int step = 0; step < 30 && co.outcome == GameOutcome::InProgress; ++step) {
        const auto m = h.hint(co);
        assert(m.has_value() && h.apply(co, *m, ev));
        assertCardConservation(co);
    }
    assert(co.outcome == GameOutcome::Won);
}

void testFiftyTwoPickupMechanics() {
    const auto& h = patienceSpatialHandler();
    std::vector<GameEvent> ev;
    GameState pk;
    h.deal(pk, GameId::FiftyTwoPickup, 31u);
    assertCardConservation(pk);
    assert(pk.piles[0].cards.size() == 52u && pk.piles[1].cards.empty());
    for (Card c : pk.piles[0].cards) {
        const std::size_t u = c.uid();
        assert(pk.scatterX[u] >= 0.10f && pk.scatterX[u] <= 0.90f);
        assert(pk.scatterY[u] >= 0.14f && pk.scatterY[u] <= 0.84f);
        assert(pk.scatterRot[u] >= -2.8f && pk.scatterRot[u] <= 2.8f);
    }
    for (int step = 1; step <= 52; ++step) {
        const Move m = (step % 3 == 0) ? Move{Move::Kind::Transfer, 0, 0, 1, 0}
                                       : Move{Move::Kind::ClickPile, 0, (step % 2 == 0) ? -1 : 0, -1, 0};
        assert(h.apply(pk, m, ev));
        assert(pk.piles[1].cards.size() == static_cast<std::size_t>(step));
        assert(pk.statusNote.find("Recovered " + std::to_string(step) + "/52") != std::string::npos);
        assertCardConservation(pk);
    }
    assert(pk.outcome == GameOutcome::Won);
}

void runSinglePlayout(GameId id, std::uint32_t seed) {
    const auto& h = patienceSpatialHandler();
    GameState s;
    h.deal(s, id, seed);
    assertCardConservation(s);
    Rng pickRng(seed * 1315423911u + static_cast<std::uint32_t>(id) + 17u);
    std::vector<GameEvent> ev;
    for (int step = 0; step < 80 && s.outcome == GameOutcome::InProgress; ++step) {
        ev.clear();
        if (h.canAutoComplete(s)) {
            assert(h.stepAutoComplete(s, ev));
            assertCardConservation(s);
            continue;
        }
        const auto legal = h.legal(s);
        if (legal.empty()) break;
        const auto hinted = h.hint(s);
        const Move chosen = (hinted.has_value() && (step % 2 == 0))
                                ? *hinted
                                : legal[pickRng.uniform(static_cast<std::uint32_t>(legal.size()))];
        assert(h.apply(s, chosen, ev));
        assertCardConservation(s);
    }
}

void testCanfieldWrapAndFreeCellAutoComplete() {
    const auto& h = patienceSpatialHandler();
    std::vector<GameEvent> ev;
    // Canfield wrapping foundation build: base rank = Queen -> Queen, King, Ace, Two!
    GameState cf;
    h.deal(cf, GameId::Canfield, 15u);
    cf.extra[0] = 12; // Queen base rank
    cf.piles[3].cards = {Card::make(Suit::Spades, Rank::Queen, true)};
    cf.piles[7].cards = {Card::make(Suit::Spades, Rank::King, true)};
    cf.piles[8].cards = {Card::make(Suit::Spades, Rank::Ace, true)};
    assert(h.apply(cf, {Move::Kind::Transfer, 7, 0, 3, 0}, ev));
    assert(h.apply(cf, {Move::Kind::Transfer, 8, 0, 3, 0}, ev));
    assert(cf.piles[3].cards.size() == 3u && cf.piles[3].cards.back().rank() == Rank::Ace);

    // FreeCell auto-complete to Victory.
    GameState fc;
    h.deal(fc, GameId::FreeCell, 2u);
    for (auto& p : fc.piles) p.cards.clear();
    for (std::uint8_t su = 0; su < 4; ++su) {
        for (std::uint8_t r = 1; r <= 10; ++r) {
            fc.piles[4u + su].cards.push_back(Card::make(static_cast<Suit>(su), static_cast<Rank>(r), true));
        }
        fc.piles[8u + su].cards.push_back(Card::make(static_cast<Suit>(su), Rank::King, true));
        fc.piles[8u + su].cards.push_back(Card::make(static_cast<Suit>(su), Rank::Queen, true));
        fc.piles[su].cards.push_back(Card::make(static_cast<Suit>(su), Rank::Jack, true));
    }
    assertCardConservation(fc);
    assert(h.canAutoComplete(fc));
    int steps = 0;
    while (h.canAutoComplete(fc) && steps++ < 20) assert(h.stepAutoComplete(fc, ev));
    assert(fc.outcome == GameOutcome::Won);
    assertCardConservation(fc);
}

void testAcesUpAndClockCraftedVictory() {
    const auto& h = patienceSpatialHandler();
    std::vector<GameEvent> ev;
    // Aces Up crafted win: 4 Aces + one 2S on col 4 (beaten by AS on col 1) -> discard 2S -> Won!
    GameState au;
    h.deal(au, GameId::AcesUp, 20u);
    for (auto& p : au.piles) p.cards.clear();
    for (std::uint8_t su = 0; su < 4; ++su) {
        au.piles[1u + su].cards.push_back(Card::make(static_cast<Suit>(su), Rank::Ace, true));
        for (std::uint8_t r = 2; r <= 13; ++r) {
            if (su == 0 && r == 2) continue;
            au.piles[5].cards.push_back(Card::make(static_cast<Suit>(su), static_cast<Rank>(r), true));
        }
    }
    au.piles[4].cards.push_back(Card::make(Suit::Spades, Rank::Two, true));
    assertCardConservation(au);
    assert(h.apply(au, {Move::Kind::ClickPile, 4, -1, -1, 0}, ev));
    assert(au.outcome == GameOutcome::Won);
    assertCardConservation(au);

    // Clock Patience crafted winning cycle (every card points to next pile in one 52-card Eulerian loop!).
    GameState ck;
    h.deal(ck, GameId::ClockPatience, 25u);
    for (auto& p : ck.piles) p.cards.clear();
    for (int sIdx = 0; sIdx < 4; ++sIdx) {
        for (int p = 0; p < 13; ++p) {
            const int nextRank = ((p + 1) % 13) + 1;
            ck.piles[static_cast<std::size_t>(p)].cards.push_back(
                Card::make(static_cast<Suit>(sIdx), static_cast<Rank>(nextRank), false, 0));
        }
    }
    ck.piles[12].cards.back().setFaceUp(true);
    ck.extra[0] = 12;
    assertCardConservation(ck);
    assert(h.apply(ck, {Move::Kind::Action, -1, -1, -1, 2}, ev));
    assert(ck.outcome == GameOutcome::Won);
    assertCardConservation(ck);
}

void testTwentySeedPlayoutsAllSixteen() {
    for (std::uint8_t raw = 0; raw <= static_cast<std::uint8_t>(GameId::FiftyTwoPickup); ++raw) {
        const auto id = static_cast<GameId>(raw);
        for (std::uint32_t seed = 1; seed <= 20; ++seed) {
            runSinglePlayout(id, seed);
        }
    }
}

} // namespace

int main() {
    testAllDealsDeterminismAndInvalidPreservation();
    testInvalidMovePreservesState();
    testKlondikeDrawAndRecycle();
    testKlondikeAutoComplete();
    testKlondikeFlipAndKingEmpty();
    testFreeCellMsDeal1AndSupermove();
    testSpiderRunCompletionAndStockRule();
    testYukonGroupTransfer();
    testTriPeaksExposureAndWrap();
    testPyramidBase13AndSelection();
    testGolfFortyThievesCanfield();
    testAcesUpAndClockPatience();
    testConcentrationMechanics();
    testFiftyTwoPickupMechanics();
    testCanfieldWrapAndFreeCellAutoComplete();
    testAcesUpAndClockCraftedVictory();
    testTwentySeedPlayoutsAllSixteen();
    std::cout << "test_solitaire: all 16 Patience & Spatial procedures verified (incl. 320 playouts).\n";
    return 0;
}
