// SPDX-License-Identifier: GPL-3.0-only
#include "bc98/engine_families.h"

#include <algorithm>
#include <array>
#undef NDEBUG
#include <cassert>
#include <cstddef>
#include <iostream>
#include <span>
#include <vector>

namespace bc98::detail {
int evaluateVideoPokerMultiplier(const std::vector<Card>& cards, const char** outName = nullptr);
bool baccaratBankerShouldDraw(int bankerTotal, bool playerDrew, int playerThirdVal) noexcept;
Suit euchreSameColor(Suit s) noexcept;
Suit euchreEffectiveSuit(Card c, Suit trump) noexcept;
int euchreCardStrength(Card c, Suit trump, Suit leadSuit) noexcept;
int ginRummyMinDeadwood(std::span<const Card> hand);
int scoreCribbageHand(const std::array<Card, 4>& hand, Card starter, bool isCrib) noexcept;
int scoreCribbagePegging(std::span<const Card> sequence, int runningCount) noexcept;
} // namespace bc98::detail

namespace {

using namespace bc98;

const FamilyHandler& handlerForMulti(GameId id) noexcept {
    const auto v = static_cast<std::uint8_t>(id);
    if (v <= static_cast<std::uint8_t>(GameId::CasinoWar)) return casinoHandler();
    if (v <= static_cast<std::uint8_t>(GameId::OhHell)) return trickHandler();
    return meldHandler();
}

std::size_t expectedDeckSize(GameId id) noexcept {
    return (id == GameId::Euchre) ? 24u : 52u;
}

void assertCardConservation(const GameState& s, std::size_t expected) {
    std::array<bool, 104> seen{};
    std::size_t total = 0;
    for (const Pile& pile : s.piles) {
        assert(pile.normX >= 0.0f && pile.normX <= 1.0f);
        assert(pile.normY >= 0.0f && pile.normY <= 1.0f);
        for (Card c : pile.cards) {
            assert(c.valid());
            const std::uint8_t uid = c.uid();
            assert(uid < 104u);
            assert(!seen[uid]);
            seen[uid] = true;
            ++total;
        }
    }
    assert(total == expected);
}

void assertStatesEqual(const GameState& a, const GameState& b) {
    assert(a.id == b.id && a.seed == b.seed && a.bankroll == b.bankroll);
    assert(a.piles.size() == b.piles.size());
    for (std::size_t i = 0; i < a.piles.size(); ++i) {
        assert(a.piles[i].cards == b.piles[i].cards);
    }
    assert(a.actions.size() == b.actions.size());
}

void testDealInvariantsAndDeterminism() {
    for (std::uint8_t raw = static_cast<std::uint8_t>(GameId::Blackjack);
         raw <= static_cast<std::uint8_t>(GameId::Cribbage); ++raw) {
        const auto id = static_cast<GameId>(raw);
        const auto& h = handlerForMulti(id);
        GameState s1;
        GameState s2;
        h.deal(s1, id, 42u);
        h.deal(s2, id, 42u);
        assertCardConservation(s1, expectedDeckSize(id));
        assertStatesEqual(s1, s2);
        assert(s1.cribbage.visible == (id == GameId::Cribbage));
        assert(s1.outcome == GameOutcome::InProgress);
        assert(!h.canAutoComplete(s1));
    }
}

void testVisibleTotals() {
    using namespace bc98;
    Pile hand;
    hand.cards = {Card::make(Suit::Hearts,Rank::Ace,true), Card::make(Suit::Clubs,Rank::Ten,false)};
    assert(visibleHandValue(GameId::Blackjack,hand) == "11 showing");
    hand.cards.back() = Card::make(Suit::Hearts,Rank::Five,false);
    assert(visibleHandValue(GameId::Blackjack,hand) == "11 showing");
    assert(visibleHandValue(GameId::Baccarat,hand) == "1");
    hand.cards.back().setFaceUp(true);
    assert(visibleHandValue(GameId::Blackjack,hand) == "Soft 16");
    hand.cards.push_back(Card::make(Suit::Clubs,Rank::King,true));
    assert(visibleHandValue(GameId::Blackjack,hand) == "16");
    assert(visibleHandValue(GameId::Baccarat,hand) == "6");
}

void testBlackjackRules() {
    GameState s;
    std::vector<GameEvent> ev;
    casinoHandler().deal(s, GameId::Blackjack, 1u);

    // Craft natural 21 for player (A♠ + K♥) vs dealer (9♣ + 8♦).
    s.piles[1].cards.clear();
    s.piles[2].cards.clear();
    s.piles[3].cards.clear();
    s.piles[0].cards = makeStandardDeck(false, 0);
    auto removeCard = [&](Card target) {
        auto& v = s.piles[0].cards;
        v.erase(std::remove_if(v.begin(), v.end(),
                               [&](Card c) { return c.sameIdentity(target); }),
                v.end());
    };
    const std::array<Card, 4> topCards{
        Card::make(Suit::Diamonds, Rank::Eight), // dealt 4th (dealer hole)
        Card::make(Suit::Hearts, Rank::King),    // dealt 3rd (player 2nd)
        Card::make(Suit::Clubs, Rank::Nine),     // dealt 2nd (dealer up)
        Card::make(Suit::Spades, Rank::Ace),     // dealt 1st (player 1st)
    };
    for (Card c : topCards) removeCard(c);
    for (Card c : topCards) s.piles[0].cards.push_back(c);
    s.bankroll = 100;
    s.roundNumber = 1;
    s.internalPhase = 1;
    assert(casinoHandler().apply(s, {Move::Kind::Action, -1, -1, -1, 4}, ev));
    assert(s.bankroll == 115); // 3:2 natural payout (+15 on 10 bet)
    assertCardConservation(s, 52u);

    // Soft Ace demotion + Stand vs Dealer < 17 draw.
    s.piles[0].cards.clear();
    s.piles[1].cards = {Card::make(Suit::Clubs, Rank::Six, true), Card::make(Suit::Diamonds, Rank::Ten, false)};
    s.piles[2].cards = {Card::make(Suit::Spades, Rank::Ace, true), Card::make(Suit::Hearts, Rank::Six, true)};
    s.piles[3].cards.clear();
    auto deck = makeStandardDeck(false, 0);
    for (Card c : deck) {
        const bool used = c.sameIdentity(s.piles[1].cards[0]) || c.sameIdentity(s.piles[1].cards[1]) ||
                          c.sameIdentity(s.piles[2].cards[0]) || c.sameIdentity(s.piles[2].cards[1]);
        if (!used) s.piles[0].cards.push_back(c);
    }
    // Put Ten of Clubs at top of shoe so Hit turns soft 17 into hard 17 (not bust!).
    auto it10 = std::find_if(s.piles[0].cards.begin(), s.piles[0].cards.end(), [](Card c) {
        return c.sameIdentity(Card::make(Suit::Spades, Rank::Ten));
    });
    std::swap(*it10, s.piles[0].cards.back());
    s.bankroll = 90;
    s.currentBet = 10;
    s.internalPhase = 0;
    s.outcome = GameOutcome::InProgress;
    assert(casinoHandler().apply(s, {Move::Kind::Action, -1, -1, -1, 1}, ev)); // Hit
    assert(s.internalPhase == 0);                                             // Still 17, not busted!
    assert(casinoHandler().apply(s, {Move::Kind::Action, -1, -1, -1, 2}, ev)); // Stand
    assert(s.piles[1].cards.size() >= 3u);                                    // Dealer had 16, drew at least 1!
    assertCardConservation(s, 52u);
}

void testVideoPokerPaytableAndHold() {
    using detail::evaluateVideoPokerMultiplier;
    const std::vector<Card> royal{
        Card::make(Suit::Spades, Rank::Ten), Card::make(Suit::Spades, Rank::Jack),
        Card::make(Suit::Spades, Rank::Queen), Card::make(Suit::Spades, Rank::King),
        Card::make(Suit::Spades, Rank::Ace)};
    assert(evaluateVideoPokerMultiplier(royal) == 250);

    const std::vector<Card> wheelSf{
        Card::make(Suit::Hearts, Rank::Ace), Card::make(Suit::Hearts, Rank::Two),
        Card::make(Suit::Hearts, Rank::Three), Card::make(Suit::Hearts, Rank::Four),
        Card::make(Suit::Hearts, Rank::Five)};
    assert(evaluateVideoPokerMultiplier(wheelSf) == 50);

    const std::vector<Card> fourKind{
        Card::make(Suit::Spades, Rank::Seven), Card::make(Suit::Hearts, Rank::Seven),
        Card::make(Suit::Clubs, Rank::Seven), Card::make(Suit::Diamonds, Rank::Seven),
        Card::make(Suit::Spades, Rank::Two)};
    assert(evaluateVideoPokerMultiplier(fourKind) == 25);

    const std::vector<Card> fullHouse{
        Card::make(Suit::Spades, Rank::Nine), Card::make(Suit::Hearts, Rank::Nine),
        Card::make(Suit::Clubs, Rank::Nine), Card::make(Suit::Diamonds, Rank::Three),
        Card::make(Suit::Spades, Rank::Three)};
    assert(evaluateVideoPokerMultiplier(fullHouse) == 9);

    const std::vector<Card> jacksOrBetter{
        Card::make(Suit::Spades, Rank::Jack), Card::make(Suit::Hearts, Rank::Jack),
        Card::make(Suit::Clubs, Rank::Two), Card::make(Suit::Diamonds, Rank::Five),
        Card::make(Suit::Spades, Rank::Nine)};
    assert(evaluateVideoPokerMultiplier(jacksOrBetter) == 1);

    const std::vector<Card> lowPair{
        Card::make(Suit::Spades, Rank::Ten), Card::make(Suit::Hearts, Rank::Ten),
        Card::make(Suit::Clubs, Rank::Two), Card::make(Suit::Diamonds, Rank::Five),
        Card::make(Suit::Spades, Rank::Nine)};
    assert(evaluateVideoPokerMultiplier(lowPair) == 0);

    // Hold toggle + Draw replaces unheld cards only.
    GameState s;
    std::vector<GameEvent> ev;
    casinoHandler().deal(s, GameId::VideoPoker, 7u);
    const Card held0 = s.piles[1].cards[0];
    const Card unheld1 = s.piles[1].cards[1];
    assert(casinoHandler().apply(s, {Move::Kind::SelectCard, 1, 0, -1, 0}, ev));
    assert(s.selected[held0.uid()] == 1u);
    assert(casinoHandler().apply(s, {Move::Kind::Action, -1, -1, -1, 1}, ev));
    assert(s.piles[1].cards[0].sameIdentity(held0));
    assert(!s.piles[1].cards[1].sameIdentity(unheld1));
    assertCardConservation(s, 52u);
}

void testBaccaratAndCasinoWarRules() {
    using detail::baccaratBankerShouldDraw;
    assert(baccaratBankerShouldDraw(5, false, 0));
    assert(!baccaratBankerShouldDraw(6, false, 0));
    assert(baccaratBankerShouldDraw(3, true, 7));
    assert(!baccaratBankerShouldDraw(3, true, 8));
    assert(baccaratBankerShouldDraw(4, true, 2));
    assert(!baccaratBankerShouldDraw(4, true, 1));
    assert(baccaratBankerShouldDraw(5, true, 4));
    assert(!baccaratBankerShouldDraw(5, true, 3));
    assert(baccaratBankerShouldDraw(6, true, 6));
    assert(!baccaratBankerShouldDraw(6, true, 5));
    assert(!baccaratBankerShouldDraw(7, true, 6));

    // Casino War tie -> Escalate burns 3 cards & deals war cards.
    GameState w;
    std::vector<GameEvent> ev;
    casinoHandler().deal(w, GameId::CasinoWar, 3u);
    auto& stock = w.piles[0].cards;
    auto pull = [&](Card target) {
        auto it = std::find_if(stock.begin(), stock.end(),
                               [&](Card c) { return c.sameIdentity(target); });
        Card c = *it;
        stock.erase(it);
        return c;
    };
    const Card pTie = pull(Card::make(Suit::Spades, Rank::King));
    const Card dTie = pull(Card::make(Suit::Hearts, Rank::King));
    stock.push_back(dTie);
    stock.push_back(pTie);
    assert(casinoHandler().apply(w, {Move::Kind::Action, -1, -1, -1, 1}, ev)); // Deal -> tie
    assert(w.internalPhase == 1);                                              // WarDecision
    const std::size_t discardBefore = w.piles[3].cards.size();
    assert(casinoHandler().apply(w, {Move::Kind::Action, -1, -1, -1, 2}, ev)); // Escalate to War
    assert(w.piles[3].cards.size() == discardBefore + 3u);                     // 3 burn cards!
    assert(w.piles[2].cards.size() == 2u && w.piles[1].cards.size() == 2u);
    assertCardConservation(w, 52u);

    // Surrender refunds 50%.
    GameState w2;
    casinoHandler().deal(w2, GameId::CasinoWar, 4u);
    w2.internalPhase = 1;
    w2.bankroll = 90;
    w2.currentBet = 10;
    assert(casinoHandler().apply(w2, {Move::Kind::Action, -1, -1, -1, 3}, ev)); // Surrender
    assert(w2.bankroll == 95);
}

void testEuchreBowerOrdering() {
    using detail::euchreCardStrength;
    using detail::euchreEffectiveSuit;
    const Card jSpades = Card::make(Suit::Spades, Rank::Jack);
    const Card jClubs = Card::make(Suit::Clubs, Rank::Jack);
    const Card aSpades = Card::make(Suit::Spades, Rank::Ace);
    const Card kSpades = Card::make(Suit::Spades, Rank::King);
    const Card aClubs = Card::make(Suit::Clubs, Rank::Ace);
    const Card jHearts = Card::make(Suit::Hearts, Rank::Jack);
    const Card jDiamonds = Card::make(Suit::Diamonds, Rank::Jack);

    // Trump = Spades: J♣ is Left Bower -> effective suit Spades!
    assert(euchreEffectiveSuit(jClubs, Suit::Spades) == Suit::Spades);
    assert(euchreEffectiveSuit(jSpades, Suit::Spades) == Suit::Spades);
    assert(euchreEffectiveSuit(jHearts, Suit::Spades) == Suit::Hearts);
    assert(euchreEffectiveSuit(jDiamonds, Suit::Hearts) == Suit::Hearts);

    // Strict strength ordering under Trump = Spades, Lead = Clubs:
    const int sRight = euchreCardStrength(jSpades, Suit::Spades, Suit::Clubs);
    const int sLeft = euchreCardStrength(jClubs, Suit::Spades, Suit::Clubs);
    const int sAceTrump = euchreCardStrength(aSpades, Suit::Spades, Suit::Clubs);
    const int sKingTrump = euchreCardStrength(kSpades, Suit::Spades, Suit::Clubs);
    const int sAceLead = euchreCardStrength(aClubs, Suit::Spades, Suit::Clubs);
    const int sOffSuit = euchreCardStrength(jHearts, Suit::Spades, Suit::Clubs);
    assert(sRight > sLeft && sLeft > sAceTrump && sAceTrump > sKingTrump);
    assert(sKingTrump > sAceLead && sAceLead > sOffSuit && sOffSuit == 0);
}

void testOhHellHookAndHeartsTwoOfClubs() {
    // Oh Hell: force South as dealer (extra[2] == 3) with handSize=5, bidSum=3 -> bid 2 is hooked!
    GameState oh;
    std::vector<GameEvent> ev;
    trickHandler().deal(oh, GameId::OhHell, 11u);
    oh.internalPhase = 0;
    oh.activeSeat = 0;
    oh.aiTurnPending = false;
    oh.extra[1] = 5;
    oh.extra[2] = 3;
    oh.extra[3] = 3; // Hooked bid = 5 - 3 = 2!
    const auto moves = trickHandler().legal(oh);
    for (const Move& m : moves) assert(m.actionCode != 2);
    assert(!trickHandler().apply(oh, {Move::Kind::Action, -1, -1, -1, 2}, ev));
    assert(trickHandler().apply(oh, {Move::Kind::Action, -1, -1, -1, 1}, ev));

    // Hearts: 2 of Clubs MUST lead Trick 1 when South holds it.
    GameState h;
    trickHandler().deal(h, GameId::Hearts, 5u);
    // Select 3 cards and confirm pass, then advance to South lead if needed.
    for (int i = 0; i < 3; ++i) {
        assert(trickHandler().apply(h, {Move::Kind::SelectCard, 0, i, -1, 0}, ev));
    }
    assert(trickHandler().apply(h, {Move::Kind::Action, -1, -1, -1, 1}, ev));
    assertCardConservation(h, 52u);
    const Card twoClubs = Card::make(Suit::Clubs, Rank::Two);
    if (h.activeSeat == 0) {
        const auto hMoves = trickHandler().legal(h);
        assert(hMoves.size() == 1u);
        assert(h.piles[0].cards[static_cast<std::size_t>(hMoves[0].cardIndex)].sameIdentity(twoClubs));
    }
}

void testGinRummyDeadwoodDp() {
    using detail::ginRummyMinDeadwood;
    // Perfect 10-card Gin hand: {A♠,A♥,A♣} + {4♦,5♦,6♦} + {9♠,10♠,J♠,Q♠} -> 0 deadwood.
    const std::array<Card, 10> ginHand{
        Card::make(Suit::Spades, Rank::Ace), Card::make(Suit::Hearts, Rank::Ace),
        Card::make(Suit::Clubs, Rank::Ace), Card::make(Suit::Diamonds, Rank::Four),
        Card::make(Suit::Diamonds, Rank::Five), Card::make(Suit::Diamonds, Rank::Six),
        Card::make(Suit::Spades, Rank::Nine), Card::make(Suit::Spades, Rank::Ten),
        Card::make(Suit::Spades, Rank::Jack), Card::make(Suit::Spades, Rank::Queen)};
    assert(ginRummyMinDeadwood(ginHand) == 0);

    // Overlapping set vs 5-card run: run melds 35 (deadwood 14), set melds 21 (deadwood 28).
    const std::array<Card, 7> overlap{
        Card::make(Suit::Spades, Rank::Seven), Card::make(Suit::Hearts, Rank::Seven),
        Card::make(Suit::Clubs, Rank::Seven), Card::make(Suit::Spades, Rank::Five),
        Card::make(Suit::Spades, Rank::Six), Card::make(Suit::Spades, Rank::Eight),
        Card::make(Suit::Spades, Rank::Nine)};
    assert(ginRummyMinDeadwood(overlap) == 14);

    // 4-of-a-kind split into 3-set + 3-run -> deadwood 0!
    const std::array<Card, 6> splitFour{
        Card::make(Suit::Spades, Rank::Seven), Card::make(Suit::Hearts, Rank::Seven),
        Card::make(Suit::Clubs, Rank::Seven), Card::make(Suit::Diamonds, Rank::Seven),
        Card::make(Suit::Spades, Rank::Five), Card::make(Suit::Spades, Rank::Six)};
    assert(ginRummyMinDeadwood(splitFour) == 0);

    // Q-K-A is NOT a valid run in Gin Rummy (deadwood = 10+10+1 = 21).
    const std::array<Card, 3> noWrap{
        Card::make(Suit::Hearts, Rank::Queen), Card::make(Suit::Hearts, Rank::King),
        Card::make(Suit::Hearts, Rank::Ace)};
    assert(ginRummyMinDeadwood(noWrap) == 21);
}

void testCribbageScoringAndPegging() {
    using detail::scoreCribbageHand;
    using detail::scoreCribbagePegging;

    // Legendary 29-hand: 5♠, 5♥, 5♣, J♦ + starter 5♦ = 16 (15s) + 12 (pairs) + 1 (nobs) = 29!
    const std::array<Card, 4> hand29{
        Card::make(Suit::Spades, Rank::Five), Card::make(Suit::Hearts, Rank::Five),
        Card::make(Suit::Clubs, Rank::Five), Card::make(Suit::Diamonds, Rank::Jack)};
    assert(scoreCribbageHand(hand29, Card::make(Suit::Diamonds, Rank::Five), false) == 29);

    // 28-hand: four 5s + 10 starter = 16 (15s) + 12 (pairs) = 28.
    const std::array<Card, 4> hand28{
        Card::make(Suit::Spades, Rank::Five), Card::make(Suit::Hearts, Rank::Five),
        Card::make(Suit::Clubs, Rank::Five), Card::make(Suit::Diamonds, Rank::Five)};
    assert(scoreCribbageHand(hand28, Card::make(Suit::Spades, Rank::Ten), false) == 28);

    // Double-double run of 3: 4,4,5,5,6 (15s: 4+5+6 x4 = 8; pairs: 4; runs: 12) = 24!
    const std::array<Card, 4> ddRun{
        Card::make(Suit::Spades, Rank::Four), Card::make(Suit::Hearts, Rank::Four),
        Card::make(Suit::Spades, Rank::Five), Card::make(Suit::Hearts, Rank::Five)};
    assert(scoreCribbageHand(ddRun, Card::make(Suit::Clubs, Rank::Six), false) == 24);

    // 4-card flush: 4 pts in hand, 0 pts in crib; 5-card flush: 5 pts in both!
    const std::array<Card, 4> flushHand{
        Card::make(Suit::Hearts, Rank::Two), Card::make(Suit::Hearts, Rank::Four),
        Card::make(Suit::Hearts, Rank::Seven), Card::make(Suit::Hearts, Rank::King)};
    assert(scoreCribbageHand(flushHand, Card::make(Suit::Spades, Rank::Nine), false) == 6); // 4 flush + 2 (4+2+9=15)
    assert(scoreCribbageHand(flushHand, Card::make(Suit::Spades, Rank::Nine), true) == 2);  // crib: 0 flush + 2 (15)
    assert(scoreCribbageHand(flushHand, Card::make(Suit::Hearts, Rank::Nine), true) == 7);  // crib: 5 flush + 2 (15)

    // Pegging checks: 15, 31, pairs/trips/quads, out-of-order runs.
    const std::array<Card, 3> peg15Run{
        Card::make(Suit::Spades, Rank::Four), Card::make(Suit::Hearts, Rank::Six),
        Card::make(Suit::Clubs, Rank::Five)};
    assert(scoreCribbagePegging(peg15Run, 15) == 5); // 15 (+2) + run of 3 (+3)

    const std::array<Card, 4> pegRun4{
        Card::make(Suit::Spades, Rank::Four), Card::make(Suit::Hearts, Rank::Six),
        Card::make(Suit::Clubs, Rank::Five), Card::make(Suit::Diamonds, Rank::Three)};
    assert(scoreCribbagePegging(pegRun4, 18) == 4);

    const std::array<Card, 4> pegQuad{
        Card::make(Suit::Spades, Rank::Seven), Card::make(Suit::Hearts, Rank::Seven),
        Card::make(Suit::Clubs, Rank::Seven), Card::make(Suit::Diamonds, Rank::Seven)};
    assert(scoreCribbagePegging(pegQuad, 28) == 12);

    const std::array<Card, 4> peg31{
        Card::make(Suit::Spades, Rank::Ten), Card::make(Suit::Hearts, Rank::King),
        Card::make(Suit::Clubs, Rank::Queen), Card::make(Suit::Diamonds, Rank::Ace)};
    assert(scoreCribbagePegging(peg31, 31) == 2);

    // Live His Heels (+2 when cut starter is a Jack).
    GameState c;
    std::vector<GameEvent> ev;
    meldHandler().deal(c, GameId::Cribbage, 2u);
    auto& stock = c.piles[3].cards;
    auto itJ = std::find_if(stock.begin(), stock.end(), [](Card card) { return card.rank() == Rank::Jack; });
    if (itJ != stock.end()) {
        std::swap(*itJ, stock.back());
        assert(meldHandler().apply(c, {Move::Kind::SelectCard, 0, 0, -1, 0}, ev));
        assert(meldHandler().apply(c, {Move::Kind::SelectCard, 0, 1, -1, 0}, ev));
        assert(meldHandler().apply(c, {Move::Kind::Action, -1, -1, -1, 1}, ev));
        assert(c.cribbage.playerScore == 2); // Round 1 dealer is player -> His Heels +2!
        assertCardConservation(c, 52u);
    }
}

void testCrazyEightsGoFishAndGinLive() {
    std::vector<GameEvent> ev;

    // Crazy Eights: playing an 8 opens suit selection and updates active suit.
    GameState ce;
    meldHandler().deal(ce, GameId::CrazyEights, 8u);
    ce.piles[0].cards[0] = Card::make(Suit::Clubs, Rank::Eight, true);
    assert(meldHandler().apply(ce, {Move::Kind::Transfer, 0, 0, 5, 0}, ev));
    assert(ce.internalPhase == 1); // PickSuit
    assert(meldHandler().apply(ce, {Move::Kind::Action, -1, -1, -1, 11}, ev)); // Hearts
    assert(ce.trumpSuit == Suit::Hearts);

    // Gin Rummy: taking Discard forbids immediately discarding that same card.
    GameState gin;
    meldHandler().deal(gin, GameId::GinRummy, 1u);
    const Card topDisc = gin.piles[3].cards.back();
    assert(meldHandler().apply(gin, {Move::Kind::Action, -1, -1, -1, 2}, ev)); // Take Discard
    auto it = std::find_if(gin.piles[0].cards.begin(), gin.piles[0].cards.end(),
                           [&](Card card) { return card.sameIdentity(topDisc); });
    assert(it != gin.piles[0].cards.end());
    const int sameIdx = static_cast<int>(it - gin.piles[0].cards.begin());
    assert(!meldHandler().apply(gin, {Move::Kind::Transfer, 0, sameIdx, 3, 0}, ev));
    const int otherIdx = (sameIdx == 0) ? 1 : 0;
    assert(meldHandler().apply(gin, {Move::Kind::Transfer, 0, otherIdx, 3, 0}, ev));
    assertCardConservation(gin, 52u);

    // Go Fish: switching target + asking a held rank transfers or fishes while conserving 52 cards.
    GameState gf;
    meldHandler().deal(gf, GameId::GoFish, 9u);
    const int initialTarget = gf.extra[0];
    assert(meldHandler().apply(gf, {Move::Kind::Action, -1, -1, -1, 100}, ev));
    assert(gf.extra[0] != initialTarget);
    const int heldRank = gf.piles[0].cards[0].rankValue();
    assert(meldHandler().apply(gf, {Move::Kind::Action, -1, -1, -1, heldRank}, ev));
    assertCardConservation(gf, 52u);
}

Move choosePlayoutMove(const FamilyHandler& h, const GameState& s, const std::vector<Move>& moves, Rng& rng) {
    const auto hinted = h.hint(s);
    assert(hinted.has_value());
    assert(std::find(moves.begin(), moves.end(), *hinted) != moves.end());
    // For multi-select toggle phases (Video Poker hold, Hearts pass, Cribbage crib), follow hint
    // so the test does not toggle checkboxes forever; elsewhere mix hint & legalMoves!
    const bool hasSelectToggle = std::any_of(moves.begin(), moves.end(), [](const Move& m) {
        return m.kind == Move::Kind::SelectCard;
    });
    if (hasSelectToggle || (rng.nextU32() & 1u) == 0u) return *hinted;
    return moves[rng.uniform(static_cast<std::uint32_t>(moves.size()))];
}

void runSinglePlayout(GameId id, std::uint32_t seed) {
    const auto& h = handlerForMulti(id);
    GameState s;
    h.deal(s, id, seed);
    Rng pickRng(seed * 2654435761u + static_cast<std::uint32_t>(id) + 17u);
    std::vector<GameEvent> ev;

    int steps = 0;
    constexpr int kMaxSteps = 6000;
    while (s.outcome == GameOutcome::InProgress && steps < kMaxSteps) {
        assertCardConservation(s, expectedDeckSize(id));
        if (s.aiTurnPending) {
            assert(h.stepAi(s, ev));
        } else {
            const auto moves = h.legal(s);
            assert(!moves.empty());
            const Move chosen = choosePlayoutMove(h, s, moves, pickRng);
            assert(h.apply(s, chosen, ev));
        }
        ++steps;
    }
    assert(s.outcome != GameOutcome::InProgress);
    assert(steps < kMaxSteps);
    assertCardConservation(s, expectedDeckSize(id));
    assert(s.cribbage.visible == (id == GameId::Cribbage));
    if (id == GameId::Cribbage) {
        assert(s.cribbage.playerScore == 121 || s.cribbage.aiScore == 121);
    }
}

void testFifteenSeedPlayoutsAllTwelveGames() {
    for (std::uint8_t raw = static_cast<std::uint8_t>(GameId::Blackjack);
         raw <= static_cast<std::uint8_t>(GameId::Cribbage); ++raw) {
        const auto id = static_cast<GameId>(raw);
        for (std::uint32_t seed = 1u; seed <= 15u; ++seed) {
            runSinglePlayout(id, seed);
        }
    }
}

} // namespace

int main() {
    testDealInvariantsAndDeterminism();
    testVisibleTotals();
    testBlackjackRules();
    testVideoPokerPaytableAndHold();
    testBaccaratAndCasinoWarRules();
    testEuchreBowerOrdering();
    testOhHellHookAndHeartsTwoOfClubs();
    testGinRummyDeadwoodDp();
    testCribbageScoringAndPegging();
    testCrazyEightsGoFishAndGinLive();
    testFifteenSeedPlayoutsAllTwelveGames();
    std::cout << "test_multi_games: ALL 12 procedures verified across unit tests + 180 full playouts.\n";
    return 0;
}
