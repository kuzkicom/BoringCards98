// SPDX-License-Identifier: GPL-3.0-only
#include "bc98/engine_families.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <span>
#include <string>
#include <vector>

namespace bc98 {

const FamilyHandler& worldWestHandler() noexcept;

namespace detail {

bool canDurakBeat(Card attack, Card defense, Suit trump) noexcept;
bool isLegalPreferansPlay(std::span<const Card> hand, Suit leadSuit, bool hasTrump,
                          Suit trumpSuit, Card candidate) noexcept;
int douDizhuRank(Card c) noexcept;
int classifyDouDizhuCombo(std::span<const Card> cards, int* outPrimaryRank,
                          int* outLength) noexcept;
bool canBeatDouDizhuCombo(std::span<const Card> candidate,
                          std::span<const Card> previous) noexcept;
int bigTwoCardOrder(Card c) noexcept;
int classifyBigTwoCombo(std::span<const Card> cards, int* outStrength) noexcept;
bool canBeatBigTwoCombo(std::span<const Card> candidate,
                        std::span<const Card> previous) noexcept;
int zhengRank(Card c) noexcept;
Suit shengJiEffectiveSuit(Card c, Suit trumpSuit) noexcept;
int shengJiCardStrength(Card c, Suit trumpSuit, Suit leadEffectiveSuit) noexcept;
int shengJiCardPoints(Card c) noexcept;

namespace {

int aceHigh(Card c) noexcept {
    const int r = c.rankValue();
    return (r == 1) ? 14 : r;
}

std::array<int, 18> buildDdzFreq(std::span<const Card> cards) noexcept {
    std::array<int, 18> freq{};
    for (Card c : cards) {
        const int r = douDizhuRank(c);
        if (r >= 3 && r <= 17) ++freq[static_cast<std::size_t>(r)];
    }
    return freq;
}

int findRankWithExactCount(const std::array<int, 18>& freq, int count) noexcept {
    for (int r = 3; r <= 17; ++r) {
        if (freq[static_cast<std::size_t>(r)] == count) return r;
    }
    return 0;
}

int classifyDdzTwoCards(const std::array<int, 18>& freq, int& primary) noexcept {
    if (freq[16] == 1 && freq[17] == 1) {
        primary = 17;
        return 13; // Rocket
    }
    primary = findRankWithExactCount(freq, 2);
    return primary ? 2 : 0;
}

int classifyDdzSmall(int n, const std::array<int, 18>& freq, int& primary) noexcept {
    if (n == 1) {
        primary = findRankWithExactCount(freq, 1);
        return primary ? 1 : 0;
    }
    if (n == 2) return classifyDdzTwoCards(freq, primary);
    if (n == 3) {
        primary = findRankWithExactCount(freq, 3);
        return primary ? 3 : 0;
    }
    const int quad = findRankWithExactCount(freq, 4);
    if (quad > 0) {
        primary = quad;
        return 12; // Bomb
    }
    primary = findRankWithExactCount(freq, 3);
    return primary ? 4 : 0; // Triple + Single
}

bool checkDdzConsecutiveRun(const std::array<int, 18>& freq, int width,
                            int perRank, int& outHigh) noexcept {
    if (freq[15] > 0 || freq[16] > 0 || freq[17] > 0) return false;
    int lo = 3;
    while (lo <= 14 && freq[static_cast<std::size_t>(lo)] == 0) ++lo;
    if (lo > 14 || lo + width - 1 > 14) return false;
    for (int r = lo; r < lo + width; ++r) {
        if (freq[static_cast<std::size_t>(r)] != perRank) return false;
    }
    outHigh = lo + width - 1;
    return true;
}

bool matchAirplaneCore(const std::array<int, 18>& freq, int k, int lo) noexcept {
    for (int r = lo; r < lo + k; ++r) {
        if (freq[static_cast<std::size_t>(r)] < 3) return false;
    }
    return true;
}

bool remainingArePairs(std::array<int, 18> rem, int lo, int k) noexcept {
    if (rem[16] > 0 || rem[17] > 0) return false;
    for (int r = lo; r < lo + k; ++r) rem[static_cast<std::size_t>(r)] -= 3;
    for (int r = 3; r <= 15; ++r) {
        if ((rem[static_cast<std::size_t>(r)] & 1) != 0) return false;
    }
    return true;
}

int airplaneWingKind(int n, int k, const std::array<int, 18>& freq, int lo) noexcept {
    if (n == 3 * k) return 8;
    if (n == 4 * k) return (freq[16] == 1 && freq[17] == 1) ? 0 : 9;
    if (n == 5 * k && remainingArePairs(freq, lo, k)) return 10;
    return 0;
}

int classifyDdzAirplaneForK(int n, const std::array<int, 18>& freq, int k,
                            int& primary) noexcept {
    int bestHi = 0;
    int bestKind = 0;
    for (int lo = 3; lo + k - 1 <= 14; ++lo) {
        if (!matchAirplaneCore(freq, k, lo)) continue;
        const int wk = airplaneWingKind(n, k, freq, lo);
        if (wk != 0) {
            bestHi = lo + k - 1;
            bestKind = wk;
        }
    }
    if (bestKind == 0) return 0;
    primary = bestHi;
    return bestKind;
}

int classifyDdzAirplane(int n, const std::array<int, 18>& freq, int& primary) noexcept {
    for (int k = 6; k >= 2; --k) {
        if (n != 3 * k && n != 4 * k && n != 5 * k) continue;
        const int kind = classifyDdzAirplaneForK(n, freq, k, primary);
        if (kind != 0) return kind;
    }
    return 0;
}

bool hasOnlyEvenNonQuadRanks(const std::array<int, 18>& freq, int quad) noexcept {
    if (freq[16] > 0 || freq[17] > 0) return false;
    for (int r = 3; r <= 15; ++r) {
        if (r != quad && (freq[static_cast<std::size_t>(r)] & 1) != 0) return false;
    }
    return true;
}

int classifyDdzFourWithTwo(int n, const std::array<int, 18>& freq, int& primary) noexcept {
    const int quad = findRankWithExactCount(freq, 4);
    if (quad == 0) return 0;
    const bool ok6 = (n == 6 && !(freq[16] == 1 && freq[17] == 1));
    const bool ok8 = (n == 8 && hasOnlyEvenNonQuadRanks(freq, quad));
    if (!ok6 && !ok8) return 0;
    primary = quad;
    return 11;
}

int bigTwoRankIdx(Card c) noexcept {
    const int r = c.rankValue();
    if (r == 2) return 12;
    if (r == 1) return 11;
    return r - 3; // 3->0 .. 13->10
}

int bigTwoSuitIdx(Suit s) noexcept {
    if (s == Suit::Diamonds) return 0;
    if (s == Suit::Clubs) return 1;
    if (s == Suit::Hearts) return 2;
    return 3; // Spades
}

int bigTwoFiveStraightScore(const std::array<Card, 5>& sorted) noexcept {
    std::array<int, 5> stdR{};
    for (std::size_t i = 0; i < 5; ++i) stdR[i] = sorted[i].rankValue();
    std::sort(stdR.begin(), stdR.end());
    // Standard Ace-high 10-J-Q-K-A
    const bool aceHighRun = (stdR == std::array<int, 5>{1, 10, 11, 12, 13});
    bool contig = true;
    for (std::size_t i = 1; i < 5; ++i) {
        if (stdR[i] != stdR[i - 1] + 1) contig = false;
    }
    if (!aceHighRun && !contig) return -1;
    // Rank straights: A-2-3-4-5 (1), 2-3-4-5-6 (2), 3-4-5-6-7 (3) .. 10-J-Q-K-A (10)
    const int seqRank = aceHighRun ? 10 : (stdR[0] == 1 ? 1 : stdR[0]);
    const int topSuit = bigTwoSuitIdx(sorted[4].suit());
    return seqRank * 4 + topSuit;
}

bool isSortedFullHouse(const std::array<int, 5>& r) noexcept {
    return (r[0] == r[2] && r[3] == r[4]) || (r[0] == r[1] && r[2] == r[4]);
}

int classifyBigTwoFive(std::span<const Card> cards, int& strength) noexcept {
    std::array<Card, 5> sorted{cards[0], cards[1], cards[2], cards[3], cards[4]};
    std::sort(sorted.begin(), sorted.end(), [](Card a, Card b) {
        return bigTwoCardOrder(a) < bigTwoCardOrder(b);
    });
    const Suit s0 = sorted[0].suit();
    const bool flush = std::all_of(sorted.begin(), sorted.end(), [s0](Card c) { return c.suit() == s0; });
    const int strScore = bigTwoFiveStraightScore(sorted);
    if (flush && strScore >= 0) {
        strength = 500000 + strScore;
        return 8; // Straight Flush
    }
    const std::array<int, 5> r{bigTwoRankIdx(sorted[0]), bigTwoRankIdx(sorted[1]),
                               bigTwoRankIdx(sorted[2]), bigTwoRankIdx(sorted[3]),
                               bigTwoRankIdx(sorted[4])};
    if (r[0] == r[3] || r[1] == r[4]) {
        strength = 400000 + r[2];
        return 7; // Four-of-a-Kind + 1
    }
    if (isSortedFullHouse(r)) {
        strength = 300000 + r[2];
        return 6; // Full House
    }
    if (flush) {
        strength = 200000 + r[4] * 64 + bigTwoSuitIdx(s0) * 16 + r[3];
        return 5; // Flush
    }
    if (strScore >= 0) {
        strength = 100000 + strScore;
        return 4; // Straight
    }
    return 0;
}

int classifyDdzTripleWithPair(int n, const std::array<int, 18>& freq, int& primary) noexcept {
    if (n != 5) return 0;
    const int tri = findRankWithExactCount(freq, 3);
    if (tri == 0 || findRankWithExactCount(freq, 2) == 0) return 0;
    primary = tri;
    return 5;
}

int classifyDdzLarge(int n, const std::array<int, 18>& freq, int& primary) noexcept {
    if (int tp = classifyDdzTripleWithPair(n, freq, primary); tp != 0) return tp;
    if (n >= 5 && n <= 12 && checkDdzConsecutiveRun(freq, n, 1, primary)) return 6;
    if (n >= 6 && (n & 1) == 0 && checkDdzConsecutiveRun(freq, n / 2, 2, primary)) return 7;
    const int air = classifyDdzAirplane(n, freq, primary);
    return (air != 0) ? air : classifyDdzFourWithTwo(n, freq, primary);
}

} // namespace

bool canDurakBeat(Card attack, Card defense, Suit trump) noexcept {
    if (defense.suit() == attack.suit()) return aceHigh(defense) > aceHigh(attack);
    return defense.suit() == trump && attack.suit() != trump;
}

bool isLegalPreferansPlay(std::span<const Card> hand, Suit leadSuit, bool hasTrump,
                          Suit trumpSuit, Card candidate) noexcept {
    const bool hasLead = std::any_of(hand.begin(), hand.end(),
                                     [leadSuit](Card c) { return c.suit() == leadSuit; });
    if (hasLead) return candidate.suit() == leadSuit;
    if (hasTrump) {
        const bool holdsTrump = std::any_of(hand.begin(), hand.end(),
                                            [trumpSuit](Card c) { return c.suit() == trumpSuit; });
        if (holdsTrump) return candidate.suit() == trumpSuit;
    }
    return true;
}

int douDizhuRank(Card c) noexcept {
    const int r = c.rankValue();
    if (r == 14) return 16; // SmallJoker
    if (r == 15) return 17; // BigJoker
    if (r == 2) return 15;
    if (r == 1) return 14;
    return r; // 3..13
}

int classifyDouDizhuCombo(std::span<const Card> cards, int* outPrimaryRank,
                          int* outLength) noexcept {
    const int n = static_cast<int>(cards.size());
    if (n <= 0 || n > 20) return 0;
    const auto freq = buildDdzFreq(cards);
    int primary = 0;
    const int kind = (n <= 4) ? classifyDdzSmall(n, freq, primary)
                              : classifyDdzLarge(n, freq, primary);
    if (outPrimaryRank) *outPrimaryRank = primary;
    if (outLength) *outLength = n;
    return kind;
}

bool canBeatDouDizhuCombo(std::span<const Card> candidate,
                          std::span<const Card> previous) noexcept {
    int cRank = 0;
    int cLen = 0;
    const int cKind = classifyDouDizhuCombo(candidate, &cRank, &cLen);
    if (cKind == 0) return false;
    if (previous.empty()) return true;
    int pRank = 0;
    int pLen = 0;
    const int pKind = classifyDouDizhuCombo(previous, &pRank, &pLen);
    if (pKind == 0) return false;
    if (cKind == 13) return true;  // Rocket beats everything
    if (pKind == 13) return false; // Nothing beats Rocket
    if (cKind == 12) return (pKind != 12) || (cRank > pRank); // Bomb
    return cKind == pKind && cLen == pLen && cRank > pRank;
}

int bigTwoCardOrder(Card c) noexcept {
    return bigTwoRankIdx(c) * 4 + bigTwoSuitIdx(c.suit());
}

int classifyBigTwoCombo(std::span<const Card> cards, int* outStrength) noexcept {
    const int n = static_cast<int>(cards.size());
    int strength = 0;
    int kind = 0;
    if (n == 1) {
        kind = 1;
        strength = bigTwoCardOrder(cards[0]);
    } else if (n == 2 && cards[0].rank() == cards[1].rank()) {
        kind = 2;
        strength = std::max(bigTwoCardOrder(cards[0]), bigTwoCardOrder(cards[1]));
    } else if (n == 3 && cards[0].rank() == cards[1].rank() && cards[1].rank() == cards[2].rank()) {
        kind = 3;
        strength = bigTwoRankIdx(cards[0]);
    } else if (n == 5) {
        kind = classifyBigTwoFive(cards, strength);
    }
    if (outStrength) *outStrength = strength;
    return kind;
}

bool canBeatBigTwoCombo(std::span<const Card> candidate,
                        std::span<const Card> previous) noexcept {
    int cStr = 0;
    const int cKind = classifyBigTwoCombo(candidate, &cStr);
    if (cKind == 0) return false;
    if (previous.empty()) return true;
    int pStr = 0;
    const int pKind = classifyBigTwoCombo(previous, &pStr);
    if (pKind == 0) return false;
    if (candidate.size() != previous.size()) return false;
    return cStr > pStr;
}

int zhengRank(Card c) noexcept {
    return bigTwoRankIdx(c); // 3->0 .. K->10, A->11, 2->12
}

Suit shengJiEffectiveSuit(Card c, Suit trumpSuit) noexcept {
    if (c.rank() == Rank::Two) return trumpSuit;
    return c.suit();
}

int shengJiCardStrength(Card c, Suit trumpSuit, Suit leadEffectiveSuit) noexcept {
    if (c.rank() == Rank::Two && c.suit() == trumpSuit) return 200;
    if (c.rank() == Rank::Two) return 190;
    const int r = aceHigh(c);
    if (c.suit() == trumpSuit) return 100 + r;
    if (shengJiEffectiveSuit(c, trumpSuit) == leadEffectiveSuit) return r;
    return 0;
}

int shengJiCardPoints(Card c) noexcept {
    if (c.rank() == Rank::Five) return 5;
    if (c.rank() == Rank::Ten || c.rank() == Rank::King) return 10;
    return 0;
}

} // namespace detail

namespace {

// -----------------------------------------------------------------------------
// Shared Helpers for East World Games (GameId 28..33)
// -----------------------------------------------------------------------------

const char* suitName(Suit s) noexcept {
    static constexpr std::array<const char*, 4> kNames{"Spades", "Hearts", "Clubs", "Diamonds"};
    return kNames[static_cast<std::size_t>(s) & 3u];
}

void emitOutcome(GameState& s, GameOutcome out, const std::string& label,
                 const std::string& note, std::vector<GameEvent>& ev) {
    s.outcome = out;
    s.aiTurnPending = false;
    s.phaseLabel = label;
    s.statusNote = note;
    s.actions.clear();
    if (out == GameOutcome::Won) {
        ev.push_back({GameEventKind::Victory, 255, -1, -1, 0.5f, s.score, note});
        ev.push_back({GameEventKind::StampApproved, 255, -1, -1, 0.5f, s.score, "Deal Complete"});
    } else if (out == GameOutcome::Lost) {
        ev.push_back({GameEventKind::Defeat, 255, -1, -1, 0.5f, s.score, note});
    } else {
        ev.push_back({GameEventKind::PhaseChanged, 255, -1, -1, 0.5f, s.score, note});
    }
}

bool isEastHumanTurn(const GameState& s) noexcept {
    return s.outcome == GameOutcome::InProgress && !s.aiTurnPending && s.activeSeat == 0;
}

bool isSouthCardTarget(const GameState& s, const Move& m, int minDst, int maxDst) noexcept {
    if (m.srcPile != 0 || m.cardIndex < 0 ||
        static_cast<std::size_t>(m.cardIndex) >= s.piles[0].cards.size()) {
        return false;
    }
    return m.kind != Move::Kind::Transfer || (m.dstPile >= minDst && m.dstPile <= maxDst);
}

std::vector<Card> selectedCardsInHand(const GameState& s, int pileIdx) {
    std::vector<Card> out;
    for (Card c : s.piles[static_cast<std::size_t>(pileIdx)].cards) {
        if (s.selected[c.uid()] != 0u) out.push_back(c);
    }
    return out;
}

std::vector<int> selectedIndicesInHand(const GameState& s, int pileIdx) {
    std::vector<int> out;
    const auto& cards = s.piles[static_cast<std::size_t>(pileIdx)].cards;
    for (std::size_t i = 0; i < cards.size(); ++i) {
        if (s.selected[cards[i].uid()] != 0u) out.push_back(static_cast<int>(i));
    }
    return out;
}

bool toggleEastSouthCard(GameState& s, const Move& m, std::size_t maxSelected) {
    if (m.kind != Move::Kind::SelectCard && m.kind != Move::Kind::ClickPile) return false;
    if (m.srcPile != 0 || m.cardIndex < 0 ||
        static_cast<std::size_t>(m.cardIndex) >= s.piles[0].cards.size()) {
        return false;
    }
    const std::uint8_t uid = s.piles[0].cards[static_cast<std::size_t>(m.cardIndex)].uid();
    const bool cur = (s.selected[uid] != 0u);
    if (!cur && selectedIndicesInHand(s, 0).size() >= maxSelected) return false;
    s.selected[uid] = cur ? 0u : 1u;
    ++s.moves;
    return true;
}

void clearPileToArchive(GameState& s, int srcPile, int archivePile, std::vector<GameEvent>& ev) {
    auto& src = s.piles[static_cast<std::size_t>(srcPile)].cards;
    auto& dst = s.piles[static_cast<std::size_t>(archivePile)].cards;
    while (!src.empty()) {
        Card c = src.back();
        src.pop_back();
        c.setFaceUp(false);
        dst.push_back(c);
        ev.push_back({GameEventKind::CardMoved, c.uid(), srcPile, archivePile,
                      s.piles[static_cast<std::size_t>(archivePile)].normX, 0, ""});
    }
}

void playIndicesToCenter(GameState& s, int seatPile, const std::vector<int>& indices,
                         int centerPile, int archivePile, std::vector<GameEvent>& ev) {
    clearPileToArchive(s, centerPile, archivePile, ev);
    std::vector<int> sorted = indices;
    std::sort(sorted.begin(), sorted.end());
    auto& hand = s.piles[static_cast<std::size_t>(seatPile)].cards;
    std::vector<Card> played;
    played.reserve(sorted.size());
    for (int idx : sorted) played.push_back(hand[static_cast<std::size_t>(idx)]);
    for (auto it = sorted.rbegin(); it != sorted.rend(); ++it) {
        hand.erase(hand.begin() + *it);
    }
    for (Card c : played) {
        s.selected[c.uid()] = 0u;
        c.setFaceUp(true);
        s.piles[static_cast<std::size_t>(centerPile)].cards.push_back(c);
        ev.push_back({GameEventKind::CardMoved, c.uid(), seatPile, centerPile,
                      s.piles[static_cast<std::size_t>(centerPile)].normX, seatPile, ""});
    }
}

std::optional<Move> steerSelectionHint(const GameState& s, const std::vector<int>& targetIndices,
                                       int centerPile, int playActionCode, int passActionCode) {
    if (targetIndices.empty()) {
        return Move{Move::Kind::Action, -1, -1, -1, passActionCode};
    }
    const auto curSel = selectedIndicesInHand(s, 0);
    if (targetIndices.size() == 1 && curSel.empty()) {
        return Move{Move::Kind::Transfer, 0, targetIndices[0], centerPile, 0};
    }
    if (curSel == targetIndices) {
        return Move{Move::Kind::Action, -1, -1, -1, playActionCode};
    }
    for (int idx : curSel) {
        if (std::find(targetIndices.begin(), targetIndices.end(), idx) == targetIndices.end()) {
            return Move{Move::Kind::SelectCard, 0, idx, -1, 0};
        }
    }
    for (int idx : targetIndices) {
        if (std::find(curSel.begin(), curSel.end(), idx) == curSel.end()) {
            return Move{Move::Kind::SelectCard, 0, idx, -1, 0};
        }
    }
    return Move{Move::Kind::Action, -1, -1, -1, playActionCode};
}

// -----------------------------------------------------------------------------
// GameId 28: Durak (Podkidnoy — 2-player vs Opponent, 36 cards)
// Piles: 0=South, 1=Opponent, 2=Stock, 3=OpenTrump, 4=Discard, 5..10=Bout 1..6
// extra[0]=attackerSeat, extra[1]=defenderSeat
// -----------------------------------------------------------------------------

constexpr int kDurakActTake = 1;
constexpr int kDurakActBito = 2;

int durakAceHigh(Card c) noexcept {
    return (c.rankValue() == 1) ? 14 : c.rankValue();
}

void sortDurakHand(std::vector<Card>& cards, Suit trump) {
    std::sort(cards.begin(), cards.end(), [trump](Card a, Card b) {
        const bool at = (a.suit() == trump);
        const bool bt = (b.suit() == trump);
        if (at != bt) return !at;
        if (a.suit() != b.suit()) return static_cast<int>(a.suit()) < static_cast<int>(b.suit());
        return durakAceHigh(a) < durakAceHigh(b);
    });
}

int durakUncoveredBoutPile(const GameState& s) noexcept {
    for (int p = 5; p <= 10; ++p) {
        if (s.piles[static_cast<std::size_t>(p)].cards.size() == 1u) return p;
    }
    return -1;
}

int durakNextEmptyBoutPile(const GameState& s) noexcept {
    for (int p = 5; p <= 10; ++p) {
        if (s.piles[static_cast<std::size_t>(p)].cards.empty()) return p;
    }
    return -1;
}

int durakAttackCount(const GameState& s) noexcept {
    int count = 0;
    for (int p = 5; p <= 10; ++p) {
        if (!s.piles[static_cast<std::size_t>(p)].cards.empty()) ++count;
    }
    return count;
}

bool durakRankOnTable(const GameState& s, Rank r) noexcept {
    for (int p = 5; p <= 10; ++p) {
        for (Card c : s.piles[static_cast<std::size_t>(p)].cards) {
            if (c.rank() == r) return true;
        }
    }
    return false;
}

bool durakTalonEmpty(const GameState& s) noexcept {
    return s.piles[2].cards.empty() && s.piles[3].cards.empty();
}

void drawDurakUpToSix(GameState& s, int seat, std::vector<GameEvent>& ev) {
    auto& hand = s.piles[static_cast<std::size_t>(seat)].cards;
    while (hand.size() < 6u && !durakTalonEmpty(s)) {
        const int src = !s.piles[2].cards.empty() ? 2 : 3;
        Card c = s.piles[static_cast<std::size_t>(src)].cards.back();
        s.piles[static_cast<std::size_t>(src)].cards.pop_back();
        c.setFaceUp(seat == 0);
        hand.push_back(c);
        ev.push_back({GameEventKind::CardMoved, c.uid(), src, seat,
                      s.piles[static_cast<std::size_t>(seat)].normX, seat, ""});
    }
    if (seat == 0) sortDurakHand(hand, s.trumpSuit);
}

void refreshDurakActions(GameState& s) {
    s.actions.clear();
    if (s.outcome != GameOutcome::InProgress) return;
    const bool defending = (durakUncoveredBoutPile(s) >= 5);
    s.phaseLabel = std::string(defending ? "Defense (Trump: " : "Attack (Trump: ") +
                   suitName(s.trumpSuit) + ")";
    if (s.aiTurnPending || s.activeSeat != 0) return;
    if (defending) {
        s.actions.push_back({"take_cards", "Take Cards", kDurakActTake, true, false});
    } else if (durakAttackCount(s) > 0) {
        s.actions.push_back({"bito", "Bito (Done)", kDurakActBito, true, true});
    }
}

bool checkDurakEnd(GameState& s, std::vector<GameEvent>& ev) {
    if (!durakTalonEmpty(s) || durakUncoveredBoutPile(s) >= 5) return false;
    const bool youEmpty = s.piles[0].cards.empty();
    const bool garyEmpty = s.piles[1].cards.empty();
    if (!youEmpty && !garyEmpty) return false;
    for (int p = 5; p <= 10; ++p) clearPileToArchive(s, p, 4, ev);
    if (youEmpty && garyEmpty) {
        s.score = 50;
        emitOutcome(s, GameOutcome::Draw, "Draw",
                    "Both players ran out of cards simultaneously. No Durak.", ev);
    } else if (youEmpty) {
        s.score = 100 + static_cast<int>(s.piles[1].cards.size()) * 10;
        emitOutcome(s, GameOutcome::Won, "You Win",
                    "Hand cleared. Opponent holds remaining cards as Durak.", ev);
    } else {
        s.score = 0;
        emitOutcome(s, GameOutcome::Lost, "Durak",
                    "Opponent cleared hand first. You are left holding cards.", ev);
    }
    return true;
}

void rebalanceDurakBouts(GameState& s) noexcept {
    int active = 0;
    for (int p = 5; p <= 10; ++p) {
        s.piles[static_cast<std::size_t>(p)].label.clear();
        if (!s.piles[static_cast<std::size_t>(p)].cards.empty()) ++active;
    }
    const float step = (active <= 3) ? 0.115f : (active == 4 ? 0.104f : 0.092f);
    for (int i = 0; i < 6; ++i) {
        auto& pile = s.piles[static_cast<std::size_t>(5 + i)];
        pile.normY = 0.47f;
        if (active == 0) {
            pile.normX = 0.50f;
        } else if (i < active) {
            pile.normX = 0.50f + (static_cast<float>(i) - static_cast<float>(active - 1) * 0.5f) * step;
        } else if (i == active) {
            const float nextX = 0.50f + (static_cast<float>(active + 1) * 0.5f) * step;
            pile.normX = std::min(0.75f, nextX);
        } else {
            pile.normX = 0.50f;
        }
    }
}

void dealDurak(GameState& s, GameId id, std::uint32_t seed) {
    s = GameState{};
    s.id = id;
    s.seed = seed;
    s.rng = Rng(seed ? seed : 1u);
    s.seatNames[1] = "Opponent";
    s.piles = {
        {PileRole::HandSouth, PileFan::FanHorizontal, 0.50f, 0.84f, 0.048f, 0.0f, {}, "You", 0},
        {PileRole::HandNorth, PileFan::FanHorizontal, 0.50f, 0.14f, 0.036f, 0.0f, {}, "Opponent", 1},
        {PileRole::Stock, PileFan::Stacked, 0.13f, 0.36f, 0.0f, 0.0f, {}, "Talon", -1},
        {PileRole::Reserve, PileFan::Stacked, 0.13f, 0.64f, 0.0f, 0.0f, {}, "Trump", -1},
        {PileRole::Discard, PileFan::Stacked, 0.88f, 0.50f, 0.0f, 0.0f, {}, "Discard", -1},
    };
    for (int i = 0; i < 6; ++i) {
        s.piles.push_back({PileRole::TrickCenter, PileFan::FanVertical,
                           0.50f, 0.47f, 0.0f, 0.048f, {}, "", -1});
    }
    auto deck = makeStrippedDeck(6, true, false, 0);
    s.rng.shuffle(deck);
    for (int i = 0; i < 12; ++i) {
        Card c = deck[static_cast<std::size_t>(i)];
        c.setFaceUp(i % 2 == 0);
        s.piles[static_cast<std::size_t>(i % 2)].cards.push_back(c);
    }
    Card trumpCard = deck[12];
    trumpCard.setFaceUp(true);
    s.piles[3].cards.push_back(trumpCard);
    for (std::size_t i = 13; i < deck.size(); ++i) s.piles[2].cards.push_back(deck[i]);
    s.trumpSuit = trumpCard.suit();
    s.hasTrump = true;
    s.piles[3].label = std::string("Trump: ") + suitName(s.trumpSuit);
    sortDurakHand(s.piles[0].cards, s.trumpSuit);
    rebalanceDurakBouts(s);
    s.extra[0] = 0;
    s.extra[1] = 1;
    s.activeSeat = 0;
    s.aiTurnPending = false;
    s.phaseLabel = std::string("Trump: ") + suitName(s.trumpSuit);
    s.statusNote = std::string("Trump suit is ") + suitName(s.trumpSuit) + ". Lead an attack card.";
    refreshDurakActions(s);
}

std::vector<int> legalDurakAttackIndices(const GameState& s, int seat) {
    std::vector<int> out;
    const int defSeat = s.extra[1];
    if (durakNextEmptyBoutPile(s) < 0 || s.piles[static_cast<std::size_t>(defSeat)].cards.empty()) {
        return out;
    }
    const bool firstAttack = (durakAttackCount(s) == 0);
    const auto& hand = s.piles[static_cast<std::size_t>(seat)].cards;
    for (std::size_t i = 0; i < hand.size(); ++i) {
        if (firstAttack || durakRankOnTable(s, hand[i].rank())) out.push_back(static_cast<int>(i));
    }
    return out;
}

std::vector<int> legalDurakDefenseIndices(const GameState& s, int seat, int boutPile) {
    std::vector<int> out;
    const Card att = s.piles[static_cast<std::size_t>(boutPile)].cards[0];
    const auto& hand = s.piles[static_cast<std::size_t>(seat)].cards;
    for (std::size_t i = 0; i < hand.size(); ++i) {
        if (detail::canDurakBeat(att, hand[i], s.trumpSuit)) out.push_back(static_cast<int>(i));
    }
    return out;
}

void executeDurakAttack(GameState& s, int seat, int cardIdx, std::vector<GameEvent>& ev) {
    const int dst = durakNextEmptyBoutPile(s);
    auto& hand = s.piles[static_cast<std::size_t>(seat)].cards;
    Card c = hand[static_cast<std::size_t>(cardIdx)];
    hand.erase(hand.begin() + cardIdx);
    c.setFaceUp(true);
    s.piles[static_cast<std::size_t>(dst)].cards.push_back(c);
    rebalanceDurakBouts(s);
    ev.push_back({GameEventKind::CardMoved, c.uid(), seat, dst,
                  s.piles[static_cast<std::size_t>(dst)].normX, seat, ""});
    s.activeSeat = s.extra[1];
    s.aiTurnPending = (s.activeSeat != 0);
    s.statusNote = s.seatNames[static_cast<std::size_t>(seat)] + " attacked with " + c.shortName() + ".";
    refreshDurakActions(s);
}

void executeDurakDefense(GameState& s, int seat, int cardIdx, int boutPile, std::vector<GameEvent>& ev) {
    auto& hand = s.piles[static_cast<std::size_t>(seat)].cards;
    Card c = hand[static_cast<std::size_t>(cardIdx)];
    hand.erase(hand.begin() + cardIdx);
    c.setFaceUp(true);
    s.piles[static_cast<std::size_t>(boutPile)].cards.push_back(c);
    ev.push_back({GameEventKind::CardMoved, c.uid(), seat, boutPile,
                  s.piles[static_cast<std::size_t>(boutPile)].normX, seat, ""});
    if (checkDurakEnd(s, ev)) return;
    s.activeSeat = s.extra[0];
    s.aiTurnPending = (s.activeSeat != 0);
    s.statusNote = s.seatNames[static_cast<std::size_t>(seat)] + " covered with " + c.shortName() + ".";
    refreshDurakActions(s);
}

void executeDurakTake(GameState& s, std::vector<GameEvent>& ev) {
    const int def = s.extra[1];
    const int att = s.extra[0];
    for (int p = 5; p <= 10; ++p) {
        auto& slot = s.piles[static_cast<std::size_t>(p)].cards;
        while (!slot.empty()) {
            Card c = slot.back();
            slot.pop_back();
            c.setFaceUp(def == 0);
            s.piles[static_cast<std::size_t>(def)].cards.push_back(c);
            ev.push_back({GameEventKind::CardMoved, c.uid(), p, def,
                          s.piles[static_cast<std::size_t>(def)].normX, def, ""});
        }
    }
    if (def == 0) sortDurakHand(s.piles[0].cards, s.trumpSuit);
    rebalanceDurakBouts(s);
    drawDurakUpToSix(s, att, ev);
    drawDurakUpToSix(s, def, ev);
    if (checkDurakEnd(s, ev)) return;
    s.activeSeat = att;
    s.aiTurnPending = (s.activeSeat != 0);
    s.statusNote = s.seatNames[static_cast<std::size_t>(def)] + " absorbed the bout cards. Attacker retains lead.";
    refreshDurakActions(s);
}

void executeDurakBito(GameState& s, std::vector<GameEvent>& ev) {
    const int att = s.extra[0];
    const int def = s.extra[1];
    for (int p = 5; p <= 10; ++p) clearPileToArchive(s, p, 4, ev);
    rebalanceDurakBouts(s);
    drawDurakUpToSix(s, att, ev);
    drawDurakUpToSix(s, def, ev);
    if (checkDurakEnd(s, ev)) return;
    s.extra[0] = def;
    s.extra[1] = att;
    s.activeSeat = s.extra[0];
    s.aiTurnPending = (s.activeSeat != 0);
    s.statusNote = "Bout cleared (Bito). Attack passes to " + s.seatNames[static_cast<std::size_t>(s.activeSeat)] + ".";
    refreshDurakActions(s);
}

int pickCheapestDurakCard(const std::vector<Card>& hand, const std::vector<int>& indices, Suit trump) noexcept {
    return *std::min_element(indices.begin(), indices.end(), [&](int a, int b) {
        const Card ca = hand[static_cast<std::size_t>(a)];
        const Card cb = hand[static_cast<std::size_t>(b)];
        const int va = (ca.suit() == trump ? 100 : 0) + durakAceHigh(ca);
        const int vb = (cb.suit() == trump ? 100 : 0) + durakAceHigh(cb);
        return va < vb;
    });
}

bool applyDurakDefenseMove(GameState& s, const Move& m, int uncov, std::vector<GameEvent>& ev) {
    if (m.kind == Move::Kind::Action && m.actionCode == kDurakActTake) {
        ++s.moves;
        executeDurakTake(s, ev);
        return true;
    }
    if (isSouthCardTarget(s, m, uncov, uncov) &&
        detail::canDurakBeat(s.piles[static_cast<std::size_t>(uncov)].cards[0],
                             s.piles[0].cards[static_cast<std::size_t>(m.cardIndex)], s.trumpSuit)) {
        ++s.moves;
        executeDurakDefense(s, 0, m.cardIndex, uncov, ev);
        return true;
    }
    return false;
}

bool applyDurak(GameState& s, const Move& m, std::vector<GameEvent>& ev) {
    if (!isEastHumanTurn(s)) return false;
    const int uncov = durakUncoveredBoutPile(s);
    if (uncov >= 5) return applyDurakDefenseMove(s, m, uncov, ev);
    if (m.kind == Move::Kind::Action && m.actionCode == kDurakActBito && durakAttackCount(s) > 0) {
        ++s.moves;
        executeDurakBito(s, ev);
        return true;
    }
    const auto legalAtt = legalDurakAttackIndices(s, 0);
    if (isSouthCardTarget(s, m, 5, 10) &&
        std::find(legalAtt.begin(), legalAtt.end(), m.cardIndex) != legalAtt.end()) {
        ++s.moves;
        executeDurakAttack(s, 0, m.cardIndex, ev);
        return true;
    }
    return false;
}

bool shouldGaryDeferHighTrump(const GameState& s, Card c, std::size_t handSize) noexcept {
    if (durakTalonEmpty(s) || c.suit() != s.trumpSuit) return false;
    return durakAceHigh(c) >= 13 && durakAttackCount(s) == 1 && handSize <= 4u;
}

bool stepDurakAiDefense(GameState& s, int uncov, std::vector<GameEvent>& ev) {
    const auto& hand = s.piles[1].cards;
    const auto defs = legalDurakDefenseIndices(s, 1, uncov);
    if (defs.empty()) {
        executeDurakTake(s, ev);
        return true;
    }
    const int best = pickCheapestDurakCard(hand, defs, s.trumpSuit);
    if (shouldGaryDeferHighTrump(s, hand[static_cast<std::size_t>(best)], hand.size())) {
        executeDurakTake(s, ev);
        return true;
    }
    executeDurakDefense(s, 1, best, uncov, ev);
    return true;
}

bool stepDurakAi(GameState& s, std::vector<GameEvent>& ev) {
    if (s.outcome != GameOutcome::InProgress || !s.aiTurnPending || s.activeSeat != 1) return false;
    const int uncov = durakUncoveredBoutPile(s);
    if (uncov >= 5) return stepDurakAiDefense(s, uncov, ev);
    const auto& hand = s.piles[1].cards;
    const auto atts = legalDurakAttackIndices(s, 1);
    if (durakAttackCount(s) == 0) {
        if (atts.empty()) return checkDurakEnd(s, ev);
        executeDurakAttack(s, 1, pickCheapestDurakCard(hand, atts, s.trumpSuit), ev);
        return true;
    }
    if (!atts.empty()) {
        const int best = pickCheapestDurakCard(hand, atts, s.trumpSuit);
        if (hand[static_cast<std::size_t>(best)].suit() != s.trumpSuit || durakTalonEmpty(s)) {
            executeDurakAttack(s, 1, best, ev);
            return true;
        }
    }
    executeDurakBito(s, ev);
    return true;
}

std::vector<Move> legalDurak(const GameState& s) {
    std::vector<Move> out;
    if (!isEastHumanTurn(s)) return out;
    const int uncov = durakUncoveredBoutPile(s);
    if (uncov >= 5) {
        for (int idx : legalDurakDefenseIndices(s, 0, uncov)) {
            out.push_back({Move::Kind::Transfer, 0, idx, uncov, 0});
        }
        out.push_back({Move::Kind::Action, -1, -1, -1, kDurakActTake});
        return out;
    }
    const int dst = durakNextEmptyBoutPile(s);
    for (int idx : legalDurakAttackIndices(s, 0)) {
        out.push_back({Move::Kind::Transfer, 0, idx, dst, 0});
    }
    if (durakAttackCount(s) > 0) out.push_back({Move::Kind::Action, -1, -1, -1, kDurakActBito});
    return out;
}

Move hintDurakAttackMove(const GameState& s) {
    const auto atts = legalDurakAttackIndices(s, 0);
    if (!atts.empty()) {
        const int best = pickCheapestDurakCard(s.piles[0].cards, atts, s.trumpSuit);
        const bool nonTrump = (s.piles[0].cards[static_cast<std::size_t>(best)].suit() != s.trumpSuit);
        if (durakAttackCount(s) == 0 || nonTrump || durakTalonEmpty(s)) {
            return {Move::Kind::Transfer, 0, best, durakNextEmptyBoutPile(s), 0};
        }
    }
    return {Move::Kind::Action, -1, -1, -1, kDurakActBito};
}

std::optional<Move> hintDurak(const GameState& s) {
    if (!isEastHumanTurn(s)) return std::nullopt;
    const int uncov = durakUncoveredBoutPile(s);
    if (uncov >= 5) {
        const auto defs = legalDurakDefenseIndices(s, 0, uncov);
        if (!defs.empty()) {
            return Move{Move::Kind::Transfer, 0,
                        pickCheapestDurakCard(s.piles[0].cards, defs, s.trumpSuit), uncov, 0};
        }
        return Move{Move::Kind::Action, -1, -1, -1, kDurakActTake};
    }
    return hintDurakAttackMove(s);
}

// -----------------------------------------------------------------------------
// GameId 29: Preferans (3-player: You, West, East; 32 cards + 2-card Talon)
// Bid codes: 0=Pass, 1..5=6S..6NT, 6..10=7S..7NT, 11..15=8S..8NT,
//            16=Misere, 17..21=9S..9NT, 22..26=10S..10NT
// Piles: 0=South, 1=Gary, 2=Brenda, 3..5=Trick 0..2, 6=Talon, 7=Discard
// extra[0]=highBid, extra[1]=declarer(-1 if raspasy), extra[2]=passMask,
// extra[3]=leader, extra[4]=leadSuit, extra[5]=tricksDone,
// extra[6]=pulyaSouth, extra[7]=goraSouth
// -----------------------------------------------------------------------------

constexpr int kPrefPhaseBid = 0;
constexpr int kPrefPhaseDiscard = 1;
constexpr int kPrefPhasePlay = 2;
constexpr int kPrefPhaseSweep = 3;
constexpr int kPrefPhaseRoundOver = 4;

constexpr int kPrefActPass = 100;
constexpr int kPrefActConfirmDiscard = 101;
constexpr int kPrefActNextRound = 102;

struct PrefContractInfo {
    const char* label;
    int level;     // 6..10, or 0 for Misere
    int denom;     // 0=Spades, 1=Clubs, 2=Diamonds, 3=Hearts, 4=NT
    int baseValue; // Sochi Pulya/Gora scale
};

constexpr std::array<PrefContractInfo, 27> kPrefContracts{{
    {"Pass", 0, 4, 0},
    {"6S", 6, 0, 2},   {"6C", 6, 1, 2},   {"6D", 6, 2, 2},   {"6H", 6, 3, 2},   {"6NT", 6, 4, 2},
    {"7S", 7, 0, 4},   {"7C", 7, 1, 4},   {"7D", 7, 2, 4},   {"7H", 7, 3, 4},   {"7NT", 7, 4, 4},
    {"8S", 8, 0, 6},   {"8C", 8, 1, 6},   {"8D", 8, 2, 6},   {"8H", 8, 3, 6},   {"8NT", 8, 4, 6},
    {"Misere", 0, 4, 10},
    {"9S", 9, 0, 8},   {"9C", 9, 1, 8},   {"9D", 9, 2, 8},   {"9H", 9, 3, 8},   {"9NT", 9, 4, 8},
    {"10S", 10, 0, 10}, {"10C", 10, 1, 10}, {"10D", 10, 2, 10}, {"10H", 10, 3, 10}, {"10NT", 10, 4, 10},
}};

Suit prefDenomToSuit(int denom) noexcept {
    static constexpr std::array<Suit, 5> kMap{
        Suit::Spades, Suit::Clubs, Suit::Diamonds, Suit::Hearts, Suit::Spades};
    return kMap[static_cast<std::size_t>(denom % 5)];
}

void sortPrefHand(std::vector<Card>& cards) {
    std::sort(cards.begin(), cards.end(), [](Card a, Card b) {
        if (a.suit() != b.suit()) return static_cast<int>(a.suit()) < static_cast<int>(b.suit());
        return durakAceHigh(a) < durakAceHigh(b);
    });
}

void refreshPrefActions(GameState& s) {
    s.actions.clear();
    if (s.outcome != GameOutcome::InProgress || s.aiTurnPending) return;
    if (s.internalPhase == kPrefPhaseBid && s.activeSeat == 0) {
        for (int code = s.extra[0] + 1; code <= 26; ++code) {
            const char* lbl = kPrefContracts[static_cast<std::size_t>(code)].label;
            s.actions.push_back({std::string("bid_") + lbl, lbl, code, true, code == s.extra[0] + 1});
        }
        s.actions.push_back({"pass", "Pass", kPrefActPass, true, false});
    } else if (s.internalPhase == kPrefPhaseDiscard && s.activeSeat == 0) {
        const auto sel = selectedIndicesInHand(s, 0);
        s.actions.push_back({"discard_2", "Discard 2 Cards", kPrefActConfirmDiscard,
                             sel.size() == 2u, sel.size() == 2u});
    } else if (s.internalPhase == kPrefPhaseRoundOver) {
        s.actions.push_back({"next_round", "Deal Next Hand", kPrefActNextRound, true, true});
    }
}

void startPrefRound(GameState& s, std::vector<Card> deck) {
    s.rng.shuffle(deck);
    for (int i = 0; i < 30; ++i) {
        const int seat = i % 3;
        Card c = deck[static_cast<std::size_t>(i)];
        c.setFaceUp(seat == 0);
        s.piles[static_cast<std::size_t>(seat)].cards.push_back(c);
    }
    for (int i = 30; i < 32; ++i) {
        Card c = deck[static_cast<std::size_t>(i)];
        c.setFaceUp(false);
        s.piles[6].cards.push_back(c);
    }
    sortPrefHand(s.piles[0].cards);
    s.selected.fill(0);
    s.seatBids.fill(-1);
    s.seatTricks.fill(0);
    s.hasTrump = false;
    s.extra[0] = 0;
    s.extra[1] = -1;
    s.extra[2] = 0;
    s.extra[5] = 0;
    s.internalPhase = kPrefPhaseBid;
    s.activeSeat = (s.roundNumber - 1) % 3;
    s.aiTurnPending = (s.activeSeat != 0);
    s.phaseLabel = "Preferans Auction";
    s.statusNote = "Submit contract bid (6S..10NT or Misere) or Pass.";
    refreshPrefActions(s);
}

void dealPreferans(GameState& s, GameId id, std::uint32_t seed) {
    s = GameState{};
    s.id = id;
    s.seed = seed;
    s.roundNumber = 1;
    s.rng = Rng(seed ? seed : 1u);
    s.seatNames[2] = "East";
    s.piles = {
        {PileRole::HandSouth, PileFan::FanHorizontal, 0.50f, 0.84f, 0.050f, 0.0f, {}, "You", 0},
        {PileRole::HandWest, PileFan::FanVertical, 0.10f, 0.46f, 0.0f, 0.024f, {}, "West", 1},
        {PileRole::HandEast, PileFan::FanVertical, 0.90f, 0.46f, 0.0f, 0.024f, {}, "East", 2},
        {PileRole::TrickCenter, PileFan::Stacked, 0.50f, 0.60f, 0.0f, 0.0f, {}, "South", 0},
        {PileRole::TrickCenter, PileFan::Stacked, 0.38f, 0.44f, 0.0f, 0.0f, {}, "West", 1},
        {PileRole::TrickCenter, PileFan::Stacked, 0.62f, 0.44f, 0.0f, 0.0f, {}, "East", 2},
        {PileRole::Reserve, PileFan::FanHorizontal, 0.50f, 0.18f, 0.055f, 0.0f, {}, "Talon (Prikup)", -1},
        {PileRole::Discard, PileFan::Stacked, 0.86f, 0.82f, 0.0f, 0.0f, {}, "Discard", -1},
    };
    startPrefRound(s, makeStrippedDeck(7, true, false, 0));
}

void beginPrefTrickPlay(GameState& s) {
    const int code = s.extra[0];
    const auto& info = kPrefContracts[static_cast<std::size_t>(code)];
    s.hasTrump = (code > 0 && info.denom < 4);
    if (s.hasTrump) s.trumpSuit = prefDenomToSuit(info.denom);
    s.internalPhase = kPrefPhasePlay;
    s.activeSeat = (s.roundNumber - 1) % 3;
    s.extra[3] = s.activeSeat;
    s.aiTurnPending = (s.activeSeat != 0);
    s.phaseLabel = (code == 0) ? "Raspasy (All-Pass)" : (std::string("Contract: ") + info.label);
    refreshPrefActions(s);
}

void awardPrefTalon(GameState& s, int declarer, std::vector<GameEvent>& ev) {
    while (!s.piles[6].cards.empty()) {
        Card c = s.piles[6].cards.back();
        s.piles[6].cards.pop_back();
        c.setFaceUp(declarer == 0);
        s.piles[static_cast<std::size_t>(declarer)].cards.push_back(c);
        ev.push_back({GameEventKind::CardMoved, c.uid(), 6, declarer,
                      s.piles[static_cast<std::size_t>(declarer)].normX, declarer, ""});
    }
    if (declarer == 0) {
        sortPrefHand(s.piles[0].cards);
        s.internalPhase = kPrefPhaseDiscard;
        s.activeSeat = 0;
        s.aiTurnPending = false;
        s.phaseLabel = "Talon Discard";
        s.statusNote = "Talon acquired. Select 2 cards to discard, then confirm.";
        refreshPrefActions(s);
        return;
    }
    auto& hand = s.piles[static_cast<std::size_t>(declarer)].cards;
    const bool misere = (s.extra[0] == 16);
    std::sort(hand.begin(), hand.end(), [misere](Card a, Card b) {
        return misere ? (durakAceHigh(a) < durakAceHigh(b)) : (durakAceHigh(a) > durakAceHigh(b));
    });
    for (int k = 0; k < 2; ++k) {
        Card disc = hand.back();
        hand.pop_back();
        disc.setFaceUp(false);
        s.piles[7].cards.push_back(disc);
        ev.push_back({GameEventKind::CardMoved, disc.uid(), declarer, 7, s.piles[7].normX, 0, ""});
    }
    beginPrefTrickPlay(s);
}

int nextUnpassedPrefSeat(int cur, int passMask) noexcept {
    for (int step = 1; step <= 3; ++step) {
        const int cand = (cur + step) % 3;
        if ((passMask & (1 << cand)) == 0) return cand;
    }
    return -1;
}

void recordPrefBid(GameState& s, int seat, int code, std::vector<GameEvent>& ev) {
    if (code == kPrefActPass) {
        s.extra[2] |= (1 << seat);
        s.seatBids[static_cast<std::size_t>(seat)] = 0;
        s.statusNote = s.seatNames[static_cast<std::size_t>(seat)] + " passed.";
    } else {
        s.extra[0] = code;
        s.extra[1] = seat;
        s.seatBids[static_cast<std::size_t>(seat)] = code;
        s.statusNote = s.seatNames[static_cast<std::size_t>(seat)] + " bid " +
                       kPrefContracts[static_cast<std::size_t>(code)].label + ".";
    }
    ev.push_back({GameEventKind::PhaseChanged, 255, seat, -1, 0.5f, code, s.statusNote});
    if (s.extra[2] == 0x07) {
        clearPileToArchive(s, 6, 7, ev);
        s.statusNote = "All players passed. Entering Raspasy (avoid tricks; +2 Gora per trick).";
        beginPrefTrickPlay(s);
        return;
    }
    const int activeBidders = 3 - ((s.extra[2] & 1) + ((s.extra[2] >> 1) & 1) + ((s.extra[2] >> 2) & 1));
    if (activeBidders == 1 && s.extra[1] >= 0) {
        awardPrefTalon(s, s.extra[1], ev);
        return;
    }
    s.activeSeat = nextUnpassedPrefSeat(seat, s.extra[2]);
    s.aiTurnPending = (s.activeSeat != 0);
    refreshPrefActions(s);
}

int evaluatePrefAiMaxBid(const std::vector<Card>& hand) noexcept {
    std::array<int, 4> suitCnt{};
    int highCards = 0;
    int lowCards = 0;
    for (Card c : hand) {
        suitCnt[static_cast<std::size_t>(c.suit())]++;
        if (durakAceHigh(c) >= 12) ++highCards;
        if (durakAceHigh(c) <= 9) ++lowCards;
    }
    if (lowCards >= 8 && highCards == 0) return 16; // Misere
    int bestDenom = 0;
    int bestCount = suitCnt[0];
    static constexpr std::array<Suit, 4> kOrder{Suit::Spades, Suit::Clubs, Suit::Diamonds, Suit::Hearts};
    for (int d = 0; d < 4; ++d) {
        const int c = suitCnt[static_cast<std::size_t>(kOrder[static_cast<std::size_t>(d)])];
        if (c >= bestCount) {
            bestCount = c;
            bestDenom = d;
        }
    }
    const int estTricks = bestCount + highCards / 2;
    if (estTricks >= 7) return 6 + bestDenom; // 7-level
    if (estTricks >= 6) return 1 + bestDenom; // 6-level
    return 0;
}

int prefTrickCount(const GameState& s) noexcept {
    int n = 0;
    for (int i = 0; i < 3; ++i) {
        if (!s.piles[static_cast<std::size_t>(3 + i)].cards.empty()) ++n;
    }
    return n;
}

int prefCardPower(Card c, Suit lead, bool hasTrump, Suit trump) noexcept {
    if (hasTrump && c.suit() == trump) return 100 + durakAceHigh(c);
    if (c.suit() == lead) return durakAceHigh(c);
    return 0;
}

int prefTrickWinner(const GameState& s) noexcept {
    const Suit lead = static_cast<Suit>(s.extra[4]);
    int winner = s.extra[3];
    int best = -1;
    for (int seat = 0; seat < 3; ++seat) {
        const auto& slot = s.piles[static_cast<std::size_t>(3 + seat)].cards;
        if (slot.empty()) continue;
        const int p = prefCardPower(slot[0], lead, s.hasTrump, s.trumpSuit);
        if (p > best) {
            best = p;
            winner = seat;
        }
    }
    return winner;
}

std::vector<int> legalPrefPlayIndices(const GameState& s, int seat) {
    const auto& hand = s.piles[static_cast<std::size_t>(seat)].cards;
    std::vector<int> out;
    const bool lead = (prefTrickCount(s) == 0);
    const Suit leadSuit = static_cast<Suit>(s.extra[4]);
    for (std::size_t i = 0; i < hand.size(); ++i) {
        if (lead || detail::isLegalPreferansPlay(hand, leadSuit, s.hasTrump, s.trumpSuit, hand[i])) {
            out.push_back(static_cast<int>(i));
        }
    }
    return out;
}

void scorePrefRaspasy(GameState& s, std::string& summary) {
    for (int i = 0; i < 3; ++i) {
        const int t = s.seatTricks[static_cast<std::size_t>(i)];
        s.seatScores[static_cast<std::size_t>(i)] += (t == 0 ? 20 : -t * 20);
    }
    const int myTricks = s.seatTricks[0];
    if (myTricks == 0) s.extra[6] += 2;
    else s.extra[7] += myTricks * 2;
    summary = "Raspasy settled (Pulya " + std::to_string(s.extra[6]) +
              " / Gora " + std::to_string(s.extra[7]) + ").";
}

void scorePrefWhists(GameState& s, int decl, int code, int baseVal) noexcept {
    if (code == 16) return;
    for (int i = 0; i < 3; ++i) {
        if (i != decl) {
            s.seatScores[static_cast<std::size_t>(i)] += s.seatTricks[static_cast<std::size_t>(i)] * baseVal * 2;
        }
    }
}

void scorePrefRound(GameState& s, std::string& summary) {
    const int code = s.extra[0];
    const int decl = s.extra[1];
    if (code == 0 || decl < 0) {
        scorePrefRaspasy(s, summary);
        return;
    }
    const auto& info = kPrefContracts[static_cast<std::size_t>(code)];
    const int dt = s.seatTricks[static_cast<std::size_t>(decl)];
    const int miss = (code == 16) ? dt : std::max(0, info.level - dt);
    if (miss == 0) {
        s.seatScores[static_cast<std::size_t>(decl)] += info.baseValue * 10;
        if (decl == 0) s.extra[6] += info.baseValue;
    } else {
        s.seatScores[static_cast<std::size_t>(decl)] -= miss * info.baseValue * 10;
        if (decl == 0) s.extra[7] += miss * info.baseValue;
    }
    scorePrefWhists(s, decl, code, info.baseValue);
    summary = std::string(info.label) + (miss == 0 ? " fulfilled! " : " under-tricks penalized! ") +
              "Your Pulya: " + std::to_string(s.extra[6]) + ", Gora: " + std::to_string(s.extra[7]) + ".";
}

void finishPrefRound(GameState& s, std::vector<GameEvent>& ev) {
    std::string summary;
    scorePrefRound(s, summary);
    s.score = s.seatScores[0];
    if (s.roundNumber >= 2 || s.extra[6] >= 10) {
        const int best = std::max({s.seatScores[0], s.seatScores[1], s.seatScores[2]});
        const GameOutcome out = (s.seatScores[0] == best)
                                    ? ((s.seatScores[1] == best || s.seatScores[2] == best)
                                           ? GameOutcome::Draw
                                           : GameOutcome::Won)
                                    : GameOutcome::Lost;
        emitOutcome(s, out, "Pulya Closed", summary, ev);
        return;
    }
    s.internalPhase = kPrefPhaseRoundOver;
    s.aiTurnPending = false;
    s.phaseLabel = "Score Updated";
    s.statusNote = summary;
    ev.push_back({GameEventKind::PhaseChanged, 255, -1, -1, 0.5f, s.score, summary});
    refreshPrefActions(s);
}

void playPrefCard(GameState& s, int seat, int idx, std::vector<GameEvent>& ev) {
    const bool isLead = (prefTrickCount(s) == 0);
    auto& hand = s.piles[static_cast<std::size_t>(seat)].cards;
    Card c = hand[static_cast<std::size_t>(idx)];
    hand.erase(hand.begin() + idx);
    c.setFaceUp(true);
    s.piles[static_cast<std::size_t>(3 + seat)].cards.push_back(c);
    ev.push_back({GameEventKind::CardMoved, c.uid(), seat, 3 + seat,
                  s.piles[static_cast<std::size_t>(3 + seat)].normX, seat, ""});
    if (isLead) {
        s.extra[3] = seat;
        s.extra[4] = static_cast<int>(c.suit());
    }
    if (prefTrickCount(s) < 3) {
        s.activeSeat = (seat + 1) % 3;
        s.aiTurnPending = (s.activeSeat != 0);
        return;
    }
    const int winner = prefTrickWinner(s);
    s.seatTricks[static_cast<std::size_t>(winner)] += 1;
    s.activeSeat = winner;
    s.internalPhase = kPrefPhaseSweep;
    s.aiTurnPending = true;
    s.statusNote = s.seatNames[static_cast<std::size_t>(winner)] + " takes the trick.";
}

bool applyPrefDiscard(GameState& s, const Move& m, std::vector<GameEvent>& ev) {
    if (m.kind == Move::Kind::Action && m.actionCode == kPrefActConfirmDiscard) {
        const auto sel = selectedIndicesInHand(s, 0);
        if (sel.size() != 2u) return false;
        ++s.moves;
        for (auto it = sel.rbegin(); it != sel.rend(); ++it) {
            Card c = s.piles[0].cards[static_cast<std::size_t>(*it)];
            s.piles[0].cards.erase(s.piles[0].cards.begin() + *it);
            s.selected[c.uid()] = 0u;
            c.setFaceUp(false);
            s.piles[7].cards.push_back(c);
            ev.push_back({GameEventKind::CardMoved, c.uid(), 0, 7, s.piles[7].normX, 0, ""});
        }
        beginPrefTrickPlay(s);
        return true;
    }
    if (!toggleEastSouthCard(s, m, 2u)) return false;
    refreshPrefActions(s);
    return true;
}

bool applyPrefNextRound(GameState& s, const Move& m) {
    if (m.kind != Move::Kind::Action || m.actionCode != kPrefActNextRound) return false;
    ++s.moves;
    ++s.roundNumber;
    std::vector<Card> deck;
    for (auto& p : s.piles) {
        for (Card c : p.cards) deck.push_back(c.flipped(false));
        p.cards.clear();
    }
    startPrefRound(s, std::move(deck));
    return true;
}

bool applyPrefBidMove(GameState& s, const Move& m, std::vector<GameEvent>& ev) {
    if (m.kind != Move::Kind::Action) return false;
    const bool validBid = (m.actionCode == kPrefActPass) ||
                          (m.actionCode > s.extra[0] && m.actionCode <= 26);
    if (!validBid) return false;
    ++s.moves;
    recordPrefBid(s, 0, m.actionCode, ev);
    return true;
}

bool applyPreferans(GameState& s, const Move& m, std::vector<GameEvent>& ev) {
    if (s.outcome != GameOutcome::InProgress || s.aiTurnPending) return false;
    if (s.internalPhase == kPrefPhaseRoundOver) return applyPrefNextRound(s, m);
    if (s.activeSeat != 0) return false;
    if (s.internalPhase == kPrefPhaseBid) return applyPrefBidMove(s, m, ev);
    if (s.internalPhase == kPrefPhaseDiscard) return applyPrefDiscard(s, m, ev);
    if (s.internalPhase == kPrefPhasePlay) {
        const auto legal = legalPrefPlayIndices(s, 0);
        if (isSouthCardTarget(s, m, 3, 5) &&
            std::find(legal.begin(), legal.end(), m.cardIndex) != legal.end()) {
            ++s.moves;
            playPrefCard(s, 0, m.cardIndex, ev);
            return true;
        }
    }
    return false;
}

int pickPrefAiCard(const GameState& s, int seat) {
    const auto legal = legalPrefPlayIndices(s, seat);
    const auto& hand = s.piles[static_cast<std::size_t>(seat)].cards;
    const bool avoidTricks = (s.extra[0] == 0) || (s.extra[0] == 16 && s.extra[1] == seat);
    if (avoidTricks) {
        return *std::min_element(legal.begin(), legal.end(), [&](int a, int b) {
            return durakAceHigh(hand[static_cast<std::size_t>(a)]) <
                   durakAceHigh(hand[static_cast<std::size_t>(b)]);
        });
    }
    return *std::max_element(legal.begin(), legal.end(), [&](int a, int b) {
        return durakAceHigh(hand[static_cast<std::size_t>(a)]) <
               durakAceHigh(hand[static_cast<std::size_t>(b)]);
    });
}

bool stepPrefSweep(GameState& s, std::vector<GameEvent>& ev) {
    for (int i = 0; i < 3; ++i) clearPileToArchive(s, 3 + i, 7, ev);
    s.extra[5] += 1;
    if (s.extra[5] >= 10) {
        finishPrefRound(s, ev);
        return true;
    }
    s.internalPhase = kPrefPhasePlay;
    s.aiTurnPending = (s.activeSeat != 0);
    return true;
}

bool stepPreferansAi(GameState& s, std::vector<GameEvent>& ev) {
    if (s.outcome != GameOutcome::InProgress || !s.aiTurnPending) return false;
    if (s.internalPhase == kPrefPhaseSweep) return stepPrefSweep(s, ev);
    if (s.activeSeat == 0) return false;
    if (s.internalPhase == kPrefPhaseBid) {
        const int maxBid = evaluatePrefAiMaxBid(s.piles[static_cast<std::size_t>(s.activeSeat)].cards);
        recordPrefBid(s, s.activeSeat, (maxBid > s.extra[0]) ? maxBid : kPrefActPass, ev);
        return true;
    }
    if (s.internalPhase == kPrefPhasePlay) {
        playPrefCard(s, s.activeSeat, pickPrefAiCard(s, s.activeSeat), ev);
        return true;
    }
    return false;
}

std::vector<Move> legalPrefDiscardMoves(const GameState& s) {
    std::vector<Move> out;
    const auto sel = selectedIndicesInHand(s, 0);
    if (sel.size() == 2u) out.push_back({Move::Kind::Action, -1, -1, -1, kPrefActConfirmDiscard});
    for (std::size_t i = 0; i < s.piles[0].cards.size(); ++i) {
        const bool isSel = (s.selected[s.piles[0].cards[i].uid()] != 0u);
        if (isSel || sel.size() < 2u) out.push_back({Move::Kind::SelectCard, 0, static_cast<int>(i), -1, 0});
    }
    return out;
}

std::vector<Move> legalPreferans(const GameState& s) {
    std::vector<Move> out;
    if (s.outcome != GameOutcome::InProgress || s.aiTurnPending) return out;
    if (s.internalPhase == kPrefPhaseRoundOver) {
        out.push_back({Move::Kind::Action, -1, -1, -1, kPrefActNextRound});
        return out;
    }
    if (s.activeSeat != 0) return out;
    if (s.internalPhase == kPrefPhaseBid) {
        for (int code = s.extra[0] + 1; code <= 26; ++code) {
            out.push_back({Move::Kind::Action, -1, -1, -1, code});
        }
        out.push_back({Move::Kind::Action, -1, -1, -1, kPrefActPass});
    } else if (s.internalPhase == kPrefPhaseDiscard) {
        return legalPrefDiscardMoves(s);
    } else if (s.internalPhase == kPrefPhasePlay) {
        for (int idx : legalPrefPlayIndices(s, 0)) {
            out.push_back({Move::Kind::Transfer, 0, idx, 3, 0});
        }
    }
    return out;
}

std::optional<Move> hintPrefDiscard(const GameState& s) {
    if (selectedIndicesInHand(s, 0).size() == 2u) {
        return Move{Move::Kind::Action, -1, -1, -1, kPrefActConfirmDiscard};
    }
    for (std::size_t i = 0; i < s.piles[0].cards.size(); ++i) {
        if (s.selected[s.piles[0].cards[i].uid()] == 0u) {
            return Move{Move::Kind::SelectCard, 0, static_cast<int>(i), -1, 0};
        }
    }
    return std::nullopt;
}

std::optional<Move> hintPreferans(const GameState& s) {
    if (s.outcome != GameOutcome::InProgress || s.aiTurnPending) return std::nullopt;
    if (s.internalPhase == kPrefPhaseRoundOver) return Move{Move::Kind::Action, -1, -1, -1, kPrefActNextRound};
    if (s.internalPhase == kPrefPhaseBid) {
        const int maxBid = evaluatePrefAiMaxBid(s.piles[0].cards);
        return Move{Move::Kind::Action, -1, -1, -1, (maxBid > s.extra[0]) ? maxBid : kPrefActPass};
    }
    if (s.internalPhase == kPrefPhaseDiscard) return hintPrefDiscard(s);
    if (s.internalPhase == kPrefPhasePlay) {
        return Move{Move::Kind::Transfer, 0, pickPrefAiCard(s, 0), 3, 0};
    }
    return std::nullopt;
}

// -----------------------------------------------------------------------------
// GameId 30: Dou Dizhu (Fight the Landlord — 3-player, 54 cards)
// Piles: 0=South, 1=Gary, 2=Brenda, 3=ActivePlay, 4=LandlordKitty, 5=Discard
// extra[0]=landlordSeat, extra[1]=stake(1..3), extra[2]=bidsCount,
// extra[3]=lastPlaySeat, extra[4]=passesInRow, extra[5]=bombMult
// -----------------------------------------------------------------------------

constexpr int kDdzPhaseBid = 0;
constexpr int kDdzPhasePlay = 1;

constexpr int kDdzActBidPass = 10;
constexpr int kDdzActPlaySelected = 20;
constexpr int kDdzActPass = 21;

void sortDdzHand(std::vector<Card>& cards) {
    std::sort(cards.begin(), cards.end(), [](Card a, Card b) {
        const int ra = detail::douDizhuRank(a);
        const int rb = detail::douDizhuRank(b);
        if (ra != rb) return ra < rb;
        return static_cast<int>(a.suit()) < static_cast<int>(b.suit());
    });
}

void refreshDdzActions(GameState& s) {
    s.actions.clear();
    if (s.outcome != GameOutcome::InProgress || s.aiTurnPending || s.activeSeat != 0) return;
    if (s.internalPhase == kDdzPhaseBid) {
        for (int b = s.extra[1] + 1; b <= 3; ++b) {
            s.actions.push_back({"bid_" + std::to_string(b), "Bid " + std::to_string(b), b, true, b == s.extra[1] + 1});
        }
        s.actions.push_back({"pass", "Pass", kDdzActBidPass, true, false});
        return;
    }
    const auto selCards = selectedCardsInHand(s, 0);
    const bool canPlay = detail::canBeatDouDizhuCombo(selCards, s.piles[3].cards);
    s.actions.push_back({"play_selected", "Play Selected", kDdzActPlaySelected, canPlay, canPlay});
    if (!s.piles[3].cards.empty()) {
        s.actions.push_back({"pass", "Pass", kDdzActPass, true, false});
    }
}

void dealDouDizhu(GameState& s, GameId id, std::uint32_t seed) {
    s = GameState{};
    s.id = id;
    s.seed = seed;
    s.rng = Rng(seed ? seed : 1u);
    s.seatNames[2] = "East";
    s.piles = {
        {PileRole::HandSouth, PileFan::FanHorizontal, 0.50f, 0.84f, 0.036f, 0.0f, {}, "You", 0},
        {PileRole::HandWest, PileFan::FanVertical, 0.09f, 0.45f, 0.0f, 0.018f, {}, "West", 1},
        {PileRole::HandEast, PileFan::FanVertical, 0.91f, 0.45f, 0.0f, 0.018f, {}, "East", 2},
        {PileRole::TrickCenter, PileFan::FanHorizontal, 0.50f, 0.48f, 0.038f, 0.0f, {}, "Active Play", -1},
        {PileRole::Reserve, PileFan::FanHorizontal, 0.50f, 0.14f, 0.055f, 0.0f, {}, "Landlord Kitty", -1},
        {PileRole::Discard, PileFan::Stacked, 0.87f, 0.82f, 0.0f, 0.0f, {}, "Cleared Plays", -1},
    };
    auto deck = makeDeckWithJokers(false, 0);
    s.rng.shuffle(deck);
    for (int i = 0; i < 51; ++i) {
        const int seat = i % 3;
        Card c = deck[static_cast<std::size_t>(i)];
        c.setFaceUp(seat == 0);
        s.piles[static_cast<std::size_t>(seat)].cards.push_back(c);
    }
    for (int i = 51; i < 54; ++i) {
        Card c = deck[static_cast<std::size_t>(i)];
        c.setFaceUp(false);
        s.piles[4].cards.push_back(c);
    }
    sortDdzHand(s.piles[0].cards);
    s.extra[0] = -1;
    s.extra[1] = 0;
    s.extra[2] = 0;
    s.extra[5] = 1;
    s.internalPhase = kDdzPhaseBid;
    s.activeSeat = 0;
    s.aiTurnPending = false;
    s.phaseLabel = "Landlord Bidding";
    s.statusNote = "Bid 1, 2, or 3 points for Landlord (20 cards vs 2 Peasants), or Pass.";
    refreshDdzActions(s);
}

void assignLandlord(GameState& s, int landlord, std::vector<GameEvent>& ev) {
    s.extra[0] = landlord;
    if (s.extra[1] <= 0) s.extra[1] = 1;
    while (!s.piles[4].cards.empty()) {
        Card c = s.piles[4].cards.back();
        s.piles[4].cards.pop_back();
        c.setFaceUp(landlord == 0);
        s.piles[static_cast<std::size_t>(landlord)].cards.push_back(c);
        ev.push_back({GameEventKind::CardMoved, c.uid(), 4, landlord,
                      s.piles[static_cast<std::size_t>(landlord)].normX, landlord, ""});
    }
    sortDdzHand(s.piles[static_cast<std::size_t>(landlord)].cards);
    s.internalPhase = kDdzPhasePlay;
    s.activeSeat = landlord;
    s.extra[3] = landlord;
    s.extra[4] = 0;
    s.aiTurnPending = (landlord != 0);
    s.phaseLabel = "Landlord: " + s.seatNames[static_cast<std::size_t>(landlord)];
    s.statusNote = s.seatNames[static_cast<std::size_t>(landlord)] +
                   " claimed Landlord (stake " + std::to_string(s.extra[1]) + ") and leads.";
    refreshDdzActions(s);
}

void recordDdzBid(GameState& s, int seat, int bidCode, std::vector<GameEvent>& ev) {
    s.extra[2] += 1;
    if (bidCode >= 1 && bidCode <= 3 && bidCode > s.extra[1]) {
        s.extra[0] = seat;
        s.extra[1] = bidCode;
        s.seatBids[static_cast<std::size_t>(seat)] = bidCode;
    } else {
        s.seatBids[static_cast<std::size_t>(seat)] = 0;
    }
    if (s.extra[1] == 3 || s.extra[2] >= 3) {
        const int ll = (s.extra[0] >= 0) ? s.extra[0] : 0;
        assignLandlord(s, ll, ev);
        return;
    }
    s.activeSeat = (seat + 1) % 3;
    s.aiTurnPending = (s.activeSeat != 0);
    refreshDdzActions(s);
}

std::array<std::vector<int>, 18> groupDdzBuckets(const std::vector<Card>& hand) {
    std::array<std::vector<int>, 18> b{};
    for (std::size_t i = 0; i < hand.size(); ++i) {
        b[static_cast<std::size_t>(detail::douDizhuRank(hand[i]))].push_back(static_cast<int>(i));
    }
    return b;
}

std::vector<int> findDdzRunReply(const std::array<std::vector<int>, 18>& b,
                                 int pRank, int width, int perRank) {
    for (int hi = pRank + 1; hi <= 14; ++hi) {
        const int lo = hi - width + 1;
        if (lo < 3) continue;
        bool ok = true;
        for (int r = lo; r <= hi; ++r) {
            if (static_cast<int>(b[static_cast<std::size_t>(r)].size()) < perRank) ok = false;
        }
        if (!ok) continue;
        std::vector<int> out;
        for (int r = lo; r <= hi; ++r) {
            for (int k = 0; k < perRank; ++k) out.push_back(b[static_cast<std::size_t>(r)][static_cast<std::size_t>(k)]);
        }
        return out;
    }
    return {};
}

std::vector<int> findDdzTripleReply(const std::array<std::vector<int>, 18>& b,
                                    int pKind, int pRank) {
    for (int r = pRank + 1; r <= 15; ++r) {
        if (b[static_cast<std::size_t>(r)].size() < 3u) continue;
        std::vector<int> out{b[static_cast<std::size_t>(r)][0],
                             b[static_cast<std::size_t>(r)][1],
                             b[static_cast<std::size_t>(r)][2]};
        if (pKind == 3) return out;
        const int need = (pKind == 4) ? 1 : 2;
        for (int w = 3; w <= 17; ++w) {
            if (w != r && static_cast<int>(b[static_cast<std::size_t>(w)].size()) >= need) {
                for (int k = 0; k < need; ++k) out.push_back(b[static_cast<std::size_t>(w)][static_cast<std::size_t>(k)]);
                return out;
            }
        }
    }
    return {};
}

std::vector<int> findDdzBombOrRocket(const std::array<std::vector<int>, 18>& b,
                                     int pKind, int pRank) {
    if (pKind == 13) return {};
    const int minBomb = (pKind == 12) ? pRank + 1 : 3;
    for (int r = minBomb; r <= 15; ++r) {
        if (b[static_cast<std::size_t>(r)].size() == 4u) return b[static_cast<std::size_t>(r)];
    }
    if (!b[16].empty() && !b[17].empty()) return {b[16][0], b[17][0]};
    return {};
}

std::vector<int> findDdzLeadMove(const std::vector<Card>& hand) {
    if (detail::classifyDouDizhuCombo(hand, nullptr, nullptr) != 0) {
        std::vector<int> all(hand.size());
        for (std::size_t i = 0; i < hand.size(); ++i) all[i] = static_cast<int>(i);
        return all;
    }
    const auto b = groupDdzBuckets(hand);
    for (int r = 3; r <= 17; ++r) {
        const auto& v = b[static_cast<std::size_t>(r)];
        if (v.empty() || v.size() == 4u) continue;
        if (v.size() == 3u) {
            for (int w = 3; w <= 15; ++w) {
                if (w != r && b[static_cast<std::size_t>(w)].size() == 1u) {
                    return {v[0], v[1], v[2], b[static_cast<std::size_t>(w)][0]};
                }
            }
        }
        return v;
    }
    return {0};
}

std::vector<int> findDdzSingleOrPairReply(const std::array<std::vector<int>, 18>& b,
                                          int pKind, int pRank) {
    const auto need = static_cast<std::size_t>(pKind);
    for (int r = pRank + 1; r <= 17; ++r) {
        const auto& v = b[static_cast<std::size_t>(r)];
        if (v.size() >= need && v.size() < 4u) {
            return std::vector<int>(v.begin(), v.begin() + pKind);
        }
    }
    return {};
}

std::vector<int> findDdzMatchedReply(const std::array<std::vector<int>, 18>& b,
                                     int pKind, int pRank, int pLen) {
    if (pKind == 1 || pKind == 2) return findDdzSingleOrPairReply(b, pKind, pRank);
    if (pKind >= 3 && pKind <= 5) return findDdzTripleReply(b, pKind, pRank);
    if (pKind == 6) return findDdzRunReply(b, pRank, pLen, 1);
    if (pKind == 7) return findDdzRunReply(b, pRank, pLen / 2, 2);
    return {};
}

std::vector<int> findDdzAiMove(const GameState& s, int seat) {
    const auto& hand = s.piles[static_cast<std::size_t>(seat)].cards;
    const auto& prev = s.piles[3].cards;
    if (prev.empty()) return findDdzLeadMove(hand);
    if (detail::canBeatDouDizhuCombo(hand, prev)) {
        std::vector<int> all(hand.size());
        for (std::size_t i = 0; i < hand.size(); ++i) all[i] = static_cast<int>(i);
        return all;
    }
    int pRank = 0;
    int pLen = 0;
    const int pKind = detail::classifyDouDizhuCombo(prev, &pRank, &pLen);
    const auto b = groupDdzBuckets(hand);
    auto matched = findDdzMatchedReply(b, pKind, pRank, pLen);
    return !matched.empty() ? matched : findDdzBombOrRocket(b, pKind, pRank);
}

void executeDdzPlay(GameState& s, int seat, const std::vector<int>& indices, std::vector<GameEvent>& ev) {
    playIndicesToCenter(s, seat, indices, 3, 5, ev);
    const int kind = detail::classifyDouDizhuCombo(s.piles[3].cards, nullptr, nullptr);
    if (kind == 12 || kind == 13) s.extra[5] *= 2;
    s.extra[3] = seat;
    s.extra[4] = 0;
    if (s.piles[static_cast<std::size_t>(seat)].cards.empty()) {
        const bool llWon = (seat == s.extra[0]);
        const bool youAreLl = (s.extra[0] == 0);
        const bool youWon = (llWon == youAreLl);
        const int pts = s.extra[1] * s.extra[5] * (youAreLl ? 20 : 10);
        s.score = youWon ? pts : 0;
        const std::string side = llWon ? "Landlord" : "Peasant Coalition";
        emitOutcome(s, youWon ? GameOutcome::Won : GameOutcome::Lost,
                    side + " Victory",
                    s.seatNames[static_cast<std::size_t>(seat)] + " emptied hand (" + side + " prevails).", ev);
        return;
    }
    s.activeSeat = (seat + 1) % 3;
    s.aiTurnPending = (s.activeSeat != 0);
    s.statusNote = s.seatNames[static_cast<std::size_t>(seat)] + " played " +
                   std::to_string(s.piles[3].cards.size()) + "-card combination.";
    refreshDdzActions(s);
}

void executeDdzPass(GameState& s, int seat, std::vector<GameEvent>& ev) {
    s.selected.fill(0);
    s.extra[4] += 1;
    s.statusNote = s.seatNames[static_cast<std::size_t>(seat)] + " passed.";
    if (s.extra[4] >= 2) {
        clearPileToArchive(s, 3, 5, ev);
        s.extra[4] = 0;
        s.activeSeat = s.extra[3];
    } else {
        s.activeSeat = (seat + 1) % 3;
    }
    s.aiTurnPending = (s.activeSeat != 0);
    refreshDdzActions(s);
}

bool applyDdzBidMove(GameState& s, const Move& m, std::vector<GameEvent>& ev) {
    if (m.kind != Move::Kind::Action) return false;
    const bool ok = (m.actionCode == kDdzActBidPass) ||
                    (m.actionCode > s.extra[1] && m.actionCode <= 3);
    if (!ok) return false;
    ++s.moves;
    recordDdzBid(s, 0, m.actionCode, ev);
    return true;
}

bool applyDdzActionMove(GameState& s, int code, std::vector<GameEvent>& ev) {
    if (code == kDdzActPlaySelected) {
        if (!detail::canBeatDouDizhuCombo(selectedCardsInHand(s, 0), s.piles[3].cards)) return false;
        ++s.moves;
        executeDdzPlay(s, 0, selectedIndicesInHand(s, 0), ev);
        return true;
    }
    if (code == kDdzActPass && !s.piles[3].cards.empty()) {
        ++s.moves;
        executeDdzPass(s, 0, ev);
        return true;
    }
    return false;
}

bool applyDouDizhu(GameState& s, const Move& m, std::vector<GameEvent>& ev) {
    if (!isEastHumanTurn(s)) return false;
    if (s.internalPhase == kDdzPhaseBid) return applyDdzBidMove(s, m, ev);
    if (m.kind == Move::Kind::Action) return applyDdzActionMove(s, m.actionCode, ev);
    if (m.kind == Move::Kind::Transfer && isSouthCardTarget(s, m, 3, 3)) {
        const Card c = s.piles[0].cards[static_cast<std::size_t>(m.cardIndex)];
        if (!detail::canBeatDouDizhuCombo(std::span<const Card>(&c, 1), s.piles[3].cards)) return false;
        ++s.moves;
        executeDdzPlay(s, 0, {m.cardIndex}, ev);
        return true;
    }
    if (!toggleEastSouthCard(s, m, 20u)) return false;
    refreshDdzActions(s);
    return true;
}

int evaluateDdzAiBid(const std::vector<Card>& hand) noexcept {
    int pts = 0;
    for (Card c : hand) {
        const int r = detail::douDizhuRank(c);
        if (r == 17) pts += 4;
        else if (r == 16) pts += 3;
        else if (r == 15) pts += 2;
    }
    if (pts >= 7) return 3;
    if (pts >= 5) return 2;
    return (pts >= 3) ? 1 : 0;
}

bool stepDouDizhuAi(GameState& s, std::vector<GameEvent>& ev) {
    if (s.outcome != GameOutcome::InProgress || !s.aiTurnPending || s.activeSeat == 0) return false;
    if (s.internalPhase == kDdzPhaseBid) {
        const int want = evaluateDdzAiBid(s.piles[static_cast<std::size_t>(s.activeSeat)].cards);
        recordDdzBid(s, s.activeSeat, (want > s.extra[1]) ? want : kDdzActBidPass, ev);
        return true;
    }
    const auto moveIdx = findDdzAiMove(s, s.activeSeat);
    if (moveIdx.empty()) executeDdzPass(s, s.activeSeat, ev);
    else executeDdzPlay(s, s.activeSeat, moveIdx, ev);
    return true;
}

std::vector<Move> legalDouDizhu(const GameState& s) {
    std::vector<Move> out;
    if (s.outcome != GameOutcome::InProgress || s.aiTurnPending || s.activeSeat != 0) return out;
    if (s.internalPhase == kDdzPhaseBid) {
        for (int b = s.extra[1] + 1; b <= 3; ++b) out.push_back({Move::Kind::Action, -1, -1, -1, b});
        out.push_back({Move::Kind::Action, -1, -1, -1, kDdzActBidPass});
        return out;
    }
    if (detail::canBeatDouDizhuCombo(selectedCardsInHand(s, 0), s.piles[3].cards)) {
        out.push_back({Move::Kind::Action, -1, -1, -1, kDdzActPlaySelected});
    }
    if (!s.piles[3].cards.empty()) out.push_back({Move::Kind::Action, -1, -1, -1, kDdzActPass});
    for (std::size_t i = 0; i < s.piles[0].cards.size(); ++i) {
        const Card c = s.piles[0].cards[i];
        out.push_back({Move::Kind::SelectCard, 0, static_cast<int>(i), -1, 0});
        if (detail::canBeatDouDizhuCombo(std::span<const Card>(&c, 1), s.piles[3].cards)) {
            out.push_back({Move::Kind::Transfer, 0, static_cast<int>(i), 3, 0});
        }
    }
    return out;
}

std::optional<Move> hintDouDizhu(const GameState& s) {
    if (s.outcome != GameOutcome::InProgress || s.aiTurnPending || s.activeSeat != 0) return std::nullopt;
    if (s.internalPhase == kDdzPhaseBid) {
        const int want = evaluateDdzAiBid(s.piles[0].cards);
        return Move{Move::Kind::Action, -1, -1, -1, (want > s.extra[1]) ? want : kDdzActBidPass};
    }
    if (detail::canBeatDouDizhuCombo(selectedCardsInHand(s, 0), s.piles[3].cards)) {
        return Move{Move::Kind::Action, -1, -1, -1, kDdzActPlaySelected};
    }
    return steerSelectionHint(s, findDdzAiMove(s, 0), 3, kDdzActPlaySelected, kDdzActPass);
}

// -----------------------------------------------------------------------------
// GameId 31: Big Two (Chu Dai Di — 4-player, 52 cards)
// Piles: 0..3=Hands 0..3, 4=ActivePlay, 5=Discard
// extra[0]=lastPlaySeat, extra[1]=passesInRow, extra[2]=mustInclude3D(1/0)
// -----------------------------------------------------------------------------

constexpr int kBtActPlaySelected = 30;
constexpr int kBtActPass = 31;

bool comboHasThreeDiamonds(std::span<const Card> cards) noexcept {
    const Card threeD = Card::make(Suit::Diamonds, Rank::Three);
    return std::any_of(cards.begin(), cards.end(), [threeD](Card c) { return c.sameIdentity(threeD); });
}

void sortBigTwoHand(std::vector<Card>& cards) {
    std::sort(cards.begin(), cards.end(), [](Card a, Card b) {
        return detail::bigTwoCardOrder(a) < detail::bigTwoCardOrder(b);
    });
}

bool isValidBigTwoPlay(const GameState& s, std::span<const Card> cards) noexcept {
    if (s.extra[2] != 0 && !comboHasThreeDiamonds(cards)) return false;
    return detail::canBeatBigTwoCombo(cards, s.piles[4].cards);
}

void refreshBigTwoActions(GameState& s) {
    s.actions.clear();
    if (s.outcome != GameOutcome::InProgress || s.aiTurnPending || s.activeSeat != 0) return;
    const bool ok = isValidBigTwoPlay(s, selectedCardsInHand(s, 0));
    s.actions.push_back({"play_selected", "Play Selected", kBtActPlaySelected, ok, ok});
    if (!s.piles[4].cards.empty()) {
        s.actions.push_back({"pass", "Pass", kBtActPass, true, false});
    }
}

void dealBigTwo(GameState& s, GameId id, std::uint32_t seed) {
    s = GameState{};
    s.id = id;
    s.seed = seed;
    s.rng = Rng(seed ? seed : 1u);
    s.piles = {
        {PileRole::HandSouth, PileFan::FanHorizontal, 0.50f, 0.84f, 0.044f, 0.0f, {}, "You", 0},
        {PileRole::HandWest, PileFan::FanVertical, 0.09f, 0.48f, 0.0f, 0.021f, {}, "West", 1},
        {PileRole::HandNorth, PileFan::FanHorizontal, 0.50f, 0.12f, 0.026f, 0.0f, {}, "North", 2},
        {PileRole::HandEast, PileFan::FanVertical, 0.91f, 0.48f, 0.0f, 0.021f, {}, "East", 3},
        {PileRole::TrickCenter, PileFan::FanHorizontal, 0.50f, 0.48f, 0.042f, 0.0f, {}, "Active Combination", -1},
        {PileRole::Discard, PileFan::Stacked, 0.86f, 0.82f, 0.0f, 0.0f, {}, "Cleared Plays", -1},
    };
    auto deck = makeStandardDeck(false, 0);
    s.rng.shuffle(deck);
    int starter = 0;
    const Card threeD = Card::make(Suit::Diamonds, Rank::Three);
    for (int i = 0; i < 52; ++i) {
        const int seat = i % 4;
        Card c = deck[static_cast<std::size_t>(i)];
        if (c.sameIdentity(threeD)) starter = seat;
        c.setFaceUp(seat == 0);
        s.piles[static_cast<std::size_t>(seat)].cards.push_back(c);
    }
    for (int seat = 0; seat < 4; ++seat) sortBigTwoHand(s.piles[static_cast<std::size_t>(seat)].cards);
    s.activeSeat = starter;
    s.extra[0] = starter;
    s.extra[1] = 0;
    s.extra[2] = 1; // opening play must include 3 of Diamonds
    s.aiTurnPending = (starter != 0);
    s.phaseLabel = "Opening Lead (3D)";
    s.statusNote = s.seatNames[static_cast<std::size_t>(starter)] +
                   " holds 3 of Diamonds and leads first.";
    refreshBigTwoActions(s);
}

bool canFiveIndicesBeat(const std::vector<Card>& hand, const std::array<int, 5>& idx,
                        std::span<const Card> prev) noexcept {
    const std::array<Card, 5> cards{
        hand[static_cast<std::size_t>(idx[0])], hand[static_cast<std::size_t>(idx[1])],
        hand[static_cast<std::size_t>(idx[2])], hand[static_cast<std::size_t>(idx[3])],
        hand[static_cast<std::size_t>(idx[4])]};
    return detail::canBeatBigTwoCombo(cards, prev);
}

std::vector<int> findBigTwoFullHouseReply(const std::vector<Card>& hand,
                                          const std::array<std::vector<int>, 14>& byRank,
                                          std::span<const Card> prev) {
    for (int r3 = 1; r3 <= 13; ++r3) {
        if (byRank[static_cast<std::size_t>(r3)].size() < 3u) continue;
        for (int r2 = 1; r2 <= 13; ++r2) {
            if (r2 == r3 || byRank[static_cast<std::size_t>(r2)].size() < 2u) continue;
            const std::array<int, 5> cand{
                byRank[static_cast<std::size_t>(r3)][0], byRank[static_cast<std::size_t>(r3)][1],
                byRank[static_cast<std::size_t>(r3)][2], byRank[static_cast<std::size_t>(r2)][0],
                byRank[static_cast<std::size_t>(r2)][1]};
            if (canFiveIndicesBeat(hand, cand, prev)) return {cand.begin(), cand.end()};
        }
    }
    return {};
}

std::vector<int> findBigTwoFiveReply(const std::vector<Card>& hand, std::span<const Card> prev) {
    if (hand.size() < 5u) return {};
    std::array<std::vector<int>, 14> byRank{};
    std::array<std::vector<int>, 4> bySuit{};
    for (std::size_t i = 0; i < hand.size(); ++i) {
        byRank[hand[i].rankValue()].push_back(static_cast<int>(i));
        bySuit[static_cast<std::size_t>(hand[i].suit())].push_back(static_cast<int>(i));
    }
    for (int s = 0; s < 4; ++s) {
        const auto& sv = bySuit[static_cast<std::size_t>(s)];
        if (sv.size() >= 5u) {
            const std::array<int, 5> cand{sv[0], sv[1], sv[2], sv[3], sv.back()};
            if (canFiveIndicesBeat(hand, cand, prev)) return {cand.begin(), cand.end()};
        }
    }
    return findBigTwoFullHouseReply(hand, byRank, prev);
}

std::vector<int> findBigTwoOpening3D(const std::vector<Card>& hand) {
    const Card threeD = Card::make(Suit::Diamonds, Rank::Three);
    std::vector<int> threes;
    int threeDIdx = 0;
    for (std::size_t i = 0; i < hand.size(); ++i) {
        if (hand[i].sameIdentity(threeD)) threeDIdx = static_cast<int>(i);
        if (hand[i].rank() == Rank::Three) threes.push_back(static_cast<int>(i));
    }
    return (threes.size() >= 2u && threes.size() <= 3u) ? threes : std::vector<int>{threeDIdx};
}

std::vector<int> findBigTwoFreeLead(const std::vector<Card>& hand) {
    if (detail::classifyBigTwoCombo(hand, nullptr) != 0) {
        std::vector<int> all(hand.size());
        for (std::size_t i = 0; i < hand.size(); ++i) all[i] = static_cast<int>(i);
        return all;
    }
    const auto it = std::min_element(hand.begin(), hand.end(), [](Card a, Card b) {
        return detail::bigTwoCardOrder(a) < detail::bigTwoCardOrder(b);
    });
    return {static_cast<int>(it - hand.begin())};
}

std::vector<int> findBigTwoTupleReply(const std::vector<Card>& hand,
                                      std::span<const Card> prev, std::size_t n) {
    for (std::size_t i = 0; i + n <= hand.size(); ++i) {
        const std::span<const Card> sub(hand.data() + i, n);
        if (detail::canBeatBigTwoCombo(sub, prev)) {
            std::vector<int> out;
            for (std::size_t k = 0; k < n; ++k) out.push_back(static_cast<int>(i + k));
            return out;
        }
    }
    return {};
}

std::vector<int> findBigTwoAiMove(const GameState& s, int seat) {
    const auto& hand = s.piles[static_cast<std::size_t>(seat)].cards;
    const auto& prev = s.piles[4].cards;
    if (s.extra[2] != 0) return findBigTwoOpening3D(hand);
    if (prev.empty()) return findBigTwoFreeLead(hand);
    if (prev.size() == 5u) return findBigTwoFiveReply(hand, prev);
    if (prev.size() > 1u) return findBigTwoTupleReply(hand, prev, prev.size());
    int best = -1;
    for (std::size_t i = 0; i < hand.size(); ++i) {
        if (!detail::canBeatBigTwoCombo(std::span<const Card>(&hand[i], 1), prev)) continue;
        if (best < 0 || detail::bigTwoCardOrder(hand[i]) <
                            detail::bigTwoCardOrder(hand[static_cast<std::size_t>(best)])) {
            best = static_cast<int>(i);
        }
    }
    return (best >= 0) ? std::vector<int>{best} : std::vector<int>{};
}

void executeBigTwoPlay(GameState& s, int seat, const std::vector<int>& indices, std::vector<GameEvent>& ev) {
    playIndicesToCenter(s, seat, indices, 4, 5, ev);
    s.extra[0] = seat;
    s.extra[1] = 0;
    s.extra[2] = 0;
    if (s.piles[static_cast<std::size_t>(seat)].cards.empty()) {
        int rem = 0;
        for (int i = 1; i < 4; ++i) rem += static_cast<int>(s.piles[static_cast<std::size_t>(i)].cards.size());
        s.score = (seat == 0) ? (50 + rem * 4) : 0;
        emitOutcome(s, (seat == 0) ? GameOutcome::Won : GameOutcome::Lost,
                    "Big Two Concluded",
                    s.seatNames[static_cast<std::size_t>(seat)] + " shed all 13 cards first.", ev);
        return;
    }
    s.activeSeat = (seat + 1) % 4;
    s.aiTurnPending = (s.activeSeat != 0);
    s.phaseLabel = "Climbing Play";
    s.statusNote = s.seatNames[static_cast<std::size_t>(seat)] + " played " +
                   std::to_string(s.piles[4].cards.size()) + " card(s).";
    refreshBigTwoActions(s);
}

void executeBigTwoPass(GameState& s, int seat, std::vector<GameEvent>& ev) {
    s.selected.fill(0);
    s.extra[1] += 1;
    s.statusNote = s.seatNames[static_cast<std::size_t>(seat)] + " passed.";
    if (s.extra[1] >= 3) {
        clearPileToArchive(s, 4, 5, ev);
        s.extra[1] = 0;
        s.activeSeat = s.extra[0];
    } else {
        s.activeSeat = (seat + 1) % 4;
    }
    s.aiTurnPending = (s.activeSeat != 0);
    refreshBigTwoActions(s);
}

bool applyBigTwoActionMove(GameState& s, int code, std::vector<GameEvent>& ev) {
    if (code == kBtActPlaySelected) {
        if (!isValidBigTwoPlay(s, selectedCardsInHand(s, 0))) return false;
        ++s.moves;
        executeBigTwoPlay(s, 0, selectedIndicesInHand(s, 0), ev);
        return true;
    }
    if (code == kBtActPass && !s.piles[4].cards.empty()) {
        ++s.moves;
        executeBigTwoPass(s, 0, ev);
        return true;
    }
    return false;
}

bool applyBigTwo(GameState& s, const Move& m, std::vector<GameEvent>& ev) {
    if (!isEastHumanTurn(s)) return false;
    if (m.kind == Move::Kind::Action) return applyBigTwoActionMove(s, m.actionCode, ev);
    if (m.kind == Move::Kind::Transfer && isSouthCardTarget(s, m, 4, 4)) {
        const Card c = s.piles[0].cards[static_cast<std::size_t>(m.cardIndex)];
        if (!isValidBigTwoPlay(s, std::span<const Card>(&c, 1))) return false;
        ++s.moves;
        executeBigTwoPlay(s, 0, {m.cardIndex}, ev);
        return true;
    }
    if (!toggleEastSouthCard(s, m, 13u)) return false;
    refreshBigTwoActions(s);
    return true;
}

bool stepBigTwoAi(GameState& s, std::vector<GameEvent>& ev) {
    if (s.outcome != GameOutcome::InProgress || !s.aiTurnPending || s.activeSeat == 0) return false;
    sortBigTwoHand(s.piles[static_cast<std::size_t>(s.activeSeat)].cards);
    const auto idx = findBigTwoAiMove(s, s.activeSeat);
    if (idx.empty()) executeBigTwoPass(s, s.activeSeat, ev);
    else executeBigTwoPlay(s, s.activeSeat, idx, ev);
    return true;
}

std::vector<Move> legalBigTwo(const GameState& s) {
    std::vector<Move> out;
    if (s.outcome != GameOutcome::InProgress || s.aiTurnPending || s.activeSeat != 0) return out;
    if (isValidBigTwoPlay(s, selectedCardsInHand(s, 0))) {
        out.push_back({Move::Kind::Action, -1, -1, -1, kBtActPlaySelected});
    }
    if (!s.piles[4].cards.empty()) out.push_back({Move::Kind::Action, -1, -1, -1, kBtActPass});
    for (std::size_t i = 0; i < s.piles[0].cards.size(); ++i) {
        const Card c = s.piles[0].cards[i];
        out.push_back({Move::Kind::SelectCard, 0, static_cast<int>(i), -1, 0});
        if (isValidBigTwoPlay(s, std::span<const Card>(&c, 1))) {
            out.push_back({Move::Kind::Transfer, 0, static_cast<int>(i), 4, 0});
        }
    }
    return out;
}

std::optional<Move> hintBigTwo(const GameState& s) {
    if (s.outcome != GameOutcome::InProgress || s.aiTurnPending || s.activeSeat != 0) return std::nullopt;
    if (isValidBigTwoPlay(s, selectedCardsInHand(s, 0))) {
        return Move{Move::Kind::Action, -1, -1, -1, kBtActPlaySelected};
    }
    return steerSelectionHint(s, findBigTwoAiMove(s, 0), 4, kBtActPlaySelected, kBtActPass);
}

// -----------------------------------------------------------------------------
// GameId 32: Zheng Shangyou / President (4-player, 52 cards)
// Piles: 0..3=Hands 0..3, 4=ActivePlay, 5=Discard
// extra[0]=lastPlaySeat, extra[1]=passesInRow
// -----------------------------------------------------------------------------

constexpr int kZsActPlaySelected = 40;
constexpr int kZsActPass = 41;

bool isValidZhengCombo(std::span<const Card> cards, std::span<const Card> prev) noexcept {
    if (cards.empty() || cards.size() > 4u) return false;
    const Rank r0 = cards[0].rank();
    for (Card c : cards) {
        if (c.rank() != r0) return false;
    }
    if (prev.empty()) return true;
    if (cards.size() != prev.size()) return false;
    return detail::zhengRank(cards[0]) > detail::zhengRank(prev[0]);
}

void refreshZhengActions(GameState& s) {
    s.actions.clear();
    if (s.outcome != GameOutcome::InProgress || s.aiTurnPending || s.activeSeat != 0) return;
    const bool ok = isValidZhengCombo(selectedCardsInHand(s, 0), s.piles[4].cards);
    s.actions.push_back({"play_selected", "Play Selected", kZsActPlaySelected, ok, ok});
    if (!s.piles[4].cards.empty()) {
        s.actions.push_back({"pass", "Pass", kZsActPass, true, false});
    }
}

void dealZhengShangyou(GameState& s, GameId id, std::uint32_t seed) {
    s = GameState{};
    s.id = id;
    s.seed = seed;
    s.rng = Rng(seed ? seed : 1u);
    s.piles = {
        {PileRole::HandSouth, PileFan::FanHorizontal, 0.50f, 0.84f, 0.044f, 0.0f, {}, "You", 0},
        {PileRole::HandWest, PileFan::FanVertical, 0.09f, 0.48f, 0.0f, 0.021f, {}, "West", 1},
        {PileRole::HandNorth, PileFan::FanHorizontal, 0.50f, 0.12f, 0.026f, 0.0f, {}, "North", 2},
        {PileRole::HandEast, PileFan::FanVertical, 0.91f, 0.48f, 0.0f, 0.021f, {}, "East", 3},
        {PileRole::TrickCenter, PileFan::FanHorizontal, 0.50f, 0.48f, 0.042f, 0.0f, {}, "Active Set", -1},
        {PileRole::Discard, PileFan::Stacked, 0.86f, 0.82f, 0.0f, 0.0f, {}, "Cleared Sets", -1},
    };
    auto deck = makeStandardDeck(false, 0);
    s.rng.shuffle(deck);
    for (int i = 0; i < 52; ++i) {
        const int seat = i % 4;
        Card c = deck[static_cast<std::size_t>(i)];
        c.setFaceUp(seat == 0);
        s.piles[static_cast<std::size_t>(seat)].cards.push_back(c);
    }
    for (int seat = 0; seat < 4; ++seat) sortBigTwoHand(s.piles[static_cast<std::size_t>(seat)].cards);
    s.activeSeat = 0;
    s.aiTurnPending = false;
    s.phaseLabel = "Rank Climbing";
    s.statusNote = "Lead any Single, Pair, Triple, or Quad (3..A < 2).";
    refreshZhengActions(s);
}

std::vector<int> findZhengAiMove(const GameState& s, int seat) {
    const auto& hand = s.piles[static_cast<std::size_t>(seat)].cards;
    const auto& prev = s.piles[4].cards;
    std::array<std::vector<int>, 13> buckets{};
    for (std::size_t i = 0; i < hand.size(); ++i) {
        buckets[static_cast<std::size_t>(detail::zhengRank(hand[i]))].push_back(static_cast<int>(i));
    }
    if (prev.empty()) {
        for (int r = 0; r < 13; ++r) {
            if (!buckets[static_cast<std::size_t>(r)].empty()) return buckets[static_cast<std::size_t>(r)];
        }
        return {};
    }
    const std::size_t need = prev.size();
    const int minR = detail::zhengRank(prev[0]) + 1;
    for (int r = minR; r < 13; ++r) {
        const auto& v = buckets[static_cast<std::size_t>(r)];
        if (v.size() >= need) {
            return std::vector<int>(v.begin(), v.begin() + static_cast<std::ptrdiff_t>(need));
        }
    }
    return {};
}

void executeZhengPlay(GameState& s, int seat, const std::vector<int>& idx, std::vector<GameEvent>& ev) {
    playIndicesToCenter(s, seat, idx, 4, 5, ev);
    s.extra[0] = seat;
    s.extra[1] = 0;
    if (s.piles[static_cast<std::size_t>(seat)].cards.empty()) {
        s.score = (seat == 0) ? 100 : 0;
        emitOutcome(s, (seat == 0) ? GameOutcome::Won : GameOutcome::Lost,
                    "Shangyou (First Out)",
                    s.seatNames[static_cast<std::size_t>(seat)] + " attained Shangyou (first empty hand).", ev);
        return;
    }
    s.activeSeat = (seat + 1) % 4;
    s.aiTurnPending = (s.activeSeat != 0);
    s.statusNote = s.seatNames[static_cast<std::size_t>(seat)] + " played " +
                   std::to_string(s.piles[4].cards.size()) + "x " + s.piles[4].cards[0].shortName() + ".";
    refreshZhengActions(s);
}

void executeZhengPass(GameState& s, int seat, std::vector<GameEvent>& ev) {
    s.selected.fill(0);
    s.extra[1] += 1;
    s.statusNote = s.seatNames[static_cast<std::size_t>(seat)] + " passed.";
    if (s.extra[1] >= 3) {
        clearPileToArchive(s, 4, 5, ev);
        s.extra[1] = 0;
        s.activeSeat = s.extra[0];
    } else {
        s.activeSeat = (seat + 1) % 4;
    }
    s.aiTurnPending = (s.activeSeat != 0);
    refreshZhengActions(s);
}

bool applyZhengActionMove(GameState& s, int code, std::vector<GameEvent>& ev) {
    if (code == kZsActPlaySelected) {
        if (!isValidZhengCombo(selectedCardsInHand(s, 0), s.piles[4].cards)) return false;
        ++s.moves;
        executeZhengPlay(s, 0, selectedIndicesInHand(s, 0), ev);
        return true;
    }
    if (code == kZsActPass && !s.piles[4].cards.empty()) {
        ++s.moves;
        executeZhengPass(s, 0, ev);
        return true;
    }
    return false;
}

bool applyZhengShangyou(GameState& s, const Move& m, std::vector<GameEvent>& ev) {
    if (!isEastHumanTurn(s)) return false;
    if (m.kind == Move::Kind::Action) return applyZhengActionMove(s, m.actionCode, ev);
    if (m.kind == Move::Kind::Transfer && isSouthCardTarget(s, m, 4, 4)) {
        const Card c = s.piles[0].cards[static_cast<std::size_t>(m.cardIndex)];
        if (!isValidZhengCombo(std::span<const Card>(&c, 1), s.piles[4].cards)) return false;
        ++s.moves;
        executeZhengPlay(s, 0, {m.cardIndex}, ev);
        return true;
    }
    if (!toggleEastSouthCard(s, m, 13u)) return false;
    refreshZhengActions(s);
    return true;
}

bool stepZhengAi(GameState& s, std::vector<GameEvent>& ev) {
    if (s.outcome != GameOutcome::InProgress || !s.aiTurnPending || s.activeSeat == 0) return false;
    const auto idx = findZhengAiMove(s, s.activeSeat);
    if (idx.empty()) executeZhengPass(s, s.activeSeat, ev);
    else executeZhengPlay(s, s.activeSeat, idx, ev);
    return true;
}

std::vector<Move> legalZhengShangyou(const GameState& s) {
    std::vector<Move> out;
    if (s.outcome != GameOutcome::InProgress || s.aiTurnPending || s.activeSeat != 0) return out;
    if (isValidZhengCombo(selectedCardsInHand(s, 0), s.piles[4].cards)) {
        out.push_back({Move::Kind::Action, -1, -1, -1, kZsActPlaySelected});
    }
    if (!s.piles[4].cards.empty()) out.push_back({Move::Kind::Action, -1, -1, -1, kZsActPass});
    for (std::size_t i = 0; i < s.piles[0].cards.size(); ++i) {
        const Card c = s.piles[0].cards[i];
        out.push_back({Move::Kind::SelectCard, 0, static_cast<int>(i), -1, 0});
        if (isValidZhengCombo(std::span<const Card>(&c, 1), s.piles[4].cards)) {
            out.push_back({Move::Kind::Transfer, 0, static_cast<int>(i), 4, 0});
        }
    }
    return out;
}

std::optional<Move> hintZhengShangyou(const GameState& s) {
    if (s.outcome != GameOutcome::InProgress || s.aiTurnPending || s.activeSeat != 0) return std::nullopt;
    if (isValidZhengCombo(selectedCardsInHand(s, 0), s.piles[4].cards)) {
        return Move{Move::Kind::Action, -1, -1, -1, kZsActPlaySelected};
    }
    return steerSelectionHint(s, findZhengAiMove(s, 0), 4, kZsActPlaySelected, kZsActPass);
}

// -----------------------------------------------------------------------------
// GameId 33: Sheng Ji / Tractor (4-player partnership: You+North vs West+East)
// West+East = Bankers, You+North = Defenders (target >= 40 of 100 pts); level = 2
// Piles: 0..3=Hands 0..3, 4..7=Trick 0..3, 8=Discard
// extra[0]=leader, extra[1]=leadEffSuit, extra[2]=tricksDone, extra[3]=defenderPts
// -----------------------------------------------------------------------------

constexpr int kSjPhaseDeclare = 0;
constexpr int kSjPhasePlay = 1;
constexpr int kSjPhaseSweep = 2;

constexpr int kSjActAcceptTrump = 50;
constexpr int kSjActSuitBase = 51; // 51..54

void sortShengJiHand(std::vector<Card>& cards, Suit trump) {
    std::sort(cards.begin(), cards.end(), [trump](Card a, Card b) {
        const Suit ea = detail::shengJiEffectiveSuit(a, trump);
        const Suit eb = detail::shengJiEffectiveSuit(b, trump);
        if ((ea == trump) != (eb == trump)) return ea != trump;
        if (ea != eb) return static_cast<int>(ea) < static_cast<int>(eb);
        return detail::shengJiCardStrength(a, trump, ea) < detail::shengJiCardStrength(b, trump, eb);
    });
}

void refreshShengJiActions(GameState& s) {
    s.actions.clear();
    if (s.outcome != GameOutcome::InProgress || s.aiTurnPending) return;
    if (s.internalPhase == kSjPhaseDeclare && s.activeSeat == 0) {
        for (int suit = 0; suit < 4; ++suit) {
            const Card levelTwo = Card::make(static_cast<Suit>(suit), Rank::Two);
            const bool holds = std::any_of(s.piles[0].cards.begin(), s.piles[0].cards.end(),
                                           [levelTwo](Card c) { return c.sameIdentity(levelTwo); });
            if (holds) {
                s.actions.push_back({"trump_" + std::to_string(suit),
                                     std::string("Declare 2 of ") + suitName(static_cast<Suit>(suit)),
                                     kSjActSuitBase + suit, true, false});
            }
        }
        s.actions.push_back({"accept_trump",
                             std::string("Confirm Trump (") + suitName(s.trumpSuit) + ")",
                             kSjActAcceptTrump, true, true});
    }
}

void dealShengJi(GameState& s, GameId id, std::uint32_t seed) {
    s = GameState{};
    s.id = id;
    s.seed = seed;
    s.rng = Rng(seed ? seed : 1u);
    s.piles = {
        {PileRole::HandSouth, PileFan::FanHorizontal, 0.50f, 0.84f, 0.044f, 0.0f, {}, "You (Defender)", 0},
        {PileRole::HandWest, PileFan::FanVertical, 0.09f, 0.48f, 0.0f, 0.021f, {}, "West (Banker)", 1},
        {PileRole::HandNorth, PileFan::FanHorizontal, 0.50f, 0.12f, 0.026f, 0.0f, {}, "North (Partner)", 2},
        {PileRole::HandEast, PileFan::FanVertical, 0.91f, 0.48f, 0.0f, 0.021f, {}, "East (Banker)", 3},
        {PileRole::TrickCenter, PileFan::Stacked, 0.50f, 0.59f, 0.0f, 0.0f, {}, "South", 0},
        {PileRole::TrickCenter, PileFan::Stacked, 0.38f, 0.48f, 0.0f, 0.0f, {}, "West", 1},
        {PileRole::TrickCenter, PileFan::Stacked, 0.50f, 0.37f, 0.0f, 0.0f, {}, "North", 2},
        {PileRole::TrickCenter, PileFan::Stacked, 0.62f, 0.48f, 0.0f, 0.0f, {}, "East", 3},
        {PileRole::Discard, PileFan::Stacked, 0.86f, 0.82f, 0.0f, 0.0f, {}, "Discard", -1},
    };
    auto deck = makeStandardDeck(false, 0);
    s.rng.shuffle(deck);
    s.trumpSuit = deck[0].suit();
    s.hasTrump = true;
    for (int i = 0; i < 52; ++i) {
        const int seat = i % 4;
        Card c = deck[static_cast<std::size_t>(i)];
        c.setFaceUp(seat == 0);
        s.piles[static_cast<std::size_t>(seat)].cards.push_back(c);
    }
    sortShengJiHand(s.piles[0].cards, s.trumpSuit);
    s.internalPhase = kSjPhaseDeclare;
    s.activeSeat = 0;
    s.aiTurnPending = false;
    s.phaseLabel = "Level 2 Trump Selection";
    s.statusNote = "Level rank is 2. Declare a held 2 as Trump or confirm current Trump; Defenders (You+North) seek >= 40 pts.";
    refreshShengJiActions(s);
}

int sjTrickCount(const GameState& s) noexcept {
    int c = 0;
    for (int i = 4; i < 8; ++i) {
        if (!s.piles[static_cast<std::size_t>(i)].cards.empty()) ++c;
    }
    return c;
}

std::vector<int> legalShengJiIndices(const GameState& s, int seat) {
    const auto& hand = s.piles[static_cast<std::size_t>(seat)].cards;
    std::vector<int> out;
    if (sjTrickCount(s) == 0) {
        for (std::size_t i = 0; i < hand.size(); ++i) out.push_back(static_cast<int>(i));
        return out;
    }
    const Suit leadEff = static_cast<Suit>(s.extra[1]);
    const bool hasEff = std::any_of(hand.begin(), hand.end(), [&](Card c) {
        return detail::shengJiEffectiveSuit(c, s.trumpSuit) == leadEff;
    });
    for (std::size_t i = 0; i < hand.size(); ++i) {
        if (!hasEff || detail::shengJiEffectiveSuit(hand[i], s.trumpSuit) == leadEff) {
            out.push_back(static_cast<int>(i));
        }
    }
    return out;
}

int shengJiTrickWinner(const GameState& s) noexcept {
    const int leader = s.extra[0];
    const Suit leadEff = static_cast<Suit>(s.extra[1]);
    int winner = leader;
    int best = -1;
    for (int k = 0; k < 4; ++k) {
        const int seat = (leader + k) % 4;
        const auto& slot = s.piles[static_cast<std::size_t>(4 + seat)].cards;
        if (slot.empty()) continue;
        const int p = detail::shengJiCardStrength(slot[0], s.trumpSuit, leadEff);
        if (p > best) {
            best = p;
            winner = seat;
        }
    }
    return winner;
}

int shengJiTrickPoints(const GameState& s) noexcept {
    int pts = 0;
    for (int seat = 0; seat < 4; ++seat) {
        const auto& slot = s.piles[static_cast<std::size_t>(4 + seat)].cards;
        if (!slot.empty()) pts += detail::shengJiCardPoints(slot[0]);
    }
    return pts;
}

void playShengJiCard(GameState& s, int seat, int idx, std::vector<GameEvent>& ev) {
    const bool lead = (sjTrickCount(s) == 0);
    auto& hand = s.piles[static_cast<std::size_t>(seat)].cards;
    Card c = hand[static_cast<std::size_t>(idx)];
    hand.erase(hand.begin() + idx);
    c.setFaceUp(true);
    s.piles[static_cast<std::size_t>(4 + seat)].cards.push_back(c);
    ev.push_back({GameEventKind::CardMoved, c.uid(), seat, 4 + seat,
                  s.piles[static_cast<std::size_t>(4 + seat)].normX, seat, ""});
    if (lead) {
        s.extra[0] = seat;
        s.extra[1] = static_cast<int>(detail::shengJiEffectiveSuit(c, s.trumpSuit));
    }
    if (sjTrickCount(s) < 4) {
        s.activeSeat = (seat + 1) % 4;
        s.aiTurnPending = (s.activeSeat != 0);
        return;
    }
    const int winner = shengJiTrickWinner(s);
    const int pts = shengJiTrickPoints(s);
    s.seatTricks[static_cast<std::size_t>(winner)] += 1;
    if (winner % 2 == 0) {
        s.extra[3] += pts;
        s.seatScores[0] = s.extra[3];
        s.seatScores[2] = s.extra[3];
        s.score = s.extra[3];
    } else {
        s.seatScores[1] += pts;
        s.seatScores[3] = s.seatScores[1];
    }
    s.activeSeat = winner;
    s.internalPhase = kSjPhaseSweep;
    s.aiTurnPending = true;
    s.statusNote = s.seatNames[static_cast<std::size_t>(winner)] + " won trick (+" +
                   std::to_string(pts) + " pts; Defenders: " + std::to_string(s.extra[3]) + "/40).";
}

int pickShengJiAiCard(const GameState& s, int seat) {
    const auto legal = legalShengJiIndices(s, seat);
    const auto& hand = s.piles[static_cast<std::size_t>(seat)].cards;
    const Suit leadEff = (sjTrickCount(s) == 0)
                             ? detail::shengJiEffectiveSuit(hand[static_cast<std::size_t>(legal[0])], s.trumpSuit)
                             : static_cast<Suit>(s.extra[1]);
    if (sjTrickCount(s) > 0 && (shengJiTrickWinner(s) % 2 == seat % 2)) {
        // Partner winning: fatten with point cards if available, else dump lowest
        for (int idx : legal) {
            if (detail::shengJiCardPoints(hand[static_cast<std::size_t>(idx)]) > 0) return idx;
        }
    }
    return *std::max_element(legal.begin(), legal.end(), [&](int a, int b) {
        return detail::shengJiCardStrength(hand[static_cast<std::size_t>(a)], s.trumpSuit, leadEff) <
               detail::shengJiCardStrength(hand[static_cast<std::size_t>(b)], s.trumpSuit, leadEff);
    });
}

bool applyShengJiDeclareMove(GameState& s, const Move& m) {
    if (m.kind != Move::Kind::Action) return false;
    if (m.actionCode >= kSjActSuitBase && m.actionCode < kSjActSuitBase + 4) {
        const Suit chosen = static_cast<Suit>(m.actionCode - kSjActSuitBase);
        const Card levelTwo = Card::make(chosen, Rank::Two);
        const bool holds = std::any_of(s.piles[0].cards.begin(), s.piles[0].cards.end(),
                                       [levelTwo](Card c) { return c.sameIdentity(levelTwo); });
        if (!holds) return false;
        s.trumpSuit = chosen;
        sortShengJiHand(s.piles[0].cards, s.trumpSuit);
    } else if (m.actionCode != kSjActAcceptTrump) {
        return false;
    }
    ++s.moves;
    s.internalPhase = kSjPhasePlay;
    s.activeSeat = 1;
    s.aiTurnPending = true;
    s.phaseLabel = std::string("Trump: ") + suitName(s.trumpSuit) + " (Lvl 2)";
    s.statusNote = "Trump locked to " + std::string(suitName(s.trumpSuit)) + ". West (Banker) leads Trick 1.";
    refreshShengJiActions(s);
    return true;
}

bool applyShengJi(GameState& s, const Move& m, std::vector<GameEvent>& ev) {
    if (!isEastHumanTurn(s)) return false;
    if (s.internalPhase == kSjPhaseDeclare) return applyShengJiDeclareMove(s, m);
    if (s.internalPhase == kSjPhasePlay) {
        const auto legal = legalShengJiIndices(s, 0);
        if (isSouthCardTarget(s, m, 4, 7) &&
            std::find(legal.begin(), legal.end(), m.cardIndex) != legal.end()) {
            ++s.moves;
            playShengJiCard(s, 0, m.cardIndex, ev);
            return true;
        }
    }
    return false;
}

bool stepShengJiAi(GameState& s, std::vector<GameEvent>& ev) {
    if (s.outcome != GameOutcome::InProgress || !s.aiTurnPending) return false;
    if (s.internalPhase == kSjPhaseSweep) {
        for (int i = 4; i < 8; ++i) clearPileToArchive(s, i, 8, ev);
        s.extra[2] += 1;
        if (s.extra[2] >= 13) {
            const int defPts = s.extra[3];
            s.score = defPts;
            const bool won = (defPts >= 40);
            emitOutcome(s, won ? GameOutcome::Won : GameOutcome::Lost,
                        won ? "Level Promoted" : "Banker Retained",
                        "Defenders (You + North) captured " + std::to_string(defPts) +
                            "/100 points (threshold: 40).",
                        ev);
            return true;
        }
        s.internalPhase = kSjPhasePlay;
        s.aiTurnPending = (s.activeSeat != 0);
        return true;
    }
    if (s.internalPhase == kSjPhasePlay && s.activeSeat != 0) {
        playShengJiCard(s, s.activeSeat, pickShengJiAiCard(s, s.activeSeat), ev);
        return true;
    }
    return false;
}

std::vector<Move> legalShengJi(const GameState& s) {
    std::vector<Move> out;
    if (s.outcome != GameOutcome::InProgress || s.aiTurnPending || s.activeSeat != 0) return out;
    if (s.internalPhase == kSjPhaseDeclare) {
        for (const auto& act : s.actions) {
            if (act.enabled) out.push_back({Move::Kind::Action, -1, -1, -1, act.code});
        }
        return out;
    }
    if (s.internalPhase == kSjPhasePlay) {
        for (int idx : legalShengJiIndices(s, 0)) {
            out.push_back({Move::Kind::Transfer, 0, idx, 4, 0});
        }
    }
    return out;
}

std::optional<Move> hintShengJi(const GameState& s) {
    if (s.outcome != GameOutcome::InProgress || s.aiTurnPending || s.activeSeat != 0) return std::nullopt;
    if (s.internalPhase == kSjPhaseDeclare) {
        return Move{Move::Kind::Action, -1, -1, -1, s.actions.front().code};
    }
    if (s.internalPhase == kSjPhasePlay) {
        return Move{Move::Kind::Transfer, 0, pickShengJiAiCard(s, 0), 4, 0};
    }
    return std::nullopt;
}

// -----------------------------------------------------------------------------
// Top-level World Classics FamilyHandler (GameId 28..39)
// -----------------------------------------------------------------------------

struct EastOps {
    void (*deal)(GameState&, GameId, std::uint32_t);
    bool (*apply)(GameState&, const Move&, std::vector<GameEvent>&);
    bool (*stepAi)(GameState&, std::vector<GameEvent>&);
    std::vector<Move> (*legal)(const GameState&);
    std::optional<Move> (*hint)(const GameState&);
};

constexpr std::array<EastOps, 6> kEastTable{{
    {dealDurak, applyDurak, stepDurakAi, legalDurak, hintDurak},
    {dealPreferans, applyPreferans, stepPreferansAi, legalPreferans, hintPreferans},
    {dealDouDizhu, applyDouDizhu, stepDouDizhuAi, legalDouDizhu, hintDouDizhu},
    {dealBigTwo, applyBigTwo, stepBigTwoAi, legalBigTwo, hintBigTwo},
    {dealZhengShangyou, applyZhengShangyou, stepZhengAi, legalZhengShangyou, hintZhengShangyou},
    {dealShengJi, applyShengJi, stepShengJiAi, legalShengJi, hintShengJi},
}};

bool isWestWorldGame(GameId id) noexcept {
    return static_cast<std::uint8_t>(id) >= static_cast<std::uint8_t>(GameId::Skat);
}

std::size_t eastIndex(GameId id) noexcept {
    const auto raw = static_cast<int>(id) - static_cast<int>(GameId::Durak);
    return (raw >= 0 && raw < 6) ? static_cast<std::size_t>(raw) : 0u;
}

void dealWorld(GameState& s, GameId id, std::uint32_t seed) {
    if (isWestWorldGame(id)) {
        worldWestHandler().deal(s, id, seed);
        return;
    }
    kEastTable[eastIndex(id)].deal(s, id, seed);
}

bool applyWorld(GameState& s, const Move& m, std::vector<GameEvent>& ev) {
    if (isWestWorldGame(s.id)) return worldWestHandler().apply(s, m, ev);
    return kEastTable[eastIndex(s.id)].apply(s, m, ev);
}

bool stepWorldAi(GameState& s, std::vector<GameEvent>& ev) {
    if (isWestWorldGame(s.id)) return worldWestHandler().stepAi(s, ev);
    return kEastTable[eastIndex(s.id)].stepAi(s, ev);
}

std::vector<Move> legalWorld(const GameState& s) {
    if (isWestWorldGame(s.id)) return worldWestHandler().legal(s);
    return kEastTable[eastIndex(s.id)].legal(s);
}

std::optional<Move> hintWorld(const GameState& s) {
    if (isWestWorldGame(s.id)) return worldWestHandler().hint(s);
    return kEastTable[eastIndex(s.id)].hint(s);
}

bool canAutoWorld(const GameState&) { return false; }
bool stepAutoWorld(GameState&, std::vector<GameEvent>&) { return false; }

const FamilyHandler kWorldHandler{
    dealWorld, applyWorld, stepWorldAi, legalWorld, hintWorld, canAutoWorld, stepAutoWorld};

} // namespace

const FamilyHandler& worldHandler() noexcept {
    return kWorldHandler;
}

} // namespace bc98
