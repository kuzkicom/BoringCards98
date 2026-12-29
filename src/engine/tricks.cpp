// SPDX-License-Identifier: GPL-3.0-only
#include "bc98/engine_families.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <string>

namespace bc98 {
namespace detail {

Suit euchreSameColor(Suit s) noexcept {
    if (s == Suit::Spades) return Suit::Clubs;
    if (s == Suit::Clubs) return Suit::Spades;
    if (s == Suit::Hearts) return Suit::Diamonds;
    return Suit::Hearts;
}

Suit euchreEffectiveSuit(Card c, Suit trump) noexcept {
    if (c.rank() == Rank::Jack && c.suit() == euchreSameColor(trump)) {
        return trump;
    }
    return c.suit();
}

int euchreCardStrength(Card c, Suit trump, Suit leadSuit) noexcept {
    if (c.rank() == Rank::Jack && c.suit() == trump) return 100;
    if (c.rank() == Rank::Jack && c.suit() == euchreSameColor(trump)) return 99;
    const int aceHigh = (c.rankValue() == 1) ? 14 : static_cast<int>(c.rankValue());
    if (c.suit() == trump) return 84 + aceHigh; // A=98, K=97, Q=96, 10=94, 9=93
    if (c.suit() == leadSuit) return 6 + aceHigh; // A=20, K=19, Q=18, J=17, 10=16, 9=15
    return 0;
}

} // namespace detail

namespace {

// -----------------------------------------------------------------------------
// Common 4-Seat Trick-Taking Helpers
// -----------------------------------------------------------------------------

int aceHighRank(Card c) noexcept {
    const int r = c.rankValue();
    return (r == 1) ? 14 : r;
}

const char* suitLabel(Suit s) noexcept {
    static constexpr std::array<const char*, 4> kNames{"Spades", "Hearts", "Clubs", "Diamonds"};
    return kNames[static_cast<std::size_t>(s) & 3u];
}

void sortHandCards(std::vector<Card>& cards) {
    std::sort(cards.begin(), cards.end(), [](Card a, Card b) {
        if (a.suit() != b.suit()) return static_cast<int>(a.suit()) < static_cast<int>(b.suit());
        return aceHighRank(a) < aceHighRank(b);
    });
}

void setupFourSeatPiles(GameState& s, bool includeStock, const char* stockLabel) {
    s.piles = {
        {PileRole::HandSouth, PileFan::FanHorizontal, 0.50f, 0.84f, 0.048f, 0.0f, {}, "Operator (You)", 0},
        {PileRole::HandWest, PileFan::FanVertical, 0.09f, 0.48f, 0.0f, 0.022f, {}, "Gary (Accounting)", 1},
        {PileRole::HandNorth, PileFan::FanHorizontal, 0.50f, 0.12f, 0.026f, 0.0f, {}, "Brenda (Compliance)", 2},
        {PileRole::HandEast, PileFan::FanVertical, 0.91f, 0.48f, 0.0f, 0.022f, {}, "Carl (Facilities)", 3},
        {PileRole::TrickCenter, PileFan::Stacked, 0.50f, 0.59f, 0.0f, 0.0f, {}, "South", 0},
        {PileRole::TrickCenter, PileFan::Stacked, 0.38f, 0.48f, 0.0f, 0.0f, {}, "West", 1},
        {PileRole::TrickCenter, PileFan::Stacked, 0.50f, 0.37f, 0.0f, 0.0f, {}, "North", 2},
        {PileRole::TrickCenter, PileFan::Stacked, 0.62f, 0.48f, 0.0f, 0.0f, {}, "East", 3},
        {PileRole::Discard, PileFan::Stacked, 0.85f, 0.84f, 0.0f, 0.0f, {}, "Completed Tricks", -1},
    };
    if (includeStock) {
        s.piles.push_back(
            {PileRole::Stock, PileFan::Stacked, 0.20f, 0.24f, 0.0f, 0.0f, {}, stockLabel, -1});
    }
}

void resetTrickState(GameState& s, GameId id, std::uint32_t seed, bool hasStock, const char* stockLabel) {
    s = GameState{};
    s.id = id;
    s.seed = seed;
    s.roundNumber = 1;
    s.activeSeat = 0;
    s.outcome = GameOutcome::InProgress;
    s.rng = Rng(seed ? seed : 1u);
    setupFourSeatPiles(s, hasStock, stockLabel);
}

std::vector<Card> gatherAllCards(GameState& s) {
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

int trickCount(const GameState& s) noexcept {
    int count = 0;
    for (int i = 4; i < 8; ++i) {
        if (!s.piles[static_cast<std::size_t>(i)].cards.empty()) ++count;
    }
    return count;
}

int extractSouthPlayIndex(const Move& m, std::size_t handSize) noexcept {
    if (m.srcPile != 0 || m.cardIndex < 0 || static_cast<std::size_t>(m.cardIndex) >= handSize) {
        return -1;
    }
    if (m.kind == Move::Kind::SelectCard || m.kind == Move::Kind::ClickPile) return m.cardIndex;
    if (m.kind == Move::Kind::Transfer && m.dstPile >= 4 && m.dstPile <= 7) return m.cardIndex;
    return -1;
}

Card playCardFromSeat(GameState& s, int seat, int idx, std::vector<GameEvent>& ev) {
    auto& hand = s.piles[static_cast<std::size_t>(seat)].cards;
    Card c = hand[static_cast<std::size_t>(idx)];
    hand.erase(hand.begin() + idx);
    c.setFaceUp(true);
    const int dst = 4 + seat;
    s.piles[static_cast<std::size_t>(dst)].cards.push_back(c);
    ev.push_back({GameEventKind::CardMoved, c.uid(), seat, dst,
                  s.piles[static_cast<std::size_t>(dst)].normX, seat, ""});
    return c;
}

void sweepTrickToArchive(GameState& s, std::vector<GameEvent>& ev) {
    for (int seat = 0; seat < 4; ++seat) {
        auto& slot = s.piles[static_cast<std::size_t>(4 + seat)].cards;
        while (!slot.empty()) {
            Card c = slot.back();
            slot.pop_back();
            c.setFaceUp(false);
            s.piles[8].cards.push_back(c);
            ev.push_back({GameEventKind::CardMoved, c.uid(), 4 + seat, 8, s.piles[8].normX, 0, ""});
        }
    }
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

bool handHasSuit(const std::vector<Card>& hand, Suit suit) noexcept {
    return std::any_of(hand.begin(), hand.end(), [suit](Card c) { return c.suit() == suit; });
}

bool noAutoComplete(const GameState&) { return false; }
bool noAutoStep(GameState&, std::vector<GameEvent>&) { return false; }

// -----------------------------------------------------------------------------
// GameId 20: Hearts
// -----------------------------------------------------------------------------

constexpr int kHeartsPhasePass = 0;
constexpr int kHeartsPhasePlay = 1;
constexpr int kHeartsPhaseSweep = 2;
constexpr int kHeartsPhaseRoundOver = 3;

constexpr int kHeartsActConfirmPass = 1;
constexpr int kHeartsActNextRound = 10;

bool isHeartsPenaltyCard(Card c) noexcept {
    return c.suit() == Suit::Hearts || (c.suit() == Suit::Spades && c.rank() == Rank::Queen);
}

int heartsCardPenalty(Card c) noexcept {
    if (c.suit() == Suit::Hearts) return 1;
    if (c.suit() == Suit::Spades && c.rank() == Rank::Queen) return 13;
    return 0;
}

int countSelectedInPile(const GameState& s, int pileIdx) noexcept {
    int count = 0;
    for (Card c : s.piles[static_cast<std::size_t>(pileIdx)].cards) {
        if (s.selected[c.uid()] != 0) ++count;
    }
    return count;
}

int heartsPassTarget(int seat, int roundNumber) noexcept {
    const int mode = roundNumber % 4;
    if (mode == 1) return (seat + 1) % 4;
    if (mode == 2) return (seat + 3) % 4;
    if (mode == 3) return (seat + 2) % 4;
    return seat;
}

const char* heartsPassLabel(int roundNumber) noexcept {
    const int mode = roundNumber % 4;
    if (mode == 1) return "Left to Gary";
    if (mode == 2) return "Right to Carl";
    if (mode == 3) return "Across to Brenda";
    return "Hold (No Pass)";
}

int findTwoOfClubsSeat(const GameState& s) noexcept {
    const Card twoClubs = Card::make(Suit::Clubs, Rank::Two);
    for (int seat = 0; seat < 4; ++seat) {
        for (Card c : s.piles[static_cast<std::size_t>(seat)].cards) {
            if (c.sameIdentity(twoClubs)) return seat;
        }
    }
    return 0;
}

void refreshHeartsActions(GameState& s) {
    s.actions.clear();
    if (s.outcome != GameOutcome::InProgress) return;
    if (s.internalPhase == kHeartsPhasePass) {
        const int picked = countSelectedInPile(s, 0);
        s.actions.push_back({"confirm_pass", "Confirm Pass (3)", kHeartsActConfirmPass,
                             picked == 3, picked == 3});
    } else if (s.internalPhase == kHeartsPhaseRoundOver) {
        s.actions.push_back({"next_round", "Deal Next Hand", kHeartsActNextRound, true, true});
    }
}

void beginHeartsPlay(GameState& s) {
    s.internalPhase = kHeartsPhasePlay;
    s.activeSeat = findTwoOfClubsSeat(s);
    s.extra[4] = s.activeSeat;
    s.extra[5] = static_cast<int>(Suit::Clubs);
    s.extra[6] = 0; // heartsBroken
    s.extra[7] = 0; // tricksPlayed
    s.aiTurnPending = (s.activeSeat != 0);
    s.phaseLabel = "Trick Play";
    s.statusNote = s.seatNames[static_cast<std::size_t>(s.activeSeat)] +
                   " holds 2 of Clubs and leads Trick 1.";
    refreshHeartsActions(s);
}

void startHeartsRound(GameState& s, std::vector<Card> deck) {
    s.rng.shuffle(deck);
    for (int i = 0; i < 52; ++i) {
        const int seat = i % 4;
        Card c = deck[static_cast<std::size_t>(i)];
        c.setFaceUp(seat == 0);
        s.piles[static_cast<std::size_t>(seat)].cards.push_back(c);
    }
    sortHandCards(s.piles[0].cards);
    s.selected.fill(0);
    s.seatTricks.fill(0);
    s.extra.fill(0);
    s.hasTrump = false;

    if (s.roundNumber % 4 == 0) {
        beginHeartsPlay(s);
        return;
    }
    s.internalPhase = kHeartsPhasePass;
    s.activeSeat = 0;
    s.aiTurnPending = false;
    s.phaseLabel = std::string("Pass 3 (") + heartsPassLabel(s.roundNumber) + ")";
    s.statusNote = "Round " + std::to_string(s.roundNumber) +
                   ": Select 3 cards to transfer (" + heartsPassLabel(s.roundNumber) + "), then Confirm Pass.";
    refreshHeartsActions(s);
}

void dealHearts(GameState& s, GameId id, std::uint32_t seed) {
    resetTrickState(s, id, seed, false, "");
    startHeartsRound(s, makeStandardDeck(false, 0));
}

int heartsDangerScore(Card c) noexcept {
    if (c.suit() == Suit::Spades && c.rank() == Rank::Queen) return 100;
    if (c.suit() == Suit::Spades && aceHighRank(c) >= 13) return 85 + aceHighRank(c);
    if (c.suit() == Suit::Hearts) return 50 + aceHighRank(c);
    return aceHighRank(c);
}

std::vector<int> pickAiPassIndices(const std::vector<Card>& hand) {
    std::vector<int> indices(hand.size());
    for (std::size_t i = 0; i < hand.size(); ++i) indices[i] = static_cast<int>(i);
    std::sort(indices.begin(), indices.end(), [&](int a, int b) {
        return heartsDangerScore(hand[static_cast<std::size_t>(a)]) >
               heartsDangerScore(hand[static_cast<std::size_t>(b)]);
    });
    if (indices.size() > 3) indices.resize(3);
    return indices;
}

void executeHeartsPass(GameState& s, std::vector<GameEvent>& ev) {
    std::array<std::vector<Card>, 4> outgoing{};
    for (int seat = 0; seat < 4; ++seat) {
        auto& hand = s.piles[static_cast<std::size_t>(seat)].cards;
        std::vector<int> chosen;
        if (seat == 0) {
            for (std::size_t i = 0; i < hand.size(); ++i) {
                if (s.selected[hand[i].uid()] != 0) chosen.push_back(static_cast<int>(i));
            }
        } else {
            chosen = pickAiPassIndices(hand);
        }
        std::sort(chosen.rbegin(), chosen.rend());
        for (int idx : chosen) {
            outgoing[static_cast<std::size_t>(seat)].push_back(hand[static_cast<std::size_t>(idx)]);
            hand.erase(hand.begin() + idx);
        }
    }
    for (int seat = 0; seat < 4; ++seat) {
        const int dst = heartsPassTarget(seat, s.roundNumber);
        for (Card c : outgoing[static_cast<std::size_t>(seat)]) {
            c.setFaceUp(dst == 0);
            s.piles[static_cast<std::size_t>(dst)].cards.push_back(c);
            ev.push_back({GameEventKind::CardMoved, c.uid(), seat, dst,
                          s.piles[static_cast<std::size_t>(dst)].normX, dst, ""});
        }
    }
    s.selected.fill(0);
    sortHandCards(s.piles[0].cards);
    beginHeartsPlay(s);
}

bool allCardsAreHearts(const std::vector<Card>& hand) noexcept {
    return std::all_of(hand.begin(), hand.end(), [](Card c) { return c.suit() == Suit::Hearts; });
}

bool allCardsArePenalty(const std::vector<Card>& hand) noexcept {
    return std::all_of(hand.begin(), hand.end(), isHeartsPenaltyCard);
}

bool isLegalHeartsPlay(const GameState& s, const std::vector<Card>& hand, Card c) noexcept {
    const int played = trickCount(s);
    const int trickIdx = s.extra[7];
    if (played == 0) {
        if (trickIdx == 0) return c.sameIdentity(Card::make(Suit::Clubs, Rank::Two));
        if (c.suit() == Suit::Hearts && s.extra[6] == 0 && !allCardsAreHearts(hand)) return false;
        return true;
    }
    const Suit leadSuit = static_cast<Suit>(s.extra[5]);
    if (handHasSuit(hand, leadSuit)) return c.suit() == leadSuit;
    if (trickIdx == 0 && isHeartsPenaltyCard(c) && !allCardsArePenalty(hand)) return false;
    return true;
}

std::vector<int> legalHeartsIndices(const GameState& s, const std::vector<Card>& hand) {
    std::vector<int> out;
    for (std::size_t i = 0; i < hand.size(); ++i) {
        if (isLegalHeartsPlay(s, hand, hand[i])) out.push_back(static_cast<int>(i));
    }
    return out;
}

int heartsTrickWinner(const GameState& s) noexcept {
    const Suit lead = static_cast<Suit>(s.extra[5]);
    int winner = s.extra[4];
    int bestRank = -1;
    for (int seat = 0; seat < 4; ++seat) {
        const auto& slot = s.piles[static_cast<std::size_t>(4 + seat)].cards;
        if (slot.empty() || slot[0].suit() != lead) continue;
        const int r = aceHighRank(slot[0]);
        if (r > bestRank) {
            bestRank = r;
            winner = seat;
        }
    }
    return winner;
}

int heartsTrickPoints(const GameState& s) noexcept {
    int pts = 0;
    for (int seat = 0; seat < 4; ++seat) {
        const auto& slot = s.piles[static_cast<std::size_t>(4 + seat)].cards;
        if (!slot.empty()) pts += heartsCardPenalty(slot[0]);
    }
    return pts;
}

void playHeartsCard(GameState& s, int seat, int idx, std::vector<GameEvent>& ev) {
    const bool isLead = (trickCount(s) == 0);
    const Card c = playCardFromSeat(s, seat, idx, ev);
    if (isLead) {
        s.extra[4] = seat;
        s.extra[5] = static_cast<int>(c.suit());
    }
    if (c.suit() == Suit::Hearts) s.extra[6] = 1;

    if (trickCount(s) < 4) {
        s.activeSeat = (seat + 1) % 4;
        s.aiTurnPending = (s.activeSeat != 0);
        s.statusNote = s.seatNames[static_cast<std::size_t>(seat)] + " played " + c.shortName() + ".";
        return;
    }
    const int winner = heartsTrickWinner(s);
    const int pts = heartsTrickPoints(s);
    s.extra[static_cast<std::size_t>(winner)] += pts;
    s.seatTricks[static_cast<std::size_t>(winner)] += 1;
    s.activeSeat = winner;
    s.internalPhase = kHeartsPhaseSweep;
    s.aiTurnPending = true;
    s.statusNote = s.seatNames[static_cast<std::size_t>(winner)] + " takes trick (" +
                   std::to_string(pts) + " penalty pts).";
}

int applyHeartsRoundScores(GameState& s) noexcept {
    int moonSeat = -1;
    for (int i = 0; i < 4; ++i) {
        if (s.extra[static_cast<std::size_t>(i)] == 26) moonSeat = i;
    }
    for (int i = 0; i < 4; ++i) {
        const int add = (moonSeat < 0) ? s.extra[static_cast<std::size_t>(i)] : (i == moonSeat ? 0 : 26);
        s.seatScores[static_cast<std::size_t>(i)] += add;
    }
    s.score = s.seatScores[0];
    return moonSeat;
}

void finalizeHeartsMatch(GameState& s, std::vector<GameEvent>& ev) {
    const int lowest = *std::min_element(s.seatScores.begin(), s.seatScores.end());
    const int ties = static_cast<int>(std::count(s.seatScores.begin(), s.seatScores.end(), lowest));
    GameOutcome out = GameOutcome::Lost;
    if (s.seatScores[0] == lowest) out = (ties == 1) ? GameOutcome::Won : GameOutcome::Draw;
    const std::string msg = "Procedure 18 concluded at " + std::to_string(s.seatScores[0]) +
                            " penalty pts (lowest: " + std::to_string(lowest) + ").";
    emitFinalOutcome(s, out, "Match Concluded", msg, ev);
}

void finishHeartsRound(GameState& s, std::vector<GameEvent>& ev) {
    const int moonSeat = applyHeartsRoundScores(s);
    if (*std::max_element(s.seatScores.begin(), s.seatScores.end()) >= 100) {
        finalizeHeartsMatch(s, ev);
        return;
    }
    s.internalPhase = kHeartsPhaseRoundOver;
    s.aiTurnPending = false;
    s.phaseLabel = "Round Tabulated";
    s.statusNote = (moonSeat >= 0)
                       ? (s.seatNames[static_cast<std::size_t>(moonSeat)] +
                          " SHOT THE MOON! +26 assessed to all other colleagues.")
                       : ("Round " + std::to_string(s.roundNumber) + " filed. Your total: " +
                          std::to_string(s.seatScores[0]) + " pts.");
    ev.push_back({GameEventKind::PhaseChanged, 255, -1, -1, 0.5f, s.score, s.statusNote});
    refreshHeartsActions(s);
}

int pickLowestRankIdx(const std::vector<Card>& hand, const std::vector<int>& legal) noexcept {
    return *std::min_element(legal.begin(), legal.end(), [&](int a, int b) {
        return aceHighRank(hand[static_cast<std::size_t>(a)]) <
               aceHighRank(hand[static_cast<std::size_t>(b)]);
    });
}

int pickHeartsFollowIdx(const GameState& s, const std::vector<Card>& hand,
                        const std::vector<int>& legal, Suit lead) noexcept {
    int curHigh = 0;
    for (int seat = 0; seat < 4; ++seat) {
        const auto& slot = s.piles[static_cast<std::size_t>(4 + seat)].cards;
        if (!slot.empty() && slot[0].suit() == lead) curHigh = std::max(curHigh, aceHighRank(slot[0]));
    }
    int bestDuck = -1;
    int bestDuckRank = -1;
    for (int idx : legal) {
        const int r = aceHighRank(hand[static_cast<std::size_t>(idx)]);
        if (r < curHigh && r > bestDuckRank) {
            bestDuck = idx;
            bestDuckRank = r;
        }
    }
    return (bestDuck >= 0) ? bestDuck : pickLowestRankIdx(hand, legal);
}

int pickHeartsAiCard(const GameState& s, const std::vector<Card>& hand) {
    const auto legal = legalHeartsIndices(s, hand);
    if (legal.size() == 1) return legal[0];
    if (trickCount(s) == 0) return pickLowestRankIdx(hand, legal);
    const Suit lead = static_cast<Suit>(s.extra[5]);
    if (!handHasSuit(hand, lead)) {
        return *std::max_element(legal.begin(), legal.end(), [&](int a, int b) {
            return heartsDangerScore(hand[static_cast<std::size_t>(a)]) <
                   heartsDangerScore(hand[static_cast<std::size_t>(b)]);
        });
    }
    return pickHeartsFollowIdx(s, hand, legal, lead);
}

bool toggleHeartsPassCard(GameState& s, const Move& move) {
    const auto sz = static_cast<int>(s.piles[0].cards.size());
    if (move.srcPile != 0 || move.cardIndex < 0 || move.cardIndex >= sz) return false;
    const Card c = s.piles[0].cards[static_cast<std::size_t>(move.cardIndex)];
    const bool already = (s.selected[c.uid()] != 0u);
    if (!already && countSelectedInPile(s, 0) >= 3) return false;
    s.selected[c.uid()] = already ? 0u : 1u;
    ++s.moves;
    refreshHeartsActions(s);
    return true;
}

bool applyHeartsPassMove(GameState& s, const Move& move, std::vector<GameEvent>& ev) {
    if (move.kind == Move::Kind::Action && move.actionCode == kHeartsActConfirmPass) {
        if (countSelectedInPile(s, 0) != 3) return false;
        ++s.moves;
        executeHeartsPass(s, ev);
        return true;
    }
    if (move.kind == Move::Kind::SelectCard || move.kind == Move::Kind::ClickPile) {
        return toggleHeartsPassCard(s, move);
    }
    return false;
}

bool applyHeartsPlayMove(GameState& s, const Move& move, std::vector<GameEvent>& ev) {
    if (s.activeSeat != 0) return false;
    const int idx = extractSouthPlayIndex(move, s.piles[0].cards.size());
    if (idx < 0) return false;
    if (!isLegalHeartsPlay(s, s.piles[0].cards, s.piles[0].cards[static_cast<std::size_t>(idx)])) {
        return false;
    }
    ++s.moves;
    playHeartsCard(s, 0, idx, ev);
    return true;
}

bool applyHearts(GameState& s, const Move& move, std::vector<GameEvent>& ev) {
    if (s.outcome != GameOutcome::InProgress || s.aiTurnPending) return false;
    if (s.internalPhase == kHeartsPhasePass) return applyHeartsPassMove(s, move, ev);
    if (s.internalPhase == kHeartsPhaseRoundOver) {
        if (move.kind != Move::Kind::Action || move.actionCode != kHeartsActNextRound) return false;
        ++s.moves;
        ++s.roundNumber;
        startHeartsRound(s, gatherAllCards(s));
        ev.push_back({GameEventKind::Dealt, 255, -1, 0, 0.5f, s.roundNumber, "Next Hearts hand dealt."});
        return true;
    }
    if (s.internalPhase == kHeartsPhasePlay) return applyHeartsPlayMove(s, move, ev);
    return false;
}

bool stepHeartsAi(GameState& s, std::vector<GameEvent>& ev) {
    if (s.outcome != GameOutcome::InProgress || !s.aiTurnPending) return false;
    if (s.internalPhase == kHeartsPhaseSweep) {
        sweepTrickToArchive(s, ev);
        s.extra[7] += 1;
        if (s.extra[7] >= 13) {
            finishHeartsRound(s, ev);
            return true;
        }
        s.internalPhase = kHeartsPhasePlay;
        s.aiTurnPending = (s.activeSeat != 0);
        return true;
    }
    if (s.internalPhase == kHeartsPhasePlay && s.activeSeat != 0) {
        const auto& hand = s.piles[static_cast<std::size_t>(s.activeSeat)].cards;
        const int idx = pickHeartsAiCard(s, hand);
        playHeartsCard(s, s.activeSeat, idx, ev);
        return true;
    }
    return false;
}

std::vector<Move> legalHeartsPass(const GameState& s) {
    std::vector<Move> out;
    const int picked = countSelectedInPile(s, 0);
    if (picked == 3) out.push_back({Move::Kind::Action, -1, -1, -1, kHeartsActConfirmPass});
    for (std::size_t i = 0; i < s.piles[0].cards.size(); ++i) {
        const bool sel = s.selected[s.piles[0].cards[i].uid()] != 0u;
        if (sel || picked < 3) out.push_back({Move::Kind::SelectCard, 0, static_cast<int>(i), -1, 0});
    }
    return out;
}

std::vector<Move> legalHearts(const GameState& s) {
    std::vector<Move> out;
    if (s.outcome != GameOutcome::InProgress || s.aiTurnPending) return out;
    if (s.internalPhase == kHeartsPhasePass) return legalHeartsPass(s);
    if (s.internalPhase == kHeartsPhaseRoundOver) {
        out.push_back({Move::Kind::Action, -1, -1, -1, kHeartsActNextRound});
        return out;
    }
    if (s.internalPhase == kHeartsPhasePlay && s.activeSeat == 0) {
        for (int idx : legalHeartsIndices(s, s.piles[0].cards)) {
            out.push_back({Move::Kind::Transfer, 0, idx, 4, 0});
        }
    }
    return out;
}

std::optional<Move> hintHeartsPass(const GameState& s) {
    if (countSelectedInPile(s, 0) == 3) return Move{Move::Kind::Action, -1, -1, -1, kHeartsActConfirmPass};
    for (int idx : pickAiPassIndices(s.piles[0].cards)) {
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

std::optional<Move> hintHearts(const GameState& s) {
    if (s.outcome != GameOutcome::InProgress || s.aiTurnPending) return std::nullopt;
    if (s.internalPhase == kHeartsPhaseRoundOver) return Move{Move::Kind::Action, -1, -1, -1, kHeartsActNextRound};
    if (s.internalPhase == kHeartsPhasePass) return hintHeartsPass(s);
    if (s.internalPhase == kHeartsPhasePlay && s.activeSeat == 0) {
        return Move{Move::Kind::Transfer, 0, pickHeartsAiCard(s, s.piles[0].cards), 4, 0};
    }
    return std::nullopt;
}

// -----------------------------------------------------------------------------
// GameId 21: Spades
// -----------------------------------------------------------------------------

constexpr int kSpadesPhaseBid = 0;
constexpr int kSpadesPhasePlay = 1;
constexpr int kSpadesPhaseSweep = 2;
constexpr int kSpadesPhaseRoundOver = 3;
constexpr int kSpadesActNextRound = 20;

void refreshSpadesActions(GameState& s) {
    s.actions.clear();
    if (s.outcome != GameOutcome::InProgress) return;
    if (s.internalPhase == kSpadesPhaseBid && s.activeSeat == 0) {
        s.actions.push_back({"bid_nil", "Nil (0)", 0, true, false});
        for (int b = 1; b <= 7; ++b) {
            s.actions.push_back({"bid_" + std::to_string(b), "Bid " + std::to_string(b), b, true, b == 3});
        }
    } else if (s.internalPhase == kSpadesPhaseRoundOver) {
        s.actions.push_back({"next_round", "Deal Next Hand", kSpadesActNextRound, true, true});
    }
}

void startSpadesRound(GameState& s, std::vector<Card> deck) {
    s.rng.shuffle(deck);
    for (int i = 0; i < 52; ++i) {
        const int seat = i % 4;
        Card c = deck[static_cast<std::size_t>(i)];
        c.setFaceUp(seat == 0);
        s.piles[static_cast<std::size_t>(seat)].cards.push_back(c);
    }
    sortHandCards(s.piles[0].cards);
    s.seatBids.fill(-1);
    s.seatTricks.fill(0);
    s.trumpSuit = Suit::Spades;
    s.hasTrump = true;
    s.extra[2] = (s.roundNumber - 1) % 4; // dealer
    s.extra[5] = 0;                       // spadesBroken
    s.extra[6] = 0;                       // tricksPlayed
    s.extra[7] = 0;                       // bidsDone
    s.internalPhase = kSpadesPhaseBid;
    s.activeSeat = (s.extra[2] + 1) % 4;
    s.aiTurnPending = (s.activeSeat != 0);
    s.phaseLabel = "Quota Bidding";
    s.statusNote = "Round " + std::to_string(s.roundNumber) +
                   ": Submit trick quota bids (You + Brenda vs Gary + Carl).";
    refreshSpadesActions(s);
}

void dealSpades(GameState& s, GameId id, std::uint32_t seed) {
    resetTrickState(s, id, seed, false, "");
    startSpadesRound(s, makeStandardDeck(false, 0));
}

int computeSpadesAiBid(const std::vector<Card>& hand) noexcept {
    int spades = 0;
    int highSpades = 0;
    int sideHonors = 0;
    for (Card c : hand) {
        const int r = aceHighRank(c);
        if (c.suit() == Suit::Spades) {
            ++spades;
            if (r >= 11) ++highSpades;
        } else if (r == 14) {
            ++sideHonors;
        } else if (r == 13) {
            ++sideHonors;
        }
    }
    int bid = highSpades + std::max(0, spades - 3) + (sideHonors * 2) / 3;
    if (bid == 0 && highSpades == 0 && spades <= 2) return 0; // Nil
    return std::clamp(bid, 1, 7);
}

void recordSpadesBid(GameState& s, int seat, int bid, std::vector<GameEvent>& ev) {
    s.seatBids[static_cast<std::size_t>(seat)] = bid;
    s.extra[7] += 1;
    s.statusNote = s.seatNames[static_cast<std::size_t>(seat)] + " declared " +
                   (bid == 0 ? "Nil (0)." : ("Bid " + std::to_string(bid) + "."));
    ev.push_back({GameEventKind::PhaseChanged, 255, seat, -1, 0.5f, bid, s.statusNote});
    if (s.extra[7] >= 4) {
        s.internalPhase = kSpadesPhasePlay;
        s.activeSeat = (s.extra[2] + 1) % 4;
        s.aiTurnPending = (s.activeSeat != 0);
        s.phaseLabel = "Trick Play";
    } else {
        s.activeSeat = (seat + 1) % 4;
        s.aiTurnPending = (s.activeSeat != 0);
    }
    refreshSpadesActions(s);
}

bool allCardsAreSpades(const std::vector<Card>& hand) noexcept {
    return std::all_of(hand.begin(), hand.end(), [](Card c) { return c.suit() == Suit::Spades; });
}

bool isLegalSpadesPlay(const GameState& s, const std::vector<Card>& hand, Card c) noexcept {
    if (trickCount(s) == 0) {
        if (c.suit() == Suit::Spades && s.extra[5] == 0 && !allCardsAreSpades(hand)) return false;
        return true;
    }
    const Suit lead = static_cast<Suit>(s.extra[4]);
    return handHasSuit(hand, lead) ? (c.suit() == lead) : true;
}

std::vector<int> legalSpadesIndices(const GameState& s, const std::vector<Card>& hand) {
    std::vector<int> out;
    for (std::size_t i = 0; i < hand.size(); ++i) {
        if (isLegalSpadesPlay(s, hand, hand[i])) out.push_back(static_cast<int>(i));
    }
    return out;
}

int spadesCardPower(Card c, Suit lead) noexcept {
    if (c.suit() == Suit::Spades) return 100 + aceHighRank(c);
    if (c.suit() == lead) return aceHighRank(c);
    return 0;
}

int spadesTrickWinner(const GameState& s) noexcept {
    const Suit lead = static_cast<Suit>(s.extra[4]);
    int winner = s.extra[3];
    int best = -1;
    for (int seat = 0; seat < 4; ++seat) {
        const auto& slot = s.piles[static_cast<std::size_t>(4 + seat)].cards;
        if (slot.empty()) continue;
        const int p = spadesCardPower(slot[0], lead);
        if (p > best) {
            best = p;
            winner = seat;
        }
    }
    return winner;
}

int pickCheapestSpadesWin(const std::vector<Card>& hand, const std::vector<int>& legal,
                          Suit lead, int curPower) noexcept {
    int cheapest = -1;
    int cheapestPow = 1000;
    for (int idx : legal) {
        const int p = spadesCardPower(hand[static_cast<std::size_t>(idx)], lead);
        if (p > curPower && p < cheapestPow) {
            cheapest = idx;
            cheapestPow = p;
        }
    }
    return cheapest;
}

int pickSpadesAiCard(const GameState& s, int seat, const std::vector<Card>& hand) {
    const auto legal = legalSpadesIndices(s, hand);
    if (legal.size() == 1) return legal[0];
    const bool tryingNil = (s.seatBids[static_cast<std::size_t>(seat)] == 0);
    if (trickCount(s) == 0) {
        if (tryingNil) return pickLowestRankIdx(hand, legal);
        return *std::max_element(legal.begin(), legal.end(), [&](int a, int b) {
            return aceHighRank(hand[static_cast<std::size_t>(a)]) <
                   aceHighRank(hand[static_cast<std::size_t>(b)]);
        });
    }
    const Suit lead = static_cast<Suit>(s.extra[4]);
    const int curWinner = spadesTrickWinner(s);
    const int curPower = spadesCardPower(s.piles[static_cast<std::size_t>(4 + curWinner)].cards[0], lead);
    if (tryingNil || (curWinner % 2 == seat % 2 && curPower >= 13)) {
        return *std::min_element(legal.begin(), legal.end(), [&](int a, int b) {
            return spadesCardPower(hand[static_cast<std::size_t>(a)], lead) <
                   spadesCardPower(hand[static_cast<std::size_t>(b)], lead);
        });
    }
    const int winIdx = pickCheapestSpadesWin(hand, legal, lead, curPower);
    return (winIdx >= 0) ? winIdx : pickLowestRankIdx(hand, legal);
}

void scoreSpadesTeam(GameState& s, int team) noexcept {
    const int sA = team;
    const int sB = team + 2;
    int delta = 0;
    int teamBid = 0;
    int teamTricks = 0;
    for (int seat : {sA, sB}) {
        const int b = s.seatBids[static_cast<std::size_t>(seat)];
        const int t = s.seatTricks[static_cast<std::size_t>(seat)];
        if (b == 0) {
            delta += (t == 0) ? 100 : -100;
        } else {
            teamBid += b;
            teamTricks += t;
        }
    }
    if (teamBid > 0) {
        if (teamTricks >= teamBid) {
            const int over = teamTricks - teamBid;
            delta += teamBid * 10 + over;
            s.extra[static_cast<std::size_t>(team)] += over;
            while (s.extra[static_cast<std::size_t>(team)] >= 10) {
                delta -= 100;
                s.extra[static_cast<std::size_t>(team)] -= 10;
            }
        } else {
            delta -= teamBid * 10;
        }
    }
    const int updated = s.seatScores[static_cast<std::size_t>(sA)] + delta;
    s.seatScores[static_cast<std::size_t>(sA)] = updated;
    s.seatScores[static_cast<std::size_t>(sB)] = updated;
}

void finishSpadesRound(GameState& s, std::vector<GameEvent>& ev) {
    scoreSpadesTeam(s, 0);
    scoreSpadesTeam(s, 1);
    s.score = s.seatScores[0];
    const int us = s.seatScores[0];
    const int them = s.seatScores[1];
    if ((us >= 200 || them >= 200) && us != them) {
        const GameOutcome out = (us > them) ? GameOutcome::Won : GameOutcome::Lost;
        const std::string msg = "Spades concluded: You+Brenda " + std::to_string(us) +
                                " vs Gary+Carl " + std::to_string(them) + ".";
        emitFinalOutcome(s, out, "Match Concluded", msg, ev);
        return;
    }
    if (s.roundNumber >= 12) {
        const GameOutcome out = (us > them) ? GameOutcome::Won : (us < them ? GameOutcome::Lost : GameOutcome::Draw);
        emitFinalOutcome(s, out, "Audit Limit", "Spades 12-round limit reached.", ev);
        return;
    }
    s.internalPhase = kSpadesPhaseRoundOver;
    s.aiTurnPending = false;
    s.phaseLabel = "Round Tabulated";
    s.statusNote = "You+Brenda: " + std::to_string(us) + " (" + std::to_string(s.extra[0]) +
                   " bags) | Gary+Carl: " + std::to_string(them) + " (" + std::to_string(s.extra[1]) + " bags).";
    ev.push_back({GameEventKind::PhaseChanged, 255, -1, -1, 0.5f, us, s.statusNote});
    refreshSpadesActions(s);
}

void playSpadesCard(GameState& s, int seat, int idx, std::vector<GameEvent>& ev) {
    const bool isLead = (trickCount(s) == 0);
    const Card c = playCardFromSeat(s, seat, idx, ev);
    if (isLead) {
        s.extra[3] = seat;
        s.extra[4] = static_cast<int>(c.suit());
    }
    if (c.suit() == Suit::Spades) s.extra[5] = 1;

    if (trickCount(s) < 4) {
        s.activeSeat = (seat + 1) % 4;
        s.aiTurnPending = (s.activeSeat != 0);
        s.statusNote = s.seatNames[static_cast<std::size_t>(seat)] + " played " + c.shortName() + ".";
        return;
    }
    const int winner = spadesTrickWinner(s);
    s.seatTricks[static_cast<std::size_t>(winner)] += 1;
    s.activeSeat = winner;
    s.internalPhase = kSpadesPhaseSweep;
    s.aiTurnPending = true;
    s.statusNote = s.seatNames[static_cast<std::size_t>(winner)] + " takes the trick.";
}

bool applySpadesBidMove(GameState& s, const Move& move, std::vector<GameEvent>& ev) {
    if (s.activeSeat != 0 || move.kind != Move::Kind::Action) return false;
    if (move.actionCode < 0 || move.actionCode > 7) return false;
    ++s.moves;
    recordSpadesBid(s, 0, move.actionCode, ev);
    return true;
}

bool applySpadesPlayMove(GameState& s, const Move& move, std::vector<GameEvent>& ev) {
    if (s.activeSeat != 0) return false;
    const int idx = extractSouthPlayIndex(move, s.piles[0].cards.size());
    if (idx < 0) return false;
    if (!isLegalSpadesPlay(s, s.piles[0].cards, s.piles[0].cards[static_cast<std::size_t>(idx)])) {
        return false;
    }
    ++s.moves;
    playSpadesCard(s, 0, idx, ev);
    return true;
}

bool applySpades(GameState& s, const Move& move, std::vector<GameEvent>& ev) {
    if (s.outcome != GameOutcome::InProgress || s.aiTurnPending) return false;
    if (s.internalPhase == kSpadesPhaseBid) return applySpadesBidMove(s, move, ev);
    if (s.internalPhase == kSpadesPhaseRoundOver) {
        if (move.kind != Move::Kind::Action || move.actionCode != kSpadesActNextRound) return false;
        ++s.moves;
        ++s.roundNumber;
        startSpadesRound(s, gatherAllCards(s));
        ev.push_back({GameEventKind::Dealt, 255, -1, 0, 0.5f, s.roundNumber, "Next Spades hand dealt."});
        return true;
    }
    if (s.internalPhase == kSpadesPhasePlay) return applySpadesPlayMove(s, move, ev);
    return false;
}

bool stepSpadesAi(GameState& s, std::vector<GameEvent>& ev) {
    if (s.outcome != GameOutcome::InProgress || !s.aiTurnPending) return false;
    if (s.internalPhase == kSpadesPhaseBid && s.activeSeat != 0) {
        const auto& hand = s.piles[static_cast<std::size_t>(s.activeSeat)].cards;
        recordSpadesBid(s, s.activeSeat, computeSpadesAiBid(hand), ev);
        return true;
    }
    if (s.internalPhase == kSpadesPhaseSweep) {
        sweepTrickToArchive(s, ev);
        s.extra[6] += 1;
        if (s.extra[6] >= 13) {
            finishSpadesRound(s, ev);
            return true;
        }
        s.internalPhase = kSpadesPhasePlay;
        s.aiTurnPending = (s.activeSeat != 0);
        return true;
    }
    if (s.internalPhase == kSpadesPhasePlay && s.activeSeat != 0) {
        const auto& hand = s.piles[static_cast<std::size_t>(s.activeSeat)].cards;
        playSpadesCard(s, s.activeSeat, pickSpadesAiCard(s, s.activeSeat, hand), ev);
        return true;
    }
    return false;
}

std::vector<Move> legalSpades(const GameState& s) {
    std::vector<Move> out;
    if (s.outcome != GameOutcome::InProgress || s.aiTurnPending) return out;
    if (s.internalPhase == kSpadesPhaseBid && s.activeSeat == 0) {
        for (int b = 0; b <= 7; ++b) out.push_back({Move::Kind::Action, -1, -1, -1, b});
        return out;
    }
    if (s.internalPhase == kSpadesPhaseRoundOver) {
        out.push_back({Move::Kind::Action, -1, -1, -1, kSpadesActNextRound});
        return out;
    }
    if (s.internalPhase == kSpadesPhasePlay && s.activeSeat == 0) {
        for (int idx : legalSpadesIndices(s, s.piles[0].cards)) {
            out.push_back({Move::Kind::Transfer, 0, idx, 4, 0});
        }
    }
    return out;
}

std::optional<Move> hintSpades(const GameState& s) {
    if (s.outcome != GameOutcome::InProgress || s.aiTurnPending) return std::nullopt;
    if (s.internalPhase == kSpadesPhaseRoundOver) return Move{Move::Kind::Action, -1, -1, -1, kSpadesActNextRound};
    if (s.internalPhase == kSpadesPhaseBid && s.activeSeat == 0) {
        return Move{Move::Kind::Action, -1, -1, -1, computeSpadesAiBid(s.piles[0].cards)};
    }
    if (s.internalPhase == kSpadesPhasePlay && s.activeSeat == 0) {
        return Move{Move::Kind::Transfer, 0, pickSpadesAiCard(s, 0, s.piles[0].cards), 4, 0};
    }
    return std::nullopt;
}

// -----------------------------------------------------------------------------
// GameId 22: Euchre (24-card deck, Right & Left Bowers, to 10 points)
// -----------------------------------------------------------------------------

constexpr int kEuchrePhaseR1 = 0;
constexpr int kEuchrePhaseDiscard = 1;
constexpr int kEuchrePhaseR2 = 2;
constexpr int kEuchrePhasePlay = 3;
constexpr int kEuchrePhaseSweep = 4;
constexpr int kEuchrePhaseRoundOver = 5;

constexpr int kEuchreActOrderUp = 1;
constexpr int kEuchreActPass = 2;
constexpr int kEuchreActNameBase = 10; // 10..13 = Spades..Diamonds
constexpr int kEuchreActNextRound = 30;

std::vector<Card> makeEuchreDeck() {
    static constexpr std::array<Rank, 6> kRanks{
        Rank::Nine, Rank::Ten, Rank::Jack, Rank::Queen, Rank::King, Rank::Ace};
    std::vector<Card> deck;
    deck.reserve(24);
    for (std::uint8_t s = 0; s < 4; ++s) {
        for (Rank r : kRanks) deck.push_back(Card::make(static_cast<Suit>(s), r, false, 0));
    }
    return deck;
}

void refreshEuchreActions(GameState& s) {
    s.actions.clear();
    if (s.outcome != GameOutcome::InProgress) return;
    if (s.internalPhase == kEuchrePhaseR1 && s.activeSeat == 0) {
        s.actions.push_back({"order_up", "Order Up", kEuchreActOrderUp, true, true});
        s.actions.push_back({"pass", "Pass", kEuchreActPass, true, false});
    } else if (s.internalPhase == kEuchrePhaseR2 && s.activeSeat == 0) {
        const int turned = s.extra[2];
        for (int suit = 0; suit < 4; ++suit) {
            if (suit == turned) continue;
            s.actions.push_back({"name_" + std::to_string(suit),
                                 std::string("Name ") + suitLabel(static_cast<Suit>(suit)),
                                 kEuchreActNameBase + suit, true, false});
        }
        const bool stickDealer = (s.extra[3] == 3);
        s.actions.push_back({"pass", stickDealer ? "Pass (Dealer Must Call)" : "Pass",
                             kEuchreActPass, !stickDealer, false});
    } else if (s.internalPhase == kEuchrePhaseRoundOver) {
        s.actions.push_back({"next_round", "Deal Next Hand", kEuchreActNextRound, true, true});
    }
}

void startEuchreRound(GameState& s, std::vector<Card> deck) {
    s.rng.shuffle(deck);
    for (int i = 0; i < 20; ++i) {
        const int seat = i % 4;
        Card c = deck[static_cast<std::size_t>(i)];
        c.setFaceUp(seat == 0);
        s.piles[static_cast<std::size_t>(seat)].cards.push_back(c);
    }
    for (int i = 20; i < 24; ++i) {
        Card c = deck[static_cast<std::size_t>(i)];
        c.setFaceUp(i == 23); // top of kitty face-up
        s.piles[9].cards.push_back(c);
    }
    sortHandCards(s.piles[0].cards);
    s.seatTricks.fill(0);
    s.hasTrump = false;
    s.extra[0] = (s.roundNumber - 1) % 4; // dealer
    s.extra[1] = 0;                       // makerTeam
    s.extra[2] = static_cast<int>(s.piles[9].cards.back().suit());
    s.extra[3] = 0; // passesCount
    s.extra[6] = 0; // tricksPlayed
    s.internalPhase = kEuchrePhaseR1;
    s.activeSeat = (s.extra[0] + 1) % 4;
    s.aiTurnPending = (s.activeSeat != 0);
    s.phaseLabel = "Trump Round 1";
    s.statusNote = "Upcard is " + s.piles[9].cards.back().formalName() +
                   ". Order Up or Pass.";
    refreshEuchreActions(s);
}

void dealEuchre(GameState& s, GameId id, std::uint32_t seed) {
    resetTrickState(s, id, seed, true, "Kitty");
    startEuchreRound(s, makeEuchreDeck());
}

int evalEuchreTrumpStrength(const std::vector<Card>& hand, Suit candidate) noexcept {
    int score = 0;
    for (Card c : hand) {
        const int str = detail::euchreCardStrength(c, candidate, candidate);
        if (str == 100) score += 4;
        else if (str == 99) score += 3;
        else if (str == 98) score += 2;
        else if (str >= 93) score += 1;
        else if (c.rank() == Rank::Ace) score += 1;
    }
    return score;
}

void beginEuchrePlay(GameState& s) {
    s.internalPhase = kEuchrePhasePlay;
    s.activeSeat = (s.extra[0] + 1) % 4;
    s.aiTurnPending = (s.activeSeat != 0);
    s.phaseLabel = std::string("Play (Trump: ") + suitLabel(s.trumpSuit) + ")";
    s.statusNote = std::string("Trump is ") + suitLabel(s.trumpSuit) + ". " +
                   s.seatNames[static_cast<std::size_t>(s.activeSeat)] + " leads.";
    refreshEuchreActions(s);
}

void orderUpEuchre(GameState& s, int callerSeat, std::vector<GameEvent>& ev) {
    const int dealer = s.extra[0];
    Card up = s.piles[9].cards.back();
    s.piles[9].cards.pop_back();
    s.trumpSuit = up.suit();
    s.hasTrump = true;
    s.extra[1] = callerSeat % 2;
    up.setFaceUp(dealer == 0);
    s.piles[static_cast<std::size_t>(dealer)].cards.push_back(up);
    if (dealer == 0) sortHandCards(s.piles[0].cards);
    ev.push_back({GameEventKind::CardMoved, up.uid(), 9, dealer,
                  s.piles[static_cast<std::size_t>(dealer)].normX, dealer, ""});
    s.internalPhase = kEuchrePhaseDiscard;
    s.activeSeat = dealer;
    s.aiTurnPending = (dealer != 0);
    s.phaseLabel = "Dealer Discard";
    s.statusNote = s.seatNames[static_cast<std::size_t>(callerSeat)] + " ordered up " +
                   suitLabel(s.trumpSuit) + ". Dealer discards 1 card.";
    refreshEuchreActions(s);
}

void discardEuchreDealerCard(GameState& s, int seat, int idx, std::vector<GameEvent>& ev) {
    auto& hand = s.piles[static_cast<std::size_t>(seat)].cards;
    Card c = hand[static_cast<std::size_t>(idx)];
    hand.erase(hand.begin() + idx);
    c.setFaceUp(false);
    s.piles[8].cards.push_back(c);
    ev.push_back({GameEventKind::CardMoved, c.uid(), seat, 8, s.piles[8].normX, 0, ""});
    beginEuchrePlay(s);
}

int pickEuchreDiscardIdx(const std::vector<Card>& hand, Suit trump) noexcept {
    int bestIdx = 0;
    int lowestVal = 1000;
    for (std::size_t i = 0; i < hand.size(); ++i) {
        const Suit eff = detail::euchreEffectiveSuit(hand[i], trump);
        const int val = (eff == trump) ? (50 + detail::euchreCardStrength(hand[i], trump, trump))
                                       : aceHighRank(hand[i]);
        if (val < lowestVal) {
            lowestVal = val;
            bestIdx = static_cast<int>(i);
        }
    }
    return bestIdx;
}

void advanceEuchrePass(GameState& s, int seat, std::vector<GameEvent>& ev) {
    s.extra[3] += 1;
    if (s.internalPhase == kEuchrePhaseR1 && s.extra[3] >= 4) {
        s.piles[9].cards.back().setFaceUp(false);
        ev.push_back({GameEventKind::CardFlipped, s.piles[9].cards.back().uid(), 9, 9, s.piles[9].normX, 0, ""});
        s.internalPhase = kEuchrePhaseR2;
        s.extra[3] = 0;
        s.activeSeat = (s.extra[0] + 1) % 4;
        s.aiTurnPending = (s.activeSeat != 0);
        s.phaseLabel = "Trump Round 2";
        s.statusNote = std::string("Upcard turned down. Name another suit (not ") +
                       suitLabel(static_cast<Suit>(s.extra[2])) + ").";
    } else {
        s.activeSeat = (seat + 1) % 4;
        s.aiTurnPending = (s.activeSeat != 0);
        s.statusNote = s.seatNames[static_cast<std::size_t>(seat)] + " passed.";
    }
    refreshEuchreActions(s);
}

bool handHasEffectiveSuit(const std::vector<Card>& hand, Suit suit, Suit trump) noexcept {
    return std::any_of(hand.begin(), hand.end(), [suit, trump](Card c) {
        return detail::euchreEffectiveSuit(c, trump) == suit;
    });
}

std::vector<int> legalEuchreIndices(const GameState& s, const std::vector<Card>& hand) {
    std::vector<int> out;
    const bool leading = (trickCount(s) == 0);
    const Suit lead = static_cast<Suit>(s.extra[5]);
    const bool mustFollow = !leading && handHasEffectiveSuit(hand, lead, s.trumpSuit);
    for (std::size_t i = 0; i < hand.size(); ++i) {
        if (!mustFollow || detail::euchreEffectiveSuit(hand[i], s.trumpSuit) == lead) {
            out.push_back(static_cast<int>(i));
        }
    }
    return out;
}

int euchreTrickWinner(const GameState& s) noexcept {
    const Suit lead = static_cast<Suit>(s.extra[5]);
    int winner = s.extra[4];
    int best = -1;
    for (int seat = 0; seat < 4; ++seat) {
        const auto& slot = s.piles[static_cast<std::size_t>(4 + seat)].cards;
        if (slot.empty()) continue;
        const int p = detail::euchreCardStrength(slot[0], s.trumpSuit, lead);
        if (p > best) {
            best = p;
            winner = seat;
        }
    }
    return winner;
}

int pickEuchreAiCard(const GameState& s, int seat, const std::vector<Card>& hand) {
    const auto legal = legalEuchreIndices(s, hand);
    if (legal.size() == 1) return legal[0];
    if (trickCount(s) == 0) {
        return *std::max_element(legal.begin(), legal.end(), [&](int a, int b) {
            return detail::euchreCardStrength(hand[static_cast<std::size_t>(a)], s.trumpSuit,
                                              detail::euchreEffectiveSuit(hand[static_cast<std::size_t>(a)], s.trumpSuit)) <
                   detail::euchreCardStrength(hand[static_cast<std::size_t>(b)], s.trumpSuit,
                                              detail::euchreEffectiveSuit(hand[static_cast<std::size_t>(b)], s.trumpSuit));
        });
    }
    const Suit lead = static_cast<Suit>(s.extra[5]);
    const int curWinner = euchreTrickWinner(s);
    const int curPower = detail::euchreCardStrength(
        s.piles[static_cast<std::size_t>(4 + curWinner)].cards[0], s.trumpSuit, lead);
    if (curWinner % 2 == seat % 2 && curPower >= 20) {
        return *std::min_element(legal.begin(), legal.end(), [&](int a, int b) {
            return detail::euchreCardStrength(hand[static_cast<std::size_t>(a)], s.trumpSuit, lead) <
                   detail::euchreCardStrength(hand[static_cast<std::size_t>(b)], s.trumpSuit, lead);
        });
    }
    int cheapest = -1;
    for (int idx : legal) {
        const int p = detail::euchreCardStrength(hand[static_cast<std::size_t>(idx)], s.trumpSuit, lead);
        if (p > curPower && (cheapest < 0 ||
            p < detail::euchreCardStrength(hand[static_cast<std::size_t>(cheapest)], s.trumpSuit, lead))) {
            cheapest = idx;
        }
    }
    if (cheapest >= 0) return cheapest;
    return *std::min_element(legal.begin(), legal.end(), [&](int a, int b) {
        return detail::euchreCardStrength(hand[static_cast<std::size_t>(a)], s.trumpSuit, lead) <
               detail::euchreCardStrength(hand[static_cast<std::size_t>(b)], s.trumpSuit, lead);
    });
}

void finishEuchreRound(GameState& s, std::vector<GameEvent>& ev) {
    const int maker = s.extra[1];
    const int makerTricks = s.seatTricks[static_cast<std::size_t>(maker)] +
                            s.seatTricks[static_cast<std::size_t>(maker + 2)];
    int scoringTeam = maker;
    int pts = 1;
    std::string tag = "Makers score +1.";
    if (makerTricks == 5) {
        pts = 2;
        tag = "March! Makers took all 5 tricks (+2).";
    } else if (makerTricks < 3) {
        scoringTeam = 1 - maker;
        pts = 2;
        tag = "Euchred! Defenders score +2.";
    }
    s.seatScores[static_cast<std::size_t>(scoringTeam)] += pts;
    s.seatScores[static_cast<std::size_t>(scoringTeam + 2)] += pts;
    s.score = s.seatScores[0];

    if (s.seatScores[0] >= 10 || s.seatScores[1] >= 10) {
        const GameOutcome out = (s.seatScores[0] >= 10) ? GameOutcome::Won : GameOutcome::Lost;
        const std::string msg = tag + " Final: You+Brenda " + std::to_string(s.seatScores[0]) +
                                " vs Gary+Carl " + std::to_string(s.seatScores[1]) + ".";
        emitFinalOutcome(s, out, "Match Concluded", msg, ev);
        return;
    }
    s.internalPhase = kEuchrePhaseRoundOver;
    s.aiTurnPending = false;
    s.phaseLabel = "Hand Tabulated";
    s.statusNote = tag + " Score: You+Brenda " + std::to_string(s.seatScores[0]) +
                   " vs Gary+Carl " + std::to_string(s.seatScores[1]) + ".";
    ev.push_back({GameEventKind::PhaseChanged, 255, -1, -1, 0.5f, s.score, s.statusNote});
    refreshEuchreActions(s);
}

void playEuchreCard(GameState& s, int seat, int idx, std::vector<GameEvent>& ev) {
    const bool isLead = (trickCount(s) == 0);
    const Card c = playCardFromSeat(s, seat, idx, ev);
    if (isLead) {
        s.extra[4] = seat;
        s.extra[5] = static_cast<int>(detail::euchreEffectiveSuit(c, s.trumpSuit));
    }
    if (trickCount(s) < 4) {
        s.activeSeat = (seat + 1) % 4;
        s.aiTurnPending = (s.activeSeat != 0);
        s.statusNote = s.seatNames[static_cast<std::size_t>(seat)] + " played " + c.shortName() + ".";
        return;
    }
    const int winner = euchreTrickWinner(s);
    s.seatTricks[static_cast<std::size_t>(winner)] += 1;
    s.activeSeat = winner;
    s.internalPhase = kEuchrePhaseSweep;
    s.aiTurnPending = true;
    s.statusNote = s.seatNames[static_cast<std::size_t>(winner)] + " takes the trick.";
}

bool applyEuchreTrumpAction(GameState& s, int code, std::vector<GameEvent>& ev) {
    if (s.internalPhase == kEuchrePhaseR1) {
        if (code == kEuchreActOrderUp) {
            ++s.moves;
            orderUpEuchre(s, 0, ev);
            return true;
        }
        if (code == kEuchreActPass) {
            ++s.moves;
            advanceEuchrePass(s, 0, ev);
            return true;
        }
        return false;
    }
    if (s.internalPhase == kEuchrePhaseR2) {
        if (code == kEuchreActPass && s.extra[3] < 3) {
            ++s.moves;
            advanceEuchrePass(s, 0, ev);
            return true;
        }
        if (code >= kEuchreActNameBase && code < kEuchreActNameBase + 4) {
            const int suit = code - kEuchreActNameBase;
            if (suit == s.extra[2]) return false;
            ++s.moves;
            s.trumpSuit = static_cast<Suit>(suit);
            s.hasTrump = true;
            s.extra[1] = 0;
            beginEuchrePlay(s);
            return true;
        }
    }
    return false;
}

bool applyEuchreDiscardMove(GameState& s, const Move& move, std::vector<GameEvent>& ev) {
    const auto sz = static_cast<int>(s.piles[0].cards.size());
    if (s.activeSeat != 0 || move.srcPile != 0 || move.cardIndex < 0 || move.cardIndex >= sz) return false;
    ++s.moves;
    discardEuchreDealerCard(s, 0, move.cardIndex, ev);
    return true;
}

bool applyEuchrePlayMove(GameState& s, const Move& move, std::vector<GameEvent>& ev) {
    if (s.activeSeat != 0) return false;
    const int idx = extractSouthPlayIndex(move, s.piles[0].cards.size());
    if (idx < 0) return false;
    const auto legal = legalEuchreIndices(s, s.piles[0].cards);
    if (std::find(legal.begin(), legal.end(), idx) == legal.end()) return false;
    ++s.moves;
    playEuchreCard(s, 0, idx, ev);
    return true;
}

bool applyEuchreNextRound(GameState& s, const Move& move, std::vector<GameEvent>& ev) {
    if (move.kind != Move::Kind::Action || move.actionCode != kEuchreActNextRound) return false;
    ++s.moves;
    ++s.roundNumber;
    startEuchreRound(s, gatherAllCards(s));
    ev.push_back({GameEventKind::Dealt, 255, -1, 0, 0.5f, s.roundNumber, "Next Euchre hand dealt."});
    return true;
}

bool applyEuchre(GameState& s, const Move& move, std::vector<GameEvent>& ev) {
    if (s.outcome != GameOutcome::InProgress || s.aiTurnPending) return false;
    if (s.internalPhase == kEuchrePhaseR1 || s.internalPhase == kEuchrePhaseR2) {
        if (move.kind != Move::Kind::Action || s.activeSeat != 0) return false;
        return applyEuchreTrumpAction(s, move.actionCode, ev);
    }
    if (s.internalPhase == kEuchrePhaseDiscard) return applyEuchreDiscardMove(s, move, ev);
    if (s.internalPhase == kEuchrePhaseRoundOver) return applyEuchreNextRound(s, move, ev);
    if (s.internalPhase == kEuchrePhasePlay) return applyEuchrePlayMove(s, move, ev);
    return false;
}

Suit bestEuchreR2Suit(const std::vector<Card>& hand, int forbiddenSuit, int& outScore) noexcept {
    Suit best = Suit::Spades;
    outScore = -1;
    for (int suit = 0; suit < 4; ++suit) {
        if (suit == forbiddenSuit) continue;
        const int sc = evalEuchreTrumpStrength(hand, static_cast<Suit>(suit));
        if (sc > outScore) {
            outScore = sc;
            best = static_cast<Suit>(suit);
        }
    }
    return best;
}

bool stepEuchreTrumpAi(GameState& s, std::vector<GameEvent>& ev) {
    const auto& hand = s.piles[static_cast<std::size_t>(s.activeSeat)].cards;
    if (s.internalPhase == kEuchrePhaseR1) {
        const Suit upSuit = s.piles[9].cards.back().suit();
        const int threshold = (s.activeSeat % 2 == s.extra[0] % 2) ? 5 : 6;
        if (evalEuchreTrumpStrength(hand, upSuit) >= threshold) orderUpEuchre(s, s.activeSeat, ev);
        else advanceEuchrePass(s, s.activeSeat, ev);
        return true;
    }
    if (s.internalPhase == kEuchrePhaseDiscard) {
        discardEuchreDealerCard(s, s.activeSeat, pickEuchreDiscardIdx(hand, s.trumpSuit), ev);
        return true;
    }
    int bestScore = 0;
    const Suit best = bestEuchreR2Suit(hand, s.extra[2], bestScore);
    if (s.extra[3] == 3 || bestScore >= 6) {
        s.trumpSuit = best;
        s.hasTrump = true;
        s.extra[1] = s.activeSeat % 2;
        beginEuchrePlay(s);
    } else {
        advanceEuchrePass(s, s.activeSeat, ev);
    }
    return true;
}

bool stepEuchreAi(GameState& s, std::vector<GameEvent>& ev) {
    if (s.outcome != GameOutcome::InProgress || !s.aiTurnPending) return false;
    if (s.internalPhase <= kEuchrePhaseR2) return stepEuchreTrumpAi(s, ev);
    if (s.internalPhase == kEuchrePhaseSweep) {
        sweepTrickToArchive(s, ev);
        s.extra[6] += 1;
        if (s.extra[6] >= 5) {
            finishEuchreRound(s, ev);
            return true;
        }
        s.internalPhase = kEuchrePhasePlay;
        s.aiTurnPending = (s.activeSeat != 0);
        return true;
    }
    if (s.internalPhase == kEuchrePhasePlay && s.activeSeat != 0) {
        const auto& hand = s.piles[static_cast<std::size_t>(s.activeSeat)].cards;
        playEuchreCard(s, s.activeSeat, pickEuchreAiCard(s, s.activeSeat, hand), ev);
        return true;
    }
    return false;
}

std::vector<Move> enabledActionMoves(const GameState& s) {
    std::vector<Move> out;
    for (const auto& btn : s.actions) {
        if (btn.enabled) out.push_back({Move::Kind::Action, -1, -1, -1, btn.code});
    }
    return out;
}

std::vector<Move> legalEuchre(const GameState& s) {
    std::vector<Move> out;
    if (s.outcome != GameOutcome::InProgress || s.aiTurnPending) return out;
    if (s.internalPhase == kEuchrePhaseDiscard && s.activeSeat == 0) {
        for (std::size_t i = 0; i < s.piles[0].cards.size(); ++i) {
            out.push_back({Move::Kind::Transfer, 0, static_cast<int>(i), 8, 0});
        }
        return out;
    }
    if (s.internalPhase == kEuchrePhasePlay && s.activeSeat == 0) {
        for (int idx : legalEuchreIndices(s, s.piles[0].cards)) {
            out.push_back({Move::Kind::Transfer, 0, idx, 4, 0});
        }
        return out;
    }
    return enabledActionMoves(s);
}

std::optional<Move> hintEuchreTrump(const GameState& s) {
    if (s.internalPhase == kEuchrePhaseR1) {
        const Suit up = s.piles[9].cards.back().suit();
        const int code = (evalEuchreTrumpStrength(s.piles[0].cards, up) >= 6) ? kEuchreActOrderUp : kEuchreActPass;
        return Move{Move::Kind::Action, -1, -1, -1, code};
    }
    int score = 0;
    const Suit best = bestEuchreR2Suit(s.piles[0].cards, s.extra[2], score);
    if (s.extra[3] == 3 || score >= 6) {
        return Move{Move::Kind::Action, -1, -1, -1, kEuchreActNameBase + static_cast<int>(best)};
    }
    return Move{Move::Kind::Action, -1, -1, -1, kEuchreActPass};
}

std::optional<Move> hintEuchre(const GameState& s) {
    if (s.outcome != GameOutcome::InProgress || s.aiTurnPending) return std::nullopt;
    if (s.internalPhase == kEuchrePhaseRoundOver) return Move{Move::Kind::Action, -1, -1, -1, kEuchreActNextRound};
    if (s.internalPhase == kEuchrePhaseR1 || s.internalPhase == kEuchrePhaseR2) return hintEuchreTrump(s);
    if (s.internalPhase == kEuchrePhaseDiscard) {
        return Move{Move::Kind::Transfer, 0, pickEuchreDiscardIdx(s.piles[0].cards, s.trumpSuit), 8, 0};
    }
    if (s.internalPhase == kEuchrePhasePlay && s.activeSeat == 0) {
        return Move{Move::Kind::Transfer, 0, pickEuchreAiCard(s, 0, s.piles[0].cards), 4, 0};
    }
    return std::nullopt;
}

// -----------------------------------------------------------------------------
// GameId 23: Oh Hell (7->1 rounds, Dealer Hook rule, 10 + tricks exact bonus)
// -----------------------------------------------------------------------------

constexpr int kOhPhaseBid = 0;
constexpr int kOhPhasePlay = 1;
constexpr int kOhPhaseSweep = 2;
constexpr int kOhPhaseRoundOver = 3;
constexpr int kOhActNextRound = 40;

int ohHellHookedBid(const GameState& s) noexcept {
    if (s.extra[2] != 3) return -1;
    const int forbidden = s.extra[1] - s.extra[3];
    return (forbidden >= 0 && forbidden <= s.extra[1]) ? forbidden : -1;
}

void refreshOhHellActions(GameState& s) {
    s.actions.clear();
    if (s.outcome != GameOutcome::InProgress) return;
    if (s.internalPhase == kOhPhaseBid && s.activeSeat == 0) {
        const int hooked = ohHellHookedBid(s);
        for (int b = 0; b <= s.extra[1]; ++b) {
            const bool allowed = (b != hooked);
            const std::string lbl = allowed ? ("Bid " + std::to_string(b))
                                            : ("Bid " + std::to_string(b) + " (Hook)");
            s.actions.push_back({"bid_" + std::to_string(b), lbl, b, allowed, false});
        }
    } else if (s.internalPhase == kOhPhaseRoundOver) {
        s.actions.push_back({"next_round", "Deal Next Round", kOhActNextRound, true, true});
    }
}

void startOhHellRound(GameState& s, std::vector<Card> deck) {
    s.rng.shuffle(deck);
    const int handSize = 8 - s.roundNumber; // 7, 6, 5, 4, 3, 2, 1
    std::size_t idx = 0;
    for (int r = 0; r < handSize; ++r) {
        for (int seat = 0; seat < 4; ++seat) {
            Card c = deck[idx++];
            c.setFaceUp(seat == 0);
            s.piles[static_cast<std::size_t>(seat)].cards.push_back(c);
        }
    }
    while (idx < deck.size()) {
        Card c = deck[idx++];
        c.setFaceUp(idx == deck.size());
        s.piles[9].cards.push_back(c);
    }
    sortHandCards(s.piles[0].cards);
    s.seatBids.fill(-1);
    s.seatTricks.fill(0);
    s.trumpSuit = s.piles[9].cards.back().suit();
    s.hasTrump = true;
    s.extra[0] = (s.roundNumber - 1) % 4; // dealer
    s.extra[1] = handSize;
    s.extra[2] = 0; // bidsDone
    s.extra[3] = 0; // bidSum
    s.extra[6] = 0; // tricksPlayed
    s.internalPhase = kOhPhaseBid;
    s.activeSeat = (s.extra[0] + 1) % 4;
    s.aiTurnPending = (s.activeSeat != 0);
    s.phaseLabel = "Bid (" + std::to_string(handSize) + " cards)";
    s.statusNote = "Round " + std::to_string(s.roundNumber) + "/7 (" + std::to_string(handSize) +
                   " cards, trump: " + suitLabel(s.trumpSuit) + "). Declare exact trick count.";
    refreshOhHellActions(s);
}

void dealOhHell(GameState& s, GameId id, std::uint32_t seed) {
    resetTrickState(s, id, seed, true, "Trump Stock");
    startOhHellRound(s, makeStandardDeck(false, 0));
}

int computeOhHellAiBid(const GameState& s, const std::vector<Card>& hand) noexcept {
    int halfTricks = 0;
    for (Card c : hand) {
        const int r = aceHighRank(c);
        if (c.suit() == s.trumpSuit) halfTricks += (r >= 10) ? 2 : 1;
        else if (r == 14) halfTricks += 2;
        else if (r == 13) halfTricks += 1;
    }
    int bid = std::clamp(halfTricks / 2, 0, s.extra[1]);
    const int hooked = ohHellHookedBid(s);
    if (bid == hooked) bid = (bid + 1 <= s.extra[1]) ? (bid + 1) : (bid - 1);
    return bid;
}

void recordOhHellBid(GameState& s, int seat, int bid, std::vector<GameEvent>& ev) {
    s.seatBids[static_cast<std::size_t>(seat)] = bid;
    s.extra[2] += 1;
    s.extra[3] += bid;
    s.statusNote = s.seatNames[static_cast<std::size_t>(seat)] + " bid " + std::to_string(bid) + ".";
    ev.push_back({GameEventKind::PhaseChanged, 255, seat, -1, 0.5f, bid, s.statusNote});
    if (s.extra[2] >= 4) {
        s.internalPhase = kOhPhasePlay;
        s.activeSeat = (s.extra[0] + 1) % 4;
        s.aiTurnPending = (s.activeSeat != 0);
        s.phaseLabel = std::string("Play (Trump: ") + suitLabel(s.trumpSuit) + ")";
    } else {
        s.activeSeat = (seat + 1) % 4;
        s.aiTurnPending = (s.activeSeat != 0);
    }
    refreshOhHellActions(s);
}

std::vector<int> legalOhHellIndices(const GameState& s, const std::vector<Card>& hand) {
    std::vector<int> out;
    const bool leading = (trickCount(s) == 0);
    const Suit lead = static_cast<Suit>(s.extra[5]);
    const bool mustFollow = !leading && handHasSuit(hand, lead);
    for (std::size_t i = 0; i < hand.size(); ++i) {
        if (!mustFollow || hand[i].suit() == lead) out.push_back(static_cast<int>(i));
    }
    return out;
}

int ohHellCardPower(Card c, Suit trump, Suit lead) noexcept {
    if (c.suit() == trump) return 100 + aceHighRank(c);
    if (c.suit() == lead) return aceHighRank(c);
    return 0;
}

int ohHellTrickWinner(const GameState& s) noexcept {
    const Suit lead = static_cast<Suit>(s.extra[5]);
    int winner = s.extra[4];
    int best = -1;
    for (int seat = 0; seat < 4; ++seat) {
        const auto& slot = s.piles[static_cast<std::size_t>(4 + seat)].cards;
        if (slot.empty()) continue;
        const int p = ohHellCardPower(slot[0], s.trumpSuit, lead);
        if (p > best) {
            best = p;
            winner = seat;
        }
    }
    return winner;
}

int pickCheapestOhHellWin(const std::vector<Card>& hand, const std::vector<int>& legal,
                          Suit trump, Suit lead, int curPower) noexcept {
    int cheapest = -1;
    int cheapestPow = 1000;
    for (int idx : legal) {
        const int p = ohHellCardPower(hand[static_cast<std::size_t>(idx)], trump, lead);
        if (p > curPower && p < cheapestPow) {
            cheapest = idx;
            cheapestPow = p;
        }
    }
    return cheapest;
}

int pickOhHellAiCard(const GameState& s, int seat, const std::vector<Card>& hand) {
    const auto legal = legalOhHellIndices(s, hand);
    if (legal.size() == 1) return legal[0];
    const bool needMore = s.seatTricks[static_cast<std::size_t>(seat)] < s.seatBids[static_cast<std::size_t>(seat)];
    if (trickCount(s) == 0) {
        if (!needMore) return pickLowestRankIdx(hand, legal);
        return *std::max_element(legal.begin(), legal.end(), [&](int a, int b) {
            return aceHighRank(hand[static_cast<std::size_t>(a)]) <
                   aceHighRank(hand[static_cast<std::size_t>(b)]);
        });
    }
    const Suit lead = static_cast<Suit>(s.extra[5]);
    const int curWinner = ohHellTrickWinner(s);
    const int curPower = ohHellCardPower(
        s.piles[static_cast<std::size_t>(4 + curWinner)].cards[0], s.trumpSuit, lead);
    if (needMore) {
        const int winIdx = pickCheapestOhHellWin(hand, legal, s.trumpSuit, lead, curPower);
        if (winIdx >= 0) return winIdx;
    }
    return *std::min_element(legal.begin(), legal.end(), [&](int a, int b) {
        return ohHellCardPower(hand[static_cast<std::size_t>(a)], s.trumpSuit, lead) <
               ohHellCardPower(hand[static_cast<std::size_t>(b)], s.trumpSuit, lead);
    });
}

void finishOhHellRound(GameState& s, std::vector<GameEvent>& ev) {
    for (int seat = 0; seat < 4; ++seat) {
        if (s.seatTricks[static_cast<std::size_t>(seat)] == s.seatBids[static_cast<std::size_t>(seat)]) {
            s.seatScores[static_cast<std::size_t>(seat)] += 10 + s.seatTricks[static_cast<std::size_t>(seat)];
        }
    }
    s.score = s.seatScores[0];
    if (s.roundNumber >= 7) {
        const int best = *std::max_element(s.seatScores.begin(), s.seatScores.end());
        int ties = 0;
        for (int v : s.seatScores) {
            if (v == best) ++ties;
        }
        const GameOutcome out =
            (s.seatScores[0] == best) ? (ties == 1 ? GameOutcome::Won : GameOutcome::Draw) : GameOutcome::Lost;
        const std::string msg = "Oh Hell 7-round schedule concluded. Your compliance score: " +
                                std::to_string(s.seatScores[0]) + " (high: " + std::to_string(best) + ").";
        emitFinalOutcome(s, out, "Schedule Concluded", msg, ev);
        return;
    }
    s.internalPhase = kOhPhaseRoundOver;
    s.aiTurnPending = false;
    s.phaseLabel = "Round Tabulated";
    s.statusNote = "Round " + std::to_string(s.roundNumber) + "/7 filed. Your total: " +
                   std::to_string(s.seatScores[0]) + " pts.";
    ev.push_back({GameEventKind::PhaseChanged, 255, -1, -1, 0.5f, s.score, s.statusNote});
    refreshOhHellActions(s);
}

void playOhHellCard(GameState& s, int seat, int idx, std::vector<GameEvent>& ev) {
    const bool isLead = (trickCount(s) == 0);
    const Card c = playCardFromSeat(s, seat, idx, ev);
    if (isLead) {
        s.extra[4] = seat;
        s.extra[5] = static_cast<int>(c.suit());
    }
    if (trickCount(s) < 4) {
        s.activeSeat = (seat + 1) % 4;
        s.aiTurnPending = (s.activeSeat != 0);
        s.statusNote = s.seatNames[static_cast<std::size_t>(seat)] + " played " + c.shortName() + ".";
        return;
    }
    const int winner = ohHellTrickWinner(s);
    s.seatTricks[static_cast<std::size_t>(winner)] += 1;
    s.activeSeat = winner;
    s.internalPhase = kOhPhaseSweep;
    s.aiTurnPending = true;
    s.statusNote = s.seatNames[static_cast<std::size_t>(winner)] + " takes the trick.";
}

bool applyOhHellBidMove(GameState& s, const Move& move, std::vector<GameEvent>& ev) {
    if (s.activeSeat != 0 || move.kind != Move::Kind::Action) return false;
    if (move.actionCode < 0 || move.actionCode > s.extra[1]) return false;
    if (move.actionCode == ohHellHookedBid(s)) return false;
    ++s.moves;
    recordOhHellBid(s, 0, move.actionCode, ev);
    return true;
}

bool applyOhHellPlayMove(GameState& s, const Move& move, std::vector<GameEvent>& ev) {
    if (s.activeSeat != 0) return false;
    const int idx = extractSouthPlayIndex(move, s.piles[0].cards.size());
    if (idx < 0) return false;
    const auto legal = legalOhHellIndices(s, s.piles[0].cards);
    if (std::find(legal.begin(), legal.end(), idx) == legal.end()) return false;
    ++s.moves;
    playOhHellCard(s, 0, idx, ev);
    return true;
}

bool applyOhHell(GameState& s, const Move& move, std::vector<GameEvent>& ev) {
    if (s.outcome != GameOutcome::InProgress || s.aiTurnPending) return false;
    if (s.internalPhase == kOhPhaseBid) return applyOhHellBidMove(s, move, ev);
    if (s.internalPhase == kOhPhaseRoundOver) {
        if (move.kind != Move::Kind::Action || move.actionCode != kOhActNextRound) return false;
        ++s.moves;
        ++s.roundNumber;
        startOhHellRound(s, gatherAllCards(s));
        ev.push_back({GameEventKind::Dealt, 255, -1, 0, 0.5f, s.roundNumber, "Next Oh Hell round dealt."});
        return true;
    }
    if (s.internalPhase == kOhPhasePlay) return applyOhHellPlayMove(s, move, ev);
    return false;
}

bool stepOhHellAi(GameState& s, std::vector<GameEvent>& ev) {
    if (s.outcome != GameOutcome::InProgress || !s.aiTurnPending) return false;
    if (s.internalPhase == kOhPhaseBid && s.activeSeat != 0) {
        const auto& hand = s.piles[static_cast<std::size_t>(s.activeSeat)].cards;
        recordOhHellBid(s, s.activeSeat, computeOhHellAiBid(s, hand), ev);
        return true;
    }
    if (s.internalPhase == kOhPhaseSweep) {
        sweepTrickToArchive(s, ev);
        s.extra[6] += 1;
        if (s.extra[6] >= s.extra[1]) {
            finishOhHellRound(s, ev);
            return true;
        }
        s.internalPhase = kOhPhasePlay;
        s.aiTurnPending = (s.activeSeat != 0);
        return true;
    }
    if (s.internalPhase == kOhPhasePlay && s.activeSeat != 0) {
        const auto& hand = s.piles[static_cast<std::size_t>(s.activeSeat)].cards;
        playOhHellCard(s, s.activeSeat, pickOhHellAiCard(s, s.activeSeat, hand), ev);
        return true;
    }
    return false;
}

std::vector<Move> legalOhHellBids(const GameState& s) {
    std::vector<Move> out;
    const int hooked = ohHellHookedBid(s);
    for (int b = 0; b <= s.extra[1]; ++b) {
        if (b != hooked) out.push_back({Move::Kind::Action, -1, -1, -1, b});
    }
    return out;
}

std::vector<Move> legalOhHell(const GameState& s) {
    std::vector<Move> out;
    if (s.outcome != GameOutcome::InProgress || s.aiTurnPending) return out;
    if (s.internalPhase == kOhPhaseBid && s.activeSeat == 0) return legalOhHellBids(s);
    if (s.internalPhase == kOhPhaseRoundOver) {
        out.push_back({Move::Kind::Action, -1, -1, -1, kOhActNextRound});
        return out;
    }
    if (s.internalPhase == kOhPhasePlay && s.activeSeat == 0) {
        for (int idx : legalOhHellIndices(s, s.piles[0].cards)) {
            out.push_back({Move::Kind::Transfer, 0, idx, 4, 0});
        }
    }
    return out;
}

std::optional<Move> hintOhHell(const GameState& s) {
    if (s.outcome != GameOutcome::InProgress || s.aiTurnPending) return std::nullopt;
    if (s.internalPhase == kOhPhaseRoundOver) return Move{Move::Kind::Action, -1, -1, -1, kOhActNextRound};
    if (s.internalPhase == kOhPhaseBid && s.activeSeat == 0) {
        return Move{Move::Kind::Action, -1, -1, -1, computeOhHellAiBid(s, s.piles[0].cards)};
    }
    if (s.internalPhase == kOhPhasePlay && s.activeSeat == 0) {
        return Move{Move::Kind::Transfer, 0, pickOhHellAiCard(s, 0, s.piles[0].cards), 4, 0};
    }
    return std::nullopt;
}

// -----------------------------------------------------------------------------
// Trick-Taking Family Dispatch Table (GameId 20..23)
// -----------------------------------------------------------------------------

constexpr std::array<FamilyHandler, 4> kTrickSubHandlers{{
    {dealHearts, applyHearts, stepHeartsAi, legalHearts, hintHearts, noAutoComplete, noAutoStep},
    {dealSpades, applySpades, stepSpadesAi, legalSpades, hintSpades, noAutoComplete, noAutoStep},
    {dealEuchre, applyEuchre, stepEuchreAi, legalEuchre, hintEuchre, noAutoComplete, noAutoStep},
    {dealOhHell, applyOhHell, stepOhHellAi, legalOhHell, hintOhHell, noAutoComplete, noAutoStep},
}};

std::size_t trickIndex(GameId id) noexcept {
    const auto v = static_cast<std::size_t>(id);
    const auto base = static_cast<std::size_t>(GameId::Hearts);
    return (v >= base && v < base + kTrickSubHandlers.size()) ? (v - base) : 0u;
}

void dispatchDeal(GameState& s, GameId id, std::uint32_t seed) {
    kTrickSubHandlers[trickIndex(id)].deal(s, id, seed);
}
bool dispatchApply(GameState& s, const Move& m, std::vector<GameEvent>& ev) {
    return kTrickSubHandlers[trickIndex(s.id)].apply(s, m, ev);
}
bool dispatchAi(GameState& s, std::vector<GameEvent>& ev) {
    return kTrickSubHandlers[trickIndex(s.id)].stepAi(s, ev);
}
std::vector<Move> dispatchLegal(const GameState& s) {
    return kTrickSubHandlers[trickIndex(s.id)].legal(s);
}
std::optional<Move> dispatchHint(const GameState& s) {
    return kTrickSubHandlers[trickIndex(s.id)].hint(s);
}

constexpr FamilyHandler kTrickHandler{
    dispatchDeal, dispatchApply, dispatchAi, dispatchLegal, dispatchHint, noAutoComplete, noAutoStep};

} // namespace

const FamilyHandler& trickHandler() noexcept { return kTrickHandler; }

} // namespace bc98
