// SPDX-License-Identifier: GPL-3.0-only
#include "bc98/engine_families.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <span>
#include <string>

namespace bc98 {
namespace detail {

namespace {

int ginCardDeadwood(Card c) noexcept {
    const int r = c.rankValue();
    return (r > 10) ? 10 : r;
}

struct MeldMask {
    std::uint16_t mask{0};
    int value{0};
};

void collectSetMelds(std::span<const Card> hand, std::vector<MeldMask>& out) {
    for (int rank = 1; rank <= 13; ++rank) {
        std::array<int, 4> idx{};
        int cnt = 0;
        for (std::size_t i = 0; i < hand.size(); ++i) {
            if (hand[i].rankValue() == rank && cnt < 4) idx[static_cast<std::size_t>(cnt++)] = static_cast<int>(i);
        }
        if (cnt < 3) continue;
        const int dv = (rank > 10) ? 10 : rank;
        if (cnt == 3) {
            const auto m = static_cast<std::uint16_t>((1u << idx[0]) | (1u << idx[1]) | (1u << idx[2]));
            out.push_back({m, dv * 3});
        } else {
            const auto full = static_cast<std::uint16_t>(
                (1u << idx[0]) | (1u << idx[1]) | (1u << idx[2]) | (1u << idx[3]));
            out.push_back({full, dv * 4});
            for (int omit = 0; omit < 4; ++omit) {
                out.push_back({static_cast<std::uint16_t>(full & ~(1u << idx[static_cast<std::size_t>(omit)])),
                               dv * 3});
            }
        }
    }
}

void collectRunMelds(std::span<const Card> hand, std::vector<MeldMask>& out) {
    for (int suit = 0; suit < 4; ++suit) {
        std::array<int, 14> rankIdx{};
        rankIdx.fill(-1);
        for (std::size_t i = 0; i < hand.size(); ++i) {
            if (static_cast<int>(hand[i].suit()) == suit) rankIdx[hand[i].rankValue()] = static_cast<int>(i);
        }
        for (int lo = 1; lo <= 11; ++lo) {
            std::uint16_t mask = 0;
            int val = 0;
            for (int hi = lo; hi <= 13 && rankIdx[static_cast<std::size_t>(hi)] >= 0; ++hi) {
                mask = static_cast<std::uint16_t>(mask | (1u << rankIdx[static_cast<std::size_t>(hi)]));
                val += (hi > 10) ? 10 : hi;
                if (hi - lo + 1 >= 3) out.push_back({mask, val});
            }
        }
    }
}

int cribPip(Card c) noexcept {
    const int r = c.rankValue();
    return (r > 10) ? 10 : r;
}

int cribScoreFifteens(const std::array<Card, 5>& cards) noexcept {
    int pts = 0;
    for (unsigned mask = 1u; mask < 32u; ++mask) {
        int sum = 0;
        for (unsigned i = 0; i < 5u; ++i) {
            if ((mask & (1u << i)) != 0u) sum += cribPip(cards[i]);
        }
        if (sum == 15) pts += 2;
    }
    return pts;
}

int cribScorePairs(const std::array<Card, 5>& cards) noexcept {
    int pts = 0;
    for (std::size_t i = 0; i < 5; ++i) {
        for (std::size_t j = i + 1; j < 5; ++j) {
            if (cards[i].rank() == cards[j].rank()) pts += 2;
        }
    }
    return pts;
}

int cribScoreRuns(const std::array<Card, 5>& cards) noexcept {
    std::array<int, 14> freq{};
    for (Card c : cards) freq[c.rankValue()]++;
    int pts = 0;
    int r = 1;
    while (r <= 13) {
        if (freq[static_cast<std::size_t>(r)] == 0) {
            ++r;
            continue;
        }
        int len = 0;
        int mult = 1;
        while (r <= 13 && freq[static_cast<std::size_t>(r)] > 0) {
            mult *= freq[static_cast<std::size_t>(r)];
            ++len;
            ++r;
        }
        if (len >= 3) pts += len * mult;
    }
    return pts;
}

int cribScoreFlushAndNobs(const std::array<Card, 4>& hand, Card starter, bool isCrib) noexcept {
    int pts = 0;
    const Suit s0 = hand[0].suit();
    const bool fourSame =
        (hand[1].suit() == s0 && hand[2].suit() == s0 && hand[3].suit() == s0);
    if (fourSame) {
        if (starter.suit() == s0) pts += 5;
        else if (!isCrib) pts += 4;
    }
    for (Card c : hand) {
        if (c.rank() == Rank::Jack && c.suit() == starter.suit()) {
            pts += 1;
            break;
        }
    }
    return pts;
}

bool isContiguousRunSuffix(std::span<const Card> seq, std::size_t len) noexcept {
    std::array<int, 8> ranks{};
    if (len == 0u || len > ranks.size() || len > seq.size()) return false;
    const std::size_t start = seq.size() - len;
    for (std::size_t i = 0; i < len; ++i) {
        const int v = seq[start + i].rankValue();
        std::size_t pos = i;
        while (pos > 0u && ranks[pos - 1u] > v) {
            ranks[pos] = ranks[pos - 1u];
            --pos;
        }
        ranks[pos] = v;
    }
    for (std::size_t i = 1; i < len; ++i) {
        if (ranks[i] != ranks[i - 1] + 1) return false;
    }
    return true;
}

} // namespace

int ginRummyMinDeadwood(std::span<const Card> hand) {
    const std::size_t n = std::min<std::size_t>(hand.size(), 11u);
    if (n == 0) return 0;
    int totalVal = 0;
    for (std::size_t i = 0; i < n; ++i) totalVal += ginCardDeadwood(hand[i]);

    std::vector<MeldMask> melds;
    collectSetMelds(hand.subspan(0, n), melds);
    collectRunMelds(hand.subspan(0, n), melds);

    const std::size_t stateCount = 1u << n;
    std::vector<int> dp(stateCount, 0);
    for (const MeldMask& m : melds) {
        for (std::size_t mask = 0; mask < stateCount; ++mask) {
            if ((mask & m.mask) == 0u) {
                const std::size_t next = mask | m.mask;
                dp[next] = std::max(dp[next], dp[mask] + m.value);
            }
        }
    }
    return totalVal - dp[stateCount - 1];
}

int scoreCribbageHand(const std::array<Card, 4>& hand, Card starter, bool isCrib) noexcept {
    const std::array<Card, 5> five{hand[0], hand[1], hand[2], hand[3], starter};
    return cribScoreFifteens(five) + cribScorePairs(five) +
           cribScoreRuns(five) + cribScoreFlushAndNobs(hand, starter, isCrib);
}

int scorePegPairs(std::span<const Card> sequence) noexcept {
    std::size_t same = 1;
    const Rank lastRank = sequence.back().rank();
    while (same < sequence.size() && sequence[sequence.size() - 1 - same].rank() == lastRank) {
        ++same;
    }
    static constexpr std::array<int, 5> kPairPts{0, 0, 2, 6, 12};
    return kPairPts[std::min<std::size_t>(same, 4u)];
}

int scorePegRuns(std::span<const Card> sequence) noexcept {
    const std::size_t maxLen = std::min<std::size_t>(sequence.size(), 8u);
    for (std::size_t len = maxLen; len >= 3; --len) {
        if (isContiguousRunSuffix(sequence, len)) return static_cast<int>(len);
    }
    return 0;
}

int scoreCribbagePegging(std::span<const Card> sequence, int runningCount) noexcept {
    if (sequence.empty()) return 0;
    int pts = scorePegPairs(sequence) + scorePegRuns(sequence);
    if (runningCount == 15 || runningCount == 31) pts += 2;
    return pts;
}

} // namespace detail

namespace {

// -----------------------------------------------------------------------------
// Common Meld/Parlor Helpers
// -----------------------------------------------------------------------------

const char* suitLabel(Suit s) noexcept {
    static constexpr std::array<const char*, 4> kNames{"Spades", "Hearts", "Clubs", "Diamonds"};
    return kNames[static_cast<std::size_t>(s) & 3u];
}

const char* rankShort(int r) noexcept {
    static constexpr std::array<const char*, 14> kRanks{
        "?", "A", "2", "3", "4", "5", "6", "7", "8", "9", "10", "J", "Q", "K"};
    return kRanks[(r >= 1 && r <= 13) ? static_cast<std::size_t>(r) : 0u];
}

void sortByRankThenSuit(std::vector<Card>& cards) {
    std::sort(cards.begin(), cards.end(), [](Card a, Card b) {
        if (a.rankValue() != b.rankValue()) return a.rankValue() < b.rankValue();
        return static_cast<int>(a.suit()) < static_cast<int>(b.suit());
    });
}

void sortBySuitThenRank(std::vector<Card>& cards) {
    std::sort(cards.begin(), cards.end(), [](Card a, Card b) {
        if (a.suit() != b.suit()) return static_cast<int>(a.suit()) < static_cast<int>(b.suit());
        return a.rankValue() < b.rankValue();
    });
}

std::vector<Card> collectAllCards(GameState& s) {
    std::vector<Card> deck;
    for (auto& pile : s.piles) {
        for (Card c : pile.cards) {
            c.setFaceUp(false);
            deck.push_back(c);
        }
        pile.cards.clear();
    }
    return deck;
}

Card moveTopCard(GameState& s, int src, int dst, bool faceUp, std::vector<GameEvent>& ev) {
    Card c = s.piles[static_cast<std::size_t>(src)].cards.back();
    s.piles[static_cast<std::size_t>(src)].cards.pop_back();
    c.setFaceUp(faceUp);
    s.piles[static_cast<std::size_t>(dst)].cards.push_back(c);
    ev.push_back({GameEventKind::CardMoved, c.uid(), src, dst,
                  s.piles[static_cast<std::size_t>(dst)].normX, 0, ""});
    return c;
}

void emitFinalOutcome(GameState& s, GameOutcome outcome, const std::string& label,
                      const std::string& note, std::vector<GameEvent>& ev) {
    s.outcome = outcome;
    s.aiTurnPending = false;
    s.phaseLabel = label;
    s.statusNote = note;
    s.actions.clear();
    if (outcome == GameOutcome::Won) {
        ev.push_back({GameEventKind::Victory, 255, -1, -1, 0.5f, s.score, note});
        ev.push_back({GameEventKind::StampApproved, 255, -1, -1, 0.5f, s.score, "Deal Complete"});
    } else if (outcome == GameOutcome::Lost) {
        ev.push_back({GameEventKind::Defeat, 255, -1, -1, 0.5f, s.score, note});
    } else {
        ev.push_back({GameEventKind::PhaseChanged, 255, -1, -1, 0.5f, s.score, note});
    }
}

bool noAutoComplete(const GameState&) { return false; }
bool noAutoStep(GameState&, std::vector<GameEvent>&) { return false; }

// -----------------------------------------------------------------------------
// GameId 24: Gin Rummy (2-player vs Gary in Accounting)
// -----------------------------------------------------------------------------

constexpr int kGinPhaseDraw = 0;
constexpr int kGinPhaseDiscard = 1;
constexpr int kGinPhaseRoundOver = 2;

constexpr int kGinActDrawStock = 1;
constexpr int kGinActTakeDiscard = 2;
constexpr int kGinActKnock = 3;
constexpr int kGinActGin = 4;
constexpr int kGinActNextRound = 5;

struct GinDiscardChoice {
    int discardIdx{0};
    int deadwood{100};
};

GinDiscardChoice findBestGinDiscard(const std::vector<Card>& hand, int forbiddenUid) {
    GinDiscardChoice best{0, 1000};
    std::vector<Card> sub;
    sub.reserve(hand.size());
    for (std::size_t i = 0; i < hand.size(); ++i) {
        if (static_cast<int>(hand[i].uid()) == forbiddenUid) continue;
        sub.clear();
        for (std::size_t j = 0; j < hand.size(); ++j) {
            if (j != i) sub.push_back(hand[j]);
        }
        const int dw = detail::ginRummyMinDeadwood(sub);
        if (dw < best.deadwood ||
            (dw == best.deadwood && hand[i].rankValue() > hand[static_cast<std::size_t>(best.discardIdx)].rankValue())) {
            best = {static_cast<int>(i), dw};
        }
    }
    return best;
}

void refreshGinActions(GameState& s) {
    s.actions.clear();
    if (s.outcome != GameOutcome::InProgress || s.aiTurnPending) return;
    if (s.internalPhase == kGinPhaseDraw && s.activeSeat == 0) {
        s.actions.push_back({"draw_stock", "Draw Stock", kGinActDrawStock, !s.piles[2].cards.empty(), true});
        s.actions.push_back({"take_discard", "Take Discard", kGinActTakeDiscard, !s.piles[3].cards.empty(), false});
    } else if (s.internalPhase == kGinPhaseDiscard && s.activeSeat == 0) {
        const auto best = findBestGinDiscard(s.piles[0].cards, s.extra[0]);
        s.actions.push_back({"knock", "Knock (DW <= 10)", kGinActKnock, best.deadwood <= 10, best.deadwood <= 10 && best.deadwood > 0});
        s.actions.push_back({"gin", "Declare Gin!", kGinActGin, best.deadwood == 0, best.deadwood == 0});
    } else if (s.internalPhase == kGinPhaseRoundOver) {
        s.actions.push_back({"next_round", "Deal Next Hand", kGinActNextRound, true, true});
    }
}

void startGinRound(GameState& s, std::vector<Card> deck) {
    s.rng.shuffle(deck);
    for (int i = 0; i < 20; ++i) {
        Card c = deck[static_cast<std::size_t>(i)];
        const int pile = (i % 2 == 0) ? 0 : 1;
        c.setFaceUp(pile == 0);
        s.piles[static_cast<std::size_t>(pile)].cards.push_back(c);
    }
    Card up = deck[20];
    up.setFaceUp(true);
    s.piles[3].cards.push_back(up);
    for (std::size_t i = 21; i < deck.size(); ++i) {
        Card c = deck[i];
        c.setFaceUp(false);
        s.piles[2].cards.push_back(c);
    }
    sortByRankThenSuit(s.piles[0].cards);
    s.extra[0] = -1;
    s.internalPhase = kGinPhaseDraw;
    s.activeSeat = (s.roundNumber % 2 == 1) ? 0 : 1;
    s.aiTurnPending = (s.activeSeat == 1);
    s.phaseLabel = "Draw Phase";
    const int dw = detail::ginRummyMinDeadwood(s.piles[0].cards);
    s.statusNote = "Round " + std::to_string(s.roundNumber) + ": Your deadwood is " +
                   std::to_string(dw) + ". " +
                   (s.activeSeat == 0 ? "Draw from Stock or Discard." : "Gary (Accounting) to draw.");
    refreshGinActions(s);
}

void dealGinRummy(GameState& s, GameId id, std::uint32_t seed) {
    s = GameState{};
    s.id = id;
    s.seed = seed;
    s.roundNumber = 1;
    s.rng = Rng(seed ? seed : 1u);
    s.piles = {
        {PileRole::HandSouth, PileFan::FanHorizontal, 0.50f, 0.82f, 0.055f, 0.0f, {}, "Operator (You)", 0},
        {PileRole::HandNorth, PileFan::FanHorizontal, 0.50f, 0.15f, 0.036f, 0.0f, {}, "Gary (Accounting)", 1},
        {PileRole::Stock, PileFan::Stacked, 0.40f, 0.48f, 0.0f, 0.0f, {}, "Stock", -1},
        {PileRole::Discard, PileFan::Stacked, 0.60f, 0.48f, 0.0f, 0.0f, {}, "Discard", -1},
    };
    startGinRound(s, makeStandardDeck(false, 0));
}

void revealGaryHand(GameState& s, std::vector<GameEvent>& ev) {
    sortByRankThenSuit(s.piles[1].cards);
    for (Card& c : s.piles[1].cards) {
        if (!c.faceUp()) {
            c.setFaceUp(true);
            ev.push_back({GameEventKind::CardFlipped, c.uid(), 1, 1, s.piles[1].normX, 0, ""});
        }
    }
}

void finishGinRound(GameState& s, const std::string& summary, std::vector<GameEvent>& ev) {
    revealGaryHand(s, ev);
    s.score = s.seatScores[0];
    const int us = s.seatScores[0];
    const int gary = s.seatScores[1];
    if (us >= 100 || gary >= 100 || s.roundNumber >= 6) {
        const GameOutcome out = (us > gary) ? GameOutcome::Won : (us < gary ? GameOutcome::Lost : GameOutcome::Draw);
        const std::string msg = summary + " Final: You " + std::to_string(us) +
                                " vs Gary " + std::to_string(gary) + ".";
        emitFinalOutcome(s, out, "Match Concluded", msg, ev);
        return;
    }
    s.internalPhase = kGinPhaseRoundOver;
    s.aiTurnPending = false;
    s.phaseLabel = "Hand Tabulated";
    s.statusNote = summary + " Score: You " + std::to_string(us) + " vs Gary " + std::to_string(gary) + ".";
    ev.push_back({GameEventKind::PhaseChanged, 255, -1, -1, 0.5f, us, s.statusNote});
    refreshGinActions(s);
}

void resolveGinKnock(GameState& s, int knockerSeat, int discardIdx, std::vector<GameEvent>& ev) {
    auto& kHand = s.piles[static_cast<std::size_t>(knockerSeat)].cards;
    Card disc = kHand[static_cast<std::size_t>(discardIdx)];
    kHand.erase(kHand.begin() + discardIdx);
    disc.setFaceUp(true);
    s.piles[3].cards.push_back(disc);
    ev.push_back({GameEventKind::CardMoved, disc.uid(), knockerSeat, 3, s.piles[3].normX, 0, ""});

    const int defSeat = 1 - knockerSeat;
    const int kDw = detail::ginRummyMinDeadwood(s.piles[static_cast<std::size_t>(knockerSeat)].cards);
    const int dDw = detail::ginRummyMinDeadwood(s.piles[static_cast<std::size_t>(defSeat)].cards);
    const std::string kName = (knockerSeat == 0) ? "Operator" : "Gary";
    const std::string dName = (defSeat == 0) ? "Operator" : "Gary";

    std::string note;
    if (kDw == 0) {
        const int pts = 25 + dDw;
        s.seatScores[static_cast<std::size_t>(knockerSeat)] += pts;
        note = kName + " declared GIN! +" + std::to_string(pts) + " pts (opponent DW " + std::to_string(dDw) + ").";
    } else if (dDw <= kDw) {
        const int pts = 25 + (kDw - dDw);
        s.seatScores[static_cast<std::size_t>(defSeat)] += pts;
        note = dName + " UNDERCUT " + kName + " (DW " + std::to_string(dDw) + " vs " +
               std::to_string(kDw) + ")! +" + std::to_string(pts) + " pts.";
    } else {
        const int pts = dDw - kDw;
        s.seatScores[static_cast<std::size_t>(knockerSeat)] += pts;
        note = kName + " knocked (DW " + std::to_string(kDw) + " vs " + std::to_string(dDw) +
               ") for +" + std::to_string(pts) + " pts.";
    }
    finishGinRound(s, note, ev);
}

void discardGinNormal(GameState& s, int seat, int idx, std::vector<GameEvent>& ev) {
    auto& hand = s.piles[static_cast<std::size_t>(seat)].cards;
    Card c = hand[static_cast<std::size_t>(idx)];
    hand.erase(hand.begin() + idx);
    c.setFaceUp(true);
    s.piles[3].cards.push_back(c);
    ev.push_back({GameEventKind::CardMoved, c.uid(), seat, 3, s.piles[3].normX, 0, ""});
    if (seat == 0) sortByRankThenSuit(s.piles[0].cards);
    s.extra[0] = -1;

    if (s.piles[2].cards.size() <= 2) {
        finishGinRound(s, "Stock depleted to 2 cards (Wall draw, 0 pts).", ev);
        return;
    }
    s.activeSeat = 1 - seat;
    s.internalPhase = kGinPhaseDraw;
    s.aiTurnPending = (s.activeSeat == 1);
    s.phaseLabel = "Draw Phase";
    const int dw = detail::ginRummyMinDeadwood(s.piles[0].cards);
    s.statusNote = (seat == 0 ? "Discarded " : "Gary discarded ") + c.shortName() +
                   ". Your deadwood: " + std::to_string(dw) + ".";
    refreshGinActions(s);
}

bool applyGinDraw(GameState& s, int srcPile, std::vector<GameEvent>& ev) {
    if (s.piles[static_cast<std::size_t>(srcPile)].cards.empty()) return false;
    const Card c = moveTopCard(s, srcPile, 0, true, ev);
    s.extra[0] = (srcPile == 3) ? static_cast<int>(c.uid()) : -1;
    sortByRankThenSuit(s.piles[0].cards);
    s.internalPhase = kGinPhaseDiscard;
    s.phaseLabel = "Discard or Knock";
    const auto best = findBestGinDiscard(s.piles[0].cards, s.extra[0]);
    s.statusNote = "Drew " + c.shortName() + ". Min deadwood after discard: " +
                   std::to_string(best.deadwood) + ". Click a card to discard.";
    refreshGinActions(s);
    return true;
}

int extractGinDiscardIdx(const Move& m, std::size_t handSize) noexcept {
    if (m.srcPile != 0 || m.cardIndex < 0 || static_cast<std::size_t>(m.cardIndex) >= handSize) return -1;
    if (m.kind == Move::Kind::SelectCard || m.kind == Move::Kind::ClickPile) return m.cardIndex;
    if (m.kind == Move::Kind::Transfer && m.dstPile == 3) return m.cardIndex;
    return -1;
}

int resolveGinDrawSource(const Move& move) noexcept {
    if (move.kind == Move::Kind::Action) {
        if (move.actionCode == kGinActDrawStock) return 2;
        if (move.actionCode == kGinActTakeDiscard) return 3;
        return -1;
    }
    if (move.kind == Move::Kind::ClickPile || move.kind == Move::Kind::Transfer) {
        return (move.srcPile == 2 || move.srcPile == 3) ? move.srcPile : -1;
    }
    return -1;
}

bool applyGinDrawMove(GameState& s, const Move& move, std::vector<GameEvent>& ev) {
    const int src = resolveGinDrawSource(move);
    if (src < 0 || !applyGinDraw(s, src, ev)) return false;
    ++s.moves;
    return true;
}

bool applyGinDiscardMove(GameState& s, const Move& move, std::vector<GameEvent>& ev) {
    if (move.kind == Move::Kind::Action && (move.actionCode == kGinActKnock || move.actionCode == kGinActGin)) {
        const auto best = findBestGinDiscard(s.piles[0].cards, s.extra[0]);
        const int limit = (move.actionCode == kGinActGin) ? 0 : 10;
        if (best.deadwood > limit) return false;
        ++s.moves;
        resolveGinKnock(s, 0, best.discardIdx, ev);
        return true;
    }
    const int idx = extractGinDiscardIdx(move, s.piles[0].cards.size());
    if (idx < 0) return false;
    if (static_cast<int>(s.piles[0].cards[static_cast<std::size_t>(idx)].uid()) == s.extra[0]) return false;
    ++s.moves;
    discardGinNormal(s, 0, idx, ev);
    return true;
}

bool applyGinRummy(GameState& s, const Move& move, std::vector<GameEvent>& ev) {
    if (s.outcome != GameOutcome::InProgress || s.aiTurnPending) return false;
    if (s.internalPhase == kGinPhaseRoundOver) {
        if (move.kind != Move::Kind::Action || move.actionCode != kGinActNextRound) return false;
        ++s.moves;
        ++s.roundNumber;
        startGinRound(s, collectAllCards(s));
        ev.push_back({GameEventKind::Dealt, 255, -1, 0, 0.5f, s.roundNumber, "Next Gin Rummy hand dealt."});
        return true;
    }
    if (s.activeSeat != 0) return false;
    if (s.internalPhase == kGinPhaseDraw) return applyGinDrawMove(s, move, ev);
    if (s.internalPhase == kGinPhaseDiscard) return applyGinDiscardMove(s, move, ev);
    return false;
}

int chooseGinAiDrawPile(const GameState& s, const std::vector<Card>& hand) {
    if (s.piles[3].cards.empty()) return 2;
    const int curDw = detail::ginRummyMinDeadwood(hand);
    std::vector<Card> trial = hand;
    const Card top = s.piles[3].cards.back();
    trial.push_back(top);
    const auto best = findBestGinDiscard(trial, static_cast<int>(top.uid()));
    return (best.deadwood <= curDw - 2 || best.deadwood <= 6) ? 3 : 2;
}

bool stepGinAi(GameState& s, std::vector<GameEvent>& ev) {
    if (s.outcome != GameOutcome::InProgress || !s.aiTurnPending || s.activeSeat != 1) return false;
    const auto& hand = s.piles[1].cards;
    if (s.internalPhase == kGinPhaseDraw) {
        const int src = chooseGinAiDrawPile(s, hand);
        const Card drawn = moveTopCard(s, src, 1, false, ev);
        s.extra[0] = (src == 3) ? static_cast<int>(drawn.uid()) : -1;
        s.internalPhase = kGinPhaseDiscard;
        s.statusNote = (src == 3) ? "Gary (Accounting) requisitioned the Discard card."
                                  : "Gary (Accounting) drew from Stock.";
        return true;
    }
    const auto best = findBestGinDiscard(hand, s.extra[0]);
    const bool lateKnock = (best.deadwood <= 10 && s.piles[2].cards.size() < 14);
    if (best.deadwood <= 6 || lateKnock) resolveGinKnock(s, 1, best.discardIdx, ev);
    else discardGinNormal(s, 1, best.discardIdx, ev);
    return true;
}

std::vector<Move> legalGinDiscardMoves(const GameState& s) {
    std::vector<Move> out;
    const auto best = findBestGinDiscard(s.piles[0].cards, s.extra[0]);
    if (best.deadwood == 0) out.push_back({Move::Kind::Action, -1, -1, -1, kGinActGin});
    if (best.deadwood <= 10) out.push_back({Move::Kind::Action, -1, -1, -1, kGinActKnock});
    for (std::size_t i = 0; i < s.piles[0].cards.size(); ++i) {
        if (static_cast<int>(s.piles[0].cards[i].uid()) != s.extra[0]) {
            out.push_back({Move::Kind::Transfer, 0, static_cast<int>(i), 3, 0});
        }
    }
    return out;
}

std::vector<Move> legalGinRummy(const GameState& s) {
    std::vector<Move> out;
    if (s.outcome != GameOutcome::InProgress || s.aiTurnPending) return out;
    if (s.internalPhase == kGinPhaseRoundOver) {
        out.push_back({Move::Kind::Action, -1, -1, -1, kGinActNextRound});
        return out;
    }
    if (s.activeSeat != 0) return out;
    if (s.internalPhase == kGinPhaseDraw) {
        if (!s.piles[2].cards.empty()) out.push_back({Move::Kind::Action, -1, -1, -1, kGinActDrawStock});
        if (!s.piles[3].cards.empty()) out.push_back({Move::Kind::Action, -1, -1, -1, kGinActTakeDiscard});
        return out;
    }
    return legalGinDiscardMoves(s);
}

std::optional<Move> hintGinRummy(const GameState& s) {
    if (s.outcome != GameOutcome::InProgress || s.aiTurnPending) return std::nullopt;
    if (s.internalPhase == kGinPhaseRoundOver) return Move{Move::Kind::Action, -1, -1, -1, kGinActNextRound};
    if (s.internalPhase == kGinPhaseDraw) {
        if (!s.piles[3].cards.empty()) {
            const int curDw = detail::ginRummyMinDeadwood(s.piles[0].cards);
            std::vector<Card> trial = s.piles[0].cards;
            const Card top = s.piles[3].cards.back();
            trial.push_back(top);
            if (findBestGinDiscard(trial, static_cast<int>(top.uid())).deadwood <= curDw - 2) {
                return Move{Move::Kind::Action, -1, -1, -1, kGinActTakeDiscard};
            }
        }
        return Move{Move::Kind::Action, -1, -1, -1, kGinActDrawStock};
    }
    const auto best = findBestGinDiscard(s.piles[0].cards, s.extra[0]);
    if (best.deadwood == 0) return Move{Move::Kind::Action, -1, -1, -1, kGinActGin};
    if (best.deadwood <= 10) return Move{Move::Kind::Action, -1, -1, -1, kGinActKnock};
    return Move{Move::Kind::Transfer, 0, best.discardIdx, 3, 0};
}

// -----------------------------------------------------------------------------
// GameId 25: Crazy Eights (4-player)
// -----------------------------------------------------------------------------

constexpr int kCePhasePlay = 0;
constexpr int kCePhasePickSuit = 1;

constexpr int kCeActDraw = 1;
constexpr int kCeActPass = 2;
constexpr int kCeActSuitBase = 10; // 10..13

bool isCrazyEightPlayable(const GameState& s, Card c) noexcept {
    if (c.rank() == Rank::Eight) return true;
    if (c.suit() == s.trumpSuit) return true;
    return !s.piles[5].cards.empty() && c.rank() == s.piles[5].cards.back().rank();
}

std::vector<int> legalCrazyEightIndices(const GameState& s, const std::vector<Card>& hand) {
    std::vector<int> out;
    for (std::size_t i = 0; i < hand.size(); ++i) {
        if (isCrazyEightPlayable(s, hand[i])) out.push_back(static_cast<int>(i));
    }
    return out;
}

bool canRecycleCrazyStock(const GameState& s) noexcept {
    return !s.piles[4].cards.empty() || s.piles[5].cards.size() > 1;
}

void refreshCrazyEightsActions(GameState& s) {
    s.actions.clear();
    if (s.outcome != GameOutcome::InProgress || s.aiTurnPending) return;
    if (s.internalPhase == kCePhasePickSuit && s.activeSeat == 0) {
        for (int suit = 0; suit < 4; ++suit) {
            s.actions.push_back({"suit_" + std::to_string(suit),
                                 std::string("Suit: ") + suitLabel(static_cast<Suit>(suit)),
                                 kCeActSuitBase + suit, true, false});
        }
        return;
    }
    if (s.activeSeat == 0 && legalCrazyEightIndices(s, s.piles[0].cards).empty()) {
        const bool canDraw = (s.extra[0] < 3 && canRecycleCrazyStock(s));
        if (canDraw) s.actions.push_back({"draw", "Draw Stock", kCeActDraw, true, true});
        else s.actions.push_back({"pass", "Pass Turn", kCeActPass, true, true});
    }
}

void dealCrazyEights(GameState& s, GameId id, std::uint32_t seed) {
    s = GameState{};
    s.id = id;
    s.seed = seed;
    s.roundNumber = 1;
    s.rng = Rng(seed ? seed : 1u);
    s.piles = {
        {PileRole::HandSouth, PileFan::FanHorizontal, 0.50f, 0.84f, 0.052f, 0.0f, {}, "Operator (You)", 0},
        {PileRole::HandWest, PileFan::FanVertical, 0.09f, 0.48f, 0.0f, 0.024f, {}, "Gary (Accounting)", 1},
        {PileRole::HandNorth, PileFan::FanHorizontal, 0.50f, 0.12f, 0.028f, 0.0f, {}, "Brenda (Compliance)", 2},
        {PileRole::HandEast, PileFan::FanVertical, 0.91f, 0.48f, 0.0f, 0.024f, {}, "Carl (Facilities)", 3},
        {PileRole::Stock, PileFan::Stacked, 0.41f, 0.48f, 0.0f, 0.0f, {}, "Stock", -1},
        {PileRole::Discard, PileFan::Stacked, 0.59f, 0.48f, 0.0f, 0.0f, {}, "Discard", -1},
    };
    auto deck = makeStandardDeck(false, 0);
    s.rng.shuffle(deck);
    for (int i = 0; i < 20; ++i) {
        const int seat = i % 4;
        Card c = deck[static_cast<std::size_t>(i)];
        c.setFaceUp(seat == 0);
        s.piles[static_cast<std::size_t>(seat)].cards.push_back(c);
    }
    for (std::size_t i = 20; i < deck.size(); ++i) s.piles[4].cards.push_back(deck[i]);
    // Ensure opening discard is not an 8.
    while (s.piles[4].cards.back().rank() == Rank::Eight) {
        Card eight = s.piles[4].cards.back();
        s.piles[4].cards.pop_back();
        s.piles[4].cards.insert(s.piles[4].cards.begin(), eight);
    }
    Card start = s.piles[4].cards.back();
    s.piles[4].cards.pop_back();
    start.setFaceUp(true);
    s.piles[5].cards.push_back(start);
    sortBySuitThenRank(s.piles[0].cards);
    s.trumpSuit = start.suit();
    s.hasTrump = true;
    s.activeSeat = 0;
    s.internalPhase = kCePhasePlay;
    s.phaseLabel = std::string("Active Suit: ") + suitLabel(s.trumpSuit);
    s.statusNote = "Opening card: " + start.formalName() + ". Match suit/rank or play an 8.";
    refreshCrazyEightsActions(s);
}

int crazyCardPenalty(Card c) noexcept {
    if (c.rank() == Rank::Eight) return 50;
    if (c.rankValue() >= 10) return 10;
    return c.rankValue();
}

int crazyHandPenalty(const std::vector<Card>& hand) noexcept {
    int sum = 0;
    for (Card c : hand) sum += crazyCardPenalty(c);
    return sum;
}

Suit pickMostCommonSuit(const std::vector<Card>& hand) noexcept {
    std::array<int, 4> counts{};
    for (Card c : hand) counts[static_cast<std::size_t>(c.suit())]++;
    int best = 0;
    for (int i = 1; i < 4; ++i) {
        if (counts[static_cast<std::size_t>(i)] > counts[static_cast<std::size_t>(best)]) best = i;
    }
    return static_cast<Suit>(best);
}

void finishCrazyEightsWin(GameState& s, int winnerSeat, std::vector<GameEvent>& ev) {
    int pts = 0;
    for (int seat = 0; seat < 4; ++seat) {
        if (seat != winnerSeat) pts += crazyHandPenalty(s.piles[static_cast<std::size_t>(seat)].cards);
    }
    s.seatScores[static_cast<std::size_t>(winnerSeat)] += pts;
    s.score = s.seatScores[0];
    const GameOutcome out = (winnerSeat == 0) ? GameOutcome::Won : GameOutcome::Lost;
    const std::string msg = s.seatNames[static_cast<std::size_t>(winnerSeat)] +
                            " emptied hand (" + std::to_string(pts) + " compliance pts).";
    emitFinalOutcome(s, out, "Hand Depleted", msg, ev);
}

void finishCrazyEightsStalemate(GameState& s, std::vector<GameEvent>& ev) {
    std::array<int, 4> pen{};
    for (int i = 0; i < 4; ++i) pen[static_cast<std::size_t>(i)] = crazyHandPenalty(s.piles[static_cast<std::size_t>(i)].cards);
    const int best = *std::min_element(pen.begin(), pen.end());
    int ties = 0;
    for (int p : pen) {
        if (p == best) ++ties;
    }
    s.score = std::max(0, 100 - pen[0]);
    const GameOutcome out = (pen[0] == best) ? (ties == 1 ? GameOutcome::Won : GameOutcome::Draw) : GameOutcome::Lost;
    emitFinalOutcome(s, out, "Stalemate Audit", "All colleagues passed; lowest penalty hand prevails.", ev);
}

void advanceCrazyTurn(GameState& s) {
    s.activeSeat = (s.activeSeat + 1) % 4;
    s.extra[0] = 0;
    s.aiTurnPending = (s.activeSeat != 0);
    s.phaseLabel = std::string("Active Suit: ") + suitLabel(s.trumpSuit);
    refreshCrazyEightsActions(s);
}

bool drawCrazyCard(GameState& s, int seat, std::vector<GameEvent>& ev) {
    if (s.piles[4].cards.empty() && s.piles[5].cards.size() > 1) {
        Card top = s.piles[5].cards.back();
        s.piles[5].cards.pop_back();
        while (!s.piles[5].cards.empty()) {
            Card c = s.piles[5].cards.back();
            s.piles[5].cards.pop_back();
            c.setFaceUp(false);
            s.piles[4].cards.push_back(c);
        }
        s.piles[5].cards.push_back(top);
        s.rng.shuffle(s.piles[4].cards);
        ev.push_back({GameEventKind::Shuffled, 255, 5, 4, s.piles[4].normX, 0, "Discard recycled to Stock."});
    }
    if (s.piles[4].cards.empty()) return false;
    moveTopCard(s, 4, seat, seat == 0, ev);
    if (seat == 0) sortBySuitThenRank(s.piles[0].cards);
    s.extra[0] += 1;
    s.extra[1] = 0;
    return true;
}

void playCrazyCard(GameState& s, int seat, int idx, std::vector<GameEvent>& ev) {
    auto& hand = s.piles[static_cast<std::size_t>(seat)].cards;
    Card c = hand[static_cast<std::size_t>(idx)];
    hand.erase(hand.begin() + idx);
    c.setFaceUp(true);
    s.piles[5].cards.push_back(c);
    ev.push_back({GameEventKind::CardMoved, c.uid(), seat, 5, s.piles[5].normX, seat, ""});
    s.extra[1] = 0;

    if (hand.empty()) {
        finishCrazyEightsWin(s, seat, ev);
        return;
    }
    if (c.rank() == Rank::Eight) {
        if (seat == 0) {
            s.internalPhase = kCePhasePickSuit;
            s.phaseLabel = "Nominate Active Suit";
            s.statusNote = "Wildcard Exception 8 filed. Nominate the active suit.";
            refreshCrazyEightsActions(s);
            return;
        }
        s.trumpSuit = pickMostCommonSuit(hand);
        s.statusNote = s.seatNames[static_cast<std::size_t>(seat)] + " played " + c.shortName() +
                       " and nominated " + suitLabel(s.trumpSuit) + ".";
    } else {
        s.trumpSuit = c.suit();
        s.statusNote = s.seatNames[static_cast<std::size_t>(seat)] + " filed " + c.shortName() + ".";
    }
    advanceCrazyTurn(s);
}

int extractCrazyPlayIdx(const Move& m, std::size_t handSize) noexcept {
    if (m.srcPile != 0 || m.cardIndex < 0 || static_cast<std::size_t>(m.cardIndex) >= handSize) return -1;
    if (m.kind == Move::Kind::SelectCard || m.kind == Move::Kind::ClickPile) return m.cardIndex;
    if (m.kind == Move::Kind::Transfer && m.dstPile == 5) return m.cardIndex;
    return -1;
}

bool applyCrazyPickSuitMove(GameState& s, const Move& move) {
    if (move.kind != Move::Kind::Action) return false;
    if (move.actionCode < kCeActSuitBase || move.actionCode >= kCeActSuitBase + 4) return false;
    ++s.moves;
    s.trumpSuit = static_cast<Suit>(move.actionCode - kCeActSuitBase);
    s.internalPhase = kCePhasePlay;
    s.statusNote = std::string("Operator nominated ") + suitLabel(s.trumpSuit) + ".";
    advanceCrazyTurn(s);
    return true;
}

bool isCrazyDrawRequest(const Move& move) noexcept {
    if (move.kind == Move::Kind::Action && move.actionCode == kCeActDraw) return true;
    return move.kind == Move::Kind::ClickPile && move.srcPile == 4;
}

bool applyCrazyPassMove(GameState& s, std::vector<GameEvent>& ev) {
    if (s.extra[0] < 3 && canRecycleCrazyStock(s)) return false;
    ++s.moves;
    s.extra[1] += 1;
    if (s.extra[1] >= 4) {
        finishCrazyEightsStalemate(s, ev);
        return true;
    }
    s.statusNote = "Operator passed turn.";
    advanceCrazyTurn(s);
    return true;
}

bool applyCrazyStuckMove(GameState& s, const Move& move, std::vector<GameEvent>& ev) {
    if (isCrazyDrawRequest(move)) {
        if (s.extra[0] >= 3 || !drawCrazyCard(s, 0, ev)) return false;
        ++s.moves;
        s.statusNote = "Operator drew a replacement card from Stock.";
        refreshCrazyEightsActions(s);
        return true;
    }
    if (move.kind == Move::Kind::Action && move.actionCode == kCeActPass) {
        return applyCrazyPassMove(s, ev);
    }
    return false;
}

bool applyCrazyEights(GameState& s, const Move& move, std::vector<GameEvent>& ev) {
    if (s.outcome != GameOutcome::InProgress || s.aiTurnPending || s.activeSeat != 0) return false;
    if (s.internalPhase == kCePhasePickSuit) return applyCrazyPickSuitMove(s, move);
    const auto legal = legalCrazyEightIndices(s, s.piles[0].cards);
    if (legal.empty()) return applyCrazyStuckMove(s, move, ev);
    const int idx = extractCrazyPlayIdx(move, s.piles[0].cards.size());
    if (idx < 0 || std::find(legal.begin(), legal.end(), idx) == legal.end()) return false;
    ++s.moves;
    playCrazyCard(s, 0, idx, ev);
    return true;
}

bool stepCrazyEightsAi(GameState& s, std::vector<GameEvent>& ev) {
    if (s.outcome != GameOutcome::InProgress || !s.aiTurnPending || s.activeSeat == 0) return false;
    const auto& hand = s.piles[static_cast<std::size_t>(s.activeSeat)].cards;
    const auto legal = legalCrazyEightIndices(s, hand);
    if (!legal.empty()) {
        int chosen = legal[0];
        for (int idx : legal) {
            if (hand[static_cast<std::size_t>(idx)].rank() != Rank::Eight) {
                chosen = idx;
                break;
            }
        }
        playCrazyCard(s, s.activeSeat, chosen, ev);
        return true;
    }
    if (s.extra[0] < 3 && drawCrazyCard(s, s.activeSeat, ev)) {
        s.statusNote = s.seatNames[static_cast<std::size_t>(s.activeSeat)] + " drew from Stock.";
        return true;
    }
    s.extra[1] += 1;
    if (s.extra[1] >= 4) {
        finishCrazyEightsStalemate(s, ev);
        return true;
    }
    s.statusNote = s.seatNames[static_cast<std::size_t>(s.activeSeat)] + " passed turn.";
    advanceCrazyTurn(s);
    return true;
}

std::vector<Move> legalCrazyEights(const GameState& s) {
    std::vector<Move> out;
    if (s.outcome != GameOutcome::InProgress || s.aiTurnPending || s.activeSeat != 0) return out;
    if (s.internalPhase == kCePhasePickSuit) {
        for (int suit = 0; suit < 4; ++suit) out.push_back({Move::Kind::Action, -1, -1, -1, kCeActSuitBase + suit});
        return out;
    }
    const auto legal = legalCrazyEightIndices(s, s.piles[0].cards);
    if (!legal.empty()) {
        for (int idx : legal) out.push_back({Move::Kind::Transfer, 0, idx, 5, 0});
        return out;
    }
    if (s.extra[0] < 3 && canRecycleCrazyStock(s)) out.push_back({Move::Kind::Action, -1, -1, -1, kCeActDraw});
    else out.push_back({Move::Kind::Action, -1, -1, -1, kCeActPass});
    return out;
}

std::optional<Move> hintCrazyEights(const GameState& s) {
    if (s.outcome != GameOutcome::InProgress || s.aiTurnPending || s.activeSeat != 0) return std::nullopt;
    if (s.internalPhase == kCePhasePickSuit) {
        const Suit best = pickMostCommonSuit(s.piles[0].cards);
        return Move{Move::Kind::Action, -1, -1, -1, kCeActSuitBase + static_cast<int>(best)};
    }
    const auto moves = legalCrazyEights(s);
    if (moves.empty()) return std::nullopt;
    for (const Move& m : moves) {
        if (m.kind == Move::Kind::Transfer &&
            s.piles[0].cards[static_cast<std::size_t>(m.cardIndex)].rank() != Rank::Eight) {
            return m;
        }
    }
    return moves[0];
}

// -----------------------------------------------------------------------------
// GameId 26: Go Fish (4-player)
// -----------------------------------------------------------------------------

constexpr int kGfActDrawPond = 50;
constexpr int kGfActCycleTarget = 100;

int countNonEmptyColleagues(const GameState& s) noexcept {
    int cnt = 0;
    for (int seat = 1; seat < 4; ++seat) {
        if (!s.piles[static_cast<std::size_t>(seat)].cards.empty()) ++cnt;
    }
    return cnt;
}

void ensureGoFishTarget(GameState& s) noexcept {
    int cur = s.extra[0];
    if (cur >= 1 && cur <= 3 && !s.piles[static_cast<std::size_t>(cur)].cards.empty()) return;
    for (int offset = 1; offset <= 3; ++offset) {
        const int cand = 1 + ((std::max(1, cur) - 1 + offset) % 3);
        if (!s.piles[static_cast<std::size_t>(cand)].cards.empty()) {
            s.extra[0] = cand;
            return;
        }
    }
    s.extra[0] = -1;
}

void cycleGoFishTarget(GameState& s) noexcept {
    const int start = (s.extra[0] >= 1 && s.extra[0] <= 3) ? s.extra[0] : 1;
    for (int offset = 1; offset <= 3; ++offset) {
        const int cand = 1 + ((start - 1 + offset) % 3);
        if (!s.piles[static_cast<std::size_t>(cand)].cards.empty()) {
            s.extra[0] = cand;
            return;
        }
    }
    s.extra[0] = -1;
}

int fileGoFishBooks(GameState& s, int seat, std::vector<GameEvent>& ev) {
    auto& hand = s.piles[static_cast<std::size_t>(seat)].cards;
    std::array<int, 14> counts{};
    for (Card c : hand) counts[c.rankValue()]++;
    int filed = 0;
    for (int r = 1; r <= 13; ++r) {
        if (counts[static_cast<std::size_t>(r)] < 4) continue;
        for (std::size_t i = hand.size(); i > 0; --i) {
            if (hand[i - 1].rankValue() == r) {
                Card c = hand[i - 1];
                hand.erase(hand.begin() + static_cast<std::ptrdiff_t>(i - 1));
                c.setFaceUp(true);
                s.piles[5].cards.push_back(c);
                ev.push_back({GameEventKind::CardMoved, c.uid(), seat, 5, s.piles[5].normX, r, ""});
            }
        }
        s.seatScores[static_cast<std::size_t>(seat)] += 1;
        s.extra[1] += 1;
        ++filed;
        ev.push_back({GameEventKind::FoundationDeposit, 255, seat, 5, s.piles[5].normX, r,
                      s.seatNames[static_cast<std::size_t>(seat)] + " filed book of " + rankShort(r) + "s."});
    }
    s.piles[5].label = "Filed Books (" + std::to_string(s.extra[1]) + "/13)";
    s.score = s.seatScores[0];
    return filed;
}

void refillEmptySeat(GameState& s, int seat, std::vector<GameEvent>& ev) {
    while (s.piles[static_cast<std::size_t>(seat)].cards.empty() && !s.piles[4].cards.empty()) {
        moveTopCard(s, 4, seat, seat == 0, ev);
        fileGoFishBooks(s, seat, ev);
    }
    if (seat == 0) sortByRankThenSuit(s.piles[0].cards);
}

bool checkGoFishEnd(GameState& s, std::vector<GameEvent>& ev) {
    if (s.extra[1] < 13) return false;
    const int best = *std::max_element(s.seatScores.begin(), s.seatScores.end());
    int ties = 0;
    for (int v : s.seatScores) {
        if (v == best) ++ties;
    }
    const GameOutcome out =
        (s.seatScores[0] == best) ? (ties == 1 ? GameOutcome::Won : GameOutcome::Draw) : GameOutcome::Lost;
    const std::string msg = "All 13 books filed! Your books: " + std::to_string(s.seatScores[0]) +
                            " (leader: " + std::to_string(best) + ").";
    emitFinalOutcome(s, out, "Inventory Complete", msg, ev);
    return true;
}

std::vector<int> distinctHandRanks(const std::vector<Card>& hand) {
    std::array<bool, 14> seen{};
    std::vector<int> out;
    for (Card c : hand) {
        if (!seen[c.rankValue()]) {
            seen[c.rankValue()] = true;
            out.push_back(c.rankValue());
        }
    }
    std::sort(out.begin(), out.end());
    return out;
}

void refreshGoFishActions(GameState& s) {
    s.actions.clear();
    if (s.outcome != GameOutcome::InProgress || s.aiTurnPending || s.activeSeat != 0) return;
    ensureGoFishTarget(s);
    if (s.extra[0] < 0) {
        s.actions.push_back({"draw_pond", "Go Fish (Draw Pond)", kGfActDrawPond, !s.piles[4].cards.empty(), true});
        return;
    }
    const std::string tgt = s.seatNames[static_cast<std::size_t>(s.extra[0])];
    s.actions.push_back({"cycle_target", "Target: " + tgt, kGfActCycleTarget,
                         countNonEmptyColleagues(s) > 1, false});
    for (int r : distinctHandRanks(s.piles[0].cards)) {
        s.actions.push_back({"ask_" + std::to_string(r), std::string("Ask ") + rankShort(r) + "s",
                             r, true, false});
    }
}

void advanceGoFishTurn(GameState& s, int nextSeat, std::vector<GameEvent>& ev) {
    if (checkGoFishEnd(s, ev)) return;
    for (int step = 0; step < 4; ++step) {
        const int cand = (nextSeat + step) % 4;
        refillEmptySeat(s, cand, ev);
        if (checkGoFishEnd(s, ev)) return;
        if (!s.piles[static_cast<std::size_t>(cand)].cards.empty()) {
            s.activeSeat = cand;
            s.aiTurnPending = (cand != 0);
            refreshGoFishActions(s);
            return;
        }
    }
}

void dealGoFish(GameState& s, GameId id, std::uint32_t seed) {
    s = GameState{};
    s.id = id;
    s.seed = seed;
    s.roundNumber = 1;
    s.rng = Rng(seed ? seed : 1u);
    s.piles = {
        {PileRole::HandSouth, PileFan::FanHorizontal, 0.50f, 0.84f, 0.052f, 0.0f, {}, "Operator (You)", 0},
        {PileRole::HandWest, PileFan::FanVertical, 0.09f, 0.48f, 0.0f, 0.024f, {}, "Gary (Accounting)", 1},
        {PileRole::HandNorth, PileFan::FanHorizontal, 0.50f, 0.12f, 0.028f, 0.0f, {}, "Brenda (Compliance)", 2},
        {PileRole::HandEast, PileFan::FanVertical, 0.91f, 0.48f, 0.0f, 0.024f, {}, "Carl (Facilities)", 3},
        {PileRole::Stock, PileFan::Stacked, 0.42f, 0.48f, 0.0f, 0.0f, {}, "Fish Pond", -1},
        {PileRole::Foundation, PileFan::Stacked, 0.60f, 0.48f, 0.0f, 0.0f, {}, "Filed Books (0/13)", -1},
    };
    auto deck = makeStandardDeck(false, 0);
    s.rng.shuffle(deck);
    for (int i = 0; i < 20; ++i) {
        const int seat = i % 4;
        Card c = deck[static_cast<std::size_t>(i)];
        c.setFaceUp(seat == 0);
        s.piles[static_cast<std::size_t>(seat)].cards.push_back(c);
    }
    for (std::size_t i = 20; i < deck.size(); ++i) s.piles[4].cards.push_back(deck[i]);
    std::vector<GameEvent> initEv;
    for (int seat = 0; seat < 4; ++seat) {
        fileGoFishBooks(s, seat, initEv);
        refillEmptySeat(s, seat, initEv);
    }
    sortByRankThenSuit(s.piles[0].cards);
    s.extra[0] = 1;
    ensureGoFishTarget(s);
    s.activeSeat = 0;
    s.phaseLabel = "Requisition Phase";
    s.statusNote = "Requisition a rank from a colleague to assemble 4-of-a-kind books.";
    refreshGoFishActions(s);
}

int transferGoFishRank(GameState& s, int asker, int target, int rank, std::vector<GameEvent>& ev) {
    auto& tgtHand = s.piles[static_cast<std::size_t>(target)].cards;
    int transferred = 0;
    for (std::size_t i = tgtHand.size(); i > 0; --i) {
        if (tgtHand[i - 1].rankValue() != rank) continue;
        Card c = tgtHand[i - 1];
        tgtHand.erase(tgtHand.begin() + static_cast<std::ptrdiff_t>(i - 1));
        c.setFaceUp(asker == 0);
        s.piles[static_cast<std::size_t>(asker)].cards.push_back(c);
        ev.push_back({GameEventKind::CardMoved, c.uid(), target, asker,
                      s.piles[static_cast<std::size_t>(asker)].normX, rank, ""});
        ++transferred;
    }
    if (asker == 0) sortByRankThenSuit(s.piles[0].cards);
    return transferred;
}

void handleGoFishMiss(GameState& s, int asker, int target, int rank, std::vector<GameEvent>& ev) {
    if (asker == 0) cycleGoFishTarget(s);
    if (s.piles[4].cards.empty()) {
        s.statusNote = s.seatNames[static_cast<std::size_t>(target)] + " has no " + rankShort(rank) +
                       "s; pond empty.";
        advanceGoFishTurn(s, (asker + 1) % 4, ev);
        return;
    }
    const Card fished = moveTopCard(s, 4, asker, asker == 0, ev);
    if (asker == 0) sortByRankThenSuit(s.piles[0].cards);
    fileGoFishBooks(s, asker, ev);
    if (checkGoFishEnd(s, ev)) return;
    const bool wished = (fished.rankValue() == rank);
    s.statusNote = s.seatNames[static_cast<std::size_t>(target)] + " replied 'Go Fish!' (" +
                   rankShort(rank) + "). " +
                   (wished ? "Fished requested rank — goes again!" : "Turn advances.");
    advanceGoFishTurn(s, wished ? asker : (asker + 1) % 4, ev);
}

void executeGoFishAsk(GameState& s, int asker, int target, int rank, std::vector<GameEvent>& ev) {
    const int transferred = transferGoFishRank(s, asker, target, rank, ev);
    fileGoFishBooks(s, asker, ev);
    if (checkGoFishEnd(s, ev)) return;
    if (transferred > 0) {
        s.statusNote = s.seatNames[static_cast<std::size_t>(target)] + " transferred " +
                       std::to_string(transferred) + "x " + rankShort(rank) + " to " +
                       s.seatNames[static_cast<std::size_t>(asker)] + ". Asker continues.";
        refillEmptySeat(s, target, ev);
        advanceGoFishTurn(s, asker, ev);
        return;
    }
    handleGoFishMiss(s, asker, target, rank, ev);
}

int extractGoFishRank(const GameState& s, const Move& move) noexcept {
    if (move.kind == Move::Kind::Action && move.actionCode >= 1 && move.actionCode <= 13) {
        return move.actionCode;
    }
    const bool cardClick = (move.kind == Move::Kind::SelectCard || move.kind == Move::Kind::ClickPile);
    if (cardClick && move.srcPile == 0 && move.cardIndex >= 0 &&
        static_cast<std::size_t>(move.cardIndex) < s.piles[0].cards.size()) {
        return s.piles[0].cards[static_cast<std::size_t>(move.cardIndex)].rankValue();
    }
    return -1;
}

bool applyGoFishSpecialAction(GameState& s, int code, std::vector<GameEvent>& ev) {
    if (code == kGfActCycleTarget) {
        if (countNonEmptyColleagues(s) <= 1) return false;
        ++s.moves;
        cycleGoFishTarget(s);
        s.statusNote = "Requisition target switched to " +
                       s.seatNames[static_cast<std::size_t>(s.extra[0])] + ".";
        refreshGoFishActions(s);
        return true;
    }
    if (code == kGfActDrawPond) {
        if (s.extra[0] >= 0 || s.piles[4].cards.empty()) return false;
        ++s.moves;
        moveTopCard(s, 4, 0, true, ev);
        sortByRankThenSuit(s.piles[0].cards);
        fileGoFishBooks(s, 0, ev);
        advanceGoFishTurn(s, 0, ev);
        return true;
    }
    return false;
}

bool applyGoFish(GameState& s, const Move& move, std::vector<GameEvent>& ev) {
    if (s.outcome != GameOutcome::InProgress || s.aiTurnPending || s.activeSeat != 0) return false;
    if (move.kind == Move::Kind::Action &&
        (move.actionCode == kGfActCycleTarget || move.actionCode == kGfActDrawPond)) {
        return applyGoFishSpecialAction(s, move.actionCode, ev);
    }
    const int askRank = extractGoFishRank(s, move);
    if (askRank < 1 || s.extra[0] < 1) return false;
    const auto ranks = distinctHandRanks(s.piles[0].cards);
    if (std::find(ranks.begin(), ranks.end(), askRank) == ranks.end()) return false;
    ++s.moves;
    executeGoFishAsk(s, 0, s.extra[0], askRank, ev);
    return true;
}

int pickGoFishAiRank(const std::vector<Card>& hand, Rng& rng) {
    std::array<int, 14> counts{};
    for (Card c : hand) counts[c.rankValue()]++;
    int bestCount = 0;
    std::vector<int> candidates;
    for (int r = 1; r <= 13; ++r) {
        if (counts[static_cast<std::size_t>(r)] > bestCount) {
            bestCount = counts[static_cast<std::size_t>(r)];
            candidates = {r};
        } else if (counts[static_cast<std::size_t>(r)] == bestCount && bestCount > 0) {
            candidates.push_back(r);
        }
    }
    return candidates[rng.uniform(static_cast<std::uint32_t>(candidates.size()))];
}

bool stepGoFishAi(GameState& s, std::vector<GameEvent>& ev) {
    if (s.outcome != GameOutcome::InProgress || !s.aiTurnPending || s.activeSeat == 0) return false;
    const int asker = s.activeSeat;
    std::vector<int> targets;
    for (int seat = 0; seat < 4; ++seat) {
        if (seat != asker && !s.piles[static_cast<std::size_t>(seat)].cards.empty()) targets.push_back(seat);
    }
    if (targets.empty()) {
        if (!s.piles[4].cards.empty()) {
            moveTopCard(s, 4, asker, false, ev);
            fileGoFishBooks(s, asker, ev);
        }
        advanceGoFishTurn(s, (asker + 1) % 4, ev);
        return true;
    }
    const int target = targets[s.rng.uniform(static_cast<std::uint32_t>(targets.size()))];
    const int rank = pickGoFishAiRank(s.piles[static_cast<std::size_t>(asker)].cards, s.rng);
    executeGoFishAsk(s, asker, target, rank, ev);
    return true;
}

std::vector<Move> legalGoFish(const GameState& s) {
    std::vector<Move> out;
    if (s.outcome != GameOutcome::InProgress || s.aiTurnPending || s.activeSeat != 0) return out;
    if (s.extra[0] < 0) {
        if (!s.piles[4].cards.empty()) out.push_back({Move::Kind::Action, -1, -1, -1, kGfActDrawPond});
        return out;
    }
    for (int r : distinctHandRanks(s.piles[0].cards)) {
        out.push_back({Move::Kind::Action, -1, -1, -1, r});
    }
    return out;
}

std::optional<Move> hintGoFish(const GameState& s) {
    const auto moves = legalGoFish(s);
    if (moves.empty()) return std::nullopt;
    std::array<int, 14> counts{};
    for (Card c : s.piles[0].cards) counts[c.rankValue()]++;
    Move best = moves[0];
    int bestCnt = 0;
    for (const Move& m : moves) {
        if (m.actionCode >= 1 && m.actionCode <= 13 &&
            counts[static_cast<std::size_t>(m.actionCode)] > bestCnt) {
            bestCnt = counts[static_cast<std::size_t>(m.actionCode)];
            best = m;
        }
    }
    return best;
}

// -----------------------------------------------------------------------------
// GameId 27: Cribbage (2-player vs Brenda in Compliance, 121-point pegboard)
// -----------------------------------------------------------------------------

constexpr int kCribPhaseDiscard = 0;
constexpr int kCribPhasePeg = 1;
constexpr int kCribPhaseShow = 2;

constexpr int kCribActConfirmCrib = 1;
constexpr int kCribActSayGo = 2;
constexpr int kCribActNextHand = 3;

int cribCardPip(Card c) noexcept {
    const int r = c.rankValue();
    return (r > 10) ? 10 : r;
}

int countSelectedCrib(const GameState& s) noexcept {
    int cnt = 0;
    for (Card c : s.piles[0].cards) {
        if (s.selected[c.uid()] != 0) ++cnt;
    }
    return cnt;
}

std::vector<int> legalCribPegIndices(const GameState& s, const std::vector<Card>& hand) {
    std::vector<int> out;
    const int rem = 31 - s.cribbage.runningCount;
    for (std::size_t i = 0; i < hand.size(); ++i) {
        if (cribCardPip(hand[i]) <= rem) out.push_back(static_cast<int>(i));
    }
    return out;
}

void awardCribbagePoints(GameState& s, bool toPlayer, int pts, const std::string& reason,
                         std::vector<GameEvent>& ev) {
    if (pts <= 0 || s.outcome != GameOutcome::InProgress) return;
    if (toPlayer) {
        s.cribbage.playerPrev = s.cribbage.playerScore;
        s.cribbage.playerScore = std::min(121, s.cribbage.playerScore + pts);
        s.seatScores[0] = s.cribbage.playerScore;
        s.score = s.cribbage.playerScore;
    } else {
        s.cribbage.aiPrev = s.cribbage.aiScore;
        s.cribbage.aiScore = std::min(121, s.cribbage.aiScore + pts);
        s.seatScores[2] = s.cribbage.aiScore;
    }
    ev.push_back({GameEventKind::PegMoved, 255, -1, -1, toPlayer ? 0.3f : 0.7f, pts, reason});
    if (s.cribbage.playerScore >= 121) {
        emitFinalOutcome(s, GameOutcome::Won, "121 Reached",
                         "Operator reached 121 on the pegboard (" + reason + "). Game complete.", ev);
    } else if (s.cribbage.aiScore >= 121) {
        emitFinalOutcome(s, GameOutcome::Lost, "Colleague Reached 121",
                         "Brenda (Compliance) pegged 121 (" + reason + ").", ev);
    }
}

void refreshCribbageActions(GameState& s) {
    s.actions.clear();
    if (s.outcome != GameOutcome::InProgress || s.aiTurnPending) return;
    if (s.internalPhase == kCribPhaseDiscard) {
        const int sel = countSelectedCrib(s);
        s.actions.push_back({"confirm_crib", "Send 2 to Crib", kCribActConfirmCrib, sel == 2, sel == 2});
    } else if (s.internalPhase == kCribPhasePeg && s.activeSeat == 0) {
        if (legalCribPegIndices(s, s.piles[0].cards).empty()) {
            s.actions.push_back({"say_go", "Say Go", kCribActSayGo, true, true});
        }
    } else if (s.internalPhase == kCribPhaseShow) {
        s.actions.push_back({"next_hand", "Deal Next Hand", kCribActNextHand, true, true});
    }
}

void startCribbageRound(GameState& s, std::vector<Card> deck) {
    s.rng.shuffle(deck);
    for (int i = 0; i < 12; ++i) {
        Card c = deck[static_cast<std::size_t>(i)];
        const int pile = (i % 2 == 0) ? 0 : 1;
        c.setFaceUp(pile == 0);
        s.piles[static_cast<std::size_t>(pile)].cards.push_back(c);
    }
    for (std::size_t i = 12; i < deck.size(); ++i) s.piles[3].cards.push_back(deck[i]);
    sortByRankThenSuit(s.piles[0].cards);
    s.selected.fill(0);
    s.cribbage.visible = true;
    s.cribbage.runningCount = 0;
    s.extra.fill(0);
    s.extra[0] = (s.roundNumber % 2 == 1) ? 1 : 0; // dealerIsPlayer
    s.extra[5] = -1;                               // lastPlayer
    s.internalPhase = kCribPhaseDiscard;
    s.activeSeat = 0;
    s.aiTurnPending = false;
    s.piles[2].label = (s.extra[0] == 1) ? "Your Crib" : "Brenda's Crib";
    s.phaseLabel = "Phase A: Crib Discard";
    s.statusNote = std::string("Round ") + std::to_string(s.roundNumber) +
                   (s.extra[0] == 1 ? " (Your Crib)" : " (Brenda's Crib)") +
                   ": Select 2 cards to discard to the Crib.";
    refreshCribbageActions(s);
}

void dealCribbage(GameState& s, GameId id, std::uint32_t seed) {
    s = GameState{};
    s.id = id;
    s.seed = seed;
    s.roundNumber = 1;
    s.rng = Rng(seed ? seed : 1u);
    s.cribbage.visible = true;
    s.piles = {
        {PileRole::HandSouth, PileFan::FanHorizontal, 0.44f, 0.83f, 0.062f, 0.0f, {}, "Operator (You)", 0},
        {PileRole::HandNorth, PileFan::FanHorizontal, 0.44f, 0.14f, 0.042f, 0.0f, {}, "Brenda (Compliance)", 2},
        {PileRole::Crib, PileFan::FanHorizontal, 0.84f, 0.72f, 0.028f, 0.0f, {}, "Crib", -1},
        {PileRole::Stock, PileFan::Stacked, 0.14f, 0.48f, 0.0f, 0.0f, {}, "Cut / Stock", -1},
        {PileRole::TrickCenter, PileFan::FanHorizontal, 0.44f, 0.48f, 0.050f, 0.0f, {}, "Pegging Sequence", -1},
    };
    startCribbageRound(s, makeStandardDeck(false, 0));
}

int evalCribbageFourKeep(const std::array<Card, 4>& keep) noexcept {
    int pts = 0;
    for (unsigned mask = 1u; mask < 16u; ++mask) {
        int sum = 0;
        for (unsigned i = 0; i < 4u; ++i) {
            if ((mask & (1u << i)) != 0u) sum += cribCardPip(keep[i]);
        }
        if (sum == 15) pts += 2;
    }
    for (std::size_t i = 0; i < 4; ++i) {
        for (std::size_t j = i + 1; j < 4; ++j) {
            if (keep[i].rank() == keep[j].rank()) pts += 2;
        }
    }
    return pts;
}

int evalCribbageDiscardOption(const std::vector<Card>& hand, std::size_t a, std::size_t b,
                              bool ownCrib) noexcept {
    std::array<Card, 4> keep{};
    std::size_t k = 0;
    for (std::size_t i = 0; i < hand.size(); ++i) {
        if (i != a && i != b) keep[k++] = hand[i];
    }
    int bonus = 0;
    if (hand[a].rank() == hand[b].rank()) bonus += 2;
    if (cribCardPip(hand[a]) + cribCardPip(hand[b]) == 15) bonus += 2;
    if (hand[a].rank() == Rank::Five || hand[b].rank() == Rank::Five) bonus += 2;
    return evalCribbageFourKeep(keep) + (ownCrib ? bonus : -bonus);
}

std::pair<int, int> pickCribbageDiscardPair(const std::vector<Card>& hand, bool ownCrib) {
    int bestScore = -1000;
    std::pair<int, int> best{0, 1};
    for (std::size_t a = 0; a < hand.size(); ++a) {
        for (std::size_t b = a + 1; b < hand.size(); ++b) {
            const int total = evalCribbageDiscardOption(hand, a, b, ownCrib);
            if (total > bestScore) {
                bestScore = total;
                best = {static_cast<int>(a), static_cast<int>(b)};
            }
        }
    }
    return best;
}

void executeCribbageCribAndCut(GameState& s, std::vector<GameEvent>& ev) {
    auto& pHand = s.piles[0].cards;
    for (std::size_t i = pHand.size(); i > 0; --i) {
        if (s.selected[pHand[i - 1].uid()] != 0) {
            Card c = pHand[i - 1];
            pHand.erase(pHand.begin() + static_cast<std::ptrdiff_t>(i - 1));
            c.setFaceUp(false);
            s.piles[2].cards.push_back(c);
            ev.push_back({GameEventKind::CardMoved, c.uid(), 0, 2, s.piles[2].normX, 0, ""});
        }
    }
    s.selected.fill(0);

    auto& aiHand = s.piles[1].cards;
    const auto [da, db] = pickCribbageDiscardPair(aiHand, s.extra[0] == 0);
    for (int idx : {std::max(da, db), std::min(da, db)}) {
        Card c = aiHand[static_cast<std::size_t>(idx)];
        aiHand.erase(aiHand.begin() + idx);
        c.setFaceUp(false);
        s.piles[2].cards.push_back(c);
        ev.push_back({GameEventKind::CardMoved, c.uid(), 1, 2, s.piles[2].normX, 0, ""});
    }

    Card& starter = s.piles[3].cards.back();
    starter.setFaceUp(true);
    ev.push_back({GameEventKind::CardFlipped, starter.uid(), 3, 3, s.piles[3].normX, 0, "Starter cut"});
    std::string note = "Cut starter: " + starter.formalName() + ".";
    if (starter.rank() == Rank::Jack) {
        awardCribbagePoints(s, s.extra[0] == 1, 2, "His Heels (+2)", ev);
        note += " His Heels! Dealer scores +2.";
        if (s.outcome != GameOutcome::InProgress) return;
    }

    s.internalPhase = kCribPhasePeg;
    s.cribbage.runningCount = 0;
    s.extra[2] = 0;
    s.extra[3] = 0;
    s.extra[4] = 0;
    s.extra[5] = -1;
    s.activeSeat = (s.extra[0] == 1) ? 2 : 0; // non-dealer leads pegging
    s.aiTurnPending = (s.activeSeat == 2);
    s.phaseLabel = "Phase B: Pegging (0/31)";
    s.statusNote = note + (s.activeSeat == 0 ? " Your lead." : " Brenda leads.");
    refreshCribbageActions(s);
}

void restoreCribbageHandsAndShow(GameState& s, std::vector<GameEvent>& ev) {
    auto& played = s.piles[4].cards;
    const int mask = s.extra[3];
    for (std::size_t i = 0; i < played.size(); ++i) {
        Card c = played[i];
        c.setFaceUp(true);
        const int dst = ((mask & (1 << i)) != 0) ? 1 : 0;
        s.piles[static_cast<std::size_t>(dst)].cards.push_back(c);
        ev.push_back({GameEventKind::CardMoved, c.uid(), 4, dst, s.piles[static_cast<std::size_t>(dst)].normX, 0, ""});
    }
    played.clear();
    sortByRankThenSuit(s.piles[0].cards);
    sortByRankThenSuit(s.piles[1].cards);
    for (Card& c : s.piles[2].cards) c.setFaceUp(true);

    const Card starter = s.piles[3].cards.back();
    std::array<Card, 4> pArr{s.piles[0].cards[0], s.piles[0].cards[1], s.piles[0].cards[2], s.piles[0].cards[3]};
    std::array<Card, 4> aiArr{s.piles[1].cards[0], s.piles[1].cards[1], s.piles[1].cards[2], s.piles[1].cards[3]};
    std::array<Card, 4> cArr{s.piles[2].cards[0], s.piles[2].cards[1], s.piles[2].cards[2], s.piles[2].cards[3]};

    const int pPts = detail::scoreCribbageHand(pArr, starter, false);
    const int aiPts = detail::scoreCribbageHand(aiArr, starter, false);
    const int cribPts = detail::scoreCribbageHand(cArr, starter, true);
    const bool playerDealer = (s.extra[0] == 1);

    // Strict Cribbage order: Non-dealer hand -> Dealer hand -> Dealer crib.
    awardCribbagePoints(s, !playerDealer, playerDealer ? aiPts : pPts, "Non-dealer hand", ev);
    if (s.outcome != GameOutcome::InProgress) return;
    awardCribbagePoints(s, playerDealer, playerDealer ? pPts : aiPts, "Dealer hand", ev);
    if (s.outcome != GameOutcome::InProgress) return;
    awardCribbagePoints(s, playerDealer, cribPts, "Dealer crib", ev);
    if (s.outcome != GameOutcome::InProgress) return;

    s.cribbage.runningCount = 0;
    s.internalPhase = kCribPhaseShow;
    s.aiTurnPending = false;
    s.phaseLabel = "Phase C: Show Tabulated";
    s.statusNote = "Show — You: +" + std::to_string(pPts) + ", Brenda: +" + std::to_string(aiPts) +
                   ", Crib (" + (playerDealer ? "Yours" : "Brenda's") + "): +" + std::to_string(cribPts) +
                   ". Total " + std::to_string(s.cribbage.playerScore) + "–" +
                   std::to_string(s.cribbage.aiScore) + ".";
    ev.push_back({GameEventKind::PhaseChanged, 255, -1, -1, 0.5f, s.cribbage.playerScore, s.statusNote});
    refreshCribbageActions(s);
}

void resetPeggingCount(GameState& s, int nextLeader) {
    s.cribbage.runningCount = 0;
    s.extra[2] = static_cast<int>(s.piles[4].cards.size());
    s.extra[4] = 0;
    const int leaderPile = (nextLeader == 0) ? 0 : 1;
    if (s.piles[static_cast<std::size_t>(leaderPile)].cards.empty()) {
        nextLeader = (nextLeader == 0) ? 2 : 0;
    }
    s.activeSeat = nextLeader;
    s.aiTurnPending = (s.activeSeat == 2);
    s.phaseLabel = "Phase B: Pegging (0/31)";
    refreshCribbageActions(s);
}

bool finishPeggingSeriesIfDone(GameState& s, std::vector<GameEvent>& ev) {
    const bool bothEmpty = s.piles[0].cards.empty() && s.piles[1].cards.empty();
    const int nextLeader = (s.extra[5] == 0) ? 2 : 0;
    if (s.cribbage.runningCount == 31) {
        if (bothEmpty) restoreCribbageHandsAndShow(s, ev);
        else resetPeggingCount(s, nextLeader);
        return true;
    }
    if (bothEmpty) {
        awardCribbagePoints(s, s.extra[5] == 0, 1, "Last Card (+1)", ev);
        if (s.outcome == GameOutcome::InProgress) restoreCribbageHandsAndShow(s, ev);
        return true;
    }
    if (s.extra[4] == 3) {
        awardCribbagePoints(s, s.extra[5] == 0, 1, "Go (+1)", ev);
        if (s.outcome == GameOutcome::InProgress) resetPeggingCount(s, nextLeader);
        return true;
    }
    return false;
}

void settlePeggingAfterAction(GameState& s, int actingSeat, std::vector<GameEvent>& ev) {
    if (s.outcome != GameOutcome::InProgress) return;
    if (s.piles[0].cards.empty()) s.extra[4] |= 1;
    if (s.piles[1].cards.empty()) s.extra[4] |= 2;
    if (finishPeggingSeriesIfDone(s, ev)) return;

    const int other = (actingSeat == 0) ? 2 : 0;
    const int otherBit = (other == 0) ? 1 : 2;
    s.activeSeat = ((s.extra[4] & otherBit) == 0) ? other : actingSeat;
    s.aiTurnPending = (s.activeSeat == 2);
    s.phaseLabel = "Phase B: Pegging (" + std::to_string(s.cribbage.runningCount) + "/31)";
    refreshCribbageActions(s);
}

void playCribbagePegCard(GameState& s, int seat, int idx, std::vector<GameEvent>& ev) {
    const int pile = (seat == 0) ? 0 : 1;
    auto& hand = s.piles[static_cast<std::size_t>(pile)].cards;
    Card c = hand[static_cast<std::size_t>(idx)];
    hand.erase(hand.begin() + idx);
    c.setFaceUp(true);
    const std::size_t slot = s.piles[4].cards.size();
    s.piles[4].cards.push_back(c);
    if (seat == 2) s.extra[3] |= (1 << slot);
    s.extra[5] = seat;
    s.cribbage.runningCount += cribCardPip(c);
    ev.push_back({GameEventKind::CardMoved, c.uid(), pile, 4, s.piles[4].normX, s.cribbage.runningCount, ""});

    const std::span<const Card> activeSeq(
        s.piles[4].cards.data() + static_cast<std::size_t>(s.extra[2]),
        s.piles[4].cards.size() - static_cast<std::size_t>(s.extra[2]));
    const int pts = detail::scoreCribbagePegging(activeSeq, s.cribbage.runningCount);
    s.statusNote = (seat == 0 ? "Operator" : "Brenda") + std::string(" pegged ") + c.shortName() +
                   " (count " + std::to_string(s.cribbage.runningCount) +
                   (pts > 0 ? ", +" + std::to_string(pts) + " pts)." : ").");
    awardCribbagePoints(s, seat == 0, pts, "Pegging +" + std::to_string(pts), ev);
    settlePeggingAfterAction(s, seat, ev);
}

bool toggleCribbageDiscardCard(GameState& s, const Move& move) {
    const auto sz = static_cast<int>(s.piles[0].cards.size());
    if (move.srcPile != 0 || move.cardIndex < 0 || move.cardIndex >= sz) return false;
    const Card c = s.piles[0].cards[static_cast<std::size_t>(move.cardIndex)];
    const bool sel = (s.selected[c.uid()] != 0u);
    if (!sel && countSelectedCrib(s) >= 2) return false;
    s.selected[c.uid()] = sel ? 0u : 1u;
    ++s.moves;
    refreshCribbageActions(s);
    return true;
}

bool applyCribbageDiscard(GameState& s, const Move& move, std::vector<GameEvent>& ev) {
    if (move.kind == Move::Kind::Action && move.actionCode == kCribActConfirmCrib) {
        if (countSelectedCrib(s) != 2) return false;
        ++s.moves;
        executeCribbageCribAndCut(s, ev);
        return true;
    }
    if (move.kind == Move::Kind::SelectCard || move.kind == Move::Kind::ClickPile) {
        return toggleCribbageDiscardCard(s, move);
    }
    return false;
}

int extractCribPegIdx(const Move& m, std::size_t handSize) noexcept {
    if (m.srcPile != 0 || m.cardIndex < 0 || static_cast<std::size_t>(m.cardIndex) >= handSize) return -1;
    if (m.kind == Move::Kind::SelectCard || m.kind == Move::Kind::ClickPile) return m.cardIndex;
    if (m.kind == Move::Kind::Transfer && m.dstPile == 4) return m.cardIndex;
    return -1;
}

bool applyCribbagePegMove(GameState& s, const Move& move, std::vector<GameEvent>& ev) {
    if (s.activeSeat != 0) return false;
    const auto legal = legalCribPegIndices(s, s.piles[0].cards);
    if (legal.empty()) {
        if (move.kind != Move::Kind::Action || move.actionCode != kCribActSayGo) return false;
        ++s.moves;
        s.extra[4] |= 1;
        s.statusNote = "Operator declared Go.";
        settlePeggingAfterAction(s, 0, ev);
        return true;
    }
    const int idx = extractCribPegIdx(move, s.piles[0].cards.size());
    if (idx < 0 || std::find(legal.begin(), legal.end(), idx) == legal.end()) return false;
    ++s.moves;
    playCribbagePegCard(s, 0, idx, ev);
    return true;
}

bool applyCribbage(GameState& s, const Move& move, std::vector<GameEvent>& ev) {
    if (s.outcome != GameOutcome::InProgress || s.aiTurnPending) return false;
    if (s.internalPhase == kCribPhaseDiscard) return applyCribbageDiscard(s, move, ev);
    if (s.internalPhase == kCribPhaseShow) {
        if (move.kind != Move::Kind::Action || move.actionCode != kCribActNextHand) return false;
        ++s.moves;
        ++s.roundNumber;
        startCribbageRound(s, collectAllCards(s));
        ev.push_back({GameEventKind::Dealt, 255, -1, 0, 0.5f, s.roundNumber, "Next Cribbage deal."});
        return true;
    }
    if (s.internalPhase == kCribPhasePeg) return applyCribbagePegMove(s, move, ev);
    return false;
}

int pickCribbageAiPegCard(const GameState& s, const std::vector<Card>& hand, const std::vector<int>& legal) {
    int bestIdx = legal[0];
    int bestPts = -1;
    std::vector<Card> trial(
        s.piles[4].cards.begin() + static_cast<std::ptrdiff_t>(s.extra[2]), s.piles[4].cards.end());
    for (int idx : legal) {
        const Card c = hand[static_cast<std::size_t>(idx)];
        trial.push_back(c);
        const int nextCount = s.cribbage.runningCount + cribCardPip(c);
        const int pts = detail::scoreCribbagePegging(trial, nextCount);
        trial.pop_back();
        if (pts > bestPts) {
            bestPts = pts;
            bestIdx = idx;
        }
    }
    return bestIdx;
}

bool stepCribbageAi(GameState& s, std::vector<GameEvent>& ev) {
    if (s.outcome != GameOutcome::InProgress || !s.aiTurnPending || s.activeSeat != 2) return false;
    if (s.internalPhase != kCribPhasePeg) return false;
    const auto& hand = s.piles[1].cards;
    const auto legal = legalCribPegIndices(s, hand);
    if (legal.empty()) {
        s.extra[4] |= 2;
        s.statusNote = "Brenda (Compliance) declared Go.";
        settlePeggingAfterAction(s, 2, ev);
        return true;
    }
    playCribbagePegCard(s, 2, pickCribbageAiPegCard(s, hand, legal), ev);
    return true;
}

std::vector<Move> legalCribbageDiscard(const GameState& s) {
    std::vector<Move> out;
    const int sel = countSelectedCrib(s);
    if (sel == 2) out.push_back({Move::Kind::Action, -1, -1, -1, kCribActConfirmCrib});
    for (std::size_t i = 0; i < s.piles[0].cards.size(); ++i) {
        const bool isSel = s.selected[s.piles[0].cards[i].uid()] != 0u;
        if (isSel || sel < 2) out.push_back({Move::Kind::SelectCard, 0, static_cast<int>(i), -1, 0});
    }
    return out;
}

std::vector<Move> legalCribbage(const GameState& s) {
    std::vector<Move> out;
    if (s.outcome != GameOutcome::InProgress || s.aiTurnPending) return out;
    if (s.internalPhase == kCribPhaseDiscard) return legalCribbageDiscard(s);
    if (s.internalPhase == kCribPhaseShow) {
        out.push_back({Move::Kind::Action, -1, -1, -1, kCribActNextHand});
        return out;
    }
    if (s.internalPhase == kCribPhasePeg && s.activeSeat == 0) {
        const auto legal = legalCribPegIndices(s, s.piles[0].cards);
        if (legal.empty()) out.push_back({Move::Kind::Action, -1, -1, -1, kCribActSayGo});
        else for (int idx : legal) out.push_back({Move::Kind::Transfer, 0, idx, 4, 0});
    }
    return out;
}

std::optional<Move> hintCribbageDiscard(const GameState& s) {
    if (countSelectedCrib(s) == 2) return Move{Move::Kind::Action, -1, -1, -1, kCribActConfirmCrib};
    const auto [a, b] = pickCribbageDiscardPair(s.piles[0].cards, s.extra[0] == 1);
    for (int idx : {a, b}) {
        if (s.selected[s.piles[0].cards[static_cast<std::size_t>(idx)].uid()] == 0u) {
            return Move{Move::Kind::SelectCard, 0, idx, -1, 0};
        }
    }
    for (std::size_t i = 0; i < s.piles[0].cards.size(); ++i) {
        if (s.selected[s.piles[0].cards[i].uid()] == 0u) {
            return Move{Move::Kind::SelectCard, 0, static_cast<int>(i), -1, 0};
        }
    }
    return std::nullopt;
}

std::optional<Move> hintCribbage(const GameState& s) {
    if (s.outcome != GameOutcome::InProgress || s.aiTurnPending) return std::nullopt;
    if (s.internalPhase == kCribPhaseShow) return Move{Move::Kind::Action, -1, -1, -1, kCribActNextHand};
    if (s.internalPhase == kCribPhaseDiscard) return hintCribbageDiscard(s);
    if (s.internalPhase == kCribPhasePeg && s.activeSeat == 0) {
        const auto legal = legalCribPegIndices(s, s.piles[0].cards);
        if (legal.empty()) return Move{Move::Kind::Action, -1, -1, -1, kCribActSayGo};
        return Move{Move::Kind::Transfer, 0, pickCribbageAiPegCard(s, s.piles[0].cards, legal), 4, 0};
    }
    return std::nullopt;
}

// -----------------------------------------------------------------------------
// Meld & Parlor Family Dispatch Table (GameId 24..27)
// -----------------------------------------------------------------------------

constexpr std::array<FamilyHandler, 4> kMeldSubHandlers{{
    {dealGinRummy, applyGinRummy, stepGinAi, legalGinRummy, hintGinRummy, noAutoComplete, noAutoStep},
    {dealCrazyEights, applyCrazyEights, stepCrazyEightsAi, legalCrazyEights, hintCrazyEights, noAutoComplete, noAutoStep},
    {dealGoFish, applyGoFish, stepGoFishAi, legalGoFish, hintGoFish, noAutoComplete, noAutoStep},
    {dealCribbage, applyCribbage, stepCribbageAi, legalCribbage, hintCribbage, noAutoComplete, noAutoStep},
}};

std::size_t meldIndex(GameId id) noexcept {
    const auto v = static_cast<std::size_t>(id);
    const auto base = static_cast<std::size_t>(GameId::GinRummy);
    return (v >= base && v < base + kMeldSubHandlers.size()) ? (v - base) : 0u;
}

void dispatchDeal(GameState& s, GameId id, std::uint32_t seed) {
    kMeldSubHandlers[meldIndex(id)].deal(s, id, seed);
}
bool dispatchApply(GameState& s, const Move& m, std::vector<GameEvent>& ev) {
    return kMeldSubHandlers[meldIndex(s.id)].apply(s, m, ev);
}
bool dispatchAi(GameState& s, std::vector<GameEvent>& ev) {
    return kMeldSubHandlers[meldIndex(s.id)].stepAi(s, ev);
}
std::vector<Move> dispatchLegal(const GameState& s) {
    return kMeldSubHandlers[meldIndex(s.id)].legal(s);
}
std::optional<Move> dispatchHint(const GameState& s) {
    return kMeldSubHandlers[meldIndex(s.id)].hint(s);
}

constexpr FamilyHandler kMeldHandler{
    dispatchDeal, dispatchApply, dispatchAi, dispatchLegal, dispatchHint, noAutoComplete, noAutoStep};

} // namespace

const FamilyHandler& meldHandler() noexcept { return kMeldHandler; }

} // namespace bc98
