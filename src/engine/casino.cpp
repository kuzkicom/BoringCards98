// SPDX-License-Identifier: GPL-3.0-only
#include "bc98/engine_families.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <string>

namespace bc98 {
namespace detail {

struct PokerStats {
    bool isFlush{false};
    bool isRoyal{false};
    bool isStraight{false};
    int maxCount{0};
    int pairs{0};
    bool hasHighPair{false};
};

bool isSequentialFive(const std::array<int, 5>& r) noexcept {
    for (std::size_t i = 1; i < 5; ++i) {
        if (r[i] != r[i - 1] + 1) return false;
    }
    return true;
}

bool isRoyalFive(const std::array<int, 5>& r) noexcept {
    static constexpr std::array<int, 5> kRoyal{1, 10, 11, 12, 13};
    return r == kRoyal;
}

PokerStats analyzePokerHand(const std::vector<Card>& cards) noexcept {
    PokerStats st{};
    std::array<int, 14> counts{};
    std::array<int, 5> ranks{};
    st.isFlush = true;
    const Suit s0 = cards[0].suit();
    for (std::size_t i = 0; i < 5; ++i) {
        counts[cards[i].rankValue()]++;
        ranks[i] = cards[i].rankValue();
        if (cards[i].suit() != s0) st.isFlush = false;
    }
    std::sort(ranks.begin(), ranks.end());
    st.isRoyal = isRoyalFive(ranks);
    st.isStraight = st.isRoyal || isSequentialFive(ranks);
    for (int r = 1; r <= 13; ++r) {
        const int c = counts[static_cast<std::size_t>(r)];
        st.maxCount = std::max(st.maxCount, c);
        if (c == 2) {
            ++st.pairs;
            st.hasHighPair = st.hasHighPair || (r == 1) || (r >= 11);
        }
    }
    return st;
}

std::pair<int, const char*> classifyPokerHigh(const PokerStats& st) noexcept {
    if (st.isFlush && st.isRoyal) return pokerAwards[0];
    if (st.isFlush && st.isStraight) return pokerAwards[1];
    if (st.maxCount == 4) return pokerAwards[2];
    if (st.maxCount == 3 && st.pairs == 1) return pokerAwards[3];
    if (st.isFlush) return pokerAwards[4];
    return {0, nullptr};
}

std::pair<int, const char*> classifyPokerStats(const PokerStats& st) noexcept {
    const auto high = classifyPokerHigh(st);
    if (high.second != nullptr) return high;
    if (st.isStraight) return pokerAwards[5];
    if (st.maxCount == 3) return pokerAwards[6];
    if (st.pairs == 2) return pokerAwards[7];
    if (st.hasHighPair) return pokerAwards[8];
    return {0, "No Qualifying Combination"};
}

int evaluateVideoPokerMultiplier(const std::vector<Card>& cards, const char** outName = nullptr) {
    if (cards.size() != 5) {
        if (outName) *outName = "Incomplete Hand";
        return 0;
    }
    const auto [mult, label] = classifyPokerStats(analyzePokerHand(cards));
    if (outName) *outName = label;
    return mult;
}

bool baccaratBankerShouldDraw(int bankerTotal, bool playerDrew, int playerThirdVal) noexcept {
    if (!playerDrew) return bankerTotal <= 5;
    if (bankerTotal < 0 || bankerTotal > 7 || playerThirdVal < 0 || playerThirdVal > 9) return false;
    static constexpr std::array<std::uint16_t, 8> kDrawMask{
        0x3FFu, // 0: always
        0x3FFu, // 1: always
        0x3FFu, // 2: always
        0x2FFu, // 3: all except 8
        0x0FCu, // 4: 2..7
        0x0F0u, // 5: 4..7
        0x0C0u, // 6: 6..7
        0x000u, // 7: never
    };
    return ((kDrawMask[static_cast<std::size_t>(bankerTotal)] >> static_cast<unsigned>(playerThirdVal)) & 1u) != 0u;
}

} // namespace detail

namespace {

// -----------------------------------------------------------------------------
// Common Casino Helpers
// -----------------------------------------------------------------------------

void resetCasinoState(GameState& s, GameId id, std::uint32_t seed, int bankroll, int bet) {
    s = GameState{};
    s.id = id;
    s.seed = seed;
    s.bankroll = bankroll;
    s.score = bankroll;
    s.currentBet = bet;
    s.roundNumber = 1;
    s.activeSeat = 0;
    s.outcome = GameOutcome::InProgress;
    s.rng = Rng(seed ? seed : 1u);
}

std::vector<Card> makeShuffledDeck(Rng& rng) {
    auto deck = makeStandardDeck(false, 0);
    rng.shuffle(deck);
    return deck;
}

Card moveTopCard(GameState& s, int srcPile, int dstPile, bool faceUp, std::vector<GameEvent>& ev) {
    Card c = s.piles[static_cast<std::size_t>(srcPile)].cards.back();
    s.piles[static_cast<std::size_t>(srcPile)].cards.pop_back();
    c.setFaceUp(faceUp);
    s.piles[static_cast<std::size_t>(dstPile)].cards.push_back(c);
    ev.push_back({GameEventKind::CardMoved, c.uid(), srcPile, dstPile,
                  s.piles[static_cast<std::size_t>(dstPile)].normX, 0, ""});
    return c;
}

void archivePile(GameState& s, int srcPile, int discardPile, std::vector<GameEvent>& ev) {
    auto& src = s.piles[static_cast<std::size_t>(srcPile)].cards;
    while (!src.empty()) {
        moveTopCard(s, srcPile, discardPile, false, ev);
    }
}

void recycleIfLow(GameState& s, int stockPile, int discardPile, std::size_t minCards,
                  std::vector<GameEvent>& ev) {
    auto& stock = s.piles[static_cast<std::size_t>(stockPile)].cards;
    if (stock.size() >= minCards) return;
    auto& discard = s.piles[static_cast<std::size_t>(discardPile)].cards;
    while (!discard.empty()) {
        Card c = discard.back();
        discard.pop_back();
        c.setFaceUp(false);
        stock.push_back(c);
    }
    s.rng.shuffle(stock);
    ev.push_back({GameEventKind::Shuffled, 255, discardPile, stockPile,
                  s.piles[static_cast<std::size_t>(stockPile)].normX, 0,
                  "Shoe reshuffled."});
}

void checkSessionOutcome(GameState& s, int startBankroll, int targetBankroll, int minBet,
                         int maxRounds, std::vector<GameEvent>& ev) {
    s.score = s.bankroll;
    if (s.bankroll < minBet) {
        s.outcome = GameOutcome::Lost;
        s.phaseLabel = "Bankroll Exhausted";
        s.statusNote += " Bankroll below minimum bet; session closed.";
        ev.push_back({GameEventKind::Defeat, 255, -1, -1, 0.5f, s.bankroll, s.statusNote});
        return;
    }
    if (s.bankroll >= targetBankroll) {
        s.outcome = GameOutcome::Won;
        s.phaseLabel = "Target Reached";
        s.statusNote += " Target bankroll reached. Session complete.";
        ev.push_back({GameEventKind::Victory, 255, -1, -1, 0.5f, s.bankroll, s.statusNote});
        ev.push_back({GameEventKind::StampApproved, 255, -1, -1, 0.5f, s.bankroll, "Deal Complete"});
        return;
    }
    if (s.roundNumber < maxRounds) return;
    if (s.bankroll > startBankroll) {
        s.outcome = GameOutcome::Won;
        s.phaseLabel = "Session Surplus";
        s.statusNote += " 12-round session ended ahead. Session complete.";
        ev.push_back({GameEventKind::Victory, 255, -1, -1, 0.5f, s.bankroll, s.statusNote});
        ev.push_back({GameEventKind::StampApproved, 255, -1, -1, 0.5f, s.bankroll, "Deal Complete"});
    } else if (s.bankroll < startBankroll) {
        s.outcome = GameOutcome::Lost;
        s.phaseLabel = "Session Deficit";
        s.statusNote += " 12-round session ended down.";
        ev.push_back({GameEventKind::Defeat, 255, -1, -1, 0.5f, s.bankroll, s.statusNote});
    } else {
        s.outcome = GameOutcome::Draw;
        s.phaseLabel = "Session Even";
        s.statusNote += " 12-round session ended even.";
        ev.push_back({GameEventKind::PhaseChanged, 255, -1, -1, 0.5f, s.bankroll, s.statusNote});
    }
}

bool noAiStep(GameState&, std::vector<GameEvent>&) { return false; }
bool noAutoComplete(const GameState&) { return false; }
bool noAutoStep(GameState&, std::vector<GameEvent>&) { return false; }

// -----------------------------------------------------------------------------
// GameId 16: Blackjack (21)
// -----------------------------------------------------------------------------

constexpr int kBjActHit = 1;
constexpr int kBjActStand = 2;
constexpr int kBjActDouble = 3;
constexpr int kBjActNewHand = 4;

struct BjTotal {
    int total{0};
    bool soft{false};
};

BjTotal evalBlackjackHand(const std::vector<Card>& cards) {
    int total = 0;
    int aces = 0;
    for (Card c : cards) {
        const int r = c.rankValue();
        if (r == 1) {
            total += 11;
            ++aces;
        } else {
            total += std::min(r, 10);
        }
    }
    while (total > 21 && aces > 0) {
        total -= 10;
        --aces;
    }
    return {total, aces > 0};
}

void refreshBlackjackActions(GameState& s) {
    const bool playing = (s.outcome == GameOutcome::InProgress && s.internalPhase == 0);
    const bool canDouble = playing && s.piles[2].cards.size() == 2 && s.bankroll >= s.currentBet;
    const bool canNew = (s.outcome == GameOutcome::InProgress && s.internalPhase == 1);
    s.actions = {
        {"hit", "Hit", kBjActHit, playing, playing},
        {"stand", "Stand", kBjActStand, playing, false},
        {"double", "Double Down", kBjActDouble, canDouble, false},
        {"new_hand", "New Hand", kBjActNewHand, canNew, canNew},
    };
}

void revealDealerHole(GameState& s, std::vector<GameEvent>& ev) {
    auto& d = s.piles[1].cards;
    for (Card& c : d) {
        if (!c.faceUp()) {
            c.setFaceUp(true);
            ev.push_back({GameEventKind::CardFlipped, c.uid(), 1, 1, s.piles[1].normX, 0, ""});
        }
    }
}

void settleBlackjackComparison(GameState& s, std::vector<GameEvent>& ev) {
    const int pTotal = evalBlackjackHand(s.piles[2].cards).total;
    const int dTotal = evalBlackjackHand(s.piles[1].cards).total;
    if (dTotal > 21 || pTotal > dTotal) {
        s.bankroll += s.currentBet * 2;
        s.statusNote = "You (" + std::to_string(pTotal) + ") beat Dealer (" +
                       std::to_string(dTotal) + "). Won +" + std::to_string(s.currentBet) + ".";
    } else if (pTotal == dTotal) {
        s.bankroll += s.currentBet;
        s.statusNote = "Push at " + std::to_string(pTotal) + ". Bet returned.";
    } else {
        s.statusNote = "Dealer (" + std::to_string(dTotal) + ") beats You (" +
                       std::to_string(pTotal) + "). Bet lost.";
    }
    s.internalPhase = 1;
    s.phaseLabel = "Hand Complete";
    checkSessionOutcome(s, 100, 200, 10, 12, ev);
    refreshBlackjackActions(s);
}

void resolveBlackjackDealer(GameState& s, std::vector<GameEvent>& ev) {
    revealDealerHole(s, ev);
    while (evalBlackjackHand(s.piles[1].cards).total < 17) {
        recycleIfLow(s, 0, 3, 1, ev);
        moveTopCard(s, 0, 1, true, ev);
    }
    settleBlackjackComparison(s, ev);
}

void settleBlackjackNatural(GameState& s, bool pNat, bool dNat, std::vector<GameEvent>& ev) {
    revealDealerHole(s, ev);
    if (pNat && dNat) {
        s.bankroll += s.currentBet;
        s.statusNote = "Both hold Natural 21. Push — bet returned.";
    } else if (pNat) {
        const int payout = s.currentBet + (s.currentBet * 3) / 2;
        s.bankroll += payout;
        s.statusNote = "Blackjack! Paid 3:2 (+" +
                       std::to_string((s.currentBet * 3) / 2) + ").";
    } else {
        s.statusNote = "Dealer has Blackjack. Bet lost.";
    }
    s.internalPhase = 1;
    s.phaseLabel = "Blackjack";
    checkSessionOutcome(s, 100, 200, 10, 12, ev);
    refreshBlackjackActions(s);
}

void startBlackjackHand(GameState& s, std::vector<GameEvent>& ev) {
    archivePile(s, 1, 3, ev);
    archivePile(s, 2, 3, ev);
    recycleIfLow(s, 0, 3, 12, ev);
    s.currentBet = std::min(10, s.bankroll);
    s.bankroll -= s.currentBet;
    s.score = s.bankroll;
    moveTopCard(s, 0, 2, true, ev);
    moveTopCard(s, 0, 1, true, ev);
    moveTopCard(s, 0, 2, true, ev);
    moveTopCard(s, 0, 1, false, ev);

    const BjTotal p = evalBlackjackHand(s.piles[2].cards);
    const BjTotal d = evalBlackjackHand(s.piles[1].cards);
    if (p.total == 21 || d.total == 21) {
        settleBlackjackNatural(s, p.total == 21, d.total == 21, ev);
        return;
    }
    s.internalPhase = 0;
    s.phaseLabel = "Your Turn";
    s.statusNote = "Round " + std::to_string(s.roundNumber) + ": Your total is " +
                   std::to_string(p.total) + (p.soft ? " (soft)" : "") +
                   ". Choose Hit, Stand, or Double Down.";
    refreshBlackjackActions(s);
}

void dealBlackjack(GameState& s, GameId id, std::uint32_t seed) {
    resetCasinoState(s, id, seed, 100, 10);
    s.piles = {
        {PileRole::Stock, PileFan::Stacked, 0.14f, 0.25f, 0.0f, 0.0f, makeShuffledDeck(s.rng), "Shoe", -1},
        {PileRole::DealerHand, PileFan::FanHorizontal, 0.50f, 0.25f, 0.06f, 0.0f, {}, "Dealer", 2},
        {PileRole::PlayerHand, PileFan::FanHorizontal, 0.50f, 0.72f, 0.06f, 0.0f, {}, "You", 0},
        {PileRole::Discard, PileFan::Stacked, 0.86f, 0.25f, 0.0f, 0.0f, {}, "Discard", -1},
    };
    std::vector<GameEvent> initEv;
    startBlackjackHand(s, initEv);
}

bool applyBlackjackHit(GameState& s, std::vector<GameEvent>& ev) {
    recycleIfLow(s, 0, 3, 1, ev);
    moveTopCard(s, 0, 2, true, ev);
    const BjTotal p = evalBlackjackHand(s.piles[2].cards);
    if (p.total > 21) {
        revealDealerHole(s, ev);
        s.internalPhase = 1;
        s.phaseLabel = "Bust";
        s.statusNote = "Bust at " + std::to_string(p.total) + ". Bet lost.";
        checkSessionOutcome(s, 100, 200, 10, 12, ev);
        refreshBlackjackActions(s);
        return true;
    }
    if (p.total == 21) {
        resolveBlackjackDealer(s, ev);
        return true;
    }
    s.statusNote = "Your total: " + std::to_string(p.total) + (p.soft ? " (soft)" : "") + ".";
    refreshBlackjackActions(s);
    return true;
}

bool applyBlackjackDouble(GameState& s, std::vector<GameEvent>& ev) {
    if (s.piles[2].cards.size() != 2 || s.bankroll < s.currentBet) return false;
    s.bankroll -= s.currentBet;
    s.currentBet *= 2;
    s.score = s.bankroll;
    recycleIfLow(s, 0, 3, 1, ev);
    moveTopCard(s, 0, 2, true, ev);
    const BjTotal p = evalBlackjackHand(s.piles[2].cards);
    if (p.total > 21) {
        revealDealerHole(s, ev);
        s.internalPhase = 1;
        s.phaseLabel = "Bust";
        s.statusNote = "Doubled hand busted at " + std::to_string(p.total) + ". Bet lost.";
        checkSessionOutcome(s, 100, 200, 10, 12, ev);
        refreshBlackjackActions(s);
        return true;
    }
    resolveBlackjackDealer(s, ev);
    return true;
}

bool applyBlackjackPlayAction(GameState& s, int code, std::vector<GameEvent>& ev) {
    if (code == kBjActHit) {
        ++s.moves;
        return applyBlackjackHit(s, ev);
    }
    if (code == kBjActStand) {
        ++s.moves;
        resolveBlackjackDealer(s, ev);
        return true;
    }
    if (code == kBjActDouble && applyBlackjackDouble(s, ev)) {
        ++s.moves;
        return true;
    }
    return false;
}

bool applyBlackjack(GameState& s, const Move& move, std::vector<GameEvent>& ev) {
    if (s.outcome != GameOutcome::InProgress || move.kind != Move::Kind::Action) return false;
    if (s.internalPhase == 0) return applyBlackjackPlayAction(s, move.actionCode, ev);
    if (s.internalPhase == 1 && move.actionCode == kBjActNewHand) {
        ++s.moves;
        ++s.roundNumber;
        startBlackjackHand(s, ev);
        ev.push_back({GameEventKind::Dealt, 255, 0, 2, 0.5f, s.roundNumber, "Next hand dealt."});
        return true;
    }
    return false;
}

std::vector<Move> legalBlackjack(const GameState& s) {
    std::vector<Move> out;
    if (s.outcome != GameOutcome::InProgress) return out;
    for (const auto& btn : s.actions) {
        if (btn.enabled) out.push_back({Move::Kind::Action, -1, -1, -1, btn.code});
    }
    return out;
}

int blackjackDealerUpValue(const GameState& s) noexcept {
    if (s.piles[1].cards.empty()) return 10;
    const int r = s.piles[1].cards[0].rankValue();
    if (r == 1) return 11;
    return std::min(r, 10);
}

bool blackjackShouldHit(BjTotal p, int dealerVal) noexcept {
    if (p.soft) return p.total <= 17;
    if (p.total <= 11) return true;
    return p.total <= 16 && dealerVal >= 7;
}

std::optional<Move> hintBlackjack(const GameState& s) {
    if (s.outcome != GameOutcome::InProgress) return std::nullopt;
    if (s.internalPhase == 1) return Move{Move::Kind::Action, -1, -1, -1, kBjActNewHand};
    const BjTotal p = evalBlackjackHand(s.piles[2].cards);
    const bool canDouble = (s.piles[2].cards.size() == 2 && s.bankroll >= s.currentBet);
    if (p.total == 11 && canDouble) return Move{Move::Kind::Action, -1, -1, -1, kBjActDouble};
    const int code = blackjackShouldHit(p, blackjackDealerUpValue(s)) ? kBjActHit : kBjActStand;
    return Move{Move::Kind::Action, -1, -1, -1, code};
}

// -----------------------------------------------------------------------------
// GameId 17: Video Poker (Jacks or Better)
// -----------------------------------------------------------------------------

constexpr int kVpActDraw = 1;
constexpr int kVpActNextHand = 2;

void refreshVideoPokerActions(GameState& s) {
    const bool holdPhase = (s.outcome == GameOutcome::InProgress && s.internalPhase == 0);
    const bool donePhase = (s.outcome == GameOutcome::InProgress && s.internalPhase == 1);
    s.actions = {
        {"draw", "Draw", kVpActDraw, holdPhase, holdPhase},
        {"next_hand", "Deal Next Hand", kVpActNextHand, donePhase, donePhase},
    };
}

void startVideoPokerHand(GameState& s, std::vector<GameEvent>& ev) {
    archivePile(s, 1, 2, ev);
    recycleIfLow(s, 0, 2, 52, ev);
    s.selected.fill(0);
    s.currentBet = std::min(5, s.bankroll);
    s.bankroll -= s.currentBet;
    s.score = s.bankroll;
    for (int i = 0; i < 5; ++i) moveTopCard(s, 0, 1, true, ev);
    s.internalPhase = 0;
    s.phaseLabel = "Hold Selection";
    s.statusNote = "Round " + std::to_string(s.roundNumber) +
                   ": Click cards to mark HOLD, then click Draw.";
    refreshVideoPokerActions(s);
}

void dealVideoPoker(GameState& s, GameId id, std::uint32_t seed) {
    resetCasinoState(s, id, seed, 100, 5);
    s.piles = {
        {PileRole::Stock, PileFan::Stacked, 0.14f, 0.28f, 0.0f, 0.0f, makeShuffledDeck(s.rng), "Deck", -1},
        {PileRole::PlayerHand, PileFan::FanHorizontal, 0.50f, 0.58f, 0.12f, 0.0f, {}, "Your Hand", 0},
        {PileRole::Discard, PileFan::Stacked, 0.86f, 0.28f, 0.0f, 0.0f, {}, "Discarded", -1},
    };
    std::vector<GameEvent> initEv;
    startVideoPokerHand(s, initEv);
}

bool applyVideoPokerDraw(GameState& s, std::vector<GameEvent>& ev) {
    auto& hand = s.piles[1].cards;
    auto& stock = s.piles[0].cards;
    auto& discard = s.piles[2].cards;
    for (std::size_t i = 0; i < hand.size(); ++i) {
        if (s.selected[hand[i].uid()] != 0) continue;
        Card oldCard = hand[i];
        oldCard.setFaceUp(false);
        discard.push_back(oldCard);
        ev.push_back({GameEventKind::CardMoved, oldCard.uid(), 1, 2, s.piles[2].normX, 0, ""});
        Card fresh = stock.back();
        stock.pop_back();
        fresh.setFaceUp(true);
        hand[i] = fresh;
        ev.push_back({GameEventKind::CardMoved, fresh.uid(), 0, 1, s.piles[1].normX, 0, ""});
    }
    s.selected.fill(0);

    const char* handName = "";
    const int mult = detail::evaluateVideoPokerMultiplier(hand, &handName);
    const int payout = mult * s.currentBet;
    s.bankroll += payout;
    s.internalPhase = 1;
    s.phaseLabel = "Hand Evaluated";
    if (mult > 0) {
        s.statusNote = std::string("Result: ") + handName + " (" + std::to_string(mult) +
                       "x). Won " + std::to_string(payout) + ".";
        ev.push_back({GameEventKind::FoundationDeposit, 255, 1, 1, 0.5f, payout, s.statusNote});
    } else {
        s.statusNote = "Result: No qualifying hand. Bet lost.";
    }
    checkSessionOutcome(s, 100, 250, 5, 12, ev);
    refreshVideoPokerActions(s);
    return true;
}

bool applyVideoPokerToggle(GameState& s, const Move& move, std::vector<GameEvent>& ev) {
    const auto sz = static_cast<int>(s.piles[1].cards.size());
    if (move.srcPile != 1 || move.cardIndex < 0 || move.cardIndex >= sz) return false;
    const Card c = s.piles[1].cards[static_cast<std::size_t>(move.cardIndex)];
    const std::uint8_t next = (s.selected[c.uid()] == 0u) ? 1u : 0u;
    s.selected[c.uid()] = next;
    ++s.moves;
    s.statusNote = (next ? "Marked HOLD: " : "Released HOLD: ") + c.formalName() + ".";
    ev.push_back({GameEventKind::PhaseChanged, c.uid(), 1, 1, s.piles[1].normX, next, s.statusNote});
    return true;
}

bool applyVideoPoker(GameState& s, const Move& move, std::vector<GameEvent>& ev) {
    if (s.outcome != GameOutcome::InProgress) return false;
    if (s.internalPhase == 0) {
        if (move.kind == Move::Kind::SelectCard || move.kind == Move::Kind::ClickPile) {
            return applyVideoPokerToggle(s, move, ev);
        }
        if (move.kind == Move::Kind::Action && move.actionCode == kVpActDraw) {
            ++s.moves;
            return applyVideoPokerDraw(s, ev);
        }
        return false;
    }
    if (move.kind == Move::Kind::Action && move.actionCode == kVpActNextHand) {
        ++s.moves;
        ++s.roundNumber;
        startVideoPokerHand(s, ev);
        ev.push_back({GameEventKind::Dealt, 255, 0, 1, 0.5f, s.roundNumber, "Next hand dealt."});
        return true;
    }
    return false;
}

std::vector<Move> legalVideoPoker(const GameState& s) {
    std::vector<Move> out;
    if (s.outcome != GameOutcome::InProgress) return out;
    if (s.internalPhase == 0) {
        out.push_back({Move::Kind::Action, -1, -1, -1, kVpActDraw});
        for (int i = 0; i < static_cast<int>(s.piles[1].cards.size()); ++i) {
            out.push_back({Move::Kind::SelectCard, 1, i, -1, 0});
        }
    } else {
        out.push_back({Move::Kind::Action, -1, -1, -1, kVpActNextHand});
    }
    return out;
}

std::array<bool, 5> recommendedPokerHolds(const std::vector<Card>& hand) {
    std::array<bool, 5> keep{};
    if (hand.size() != 5) return keep;
    if (detail::evaluateVideoPokerMultiplier(hand) >= 4) {
        keep.fill(true);
        return keep;
    }
    std::array<int, 14> counts{};
    for (Card c : hand) counts[c.rankValue()]++;
    bool anyPairPlus = false;
    for (std::size_t i = 0; i < 5; ++i) {
        if (counts[hand[i].rankValue()] >= 2) {
            keep[i] = true;
            anyPairPlus = true;
        }
    }
    if (anyPairPlus) return keep;
    for (std::size_t i = 0; i < 5; ++i) {
        const int r = hand[i].rankValue();
        if (r == 1 || r >= 11) keep[i] = true;
    }
    return keep;
}

std::optional<Move> hintVideoPoker(const GameState& s) {
    if (s.outcome != GameOutcome::InProgress) return std::nullopt;
    if (s.internalPhase == 1) return Move{Move::Kind::Action, -1, -1, -1, kVpActNextHand};
    const auto keep = recommendedPokerHolds(s.piles[1].cards);
    for (std::size_t i = 0; i < s.piles[1].cards.size(); ++i) {
        const bool isHeld = s.selected[s.piles[1].cards[i].uid()] != 0;
        if (isHeld != keep[i]) return Move{Move::Kind::SelectCard, 1, static_cast<int>(i), -1, 0};
    }
    return Move{Move::Kind::Action, -1, -1, -1, kVpActDraw};
}

// -----------------------------------------------------------------------------
// GameId 18: Baccarat (Punto Banco)
// -----------------------------------------------------------------------------

constexpr int kBacBetPlayer = 1;
constexpr int kBacBetBanker = 2;
constexpr int kBacBetTie = 3;

int baccaratCardVal(Card c) noexcept {
    const int r = c.rankValue();
    return (r >= 10) ? 0 : r;
}

int baccaratHandTotal(const std::vector<Card>& cards) noexcept {
    int sum = 0;
    for (Card c : cards) sum += baccaratCardVal(c);
    return sum % 10;
}

void refreshBaccaratActions(GameState& s) {
    const bool active = (s.outcome == GameOutcome::InProgress);
    s.actions = {
        {"bet_player", "Bet Player (1:1)", kBacBetPlayer, active, false},
        {"bet_banker", "Bet Banker (0.95:1)", kBacBetBanker, active, active},
        {"bet_tie", "Bet Tie (8:1)", kBacBetTie, active, false},
    };
}

void dealBaccarat(GameState& s, GameId id, std::uint32_t seed) {
    resetCasinoState(s, id, seed, 200, 20);
    s.piles = {
        {PileRole::Stock, PileFan::Stacked, 0.14f, 0.25f, 0.0f, 0.0f, makeShuffledDeck(s.rng), "Shoe", -1},
        {PileRole::PlayerHand, PileFan::FanHorizontal, 0.35f, 0.58f, 0.065f, 0.0f, {}, "Player (Punto)", 0},
        {PileRole::DealerHand, PileFan::FanHorizontal, 0.67f, 0.58f, 0.065f, 0.0f, {}, "Banker (Banco)", 2},
        {PileRole::Discard, PileFan::Stacked, 0.86f, 0.25f, 0.0f, 0.0f, {}, "Discard", -1},
    };
    s.phaseLabel = "Place Bet";
    s.statusNote = "Bet Player, Banker, or Tie for the next Baccarat hand.";
    refreshBaccaratActions(s);
}

void settleBaccaratCoup(GameState& s, int betCode, int pTotal, int bTotal, std::vector<GameEvent>& ev) {
    const std::string scores = "Player " + std::to_string(pTotal) + " vs Banker " + std::to_string(bTotal) + ". ";
    if (pTotal > bTotal) {
        if (betCode == kBacBetPlayer) {
            s.bankroll += s.currentBet * 2;
            s.statusNote = scores + "Player wins; won +" + std::to_string(s.currentBet) + ".";
        } else {
            s.statusNote = scores + "Player wins; bet lost.";
        }
    } else if (bTotal > pTotal) {
        if (betCode == kBacBetBanker) {
            const int profit = (s.currentBet * 19) / 20;
            s.bankroll += s.currentBet + profit;
            s.statusNote = scores + "Banker wins; won +" + std::to_string(profit) + " (5% commission).";
        } else {
            s.statusNote = scores + "Banker wins; bet lost.";
        }
    } else {
        if (betCode == kBacBetTie) {
            s.bankroll += s.currentBet * 9;
            s.statusNote = scores + "Tie! Paid 8:1 (+" + std::to_string(s.currentBet * 8) + ").";
        } else {
            s.bankroll += s.currentBet;
            s.statusNote = scores + "Tie; Player/Banker bet pushed.";
        }
    }
    s.phaseLabel = "Hand Settled";
    checkSessionOutcome(s, 200, 400, 20, 12, ev);
    if (s.outcome == GameOutcome::InProgress) ++s.roundNumber;
    refreshBaccaratActions(s);
}

bool applyBaccarat(GameState& s, const Move& move, std::vector<GameEvent>& ev) {
    if (s.outcome != GameOutcome::InProgress || move.kind != Move::Kind::Action) return false;
    if (move.actionCode < kBacBetPlayer || move.actionCode > kBacBetTie) return false;

    ++s.moves;
    archivePile(s, 1, 3, ev);
    archivePile(s, 2, 3, ev);
    recycleIfLow(s, 0, 3, 12, ev);
    s.currentBet = std::min(20, s.bankroll);
    s.bankroll -= s.currentBet;

    moveTopCard(s, 0, 1, true, ev);
    moveTopCard(s, 0, 2, true, ev);
    moveTopCard(s, 0, 1, true, ev);
    moveTopCard(s, 0, 2, true, ev);

    int pTotal = baccaratHandTotal(s.piles[1].cards);
    int bTotal = baccaratHandTotal(s.piles[2].cards);
    if (pTotal < 8 && bTotal < 8) {
        bool pDrew = false;
        int pThirdVal = 0;
        if (pTotal <= 5) {
            const Card c3 = moveTopCard(s, 0, 1, true, ev);
            pDrew = true;
            pThirdVal = baccaratCardVal(c3);
            pTotal = baccaratHandTotal(s.piles[1].cards);
        }
        if (detail::baccaratBankerShouldDraw(bTotal, pDrew, pThirdVal)) {
            moveTopCard(s, 0, 2, true, ev);
            bTotal = baccaratHandTotal(s.piles[2].cards);
        }
    }
    settleBaccaratCoup(s, move.actionCode, pTotal, bTotal, ev);
    return true;
}

std::vector<Move> legalBaccarat(const GameState& s) {
    std::vector<Move> out;
    if (s.outcome != GameOutcome::InProgress) return out;
    out.push_back({Move::Kind::Action, -1, -1, -1, kBacBetPlayer});
    out.push_back({Move::Kind::Action, -1, -1, -1, kBacBetBanker});
    out.push_back({Move::Kind::Action, -1, -1, -1, kBacBetTie});
    return out;
}

std::optional<Move> hintBaccarat(const GameState& s) {
    if (s.outcome != GameOutcome::InProgress) return std::nullopt;
    return Move{Move::Kind::Action, -1, -1, -1, kBacBetBanker};
}

// -----------------------------------------------------------------------------
// GameId 19: Casino War
// -----------------------------------------------------------------------------

constexpr int kWarActDeal = 1;
constexpr int kWarActEscalate = 2;
constexpr int kWarActSurrender = 3;

int aceHighRank(Card c) noexcept {
    const int r = c.rankValue();
    return (r == 1) ? 14 : r;
}

void refreshCasinoWarActions(GameState& s) {
    const bool ready = (s.outcome == GameOutcome::InProgress && s.internalPhase == 0);
    const bool inWar = (s.outcome == GameOutcome::InProgress && s.internalPhase == 1);
    const bool canEscalate = inWar && s.bankroll >= s.currentBet;
    s.actions = {
        {"deal", "Deal", kWarActDeal, ready, ready},
        {"war", "Go to War", kWarActEscalate, canEscalate, canEscalate},
        {"surrender", "Surrender (50%)", kWarActSurrender, inWar, inWar && !canEscalate},
    };
}

void dealCasinoWar(GameState& s, GameId id, std::uint32_t seed) {
    resetCasinoState(s, id, seed, 100, 10);
    s.piles = {
        {PileRole::Stock, PileFan::Stacked, 0.14f, 0.50f, 0.0f, 0.0f, makeShuffledDeck(s.rng), "Shoe", -1},
        {PileRole::DealerHand, PileFan::FanHorizontal, 0.50f, 0.28f, 0.07f, 0.0f, {}, "Dealer", 2},
        {PileRole::PlayerHand, PileFan::FanHorizontal, 0.50f, 0.72f, 0.07f, 0.0f, {}, "You", 0},
        {PileRole::Discard, PileFan::Stacked, 0.86f, 0.50f, 0.0f, 0.0f, {}, "Discard", -1},
    };
    s.internalPhase = 0;
    s.phaseLabel = "Ready to Deal";
    s.statusNote = "Click Deal to draw one card each against the dealer.";
    refreshCasinoWarActions(s);
}

bool applyWarDeal(GameState& s, std::vector<GameEvent>& ev) {
    archivePile(s, 1, 3, ev);
    archivePile(s, 2, 3, ev);
    recycleIfLow(s, 0, 3, 12, ev);
    s.currentBet = std::min(10, s.bankroll);
    s.bankroll -= s.currentBet;

    const Card pCard = moveTopCard(s, 0, 2, true, ev);
    const Card dCard = moveTopCard(s, 0, 1, true, ev);
    const int pRank = aceHighRank(pCard);
    const int dRank = aceHighRank(dCard);
    if (pRank > dRank) {
        s.bankroll += s.currentBet * 2;
        s.statusNote = pCard.shortName() + " beats " + dCard.shortName() + ". Won +" +
                       std::to_string(s.currentBet) + ".";
        s.phaseLabel = "Round Won";
        checkSessionOutcome(s, 100, 200, 10, 12, ev);
        if (s.outcome == GameOutcome::InProgress) ++s.roundNumber;
    } else if (pRank < dRank) {
        s.statusNote = dCard.shortName() + " beats " + pCard.shortName() + ". Bet lost.";
        s.phaseLabel = "Round Lost";
        checkSessionOutcome(s, 100, 200, 10, 12, ev);
        if (s.outcome == GameOutcome::InProgress) ++s.roundNumber;
    } else {
        s.internalPhase = 1;
        s.phaseLabel = "Tie — War?";
        s.statusNote = "Tie (" + pCard.shortName() + " vs " + dCard.shortName() +
                       "). Go to War or Surrender half your bet.";
        ev.push_back({GameEventKind::PhaseChanged, 255, -1, -1, 0.5f, 0, s.statusNote});
    }
    s.score = s.bankroll;
    refreshCasinoWarActions(s);
    return true;
}

bool applyWarEscalate(GameState& s, std::vector<GameEvent>& ev) {
    if (s.bankroll < s.currentBet) return false;
    s.bankroll -= s.currentBet;
    recycleIfLow(s, 0, 3, 5, ev);
    for (int i = 0; i < 3; ++i) moveTopCard(s, 0, 3, false, ev);
    const Card pWar = moveTopCard(s, 0, 2, true, ev);
    const Card dWar = moveTopCard(s, 0, 1, true, ev);
    const int pRank = aceHighRank(pWar);
    const int dRank = aceHighRank(dWar);

    if (pRank > dRank) {
        s.bankroll += s.currentBet * 3;
        s.statusNote = "War resolved: " + pWar.shortName() + " beats " + dWar.shortName() +
                       " (3 cards burned). Net +" + std::to_string(s.currentBet) + ".";
    } else if (pRank == dRank) {
        s.bankroll += s.currentBet * 4;
        s.statusNote = "War double-tie bonus (" + pWar.shortName() + ")! Net +" +
                       std::to_string(s.currentBet * 2) + ".";
    } else {
        s.statusNote = "War lost: " + dWar.shortName() + " defeats " + pWar.shortName() +
                       ". Both wagers forfeited.";
    }
    s.internalPhase = 0;
    s.phaseLabel = "War Concluded";
    checkSessionOutcome(s, 100, 200, 10, 12, ev);
    if (s.outcome == GameOutcome::InProgress) ++s.roundNumber;
    refreshCasinoWarActions(s);
    return true;
}

bool applyWarSurrender(GameState& s, std::vector<GameEvent>& ev) {
    const int refund = s.currentBet / 2;
    s.bankroll += refund;
    s.internalPhase = 0;
    s.phaseLabel = "Surrendered";
    s.statusNote = "Surrendered the tie. Refunded 50% (" + std::to_string(refund) + ").";
    checkSessionOutcome(s, 100, 200, 10, 12, ev);
    if (s.outcome == GameOutcome::InProgress) ++s.roundNumber;
    refreshCasinoWarActions(s);
    return true;
}

bool applyCasinoWar(GameState& s, const Move& move, std::vector<GameEvent>& ev) {
    if (s.outcome != GameOutcome::InProgress || move.kind != Move::Kind::Action) return false;
    if (s.internalPhase == 0 && move.actionCode == kWarActDeal) {
        ++s.moves;
        return applyWarDeal(s, ev);
    }
    if (s.internalPhase == 1 && move.actionCode == kWarActEscalate) {
        if (!applyWarEscalate(s, ev)) return false;
        ++s.moves;
        return true;
    }
    if (s.internalPhase == 1 && move.actionCode == kWarActSurrender) {
        ++s.moves;
        return applyWarSurrender(s, ev);
    }
    return false;
}

std::vector<Move> legalCasinoWar(const GameState& s) {
    std::vector<Move> out;
    if (s.outcome != GameOutcome::InProgress) return out;
    for (const auto& btn : s.actions) {
        if (btn.enabled) out.push_back({Move::Kind::Action, -1, -1, -1, btn.code});
    }
    return out;
}

std::optional<Move> hintCasinoWar(const GameState& s) {
    if (s.outcome != GameOutcome::InProgress) return std::nullopt;
    if (s.internalPhase == 0) return Move{Move::Kind::Action, -1, -1, -1, kWarActDeal};
    const int code = (s.bankroll >= s.currentBet) ? kWarActEscalate : kWarActSurrender;
    return Move{Move::Kind::Action, -1, -1, -1, code};
}

// -----------------------------------------------------------------------------
// Casino Family Dispatch Table (GameId 16..19)
// -----------------------------------------------------------------------------

constexpr std::array<FamilyHandler, 4> kCasinoSubHandlers{{
    {dealBlackjack, applyBlackjack, noAiStep, legalBlackjack, hintBlackjack, noAutoComplete, noAutoStep},
    {dealVideoPoker, applyVideoPoker, noAiStep, legalVideoPoker, hintVideoPoker, noAutoComplete, noAutoStep},
    {dealBaccarat, applyBaccarat, noAiStep, legalBaccarat, hintBaccarat, noAutoComplete, noAutoStep},
    {dealCasinoWar, applyCasinoWar, noAiStep, legalCasinoWar, hintCasinoWar, noAutoComplete, noAutoStep},
}};

std::size_t casinoIndex(GameId id) noexcept {
    const auto v = static_cast<std::size_t>(id);
    const auto base = static_cast<std::size_t>(GameId::Blackjack);
    return (v >= base && v < base + kCasinoSubHandlers.size()) ? (v - base) : 0u;
}

void dispatchDeal(GameState& s, GameId id, std::uint32_t seed) {
    kCasinoSubHandlers[casinoIndex(id)].deal(s, id, seed);
}
bool dispatchApply(GameState& s, const Move& m, std::vector<GameEvent>& ev) {
    return kCasinoSubHandlers[casinoIndex(s.id)].apply(s, m, ev);
}
bool dispatchAi(GameState& s, std::vector<GameEvent>& ev) {
    return kCasinoSubHandlers[casinoIndex(s.id)].stepAi(s, ev);
}
std::vector<Move> dispatchLegal(const GameState& s) {
    return kCasinoSubHandlers[casinoIndex(s.id)].legal(s);
}
std::optional<Move> dispatchHint(const GameState& s) {
    return kCasinoSubHandlers[casinoIndex(s.id)].hint(s);
}

constexpr FamilyHandler kCasinoHandler{
    dispatchDeal, dispatchApply, dispatchAi, dispatchLegal, dispatchHint, noAutoComplete, noAutoStep};

} // namespace

std::string visibleHandValue(GameId id, const Pile& hand) {
    std::vector<Card> visible;
    for (auto card : hand.cards) if (card.faceUp()) visible.push_back(card);
    if (visible.empty()) return {};
    if (id == GameId::Blackjack) {
        const auto [points, soft] = evalBlackjackHand(visible);
        const bool partial = visible.size() < hand.cards.size();
        if (points == 21 && visible.size() == 2 && !partial) return "Blackjack";
        return (soft && !partial ? "Soft " : "") + std::to_string(points) + (partial ? " showing" : "");
    }
    if (id == GameId::Baccarat) return std::to_string(baccaratHandTotal(visible));
    if (id == GameId::VideoPoker) {
        const char* label = nullptr;
        if (detail::evaluateVideoPokerMultiplier(visible, &label) > 0) return label;
    }
    return {};
}

const FamilyHandler& casinoHandler() noexcept { return kCasinoHandler; }

} // namespace bc98
