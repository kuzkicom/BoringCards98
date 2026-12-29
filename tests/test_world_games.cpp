// SPDX-License-Identifier: GPL-3.0-only
#include "bc98/engine_families.h"

#include <algorithm>
#include <array>
#undef NDEBUG
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <iostream>
#include <span>
#include <vector>

namespace bc98::detail {
bool canDurakBeat(Card attack, Card defense, Suit trump) noexcept;
bool isLegalPreferansPlay(std::span<const Card> hand, Suit leadSuit, bool hasTrump,
                          Suit trumpSuit, Card candidate) noexcept;
int douDizhuRank(Card c) noexcept;
int classifyDouDizhuCombo(std::span<const Card> cards, int* outPrimaryRank = nullptr,
                          int* outLength = nullptr) noexcept;
bool canBeatDouDizhuCombo(std::span<const Card> candidate,
                          std::span<const Card> previous) noexcept;
int bigTwoCardOrder(Card c) noexcept;
int classifyBigTwoCombo(std::span<const Card> cards, int* outStrength = nullptr) noexcept;
bool canBeatBigTwoCombo(std::span<const Card> candidate,
                        std::span<const Card> previous) noexcept;
int zhengRank(Card c) noexcept;
Suit shengJiEffectiveSuit(Card c, Suit trumpSuit) noexcept;
int shengJiCardStrength(Card c, Suit trumpSuit, Suit leadEffectiveSuit) noexcept;
int shengJiCardPoints(Card c) noexcept;

int skatCardPoints(Card c) noexcept;
int skatCardStrength(Card c, int contract, Suit leadSuit) noexcept;
int beloteCardPoints(Card c, bool isTrump) noexcept;
int beloteCardStrength(Card c, Suit trumpSuit, Suit leadSuit) noexcept;
int scopaCardValue(Card c) noexcept;
int scopaPrimieraCardScore(Card c) noexcept;
std::uint32_t chooseScopaCaptureMask(std::span<const Card> table, Card played) noexcept;
int briscolaCardPoints(Card c) noexcept;
int briscolaCardStrength(Card c, Suit trumpSuit, Suit leadSuit) noexcept;
int schnapsenCardPoints(Card c) noexcept;
bool isLegalSchnapsenClosedPlay(std::span<const Card> hand, Card leadCard,
                                Suit trumpSuit, Card candidate) noexcept;
int scorePinochleMelds(std::span<const Card> hand, Suit trumpSuit) noexcept;
} // namespace bc98::detail

namespace {

using namespace bc98;

std::size_t expectedWorldDeckSize(GameId id) noexcept {
    static constexpr std::array<std::size_t, 12> kSizes{
        36u, // Durak
        32u, // Preferans
        54u, // DouDizhu
        52u, // BigTwo
        52u, // ZhengShangyou
        52u, // ShengJi
        32u, // Skat
        32u, // Belote
        40u, // Scopa
        40u, // Briscola
        20u, // Schnapsen
        48u, // Pinochle
    };
    const auto idx = static_cast<std::size_t>(id) - static_cast<std::size_t>(GameId::Durak);
    return kSizes[idx];
}

void assertWorldCardConservation(const GameState& s, std::size_t expected) {
    std::array<bool, 108> seen{};
    std::size_t total = 0;
    for (const Pile& pile : s.piles) {
        assert(pile.normX >= 0.0f && pile.normX <= 1.0f);
        assert(pile.normY >= 0.0f && pile.normY <= 1.0f);
        for (Card c : pile.cards) {
            assert(c.valid());
            const std::uint8_t uid = c.uid();
            assert(uid < 108u);
            assert(!seen[uid]);
            seen[uid] = true;
            ++total;
        }
    }
    assert(total == expected);
}

void testDealInvariantsAllTwelve() {
    const auto& h = worldHandler();
    for (std::uint8_t raw = static_cast<std::uint8_t>(GameId::Durak);
         raw <= static_cast<std::uint8_t>(GameId::Pinochle); ++raw) {
        const auto id = static_cast<GameId>(raw);
        GameState a;
        GameState b;
        h.deal(a, id, 98u);
        h.deal(b, id, 98u);
        assertWorldCardConservation(a, expectedWorldDeckSize(id));
        assert(a.piles.size() == b.piles.size());
        for (std::size_t i = 0; i < a.piles.size(); ++i) {
            assert(a.piles[i].cards == b.piles[i].cards);
        }
        assert(a.outcome == GameOutcome::InProgress);
        assert(!h.canAutoComplete(a));
    }
}

void testDurakThrowInDefenseAndTake() {
    assert(detail::canDurakBeat(Card::make(Suit::Clubs, Rank::Nine),
                                Card::make(Suit::Clubs, Rank::Ace), Suit::Hearts));
    assert(detail::canDurakBeat(Card::make(Suit::Clubs, Rank::Ace),
                                Card::make(Suit::Hearts, Rank::Six), Suit::Hearts));
    assert(!detail::canDurakBeat(Card::make(Suit::Hearts, Rank::Ten),
                                 Card::make(Suit::Clubs, Rank::Ace), Suit::Hearts));

    GameState s;
    std::vector<GameEvent> ev;
    worldHandler().deal(s, GameId::Durak, 1u);
    assert(s.piles[5].label.empty() && std::abs(s.piles[5].normX - 0.50f) < 1e-4f);
    s.trumpSuit = Suit::Hearts;
    s.piles[0].cards = {Card::make(Suit::Clubs, Rank::Seven, true),
                        Card::make(Suit::Spades, Rank::Seven, true),
                        Card::make(Suit::Diamonds, Rank::King, true)};
    s.piles[1].cards = {Card::make(Suit::Clubs, Rank::Ten, false),
                        Card::make(Suit::Spades, Rank::Eight, false)};
    s.piles[2].cards.clear();
    s.piles[3].cards.clear();

    // Attack with 7♣ -> Opponent covers with 10♣ -> Throw-in 7♠ (matches 7 on table), King♦ rejected!
    assert(worldHandler().apply(s, {Move::Kind::Transfer, 0, 0, 5, 0}, ev));
    assert(std::abs(s.piles[5].normX - 0.50f) < 1e-4f);
    assert(s.aiTurnPending);
    assert(worldHandler().stepAi(s, ev));
    assert(s.piles[5].cards.size() == 2u);
    assert(!worldHandler().apply(s, {Move::Kind::Transfer, 0, 1, 6, 0}, ev)); // K♦ not on table
    assert(worldHandler().apply(s, {Move::Kind::Transfer, 0, 0, 6, 0}, ev));  // 7♠ throw-in!
    assert(s.piles[6].cards.size() == 1u);
    assert(s.piles[5].normX < 0.50f && s.piles[6].normX > 0.50f);
    assert(std::abs((s.piles[5].normX + s.piles[6].normX) * 0.5f - 0.50f) < 1e-4f);

    // Test Defender "Take Cards" when Gary attacks South.
    GameState s2;
    worldHandler().deal(s2, GameId::Durak, 2u);
    s2.extra[0] = 1;
    s2.extra[1] = 0;
    s2.activeSeat = 1;
    s2.aiTurnPending = true;
    assert(worldHandler().stepAi(s2, ev)); // Gary leads attack to Bout 1
    assert(s2.activeSeat == 0 && !s2.aiTurnPending);
    const std::size_t before = s2.piles[0].cards.size();
    assert(worldHandler().apply(s2, {Move::Kind::Action, -1, -1, -1, 1}, ev)); // Take Cards
    assert(s2.piles[0].cards.size() == before + 1u);
    assert(std::abs(s2.piles[5].normX - 0.50f) < 1e-4f);
    assert(s2.extra[0] == 1); // Opponent retains attack after Take!
    assertWorldCardConservation(s2, 36u);
}

void testPreferansTalonMustTrumpAndMisere() {
    const std::vector<Card> voidClubsWithTrump{
        Card::make(Suit::Spades, Rank::Seven), Card::make(Suit::Diamonds, Rank::Ace)};
    // Lead = Clubs, Trump = Spades -> void in Clubs MUST play Spades trump!
    assert(detail::isLegalPreferansPlay(voidClubsWithTrump, Suit::Clubs, true, Suit::Spades,
                                        Card::make(Suit::Spades, Rank::Seven)));
    assert(!detail::isLegalPreferansPlay(voidClubsWithTrump, Suit::Clubs, true, Suit::Spades,
                                         Card::make(Suit::Diamonds, Rank::Ace)));

    // Live Misere bid (code 16) + Gary/Brenda pass -> South acquires 2-card Talon (12 cards) & discards 2!
    GameState s;
    std::vector<GameEvent> ev;
    worldHandler().deal(s, GameId::Preferans, 3u);
    assert(worldHandler().apply(s, {Move::Kind::Action, -1, -1, -1, 16}, ev)); // Bid Misere
    while (s.aiTurnPending) assert(worldHandler().stepAi(s, ev));
    if (s.internalPhase == 1) { // South won auction with Misere
        assert(s.piles[0].cards.size() == 12u && s.piles[6].cards.empty());
        assert(worldHandler().apply(s, {Move::Kind::SelectCard, 0, 0, -1, 0}, ev));
        assert(worldHandler().apply(s, {Move::Kind::SelectCard, 0, 1, -1, 0}, ev));
        assert(worldHandler().apply(s, {Move::Kind::Action, -1, -1, -1, 101}, ev));
        assert(s.piles[0].cards.size() == 10u && !s.hasTrump);
    }
    assertWorldCardConservation(s, 32u);
}

void testDouDizhuCombosBombsAndRocket() {
    assert(detail::douDizhuRank(Card::make(Suit::Clubs, Rank::Three)) <
           detail::douDizhuRank(Card::make(Suit::Clubs, Rank::Ace)));
    assert(detail::douDizhuRank(Card::make(Suit::Clubs, Rank::Ace)) <
           detail::douDizhuRank(Card::make(Suit::Clubs, Rank::Two)));
    assert(detail::douDizhuRank(Card::make(Suit::Clubs, Rank::Two)) <
           detail::douDizhuRank(Card::make(Suit::Spades, Rank::SmallJoker)));
    assert(detail::douDizhuRank(Card::make(Suit::Spades, Rank::SmallJoker)) <
           detail::douDizhuRank(Card::make(Suit::Hearts, Rank::BigJoker)));

    const std::vector<Card> straight{
        Card::make(Suit::Spades, Rank::Three), Card::make(Suit::Hearts, Rank::Four),
        Card::make(Suit::Clubs, Rank::Five), Card::make(Suit::Diamonds, Rank::Six),
        Card::make(Suit::Spades, Rank::Seven)};
    assert(detail::classifyDouDizhuCombo(straight) == 6);

    const std::vector<Card> illegalTwoStraight{
        Card::make(Suit::Spades, Rank::Jack), Card::make(Suit::Hearts, Rank::Queen),
        Card::make(Suit::Clubs, Rank::King), Card::make(Suit::Diamonds, Rank::Ace),
        Card::make(Suit::Spades, Rank::Two)};
    assert(detail::classifyDouDizhuCombo(illegalTwoStraight) == 0);

    const std::vector<Card> doubleStraight{
        Card::make(Suit::Spades, Rank::Eight), Card::make(Suit::Hearts, Rank::Eight),
        Card::make(Suit::Clubs, Rank::Nine), Card::make(Suit::Diamonds, Rank::Nine),
        Card::make(Suit::Spades, Rank::Ten), Card::make(Suit::Hearts, Rank::Ten)};
    assert(detail::classifyDouDizhuCombo(doubleStraight) == 7);

    const std::vector<Card> airplaneWithSingles{
        Card::make(Suit::Spades, Rank::Seven), Card::make(Suit::Hearts, Rank::Seven),
        Card::make(Suit::Clubs, Rank::Seven), Card::make(Suit::Spades, Rank::Eight),
        Card::make(Suit::Hearts, Rank::Eight), Card::make(Suit::Clubs, Rank::Eight),
        Card::make(Suit::Diamonds, Rank::Three), Card::make(Suit::Spades, Rank::King)};
    assert(detail::classifyDouDizhuCombo(airplaneWithSingles) == 9);

    const std::vector<Card> lowBomb{
        Card::make(Suit::Spades, Rank::Four), Card::make(Suit::Hearts, Rank::Four),
        Card::make(Suit::Clubs, Rank::Four), Card::make(Suit::Diamonds, Rank::Four)};
    const std::vector<Card> highBomb{
        Card::make(Suit::Spades, Rank::Two), Card::make(Suit::Hearts, Rank::Two),
        Card::make(Suit::Clubs, Rank::Two), Card::make(Suit::Diamonds, Rank::Two)};
    const std::vector<Card> rocket{
        Card::make(Suit::Spades, Rank::SmallJoker), Card::make(Suit::Hearts, Rank::BigJoker)};

    assert(detail::classifyDouDizhuCombo(lowBomb) == 12);
    assert(detail::classifyDouDizhuCombo(rocket) == 13);
    assert(detail::canBeatDouDizhuCombo(lowBomb, straight));
    assert(detail::canBeatDouDizhuCombo(lowBomb, airplaneWithSingles));
    assert(detail::canBeatDouDizhuCombo(highBomb, lowBomb));
    assert(detail::canBeatDouDizhuCombo(rocket, highBomb));
    assert(!detail::canBeatDouDizhuCombo(highBomb, rocket));
}

void testBigTwoHierarchyAndThreeDiamondsLead() {
    assert(detail::bigTwoCardOrder(Card::make(Suit::Diamonds, Rank::Three)) == 0);
    assert(detail::bigTwoCardOrder(Card::make(Suit::Clubs, Rank::Three)) == 1);
    assert(detail::bigTwoCardOrder(Card::make(Suit::Hearts, Rank::Three)) == 2);
    assert(detail::bigTwoCardOrder(Card::make(Suit::Spades, Rank::Three)) == 3);
    assert(detail::bigTwoCardOrder(Card::make(Suit::Spades, Rank::Two)) == 51);

    const std::vector<Card> straight{
        Card::make(Suit::Diamonds, Rank::Five), Card::make(Suit::Clubs, Rank::Six),
        Card::make(Suit::Hearts, Rank::Seven), Card::make(Suit::Spades, Rank::Eight),
        Card::make(Suit::Diamonds, Rank::Nine)};
    const std::vector<Card> flush{
        Card::make(Suit::Clubs, Rank::Three), Card::make(Suit::Clubs, Rank::Five),
        Card::make(Suit::Clubs, Rank::Eight), Card::make(Suit::Clubs, Rank::Jack),
        Card::make(Suit::Clubs, Rank::King)};
    const std::vector<Card> fullHouse{
        Card::make(Suit::Spades, Rank::Six), Card::make(Suit::Hearts, Rank::Six),
        Card::make(Suit::Clubs, Rank::Six), Card::make(Suit::Diamonds, Rank::King),
        Card::make(Suit::Spades, Rank::King)};
    const std::vector<Card> quads{
        Card::make(Suit::Spades, Rank::Four), Card::make(Suit::Hearts, Rank::Four),
        Card::make(Suit::Clubs, Rank::Four), Card::make(Suit::Diamonds, Rank::Four),
        Card::make(Suit::Spades, Rank::Ace)};
    const std::vector<Card> straightFlush{
        Card::make(Suit::Hearts, Rank::Four), Card::make(Suit::Hearts, Rank::Five),
        Card::make(Suit::Hearts, Rank::Six), Card::make(Suit::Hearts, Rank::Seven),
        Card::make(Suit::Hearts, Rank::Eight)};

    assert(detail::canBeatBigTwoCombo(flush, straight));
    assert(detail::canBeatBigTwoCombo(fullHouse, flush));
    assert(detail::canBeatBigTwoCombo(quads, fullHouse));
    assert(detail::canBeatBigTwoCombo(straightFlush, quads));

    // Verify 3♦ opening play enforcement when South holds 3♦.
    GameState s;
    std::vector<GameEvent> ev;
    for (std::uint32_t seed = 1u; seed <= 30u; ++seed) {
        worldHandler().deal(s, GameId::BigTwo, seed);
        if (s.activeSeat == 0) break;
    }
    assert(s.activeSeat == 0);
    assert(s.piles[0].cards[0].sameIdentity(Card::make(Suit::Diamonds, Rank::Three)));
    assert(!worldHandler().apply(s, {Move::Kind::Transfer, 0, 1, 4, 0}, ev)); // Missing 3♦!
    assert(worldHandler().apply(s, {Move::Kind::Transfer, 0, 0, 4, 0}, ev));  // 3♦ accepted!
    assertWorldCardConservation(s, 52u);
}

void testZhengShangyouAndShengJiRules() {
    assert(detail::zhengRank(Card::make(Suit::Spades, Rank::Three)) == 0);
    assert(detail::zhengRank(Card::make(Suit::Spades, Rank::Ace)) == 11);
    assert(detail::zhengRank(Card::make(Suit::Spades, Rank::Two)) == 12);

    // Live Zheng Shangyou: play lowest single, force 3 passes -> clears pile and returns lead.
    GameState zs;
    std::vector<GameEvent> ev;
    worldHandler().deal(zs, GameId::ZhengShangyou, 4u);
    zs.piles[0].cards.back() = Card::make(Suit::Spades, Rank::Two, true);
    const int topIdx = static_cast<int>(zs.piles[0].cards.size() - 1);
    assert(worldHandler().apply(zs, {Move::Kind::Transfer, 0, topIdx, 4, 0}, ev)); // Play 2♠ (unbeatable single)
    while (zs.aiTurnPending) assert(worldHandler().stepAi(zs, ev));
    assert(zs.activeSeat == 0 && zs.piles[4].cards.empty()); // All 3 colleagues passed -> cleared!

    // Sheng Ji: Level-2 trump hierarchy & 100 total points across 52-card deck.
    const Suit trump = Suit::Hearts;
    assert(detail::shengJiEffectiveSuit(Card::make(Suit::Clubs, Rank::Two), trump) == Suit::Hearts);
    const int sMain2 = detail::shengJiCardStrength(Card::make(Suit::Hearts, Rank::Two), trump, Suit::Spades);
    const int sSub2 = detail::shengJiCardStrength(Card::make(Suit::Clubs, Rank::Two), trump, Suit::Spades);
    const int sTrumpA = detail::shengJiCardStrength(Card::make(Suit::Hearts, Rank::Ace), trump, Suit::Spades);
    const int sLeadA = detail::shengJiCardStrength(Card::make(Suit::Spades, Rank::Ace), trump, Suit::Spades);
    assert(sMain2 > sSub2 && sSub2 > sTrumpA && sTrumpA > sLeadA);

    int totalPts = 0;
    for (Card c : makeStandardDeck()) totalPts += detail::shengJiCardPoints(c);
    assert(totalPts == 100);
}

void testSkatAndBeloteRules() {
    // Skat: 120 total deck points & 4-Jack hierarchy J♣ > J♠ > J♥ > J♦ > A_trump > 10_trump > K_trump.
    int skatSum = 0;
    for (Card c : makeStrippedDeck(7, true)) skatSum += detail::skatCardPoints(c);
    assert(skatSum == 120);

    const int contractHearts = 1; // Hearts suit game
    const int jC = detail::skatCardStrength(Card::make(Suit::Clubs, Rank::Jack), contractHearts, Suit::Spades);
    const int jS = detail::skatCardStrength(Card::make(Suit::Spades, Rank::Jack), contractHearts, Suit::Spades);
    const int jH = detail::skatCardStrength(Card::make(Suit::Hearts, Rank::Jack), contractHearts, Suit::Spades);
    const int jD = detail::skatCardStrength(Card::make(Suit::Diamonds, Rank::Jack), contractHearts, Suit::Spades);
    const int aH = detail::skatCardStrength(Card::make(Suit::Hearts, Rank::Ace), contractHearts, Suit::Spades);
    const int tH = detail::skatCardStrength(Card::make(Suit::Hearts, Rank::Ten), contractHearts, Suit::Spades);
    const int kH = detail::skatCardStrength(Card::make(Suit::Hearts, Rank::King), contractHearts, Suit::Spades);
    assert(jC > jS && jS > jH && jH > jD && jD > aH && aH > tH && tH > kH);

    // Belote: J=20, 9=14 in trump; 62 trump + 3*30 non-trump + 10 Dix de Der = 162; live Belote-Rebelote!
    assert(detail::beloteCardPoints(Card::make(Suit::Spades, Rank::Jack), true) == 20);
    assert(detail::beloteCardPoints(Card::make(Suit::Spades, Rank::Nine), true) == 14);
    assert(detail::beloteCardPoints(Card::make(Suit::Spades, Rank::Jack), false) == 2);
    assert(detail::beloteCardPoints(Card::make(Suit::Spades, Rank::Nine), false) == 0);

    int beloteDeckPts = 0;
    for (Card c : makeStrippedDeck(7, true)) {
        beloteDeckPts += detail::beloteCardPoints(c, c.suit() == Suit::Spades);
    }
    assert(beloteDeckPts + 10 == 162);

    // Live Belote-Rebelote (+20) verification.
    GameState bel;
    std::vector<GameEvent> ev;
    worldHandler().deal(bel, GameId::Belote, 5u);
    assert(worldHandler().apply(bel, {Move::Kind::Action, -1, -1, -1, 1}, ev)); // Take Trump
    const Card kT = Card::make(bel.trumpSuit, Rank::King, true);
    const Card qT = Card::make(bel.trumpSuit, Rank::Queen, true);
    bel.piles[0].cards[0] = kT;
    bel.piles[0].cards[1] = qT;
    bel.extra[5] = 0;
    bel.extra[6] = 0;
    assert(worldHandler().apply(bel, {Move::Kind::Transfer, 0, 0, 4, 0}, ev));
    assert(bel.extra[6] == 1); // "Belote!" announced
}

void testSkatNullHintAvoidsAce() {
    GameState sk;
    std::vector<GameEvent> ev;
    worldHandler().deal(sk, GameId::Skat, 12u);
    assert(worldHandler().apply(sk, {Move::Kind::Action, -1, -1, -1, 5}, ev)); // Declare Null
    assert(worldHandler().apply(sk, {Move::Kind::SelectCard, 0, 10, -1, 0}, ev));
    assert(worldHandler().apply(sk, {Move::Kind::SelectCard, 0, 11, -1, 0}, ev));
    assert(worldHandler().apply(sk, {Move::Kind::Action, -1, -1, -1, 11}, ev)); // Bury 2
    sk.piles[0].cards = {Card::make(Suit::Spades, Rank::Ace, true),
                         Card::make(Suit::Spades, Rank::Seven, true)};
    const auto hinted = worldHandler().hint(sk);
    assert(hinted.has_value());
    assert(hinted->kind == Move::Kind::Transfer && hinted->srcPile == 0);
    assert(sk.piles[0].cards[static_cast<std::size_t>(hinted->cardIndex)].rank() == Rank::Seven);
}

void testScopaAndBriscolaRules() {
    // Scopa: equal-value single capture is mandatory over 2-card sum!
    const std::vector<Card> tableWithEqual{
        Card::make(Suit::Clubs, Rank::Three), Card::make(Suit::Hearts, Rank::Four),
        Card::make(Suit::Diamonds, Rank::Seven)};
    const std::uint32_t maskEqual =
        detail::chooseScopaCaptureMask(tableWithEqual, Card::make(Suit::Spades, Rank::Seven));
    assert(maskEqual == (1u << 2)); // Must capture single 7♦, NOT 3+4!

    // Scopa: subset-sum capture & full table Scopa sweep (+1).
    const std::vector<Card> tableSum{
        Card::make(Suit::Clubs, Rank::Three), Card::make(Suit::Diamonds, Rank::Five)};
    const std::uint32_t maskSum =
        detail::chooseScopaCaptureMask(tableSum, Card::make(Suit::Spades, Rank::Jack)); // J = 8 = 3 + 5
    assert(maskSum == 0x03u);

    GameState sc;
    std::vector<GameEvent> ev;
    worldHandler().deal(sc, GameId::Scopa, 6u);
    sc.piles[2].cards = {Card::make(Suit::Clubs, Rank::Four, true),
                         Card::make(Suit::Diamonds, Rank::Five, true)};
    sc.piles[0].cards[0] = Card::make(Suit::Spades, Rank::Queen, true); // Q = 9 = 4 + 5 -> Scopa!
    assert(worldHandler().apply(sc, {Move::Kind::Transfer, 0, 0, 2, 0}, ev));
    assert(sc.piles[2].cards.empty());
    assert(sc.extra[0] == 1); // +1 Scopa recorded!

    // Briscola: A=11, 3=10, K=4, Q=3, J=2 (120 total) & 3 beats King!
    int brisSum = 0;
    for (Card c : makeItalian40Deck()) brisSum += detail::briscolaCardPoints(c);
    assert(brisSum == 120);
    assert(detail::briscolaCardPoints(Card::make(Suit::Clubs, Rank::Three)) == 10);
    assert(detail::briscolaCardStrength(Card::make(Suit::Clubs, Rank::Three), Suit::Hearts, Suit::Clubs) >
           detail::briscolaCardStrength(Card::make(Suit::Clubs, Rank::King), Suit::Hearts, Suit::Clubs));
}

void testSchnapsenAndPinochleRules() {
    // Schnapsen: live Marriage (+40 trump, +20 plain) & Close Talon strict rules!
    GameState sch;
    std::vector<GameEvent> ev;
    worldHandler().deal(sch, GameId::Schnapsen, 7u);
    sch.trumpSuit = Suit::Hearts;
    sch.piles[0].cards[0] = Card::make(Suit::Hearts, Rank::King, true);
    sch.piles[0].cards[1] = Card::make(Suit::Hearts, Rank::Queen, true);
    sch.piles[0].cards[2] = Card::make(Suit::Spades, Rank::King, true);
    sch.piles[0].cards[3] = Card::make(Suit::Spades, Rank::Queen, true);
    assert(worldHandler().apply(sch, {Move::Kind::Action, -1, -1, -1, 11}, ev)); // Royal Marriage Hearts (+40)
    assert(sch.seatScores[0] == 40);
    // Lead must now be K♥ or Q♥!
    assert(!worldHandler().apply(sch, {Move::Kind::Transfer, 0, 2, 4, 0}, ev));
    assert(worldHandler().apply(sch, {Move::Kind::Transfer, 0, 0, 4, 0}, ev));

    // Close Talon strict follow-suit & must-head check:
    const std::vector<Card> closedHand{
        Card::make(Suit::Clubs, Rank::Ten), Card::make(Suit::Clubs, Rank::Jack),
        Card::make(Suit::Hearts, Rank::Ace)};
    const Card leadKingClubs = Card::make(Suit::Clubs, Rank::King); // K=4 < 10=10 in Schnapsen!
    assert(detail::isLegalSchnapsenClosedPlay(closedHand, leadKingClubs, Suit::Hearts,
                                              Card::make(Suit::Clubs, Rank::Ten)));
    assert(!detail::isLegalSchnapsenClosedPlay(closedHand, leadKingClubs, Suit::Hearts,
                                               Card::make(Suit::Clubs, Rank::Jack)));

    // Pinochle: Q♠ + J♦ = 40, Double Pinochle = 300, Trump Run = 150, Dix = 10!
    const std::vector<Card> singlePinochle{
        Card::make(Suit::Spades, Rank::Queen, true, 0),
        Card::make(Suit::Diamonds, Rank::Jack, true, 0)};
    assert(detail::scorePinochleMelds(singlePinochle, Suit::Hearts) == 40);

    const std::vector<Card> doublePinochle{
        Card::make(Suit::Spades, Rank::Queen, true, 0),
        Card::make(Suit::Spades, Rank::Queen, true, 1),
        Card::make(Suit::Diamonds, Rank::Jack, true, 0),
        Card::make(Suit::Diamonds, Rank::Jack, true, 1)};
    assert(detail::scorePinochleMelds(doublePinochle, Suit::Hearts) == 300);

    const std::vector<Card> trumpRunPlusDix{
        Card::make(Suit::Clubs, Rank::Ace), Card::make(Suit::Clubs, Rank::Ten),
        Card::make(Suit::Clubs, Rank::King), Card::make(Suit::Clubs, Rank::Queen),
        Card::make(Suit::Clubs, Rank::Jack), Card::make(Suit::Clubs, Rank::Nine)};
    assert(detail::scorePinochleMelds(trumpRunPlusDix, Suit::Clubs) == 160); // 150 + 10 Dix
}

Move chooseWorldPlayoutMove(const FamilyHandler& h, const GameState& s,
                            const std::vector<Move>& moves, Rng& rng) {
    const auto hinted = h.hint(s);
    assert(hinted.has_value());
    assert(std::find(moves.begin(), moves.end(), *hinted) != moves.end());
    const bool hasSelectToggle = std::any_of(moves.begin(), moves.end(), [](const Move& m) {
        return m.kind == Move::Kind::SelectCard;
    });
    if (hasSelectToggle || (rng.nextU32() & 1u) == 0u) return *hinted;
    return moves[rng.uniform(static_cast<std::uint32_t>(moves.size()))];
}

void runWorldPlayout(GameId id, std::uint32_t seed) {
    const auto& h = worldHandler();
    const std::size_t expectedCards = expectedWorldDeckSize(id);
    GameState s;
    h.deal(s, id, seed);
    Rng pickRng(seed * 2654435761u + static_cast<std::uint32_t>(id) + 31u);
    std::vector<GameEvent> ev;

    int steps = 0;
    constexpr int kMaxSteps = 4000;
    while (s.outcome == GameOutcome::InProgress && steps < kMaxSteps) {
        assertWorldCardConservation(s, expectedCards);
        if (s.aiTurnPending) {
            assert(h.stepAi(s, ev));
        } else {
            const auto moves = h.legal(s);
            assert(!moves.empty());
            const Move chosen = chooseWorldPlayoutMove(h, s, moves, pickRng);
            assert(h.apply(s, chosen, ev));
        }
        ++steps;
    }
    assert(s.outcome != GameOutcome::InProgress);
    assert(steps < kMaxSteps);
    assertWorldCardConservation(s, expectedCards);
}

void testTenSeedPlayoutsAllTwelveWorldGames() {
    for (std::uint8_t raw = static_cast<std::uint8_t>(GameId::Durak);
         raw <= static_cast<std::uint8_t>(GameId::Pinochle); ++raw) {
        const auto id = static_cast<GameId>(raw);
        for (std::uint32_t seed = 1u; seed <= 10u; ++seed) {
            runWorldPlayout(id, seed);
        }
    }
}

} // namespace

int main() {
    testDealInvariantsAllTwelve();
    testDurakThrowInDefenseAndTake();
    testPreferansTalonMustTrumpAndMisere();
    testDouDizhuCombosBombsAndRocket();
    testBigTwoHierarchyAndThreeDiamondsLead();
    testZhengShangyouAndShengJiRules();
    testSkatAndBeloteRules();
    testSkatNullHintAvoidsAce();
    testScopaAndBriscolaRules();
    testSchnapsenAndPinochleRules();
    testTenSeedPlayoutsAllTwelveWorldGames();
    std::cout << "test_world_games: ALL 12 World Classics verified across unit tests + 120 full playouts.\n";
    return 0;
}
