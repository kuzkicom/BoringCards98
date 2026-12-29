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

namespace {

int skatJackRank(Suit s) noexcept {
    if (s == Suit::Clubs) return 4;
    if (s == Suit::Spades) return 3;
    if (s == Suit::Hearts) return 2;
    return 1; // Diamonds
}

int skatSuitPipOrder(Card c) noexcept {
    switch (c.rank()) {
    case Rank::Ace: return 8;
    case Rank::Ten: return 7;
    case Rank::King: return 6;
    case Rank::Queen: return 5;
    case Rank::Nine: return 4;
    case Rank::Eight: return 3;
    case Rank::Seven: return 2;
    default: return 1;
    }
}

int skatNullOrder(Card c) noexcept {
    return (c.rankValue() == 1) ? 14 : c.rankValue();
}

Suit skatContractSuit(int contract) noexcept {
    static constexpr std::array<Suit, 4> kSuits{
        Suit::Diamonds, Suit::Hearts, Suit::Spades, Suit::Clubs};
    return kSuits[static_cast<std::size_t>(contract & 3)];
}

int beloteTrumpOrder(Card c) noexcept {
    switch (c.rank()) {
    case Rank::Jack: return 8;
    case Rank::Nine: return 7;
    case Rank::Ace: return 6;
    case Rank::Ten: return 5;
    case Rank::King: return 4;
    case Rank::Queen: return 3;
    case Rank::Eight: return 2;
    default: return 1;
    }
}

int belotePlainOrder(Card c) noexcept {
    switch (c.rank()) {
    case Rank::Ace: return 8;
    case Rank::Ten: return 7;
    case Rank::King: return 6;
    case Rank::Queen: return 5;
    case Rank::Jack: return 4;
    case Rank::Nine: return 3;
    case Rank::Eight: return 2;
    default: return 1;
    }
}

int scopaSubsetQuality(std::span<const Card> table, std::uint32_t mask, bool isSweep) noexcept {
    int score = isSweep ? 100000 : 0;
    for (std::size_t i = 0; i < table.size(); ++i) {
        if ((mask & (1u << i)) == 0u) continue;
        const Card c = table[i];
        score += 100 + scopaPrimieraCardScore(c);
        if (c.suit() == Suit::Diamonds) score += 500;
        if (c.suit() == Suit::Diamonds && c.rank() == Rank::Seven) score += 5000;
    }
    return score;
}

int briscolaOrder(Card c) noexcept {
    switch (c.rank()) {
    case Rank::Ace: return 10;
    case Rank::Three: return 9;
    case Rank::King: return 8;
    case Rank::Queen: return 7;
    case Rank::Jack: return 6;
    case Rank::Two: return 1;
    default: return static_cast<int>(c.rankValue()) - 2; // 7->5, 6->4, 5->3, 4->2
    }
}

int schnapsenOrder(Card c) noexcept {
    switch (c.rank()) {
    case Rank::Ace: return 5;
    case Rank::Ten: return 4;
    case Rank::King: return 3;
    case Rank::Queen: return 2;
    default: return 1; // Jack
    }
}

int pinochleCount(std::span<const Card> hand, Suit s, Rank r) noexcept {
    int cnt = 0;
    for (Card c : hand) {
        if (c.suit() == s && c.rank() == r) ++cnt;
    }
    return cnt;
}

int pinochleAroundMultiplier(std::span<const Card> hand, Rank r) noexcept {
    int minPerSuit = 2;
    for (int s = 0; s < 4; ++s) {
        minPerSuit = std::min(minPerSuit, pinochleCount(hand, static_cast<Suit>(s), r));
    }
    return (minPerSuit == 2) ? 10 : minPerSuit; // 0, 1 (single), or 10 (double = 10x)
}

int scorePinochleTrumpSeq(std::span<const Card> hand, Suit trump) noexcept {
    const int a = pinochleCount(hand, trump, Rank::Ace);
    const int t = pinochleCount(hand, trump, Rank::Ten);
    const int k = pinochleCount(hand, trump, Rank::King);
    const int q = pinochleCount(hand, trump, Rank::Queen);
    const int j = pinochleCount(hand, trump, Rank::Jack);
    const int runs = std::min({a, t, k, q, j});
    if (runs == 2) return 1500;
    if (runs == 1) {
        const int extraMarriage = std::min(k - 1, q - 1);
        return 150 + extraMarriage * 40;
    }
    return std::min(k, q) * 40;
}

} // namespace

int skatCardPoints(Card c) noexcept {
    switch (c.rank()) {
    case Rank::Ace: return 11;
    case Rank::Ten: return 10;
    case Rank::King: return 4;
    case Rank::Queen: return 3;
    case Rank::Jack: return 2;
    default: return 0;
    }
}

// contract: 0=Diamonds, 1=Hearts, 2=Spades, 3=Clubs, 4=Grand, 5=Null
// Note: If lead card was a Trump in Suit/Grand, pass leadSuit = Suit::Spades with high bit?
// Wait: caller passes actual leadSuit; if lead card was a Jack in Suit/Grand, caller passes
// skatContractSuit(contract) for Suit, or for Grand any Jack beats non-Jack and non-Jack leadSuit works!
int skatCardStrength(Card c, int contract, Suit leadSuit) noexcept {
    if (contract == 5) {
        return (c.suit() == leadSuit) ? skatNullOrder(c) : 0;
    }
    if (c.rank() == Rank::Jack) return 396 + skatJackRank(c.suit());
    if (contract >= 0 && contract < 4 && c.suit() == skatContractSuit(contract)) {
        return 300 + skatSuitPipOrder(c);
    }
    return (c.suit() == leadSuit) ? (100 + skatSuitPipOrder(c)) : 0;
}

int beloteCardPoints(Card c, bool isTrump) noexcept {
    if (isTrump) {
        if (c.rank() == Rank::Jack) return 20;
        if (c.rank() == Rank::Nine) return 14;
    } else if (c.rank() == Rank::Jack) {
        return 2;
    }
    if (c.rank() == Rank::Ace) return 11;
    if (c.rank() == Rank::Ten) return 10;
    if (c.rank() == Rank::King) return 4;
    if (c.rank() == Rank::Queen) return 3;
    return 0;
}

int beloteCardStrength(Card c, Suit trumpSuit, Suit leadSuit) noexcept {
    if (c.suit() == trumpSuit) return 100 + beloteTrumpOrder(c);
    if (c.suit() == leadSuit) return 10 + belotePlainOrder(c);
    return 0;
}

int scopaCardValue(Card c) noexcept {
    const int r = c.rankValue();
    return (r <= 7) ? r : (r - 3); // J(11)->8, Q(12)->9, K(13)->10
}

int scopaPrimieraCardScore(Card c) noexcept {
    static constexpr std::array<int, 14> kTable{
        0, 16, 12, 13, 14, 15, 18, 21, 0, 0, 0, 10, 10, 10};
    const int r = c.rankValue();
    return (r >= 1 && r <= 13) ? kTable[static_cast<std::size_t>(r)] : 0;
}

std::uint32_t chooseScopaSingleEqual(std::span<const Card> table, int target) noexcept {
    std::uint32_t bestSingle = 0u;
    int bestScore = -1;
    for (std::size_t i = 0; i < table.size(); ++i) {
        if (scopaCardValue(table[i]) != target) continue;
        const std::uint32_t m = (1u << i);
        const int q = scopaSubsetQuality(table, m, table.size() == 1u);
        if (q > bestScore) {
            bestScore = q;
            bestSingle = m;
        }
    }
    return bestSingle;
}

int sumScopaMask(std::span<const Card> table, std::uint32_t mask, std::size_t n) noexcept {
    int sum = 0;
    for (std::size_t i = 0; i < n; ++i) {
        if ((mask & (1u << i)) != 0u) sum += scopaCardValue(table[i]);
    }
    return sum;
}

std::uint32_t chooseScopaCaptureMask(std::span<const Card> table, Card played) noexcept {
    if (table.empty()) return 0u;
    const int target = scopaCardValue(played);
    const std::uint32_t single = chooseScopaSingleEqual(table, target);
    if (single != 0u) return single;

    const std::size_t n = std::min<std::size_t>(table.size(), 12u);
    const std::uint32_t limit = (1u << n);
    std::uint32_t bestMask = 0u;
    int bestScore = -1;
    for (std::uint32_t mask = 1u; mask < limit; ++mask) {
        if (sumScopaMask(table, mask, n) != target) continue;
        const int q = scopaSubsetQuality(table, mask, mask == (limit - 1u) && n == table.size());
        if (q > bestScore) {
            bestScore = q;
            bestMask = mask;
        }
    }
    return bestMask;
}

int briscolaCardPoints(Card c) noexcept {
    switch (c.rank()) {
    case Rank::Ace: return 11;
    case Rank::Three: return 10;
    case Rank::King: return 4;
    case Rank::Queen: return 3;
    case Rank::Jack: return 2;
    default: return 0;
    }
}

int briscolaCardStrength(Card c, Suit trumpSuit, Suit leadSuit) noexcept {
    const int ord = briscolaOrder(c);
    if (c.suit() == trumpSuit) return 100 + ord;
    if (c.suit() == leadSuit) return 10 + ord;
    return 0;
}

int schnapsenCardPoints(Card c) noexcept {
    return skatCardPoints(c);
}

bool isLegalSchnapsenClosedPlay(std::span<const Card> hand, Card leadCard,
                                Suit trumpSuit, Card candidate) noexcept {
    const Suit leadSuit = leadCard.suit();
    const int leadOrd = schnapsenOrder(leadCard);
    bool hasHigherSame = false;
    bool hasSame = false;
    bool hasTrump = false;
    for (Card c : hand) {
        if (c.suit() == leadSuit) {
            hasSame = true;
            if (schnapsenOrder(c) > leadOrd) hasHigherSame = true;
        }
        if (c.suit() == trumpSuit) hasTrump = true;
    }
    if (hasHigherSame) return candidate.suit() == leadSuit && schnapsenOrder(candidate) > leadOrd;
    if (hasSame) return candidate.suit() == leadSuit;
    if (hasTrump) return candidate.suit() == trumpSuit;
    return true;
}

int scorePinochleMelds(std::span<const Card> hand, Suit trumpSuit) noexcept {
    int pts = scorePinochleTrumpSeq(hand, trumpSuit);
    pts += pinochleCount(hand, trumpSuit, Rank::Nine) * 10; // Dix
    for (int s = 0; s < 4; ++s) {
        const Suit suit = static_cast<Suit>(s);
        if (suit != trumpSuit) {
            pts += std::min(pinochleCount(hand, suit, Rank::King),
                            pinochleCount(hand, suit, Rank::Queen)) * 20;
        }
    }
    pts += pinochleAroundMultiplier(hand, Rank::Ace) * 100;
    pts += pinochleAroundMultiplier(hand, Rank::King) * 80;
    pts += pinochleAroundMultiplier(hand, Rank::Queen) * 60;
    pts += pinochleAroundMultiplier(hand, Rank::Jack) * 40;

    const int qs = pinochleCount(hand, Suit::Spades, Rank::Queen);
    const int jd = pinochleCount(hand, Suit::Diamonds, Rank::Jack);
    const int pin = std::min(qs, jd);
    if (pin == 2) pts += 300;
    else if (pin == 1) pts += 40;
    return pts;
}

} // namespace detail

namespace {

// -----------------------------------------------------------------------------
// Common European Helpers
// -----------------------------------------------------------------------------

const char* suitLabel(Suit s) noexcept {
    static constexpr std::array<const char*, 4> kNames{"Spades", "Hearts", "Clubs", "Diamonds"};
    return kNames[static_cast<std::size_t>(s) & 3u];
}

void emitWestOutcome(GameState& s, GameOutcome out, const std::string& label,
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

void moveAllToArchive(GameState& s, int srcPile, int dstPile, bool faceUp, std::vector<GameEvent>& ev) {
    auto& src = s.piles[static_cast<std::size_t>(srcPile)].cards;
    auto& dst = s.piles[static_cast<std::size_t>(dstPile)].cards;
    while (!src.empty()) {
        Card c = src.back();
        src.pop_back();
        c.setFaceUp(faceUp);
        dst.push_back(c);
        ev.push_back({GameEventKind::CardMoved, c.uid(), srcPile, dstPile,
                      s.piles[static_cast<std::size_t>(dstPile)].normX, 0, ""});
    }
}

bool isWestHumanTurn(const GameState& s) noexcept {
    return s.outcome == GameOutcome::InProgress && !s.aiTurnPending && s.activeSeat == 0;
}

bool isWestCardPlayTarget(const GameState& s, const Move& m, int minDst, int maxDst) noexcept {
    if (m.srcPile != 0 || m.cardIndex < 0 ||
        static_cast<std::size_t>(m.cardIndex) >= s.piles[0].cards.size()) {
        return false;
    }
    return m.kind != Move::Kind::Transfer || (m.dstPile >= minDst && m.dstPile <= maxDst);
}

std::vector<int> westSelectedIndices(const GameState& s, int pileIdx) {
    std::vector<int> out;
    const auto& cards = s.piles[static_cast<std::size_t>(pileIdx)].cards;
    for (std::size_t i = 0; i < cards.size(); ++i) {
        if (s.selected[cards[i].uid()] != 0u) out.push_back(static_cast<int>(i));
    }
    return out;
}

// -----------------------------------------------------------------------------
// GameId 34: Skat (3-player German classic: You, West, East; 32 cards)
// Contracts: 0=Diamonds, 1=Hearts, 2=Spades, 3=Clubs, 4=Grand, 5=Null, 10=Pass
// Piles: 0=South, 1=Gary, 2=Brenda, 3..5=Trick 0..2, 6=Skat, 7=DeclarerWon, 8=DefendersWon
// extra[0]=contract, extra[1]=declarer, extra[2]=leader, extra[3]=leadDomain(0..3 or 4=Trump),
// extra[4]=tricksDone
// -----------------------------------------------------------------------------

constexpr int kSkatPhaseContract = 0;
constexpr int kSkatPhaseBury = 1;
constexpr int kSkatPhasePlay = 2;
constexpr int kSkatPhaseSweep = 3;

constexpr int kSkatActPass = 10;
constexpr int kSkatActConfirmBury = 11;

const char* skatContractName(int contract) noexcept {
    static constexpr std::array<const char*, 6> kNames{
        "Diamonds", "Hearts", "Spades", "Clubs", "Grand", "Null"};
    return (contract >= 0 && contract < 6) ? kNames[static_cast<std::size_t>(contract)] : "Pass";
}

int skatDomain(Card c, int contract) noexcept {
    if (contract != 5 && (c.rank() == Rank::Jack ||
                          (contract < 4 && c.suit() == detail::skatContractSuit(contract)))) {
        return 4; // Trump domain
    }
    return static_cast<int>(c.suit());
}

void sortSkatHand(std::vector<Card>& cards, int contract) {
    std::sort(cards.begin(), cards.end(), [contract](Card a, Card b) {
        const int da = skatDomain(a, contract);
        const int db = skatDomain(b, contract);
        if (da != db) return da < db;
        return detail::skatCardStrength(a, contract, a.suit()) <
               detail::skatCardStrength(b, contract, b.suit());
    });
}

void refreshSkatActions(GameState& s) {
    s.actions.clear();
    if (s.outcome != GameOutcome::InProgress || s.aiTurnPending || s.activeSeat != 0) return;
    if (s.internalPhase == kSkatPhaseContract) {
        s.actions.push_back({"clubs", "Clubs", 3, true, true});
        s.actions.push_back({"spades", "Spades", 2, true, false});
        s.actions.push_back({"hearts", "Hearts", 1, true, false});
        s.actions.push_back({"diamonds", "Diamonds", 0, true, false});
        s.actions.push_back({"grand", "Grand", 4, true, false});
        s.actions.push_back({"null_game", "Null", 5, true, false});
        s.actions.push_back({"pass", "Pass", kSkatActPass, true, false});
    } else if (s.internalPhase == kSkatPhaseBury) {
        const auto sel = westSelectedIndices(s, 0);
        s.actions.push_back({"bury", "Bury 2 to Skat", kSkatActConfirmBury,
                             sel.size() == 2u, sel.size() == 2u});
    }
}

void dealSkat(GameState& s, GameId id, std::uint32_t seed) {
    s = GameState{};
    s.id = id;
    s.seed = seed;
    s.rng = Rng(seed ? seed : 1u);
    s.seatNames[2] = "East";
    s.piles = {
        {PileRole::HandSouth, PileFan::FanHorizontal, 0.50f, 0.84f, 0.050f, 0.0f, {}, "You", 0},
        {PileRole::HandWest, PileFan::FanVertical, 0.10f, 0.45f, 0.0f, 0.024f, {}, "West", 1},
        {PileRole::HandEast, PileFan::FanVertical, 0.90f, 0.45f, 0.0f, 0.024f, {}, "East", 2},
        {PileRole::TrickCenter, PileFan::Stacked, 0.50f, 0.60f, 0.0f, 0.0f, {}, "South", 0},
        {PileRole::TrickCenter, PileFan::Stacked, 0.38f, 0.45f, 0.0f, 0.0f, {}, "West", 1},
        {PileRole::TrickCenter, PileFan::Stacked, 0.62f, 0.45f, 0.0f, 0.0f, {}, "East", 2},
        {PileRole::Reserve, PileFan::FanHorizontal, 0.50f, 0.16f, 0.055f, 0.0f, {}, "Skat (2)", -1},
        {PileRole::Discard, PileFan::Stacked, 0.84f, 0.82f, 0.0f, 0.0f, {}, "Declarer Tricks", -1},
        {PileRole::Discard, PileFan::Stacked, 0.16f, 0.82f, 0.0f, 0.0f, {}, "Defender Tricks", -1},
    };
    auto deck = makeStrippedDeck(7, true, false, 0);
    s.rng.shuffle(deck);
    for (int i = 0; i < 30; ++i) {
        const int seat = i % 3;
        Card c = deck[static_cast<std::size_t>(i)];
        c.setFaceUp(seat == 0);
        s.piles[static_cast<std::size_t>(seat)].cards.push_back(c);
    }
    s.piles[6].cards.push_back(deck[30]);
    s.piles[6].cards.push_back(deck[31]);
    sortSkatHand(s.piles[0].cards, 3);
    s.internalPhase = kSkatPhaseContract;
    s.activeSeat = 0;
    s.aiTurnPending = false;
    s.phaseLabel = "Skat Contract";
    s.statusNote = "Declare Clubs, Spades, Hearts, Diamonds, Grand, Null, or Pass.";
    refreshSkatActions(s);
}

int chooseBestSkatAiContract(const std::vector<Card>& hand) noexcept {
    std::array<int, 4> counts{};
    int jacks = 0;
    for (Card c : hand) {
        if (c.rank() == Rank::Jack) ++jacks;
        else counts[static_cast<std::size_t>(c.suit())]++;
    }
    if (jacks >= 3) return 4; // Grand
    static constexpr std::array<Suit, 4> kMap{
        Suit::Diamonds, Suit::Hearts, Suit::Spades, Suit::Clubs};
    int bestC = 0;
    int bestN = -1;
    for (int c = 0; c < 4; ++c) {
        const int n = counts[static_cast<std::size_t>(kMap[static_cast<std::size_t>(c)])];
        if (n >= bestN) {
            bestN = n;
            bestC = c;
        }
    }
    return bestC;
}

void beginSkatPlay(GameState& s) {
    const int contract = s.extra[0];
    s.hasTrump = (contract < 4);
    if (s.hasTrump) s.trumpSuit = detail::skatContractSuit(contract);
    s.internalPhase = kSkatPhasePlay;
    s.activeSeat = 0; // Forehand leads Trick 1
    s.extra[2] = 0;
    s.aiTurnPending = false;
    s.phaseLabel = std::string("Skat: ") + skatContractName(contract) +
                   " (" + s.seatNames[static_cast<std::size_t>(s.extra[1])] + ")";
    refreshSkatActions(s);
}

int skatTrickCount(const GameState& s) noexcept {
    int c = 0;
    for (int i = 0; i < 3; ++i) {
        if (!s.piles[static_cast<std::size_t>(3 + i)].cards.empty()) ++c;
    }
    return c;
}

std::vector<int> legalSkatIndices(const GameState& s, int seat) {
    const auto& hand = s.piles[static_cast<std::size_t>(seat)].cards;
    std::vector<int> out;
    if (skatTrickCount(s) == 0) {
        for (std::size_t i = 0; i < hand.size(); ++i) out.push_back(static_cast<int>(i));
        return out;
    }
    const int contract = s.extra[0];
    const int leadDom = s.extra[3];
    const bool hasDom = std::any_of(hand.begin(), hand.end(), [&](Card c) {
        return skatDomain(c, contract) == leadDom;
    });
    for (std::size_t i = 0; i < hand.size(); ++i) {
        if (!hasDom || skatDomain(hand[i], contract) == leadDom) out.push_back(static_cast<int>(i));
    }
    return out;
}

int skatTrickWinner(const GameState& s) noexcept {
    const int contract = s.extra[0];
    const int leader = s.extra[2];
    const Card leadCard = s.piles[static_cast<std::size_t>(3 + leader)].cards[0];
    const Suit leadSuit = leadCard.suit();
    int winner = leader;
    int best = -1;
    for (int seat = 0; seat < 3; ++seat) {
        const auto& slot = s.piles[static_cast<std::size_t>(3 + seat)].cards;
        if (slot.empty()) continue;
        const int p = detail::skatCardStrength(slot[0], contract, leadSuit);
        if (p > best) {
            best = p;
            winner = seat;
        }
    }
    return winner;
}

void concludeSkatDeal(GameState& s, std::vector<GameEvent>& ev) {
    const int contract = s.extra[0];
    const int decl = s.extra[1];
    int declPts = 0;
    for (Card c : s.piles[7].cards) declPts += detail::skatCardPoints(c);
    const bool declWon = (contract == 5) ? (s.seatTricks[static_cast<std::size_t>(decl)] == 0)
                                         : (declPts >= 61);
    const bool youWon = (decl == 0) ? declWon : !declWon;
    s.seatScores[static_cast<std::size_t>(decl)] = declPts;
    s.score = (decl == 0) ? declPts : (120 - declPts);
    const std::string msg = s.seatNames[static_cast<std::size_t>(decl)] + " (" +
                            skatContractName(contract) + ") scored " + std::to_string(declPts) +
                            "/120 pts (" + (declWon ? "contract fulfilled" : "contract defeated") + ").";
    emitWestOutcome(s, youWon ? GameOutcome::Won : GameOutcome::Lost,
                    declWon ? "Skat Contract Fulfilled" : "Skat Contract Defeated", msg, ev);
}

void playSkatCard(GameState& s, int seat, int idx, std::vector<GameEvent>& ev) {
    const bool isLead = (skatTrickCount(s) == 0);
    auto& hand = s.piles[static_cast<std::size_t>(seat)].cards;
    Card c = hand[static_cast<std::size_t>(idx)];
    hand.erase(hand.begin() + idx);
    c.setFaceUp(true);
    s.piles[static_cast<std::size_t>(3 + seat)].cards.push_back(c);
    ev.push_back({GameEventKind::CardMoved, c.uid(), seat, 3 + seat,
                  s.piles[static_cast<std::size_t>(3 + seat)].normX, seat, ""});
    if (isLead) {
        s.extra[2] = seat;
        s.extra[3] = skatDomain(c, s.extra[0]);
    }
    if (skatTrickCount(s) < 3) {
        s.activeSeat = (seat + 1) % 3;
        s.aiTurnPending = (s.activeSeat != 0);
        return;
    }
    const int winner = skatTrickWinner(s);
    s.seatTricks[static_cast<std::size_t>(winner)] += 1;
    s.activeSeat = winner;
    s.internalPhase = kSkatPhaseSweep;
    s.aiTurnPending = true;
    s.statusNote = s.seatNames[static_cast<std::size_t>(winner)] + " takes the trick.";
}

int pickSkatAiCard(const GameState& s, int seat) {
    const auto legal = legalSkatIndices(s, seat);
    const auto& hand = s.piles[static_cast<std::size_t>(seat)].cards;
    const int contract = s.extra[0];
    const bool avoid = (contract == 5 && seat == s.extra[1]);
    if (avoid) {
        return *std::min_element(legal.begin(), legal.end(), [&](int a, int b) {
            return detail::skatNullOrder(hand[static_cast<std::size_t>(a)]) <
                   detail::skatNullOrder(hand[static_cast<std::size_t>(b)]);
        });
    }
    const Suit leadSuit = (skatTrickCount(s) == 0)
                              ? hand[static_cast<std::size_t>(legal[0])].suit()
                              : s.piles[static_cast<std::size_t>(3 + s.extra[2])].cards[0].suit();
    return *std::max_element(legal.begin(), legal.end(), [&](int a, int b) {
        return detail::skatCardStrength(hand[static_cast<std::size_t>(a)], contract, leadSuit) <
               detail::skatCardStrength(hand[static_cast<std::size_t>(b)], contract, leadSuit);
    });
}

bool applySkatContract(GameState& s, int code, std::vector<GameEvent>& ev) {
    if (code == kSkatActPass) {
        s.extra[1] = 1;
        s.extra[0] = chooseBestSkatAiContract(s.piles[1].cards);
        moveAllToArchive(s, 6, 1, false, ev);
        auto& gary = s.piles[1].cards;
        sortSkatHand(gary, s.extra[0]);
        for (int k = 0; k < 2; ++k) {
            Card b = gary.front();
            gary.erase(gary.begin());
            b.setFaceUp(false);
            s.piles[7].cards.push_back(b);
            ev.push_back({GameEventKind::CardMoved, b.uid(), 1, 7, s.piles[7].normX, 0, ""});
        }
        s.statusNote = "You passed. West declares " +
                       std::string(skatContractName(s.extra[0])) + ". You lead Trick 1.";
        beginSkatPlay(s);
        return true;
    }
    if (code < 0 || code > 5) return false;
    s.extra[0] = code;
    s.extra[1] = 0;
    moveAllToArchive(s, 6, 0, true, ev);
    sortSkatHand(s.piles[0].cards, code);
    s.internalPhase = kSkatPhaseBury;
    s.phaseLabel = "Skat Druecken";
    s.statusNote = "Skat picked up. Select 2 cards to bury into your Skat pile (points count for you!).";
    refreshSkatActions(s);
    return true;
}

bool toggleSkatBuryCard(GameState& s, const Move& m) {
    if (m.kind != Move::Kind::SelectCard && m.kind != Move::Kind::ClickPile) return false;
    if (m.srcPile != 0 || m.cardIndex < 0 ||
        static_cast<std::size_t>(m.cardIndex) >= s.piles[0].cards.size()) {
        return false;
    }
    const Card c = s.piles[0].cards[static_cast<std::size_t>(m.cardIndex)];
    const bool cur = (s.selected[c.uid()] != 0u);
    if (!cur && westSelectedIndices(s, 0).size() >= 2u) return false;
    s.selected[c.uid()] = cur ? 0u : 1u;
    ++s.moves;
    refreshSkatActions(s);
    return true;
}

bool applySkatBury(GameState& s, const Move& m, std::vector<GameEvent>& ev) {
    if (m.kind == Move::Kind::Action && m.actionCode == kSkatActConfirmBury) {
        const auto sel = westSelectedIndices(s, 0);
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
        s.statusNote = "2 cards buried to Skat. Lead Trick 1.";
        beginSkatPlay(s);
        return true;
    }
    return toggleSkatBuryCard(s, m);
}

bool applySkat(GameState& s, const Move& m, std::vector<GameEvent>& ev) {
    if (!isWestHumanTurn(s)) return false;
    if (s.internalPhase == kSkatPhaseContract) {
        if (m.kind != Move::Kind::Action || !applySkatContract(s, m.actionCode, ev)) return false;
        ++s.moves;
        return true;
    }
    if (s.internalPhase == kSkatPhaseBury) return applySkatBury(s, m, ev);
    const auto legal = legalSkatIndices(s, 0);
    if (s.internalPhase == kSkatPhasePlay && isWestCardPlayTarget(s, m, 3, 5) &&
        std::find(legal.begin(), legal.end(), m.cardIndex) != legal.end()) {
        ++s.moves;
        playSkatCard(s, 0, m.cardIndex, ev);
        return true;
    }
    return false;
}

bool isSkatDealOver(const GameState& s) noexcept {
    if (s.extra[4] >= 10) return true;
    return s.extra[0] == 5 && s.seatTricks[static_cast<std::size_t>(s.extra[1])] > 0;
}

bool stepSkatAi(GameState& s, std::vector<GameEvent>& ev) {
    if (s.outcome != GameOutcome::InProgress || !s.aiTurnPending) return false;
    if (s.internalPhase == kSkatPhaseSweep) {
        const int dst = (s.activeSeat == s.extra[1]) ? 7 : 8;
        for (int i = 0; i < 3; ++i) moveAllToArchive(s, 3 + i, dst, false, ev);
        s.extra[4] += 1;
        if (isSkatDealOver(s)) {
            concludeSkatDeal(s, ev);
            return true;
        }
        s.internalPhase = kSkatPhasePlay;
        s.aiTurnPending = (s.activeSeat != 0);
        return true;
    }
    if (s.internalPhase == kSkatPhasePlay && s.activeSeat != 0) {
        playSkatCard(s, s.activeSeat, pickSkatAiCard(s, s.activeSeat), ev);
        return true;
    }
    return false;
}

std::vector<Move> legalSkatBuryMoves(const GameState& s) {
    std::vector<Move> out;
    const auto sel = westSelectedIndices(s, 0);
    if (sel.size() == 2u) out.push_back({Move::Kind::Action, -1, -1, -1, kSkatActConfirmBury});
    for (std::size_t i = 0; i < s.piles[0].cards.size(); ++i) {
        const bool isSel = (s.selected[s.piles[0].cards[i].uid()] != 0u);
        if (isSel || sel.size() < 2u) out.push_back({Move::Kind::SelectCard, 0, static_cast<int>(i), -1, 0});
    }
    return out;
}

std::vector<Move> legalSkat(const GameState& s) {
    std::vector<Move> out;
    if (!isWestHumanTurn(s)) return out;
    if (s.internalPhase == kSkatPhaseContract) {
        for (const auto& act : s.actions) out.push_back({Move::Kind::Action, -1, -1, -1, act.code});
    } else if (s.internalPhase == kSkatPhaseBury) {
        return legalSkatBuryMoves(s);
    } else if (s.internalPhase == kSkatPhasePlay) {
        for (int idx : legalSkatIndices(s, 0)) out.push_back({Move::Kind::Transfer, 0, idx, 3, 0});
    }
    return out;
}

std::optional<Move> hintSkat(const GameState& s) {
    if (s.outcome != GameOutcome::InProgress || s.aiTurnPending || s.activeSeat != 0) return std::nullopt;
    if (s.internalPhase == kSkatPhaseContract) {
        return Move{Move::Kind::Action, -1, -1, -1, chooseBestSkatAiContract(s.piles[0].cards)};
    }
    if (s.internalPhase == kSkatPhaseBury) {
        const auto sel = westSelectedIndices(s, 0);
        if (sel.size() == 2u) return Move{Move::Kind::Action, -1, -1, -1, kSkatActConfirmBury};
        for (std::size_t i = 0; i < s.piles[0].cards.size(); ++i) {
            if (s.selected[s.piles[0].cards[i].uid()] == 0u) {
                return Move{Move::Kind::SelectCard, 0, static_cast<int>(i), -1, 0};
            }
        }
    }
    if (s.internalPhase == kSkatPhasePlay) {
        return Move{Move::Kind::Transfer, 0, pickSkatAiCard(s, 0), 3, 0};
    }
    return std::nullopt;
}

// -----------------------------------------------------------------------------
// GameId 35: Belote (4-player French partnership: You+North vs West+East, 32 cards)
// Piles: 0..3=Hands, 4..7=Trick 0..3, 8=South/North Won, 9=ProposedTrump,
//        10=Talon, 11=West/East Won
// extra[0]=takerTeam(0/1), extra[1]=passes, extra[2]=leader, extra[3]=leadSuit,
// extra[4]=tricksDone, extra[5]=beloteHolder(-1..3), extra[6]=belotePlayedCount(0..2)
// -----------------------------------------------------------------------------

constexpr int kBelPhaseBid1 = 0;
constexpr int kBelPhaseBid2 = 1;
constexpr int kBelPhasePlay = 2;
constexpr int kBelPhaseSweep = 3;

constexpr int kBelActTakeTrump = 1;
constexpr int kBelActPass = 2;
constexpr int kBelActSuitBase = 10; // 10..13

void sortBeloteHand(std::vector<Card>& cards, Suit trump) {
    std::sort(cards.begin(), cards.end(), [trump](Card a, Card b) {
        if ((a.suit() == trump) != (b.suit() == trump)) return a.suit() != trump;
        if (a.suit() != b.suit()) return static_cast<int>(a.suit()) < static_cast<int>(b.suit());
        return detail::beloteCardStrength(a, trump, a.suit()) <
               detail::beloteCardStrength(b, trump, b.suit());
    });
}

void refreshBeloteActions(GameState& s) {
    s.actions.clear();
    if (s.outcome != GameOutcome::InProgress || s.aiTurnPending || s.activeSeat != 0) return;
    if (s.internalPhase == kBelPhaseBid1) {
        s.actions.push_back({"take_trump",
                             std::string("Take Trump (") + suitLabel(s.trumpSuit) + ")",
                             kBelActTakeTrump, true, true});
        s.actions.push_back({"pass", "Pass", kBelActPass, true, false});
    } else if (s.internalPhase == kBelPhaseBid2) {
        const Suit turned = s.piles[9].cards.empty() ? Suit::Spades : s.piles[9].cards[0].suit();
        for (int suit = 0; suit < 4; ++suit) {
            if (static_cast<Suit>(suit) == turned) continue;
            s.actions.push_back({"suit_" + std::to_string(suit),
                                 std::string("Take ") + suitLabel(static_cast<Suit>(suit)),
                                 kBelActSuitBase + suit, true, false});
        }
        s.actions.push_back({"pass", "Pass", kBelActPass, true, false});
    }
}

void dealBelote(GameState& s, GameId id, std::uint32_t seed) {
    s = GameState{};
    s.id = id;
    s.seed = seed;
    s.rng = Rng(seed ? seed : 1u);
    s.piles = {
        {PileRole::HandSouth, PileFan::FanHorizontal, 0.50f, 0.84f, 0.052f, 0.0f, {}, "You", 0},
        {PileRole::HandWest, PileFan::FanVertical, 0.09f, 0.48f, 0.0f, 0.025f, {}, "West", 1},
        {PileRole::HandNorth, PileFan::FanHorizontal, 0.50f, 0.12f, 0.032f, 0.0f, {}, "North (Partner)", 2},
        {PileRole::HandEast, PileFan::FanVertical, 0.91f, 0.48f, 0.0f, 0.025f, {}, "East", 3},
        {PileRole::TrickCenter, PileFan::Stacked, 0.50f, 0.59f, 0.0f, 0.0f, {}, "South", 0},
        {PileRole::TrickCenter, PileFan::Stacked, 0.38f, 0.48f, 0.0f, 0.0f, {}, "West", 1},
        {PileRole::TrickCenter, PileFan::Stacked, 0.50f, 0.37f, 0.0f, 0.0f, {}, "North", 2},
        {PileRole::TrickCenter, PileFan::Stacked, 0.62f, 0.48f, 0.0f, 0.0f, {}, "East", 3},
        {PileRole::Discard, PileFan::Stacked, 0.84f, 0.82f, 0.0f, 0.0f, {}, "Your Partnership", -1},
        {PileRole::Reserve, PileFan::Stacked, 0.22f, 0.24f, 0.0f, 0.0f, {}, "Proposed Trump", -1},
        {PileRole::Stock, PileFan::Stacked, 0.13f, 0.24f, 0.0f, 0.0f, {}, "Talon", -1},
        {PileRole::Discard, PileFan::Stacked, 0.16f, 0.82f, 0.0f, 0.0f, {}, "Opponent Tricks", -1},
    };
    auto deck = makeStrippedDeck(7, true, false, 0);
    s.rng.shuffle(deck);
    for (int i = 0; i < 20; ++i) {
        const int seat = i % 4;
        Card c = deck[static_cast<std::size_t>(i)];
        c.setFaceUp(seat == 0);
        s.piles[static_cast<std::size_t>(seat)].cards.push_back(c);
    }
    Card prop = deck[20];
    prop.setFaceUp(true);
    s.piles[9].cards.push_back(prop);
    for (std::size_t i = 21; i < deck.size(); ++i) s.piles[10].cards.push_back(deck[i]);
    s.trumpSuit = prop.suit();
    s.hasTrump = true;
    sortBeloteHand(s.piles[0].cards, s.trumpSuit);
    s.internalPhase = kBelPhaseBid1;
    s.activeSeat = 0;
    s.extra[5] = -1;
    s.phaseLabel = "Belote Bidding";
    s.statusNote = "Proposed Trump: " + prop.formalName() + ". Take Trump or Pass.";
    refreshBeloteActions(s);
}

int findBeloteRebeloteHolder(const GameState& s) noexcept {
    const Card kT = Card::make(s.trumpSuit, Rank::King);
    const Card qT = Card::make(s.trumpSuit, Rank::Queen);
    for (int seat = 0; seat < 4; ++seat) {
        bool hasK = false;
        bool hasQ = false;
        for (Card c : s.piles[static_cast<std::size_t>(seat)].cards) {
            if (c.sameIdentity(kT)) hasK = true;
            if (c.sameIdentity(qT)) hasQ = true;
        }
        if (hasK && hasQ) return seat;
    }
    return -1;
}

void completeBeloteDeal(GameState& s, int takerSeat, Suit trump, std::vector<GameEvent>& ev) {
    s.trumpSuit = trump;
    s.hasTrump = true;
    s.extra[0] = takerSeat % 2;
    if (!s.piles[9].cards.empty()) {
        Card up = s.piles[9].cards.back();
        s.piles[9].cards.pop_back();
        up.setFaceUp(takerSeat == 0);
        s.piles[static_cast<std::size_t>(takerSeat)].cards.push_back(up);
        ev.push_back({GameEventKind::CardMoved, up.uid(), 9, takerSeat,
                      s.piles[static_cast<std::size_t>(takerSeat)].normX, takerSeat, ""});
    }
    for (int seat = 0; seat < 4; ++seat) {
        while (s.piles[static_cast<std::size_t>(seat)].cards.size() < 8u && !s.piles[10].cards.empty()) {
            Card c = s.piles[10].cards.back();
            s.piles[10].cards.pop_back();
            c.setFaceUp(seat == 0);
            s.piles[static_cast<std::size_t>(seat)].cards.push_back(c);
            ev.push_back({GameEventKind::CardMoved, c.uid(), 10, seat,
                          s.piles[static_cast<std::size_t>(seat)].normX, seat, ""});
        }
    }
    sortBeloteHand(s.piles[0].cards, s.trumpSuit);
    s.extra[5] = findBeloteRebeloteHolder(s);
    s.extra[6] = 0;
    s.internalPhase = kBelPhasePlay;
    s.activeSeat = 0;
    s.extra[2] = 0;
    s.aiTurnPending = false;
    s.phaseLabel = std::string("Trump: ") + suitLabel(s.trumpSuit);
    s.statusNote = s.seatNames[static_cast<std::size_t>(takerSeat)] +
                   " took Trump (" + suitLabel(s.trumpSuit) + "). You lead Trick 1.";
    refreshBeloteActions(s);
}

int beloteTrickCount(const GameState& s) noexcept {
    int n = 0;
    for (int i = 4; i < 8; ++i) {
        if (!s.piles[static_cast<std::size_t>(i)].cards.empty()) ++n;
    }
    return n;
}

int beloteCurrentWinner(const GameState& s, int& outBestTrumpStr) noexcept {
    const Suit lead = static_cast<Suit>(s.extra[3]);
    int winner = s.extra[2];
    int best = -1;
    outBestTrumpStr = -1;
    for (int seat = 0; seat < 4; ++seat) {
        const auto& slot = s.piles[static_cast<std::size_t>(4 + seat)].cards;
        if (slot.empty()) continue;
        const int p = detail::beloteCardStrength(slot[0], s.trumpSuit, lead);
        if (slot[0].suit() == s.trumpSuit) outBestTrumpStr = std::max(outBestTrumpStr, p);
        if (p > best) {
            best = p;
            winner = seat;
        }
    }
    return winner;
}

void partitionBeloteHand(const std::vector<Card>& hand, Suit lead, Suit trump, int highTrump,
                         std::vector<int>& sameSuit, std::vector<int>& higherTrump,
                         std::vector<int>& anyTrump) {
    for (std::size_t i = 0; i < hand.size(); ++i) {
        const Card c = hand[i];
        if (c.suit() == lead) sameSuit.push_back(static_cast<int>(i));
        if (c.suit() == trump) {
            anyTrump.push_back(static_cast<int>(i));
            if (detail::beloteCardStrength(c, trump, lead) > highTrump) {
                higherTrump.push_back(static_cast<int>(i));
            }
        }
    }
}

std::vector<int> legalBeloteIndices(const GameState& s, int seat) {
    const auto& hand = s.piles[static_cast<std::size_t>(seat)].cards;
    std::vector<int> all(hand.size());
    for (std::size_t i = 0; i < hand.size(); ++i) all[i] = static_cast<int>(i);
    if (beloteTrickCount(s) == 0) return all;

    const Suit lead = static_cast<Suit>(s.extra[3]);
    int highTrump = -1;
    const int curWinner = beloteCurrentWinner(s, highTrump);
    std::vector<int> sameSuit;
    std::vector<int> higherTrump;
    std::vector<int> anyTrump;
    partitionBeloteHand(hand, lead, s.trumpSuit, highTrump, sameSuit, higherTrump, anyTrump);

    if (!sameSuit.empty()) {
        return (lead == s.trumpSuit && !higherTrump.empty()) ? higherTrump : sameSuit;
    }
    if (curWinner % 2 == seat % 2) return all;
    return !higherTrump.empty() ? higherTrump : (!anyTrump.empty() ? anyTrump : all);
}

int sumBelotePile(const std::vector<Card>& cards, Suit trump) noexcept {
    int pts = 0;
    for (Card c : cards) pts += detail::beloteCardPoints(c, c.suit() == trump);
    return pts;
}

void finalizeBeloteDeal(GameState& s, int lastWinner, std::vector<GameEvent>& ev) {
    const int beloteTeam = (s.extra[5] >= 0 && s.extra[6] >= 2) ? (s.extra[5] % 2) : -1;
    std::array<int, 2> pts{sumBelotePile(s.piles[8].cards, s.trumpSuit),
                           sumBelotePile(s.piles[11].cards, s.trumpSuit)};
    pts[static_cast<std::size_t>(lastWinner % 2)] += 10; // Dix de Der
    if (beloteTeam >= 0) pts[static_cast<std::size_t>(beloteTeam)] += 20;

    const int taker = s.extra[0];
    const bool rempli = pts[static_cast<std::size_t>(taker)] > pts[static_cast<std::size_t>(1 - taker)];
    if (!rempli) {
        pts[static_cast<std::size_t>(taker)] = (beloteTeam == taker) ? 20 : 0;
        pts[static_cast<std::size_t>(1 - taker)] = 162 + (beloteTeam == 1 - taker ? 20 : 0);
    }
    s.seatScores = {pts[0], pts[1], pts[0], pts[1]};
    s.score = pts[0];
    const GameOutcome out = (pts[0] > pts[1]) ? GameOutcome::Won
                                              : (pts[0] < pts[1] ? GameOutcome::Lost : GameOutcome::Draw);
    const std::string msg = "Final Belote score (incl. Dix de Der): You+North " +
                            std::to_string(pts[0]) + " vs West+East " + std::to_string(pts[1]) + ".";
    emitWestOutcome(s, out, rempli ? "Contrat Rempli" : "Dedans!", msg, ev);
}

void playBeloteCard(GameState& s, int seat, int idx, std::vector<GameEvent>& ev) {
    const bool isLead = (beloteTrickCount(s) == 0);
    auto& hand = s.piles[static_cast<std::size_t>(seat)].cards;
    Card c = hand[static_cast<std::size_t>(idx)];
    hand.erase(hand.begin() + idx);
    c.setFaceUp(true);
    s.piles[static_cast<std::size_t>(4 + seat)].cards.push_back(c);
    ev.push_back({GameEventKind::CardMoved, c.uid(), seat, 4 + seat,
                  s.piles[static_cast<std::size_t>(4 + seat)].normX, seat, ""});
    if (isLead) {
        s.extra[2] = seat;
        s.extra[3] = static_cast<int>(c.suit());
    }
    std::string beloteTag;
    if (seat == s.extra[5] && c.suit() == s.trumpSuit &&
        (c.rank() == Rank::King || c.rank() == Rank::Queen)) {
        s.extra[6] += 1;
        beloteTag = (s.extra[6] == 1) ? " [Belote!]" : " [Rebelote! +20]";
    }
    if (beloteTrickCount(s) < 4) {
        s.activeSeat = (seat + 1) % 4;
        s.aiTurnPending = (s.activeSeat != 0);
        s.statusNote = s.seatNames[static_cast<std::size_t>(seat)] + " played " + c.shortName() + beloteTag + ".";
        return;
    }
    int unused = 0;
    const int winner = beloteCurrentWinner(s, unused);
    s.seatTricks[static_cast<std::size_t>(winner)] += 1;
    s.activeSeat = winner;
    s.internalPhase = kBelPhaseSweep;
    s.aiTurnPending = true;
    s.statusNote = s.seatNames[static_cast<std::size_t>(winner)] + " wins trick" + beloteTag + ".";
}

bool shouldBeloteAiTake(const std::vector<Card>& hand, Suit suit) noexcept {
    int score = 0;
    for (Card c : hand) {
        if (c.suit() == suit) {
            if (c.rank() == Rank::Jack) score += 20;
            else if (c.rank() == Rank::Nine) score += 14;
            else score += 6;
        } else if (c.rank() == Rank::Ace) {
            score += 5;
        }
    }
    return score >= 32;
}

void advanceBeloteBid(GameState& s, int seat, std::vector<GameEvent>& ev) {
    s.extra[1] += 1;
    if (s.internalPhase == kBelPhaseBid1 && s.extra[1] >= 4) {
        s.internalPhase = kBelPhaseBid2;
        s.extra[1] = 0;
        s.activeSeat = 0;
        s.aiTurnPending = false;
        s.statusNote = "Round 1 passed. Nominate an alternate Trump suit or Pass.";
        refreshBeloteActions(s);
        return;
    }
    if (s.internalPhase == kBelPhaseBid2 && s.extra[1] >= 4) {
        const Suit turned = s.piles[9].cards[0].suit();
        const Suit fallback = (turned == Suit::Spades) ? Suit::Hearts : Suit::Spades;
        completeBeloteDeal(s, 1, fallback, ev);
        return;
    }
    s.activeSeat = (seat + 1) % 4;
    s.aiTurnPending = (s.activeSeat != 0);
    refreshBeloteActions(s);
}

bool applyBeloteBidMove(GameState& s, int code, std::vector<GameEvent>& ev) {
    if (code == kBelActPass) {
        ++s.moves;
        advanceBeloteBid(s, 0, ev);
        return true;
    }
    if (s.internalPhase == kBelPhaseBid1 && code == kBelActTakeTrump) {
        ++s.moves;
        completeBeloteDeal(s, 0, s.piles[9].cards[0].suit(), ev);
        return true;
    }
    const int suit = code - kBelActSuitBase;
    if (s.internalPhase == kBelPhaseBid2 && suit >= 0 && suit < 4 &&
        static_cast<Suit>(suit) != s.piles[9].cards[0].suit()) {
        ++s.moves;
        completeBeloteDeal(s, 0, static_cast<Suit>(suit), ev);
        return true;
    }
    return false;
}

bool applyBelote(GameState& s, const Move& m, std::vector<GameEvent>& ev) {
    if (!isWestHumanTurn(s)) return false;
    if (s.internalPhase == kBelPhaseBid1 || s.internalPhase == kBelPhaseBid2) {
        return (m.kind == Move::Kind::Action) && applyBeloteBidMove(s, m.actionCode, ev);
    }
    const auto legal = legalBeloteIndices(s, 0);
    if (s.internalPhase == kBelPhasePlay && isWestCardPlayTarget(s, m, 4, 7) &&
        std::find(legal.begin(), legal.end(), m.cardIndex) != legal.end()) {
        ++s.moves;
        playBeloteCard(s, 0, m.cardIndex, ev);
        return true;
    }
    return false;
}

bool stepBeloteAiBid(GameState& s, int seat, std::vector<GameEvent>& ev) {
    const auto& hand = s.piles[static_cast<std::size_t>(seat)].cards;
    const Suit turned = s.piles[9].cards[0].suit();
    if (s.internalPhase == kBelPhaseBid1) {
        if (shouldBeloteAiTake(hand, turned)) completeBeloteDeal(s, seat, turned, ev);
        else advanceBeloteBid(s, seat, ev);
        return true;
    }
    for (int su = 0; su < 4; ++su) {
        const Suit cand = static_cast<Suit>(su);
        if (cand != turned && shouldBeloteAiTake(hand, cand)) {
            completeBeloteDeal(s, seat, cand, ev);
            return true;
        }
    }
    advanceBeloteBid(s, seat, ev);
    return true;
}

bool stepBeloteAi(GameState& s, std::vector<GameEvent>& ev) {
    if (s.outcome != GameOutcome::InProgress || !s.aiTurnPending) return false;
    if (s.internalPhase == kBelPhaseSweep) {
        const int dst = (s.activeSeat % 2 == 0) ? 8 : 11;
        for (int i = 4; i < 8; ++i) moveAllToArchive(s, i, dst, false, ev);
        s.extra[4] += 1;
        if (s.extra[4] >= 8) {
            finalizeBeloteDeal(s, s.activeSeat, ev);
            return true;
        }
        s.internalPhase = kBelPhasePlay;
        s.aiTurnPending = (s.activeSeat != 0);
        return true;
    }
    const int seat = s.activeSeat;
    if (s.internalPhase != kBelPhasePlay) return stepBeloteAiBid(s, seat, ev);
    const auto& hand = s.piles[static_cast<std::size_t>(seat)].cards;
    const auto legal = legalBeloteIndices(s, seat);
    const Suit lead = (beloteTrickCount(s) == 0)
                          ? hand[static_cast<std::size_t>(legal[0])].suit()
                          : static_cast<Suit>(s.extra[3]);
    const int best = *std::max_element(legal.begin(), legal.end(), [&](int a, int b) {
        return detail::beloteCardStrength(hand[static_cast<std::size_t>(a)], s.trumpSuit, lead) <
               detail::beloteCardStrength(hand[static_cast<std::size_t>(b)], s.trumpSuit, lead);
    });
    playBeloteCard(s, seat, best, ev);
    return true;
}

std::vector<Move> legalBelote(const GameState& s) {
    std::vector<Move> out;
    if (s.outcome != GameOutcome::InProgress || s.aiTurnPending || s.activeSeat != 0) return out;
    if (s.internalPhase == kBelPhaseBid1 || s.internalPhase == kBelPhaseBid2) {
        for (const auto& act : s.actions) out.push_back({Move::Kind::Action, -1, -1, -1, act.code});
        return out;
    }
    for (int idx : legalBeloteIndices(s, 0)) out.push_back({Move::Kind::Transfer, 0, idx, 4, 0});
    return out;
}

std::optional<Move> hintBelote(const GameState& s) {
    const auto moves = legalBelote(s);
    if (moves.empty()) return std::nullopt;
    if (s.internalPhase == kBelPhaseBid1) {
        return shouldBeloteAiTake(s.piles[0].cards, s.piles[9].cards[0].suit()) ? moves[0] : moves.back();
    }
    return moves.front();
}

// -----------------------------------------------------------------------------
// GameId 36: Scopa (2-player Italian classic vs Opponent, 40-card deck)
// Piles: 0=South, 1=Gary, 2=Table, 3=Stock, 4=YourCaptures, 5=GaryCaptures
// extra[0]=yourScopas, extra[1]=garyScopas, extra[2]=lastCapturer(0/1)
// -----------------------------------------------------------------------------

void dealScopaBatch(GameState& s, std::vector<GameEvent>& ev) {
    for (int i = 0; i < 6 && !s.piles[3].cards.empty(); ++i) {
        const int seat = i % 2;
        Card c = s.piles[3].cards.back();
        s.piles[3].cards.pop_back();
        c.setFaceUp(seat == 0);
        s.piles[static_cast<std::size_t>(seat)].cards.push_back(c);
        ev.push_back({GameEventKind::CardMoved, c.uid(), 3, seat,
                      s.piles[static_cast<std::size_t>(seat)].normX, seat, ""});
    }
}

void dealScopa(GameState& s, GameId id, std::uint32_t seed) {
    s = GameState{};
    s.id = id;
    s.seed = seed;
    s.rng = Rng(seed ? seed : 1u);
    s.seatNames[1] = "Opponent";
    s.piles = {
        {PileRole::HandSouth, PileFan::FanHorizontal, 0.50f, 0.84f, 0.065f, 0.0f, {}, "You", 0},
        {PileRole::HandNorth, PileFan::FanHorizontal, 0.50f, 0.14f, 0.055f, 0.0f, {}, "Opponent", 1},
        {PileRole::TrickCenter, PileFan::FanHorizontal, 0.50f, 0.48f, 0.062f, 0.0f, {}, "Table", -1},
        {PileRole::Stock, PileFan::Stacked, 0.14f, 0.48f, 0.0f, 0.0f, {}, "40-Card Stock", -1},
        {PileRole::Discard, PileFan::Stacked, 0.86f, 0.80f, 0.0f, 0.0f, {}, "Your Captures", -1},
        {PileRole::Discard, PileFan::Stacked, 0.86f, 0.20f, 0.0f, 0.0f, {}, "Opponent Captures", -1},
    };
    auto deck = makeItalian40Deck(false);
    for (int tries = 0; tries < 8; ++tries) {
        s.rng.shuffle(deck);
        int kings = 0;
        for (int i = 0; i < 4; ++i) {
            if (deck[static_cast<std::size_t>(i)].rank() == Rank::King) ++kings;
        }
        if (kings < 3) break;
    }
    for (int i = 0; i < 4; ++i) {
        Card t = deck[static_cast<std::size_t>(i)];
        t.setFaceUp(true);
        s.piles[2].cards.push_back(t);
    }
    for (std::size_t i = 4; i < deck.size(); ++i) s.piles[3].cards.push_back(deck[i]);
    std::vector<GameEvent> unused;
    dealScopaBatch(s, unused);
    s.activeSeat = 0;
    s.aiTurnPending = false;
    s.phaseLabel = "Scopa Capture";
    s.statusNote = "Capture matching card value (A=1..7, J=8, Q=9, K=10) or subset sum; sweep table for Scopa (+1).";
}

int computePrimieraTotal(const std::vector<Card>& captured) noexcept {
    std::array<int, 4> best{};
    for (Card c : captured) {
        const auto s = static_cast<std::size_t>(c.suit());
        best[s] = std::max(best[s], detail::scopaPrimieraCardScore(c));
    }
    if (best[0] == 0 || best[1] == 0 || best[2] == 0 || best[3] == 0) return 0;
    return best[0] + best[1] + best[2] + best[3];
}

void scoreScopaEndgame(GameState& s, std::vector<GameEvent>& ev) {
    const int lastCap = s.extra[2];
    moveAllToArchive(s, 2, 4 + lastCap, false, ev);
    int p0 = s.extra[0];
    int p1 = s.extra[1];
    const auto& c0 = s.piles[4].cards;
    const auto& c1 = s.piles[5].cards;
    if (c0.size() > c1.size()) ++p0;
    else if (c1.size() > c0.size()) ++p1;

    const auto countDiam = [](const std::vector<Card>& v) {
        return std::count_if(v.begin(), v.end(), [](Card c) { return c.suit() == Suit::Diamonds; });
    };
    const auto d0 = countDiam(c0);
    const auto d1 = countDiam(c1);
    if (d0 > d1) ++p0;
    else if (d1 > d0) ++p1;

    const Card settebello = Card::make(Suit::Diamonds, Rank::Seven);
    const bool sb0 = std::any_of(c0.begin(), c0.end(), [&](Card c) { return c.sameIdentity(settebello); });
    if (sb0) ++p0;
    else ++p1;

    const int pr0 = computePrimieraTotal(c0);
    const int pr1 = computePrimieraTotal(c1);
    if (pr0 > pr1) ++p0;
    else if (pr1 > pr0) ++p1;

    s.seatScores[0] = p0;
    s.seatScores[1] = p1;
    s.score = p0 * 10;
    const GameOutcome out = (p0 > p1) ? GameOutcome::Won : (p0 < p1 ? GameOutcome::Lost : GameOutcome::Draw);
    const std::string msg = "Scopa complete (Cards/Diamonds/Settebello/Primiera): You " +
                            std::to_string(p0) + " vs Opponent " + std::to_string(p1) + ".";
    emitWestOutcome(s, out, "Scopa Tabulated", msg, ev);
}

void captureScopaTableCards(GameState& s, int seat, Card played, std::uint32_t mask,
                            std::vector<GameEvent>& ev) {
    const int capPile = 4 + seat;
    played.setFaceUp(false);
    s.piles[static_cast<std::size_t>(capPile)].cards.push_back(played);
    ev.push_back({GameEventKind::CardMoved, played.uid(), seat, capPile,
                  s.piles[static_cast<std::size_t>(capPile)].normX, seat, ""});
    for (int i = static_cast<int>(s.piles[2].cards.size()) - 1; i >= 0; --i) {
        if ((mask & (1u << static_cast<unsigned>(i))) == 0u) continue;
        Card t = s.piles[2].cards[static_cast<std::size_t>(i)];
        s.piles[2].cards.erase(s.piles[2].cards.begin() + i);
        t.setFaceUp(false);
        s.piles[static_cast<std::size_t>(capPile)].cards.push_back(t);
        ev.push_back({GameEventKind::CardMoved, t.uid(), 2, capPile,
                      s.piles[static_cast<std::size_t>(capPile)].normX, seat, ""});
    }
    s.extra[2] = seat;
    const bool allDealt = s.piles[0].cards.empty() && s.piles[1].cards.empty() && s.piles[3].cards.empty();
    if (s.piles[2].cards.empty() && !allDealt) {
        s.extra[static_cast<std::size_t>(seat)] += 1;
        s.seatScores[static_cast<std::size_t>(seat)] = s.extra[static_cast<std::size_t>(seat)];
        s.statusNote = s.seatNames[static_cast<std::size_t>(seat)] + " swept the table — SCOPA (+1)!";
    } else {
        s.statusNote = s.seatNames[static_cast<std::size_t>(seat)] + " captured with " + played.shortName() + ".";
    }
}

void executeScopaPlay(GameState& s, int seat, int idx, std::vector<GameEvent>& ev) {
    auto& hand = s.piles[static_cast<std::size_t>(seat)].cards;
    Card played = hand[static_cast<std::size_t>(idx)];
    hand.erase(hand.begin() + idx);
    const std::uint32_t mask = detail::chooseScopaCaptureMask(s.piles[2].cards, played);
    if (mask == 0u) {
        played.setFaceUp(true);
        s.piles[2].cards.push_back(played);
        ev.push_back({GameEventKind::CardMoved, played.uid(), seat, 2, s.piles[2].normX, seat, ""});
        s.statusNote = s.seatNames[static_cast<std::size_t>(seat)] + " trailed " + played.shortName() + " to table.";
    } else {
        captureScopaTableCards(s, seat, played, mask, ev);
    }
    if (s.piles[0].cards.empty() && s.piles[1].cards.empty()) {
        if (s.piles[3].cards.empty()) {
            scoreScopaEndgame(s, ev);
            return;
        }
        dealScopaBatch(s, ev);
    }
    s.activeSeat = 1 - seat;
    s.aiTurnPending = (s.activeSeat != 0);
}

int pickScopaBestIdx(const GameState& s, int seat) {
    const auto& hand = s.piles[static_cast<std::size_t>(seat)].cards;
    int bestIdx = 0;
    int bestScore = -10000;
    for (std::size_t i = 0; i < hand.size(); ++i) {
        const std::uint32_t m = detail::chooseScopaCaptureMask(s.piles[2].cards, hand[i]);
        int sc = 0;
        if (m != 0u) {
            const bool sweep = (m + 1u == (1u << s.piles[2].cards.size()));
            sc = 1000 + (sweep ? 5000 : 0) + detail::scopaCardValue(hand[i]) * 10;
        } else {
            sc = -detail::scopaCardValue(hand[i]);
        }
        if (sc > bestScore) {
            bestScore = sc;
            bestIdx = static_cast<int>(i);
        }
    }
    return bestIdx;
}

bool applyScopa(GameState& s, const Move& m, std::vector<GameEvent>& ev) {
    if (s.outcome != GameOutcome::InProgress || s.aiTurnPending || s.activeSeat != 0) return false;
    const bool validDst = (m.kind != Move::Kind::Transfer || m.dstPile == 2);
    if (m.srcPile == 0 && validDst && m.cardIndex >= 0 &&
        static_cast<std::size_t>(m.cardIndex) < s.piles[0].cards.size()) {
        ++s.moves;
        executeScopaPlay(s, 0, m.cardIndex, ev);
        return true;
    }
    return false;
}

bool stepScopaAi(GameState& s, std::vector<GameEvent>& ev) {
    if (s.outcome != GameOutcome::InProgress || !s.aiTurnPending || s.activeSeat != 1) return false;
    executeScopaPlay(s, 1, pickScopaBestIdx(s, 1), ev);
    return true;
}

std::vector<Move> legalScopa(const GameState& s) {
    std::vector<Move> out;
    if (s.outcome != GameOutcome::InProgress || s.aiTurnPending || s.activeSeat != 0) return out;
    for (std::size_t i = 0; i < s.piles[0].cards.size(); ++i) {
        out.push_back({Move::Kind::Transfer, 0, static_cast<int>(i), 2, 0});
    }
    return out;
}

std::optional<Move> hintScopa(const GameState& s) {
    if (s.outcome != GameOutcome::InProgress || s.aiTurnPending || s.activeSeat != 0) return std::nullopt;
    return Move{Move::Kind::Transfer, 0, pickScopaBestIdx(s, 0), 2, 0};
}

// -----------------------------------------------------------------------------
// GameId 37: Briscola (2-player Italian classic vs Opponent, 40-card deck)
// Piles: 0=South, 1=Brenda, 2=Stock, 3=OpenBriscola, 4=SouthTrick, 5=BrendaTrick,
//        6=YourWon, 7=BrendaWon
// extra[0]=leader, extra[1]=tricksDone
// -----------------------------------------------------------------------------

constexpr int kBrisPhasePlay = 0;
constexpr int kBrisPhaseSweep = 1;

void dealBriscola(GameState& s, GameId id, std::uint32_t seed) {
    s = GameState{};
    s.id = id;
    s.seed = seed;
    s.rng = Rng(seed ? seed : 1u);
    s.seatNames[1] = "Opponent";
    s.piles = {
        {PileRole::HandSouth, PileFan::FanHorizontal, 0.50f, 0.84f, 0.065f, 0.0f, {}, "You", 0},
        {PileRole::HandNorth, PileFan::FanHorizontal, 0.50f, 0.14f, 0.055f, 0.0f, {}, "Opponent", 1},
        {PileRole::Stock, PileFan::Stacked, 0.14f, 0.36f, 0.0f, 0.0f, {}, "Talon", -1},
        {PileRole::Reserve, PileFan::Stacked, 0.14f, 0.64f, 0.0f, 0.0f, {}, "Trump", -1},
        {PileRole::TrickCenter, PileFan::Stacked, 0.46f, 0.54f, 0.0f, 0.0f, {}, "South", 0},
        {PileRole::TrickCenter, PileFan::Stacked, 0.54f, 0.42f, 0.0f, 0.0f, {}, "North", 1},
        {PileRole::Discard, PileFan::Stacked, 0.86f, 0.80f, 0.0f, 0.0f, {}, "Your Tricks", -1},
        {PileRole::Discard, PileFan::Stacked, 0.86f, 0.20f, 0.0f, 0.0f, {}, "Opponent Tricks", -1},
    };
    auto deck = makeItalian40Deck(false);
    s.rng.shuffle(deck);
    for (int i = 0; i < 6; ++i) {
        Card c = deck[static_cast<std::size_t>(i)];
        c.setFaceUp(i % 2 == 0);
        s.piles[static_cast<std::size_t>(i % 2)].cards.push_back(c);
    }
    Card bris = deck[6];
    bris.setFaceUp(true);
    s.piles[3].cards.push_back(bris);
    for (std::size_t i = 7; i < deck.size(); ++i) s.piles[2].cards.push_back(deck[i]);
    s.trumpSuit = bris.suit();
    s.hasTrump = true;
    s.piles[3].label = std::string("Trump: ") + suitLabel(s.trumpSuit);
    s.activeSeat = 0;
    s.phaseLabel = std::string("Briscola: ") + suitLabel(s.trumpSuit);
    s.statusNote = "Briscola is " + bris.formalName() + ". No follow-suit requirement; >= 61/120 pts wins.";
}

void drawOneTalonOrTrump(GameState& s, int seat, std::vector<GameEvent>& ev) {
    const int src = !s.piles[2].cards.empty() ? 2 : (!s.piles[3].cards.empty() ? 3 : -1);
    if (src < 0) return;
    Card c = s.piles[static_cast<std::size_t>(src)].cards.back();
    s.piles[static_cast<std::size_t>(src)].cards.pop_back();
    c.setFaceUp(seat == 0);
    s.piles[static_cast<std::size_t>(seat)].cards.push_back(c);
    ev.push_back({GameEventKind::CardMoved, c.uid(), src, seat,
                  s.piles[static_cast<std::size_t>(seat)].normX, seat, ""});
}

void playBriscolaCard(GameState& s, int seat, int idx, std::vector<GameEvent>& ev) {
    const bool lead = s.piles[4].cards.empty() && s.piles[5].cards.empty();
    auto& hand = s.piles[static_cast<std::size_t>(seat)].cards;
    Card c = hand[static_cast<std::size_t>(idx)];
    hand.erase(hand.begin() + idx);
    c.setFaceUp(true);
    s.piles[static_cast<std::size_t>(4 + seat)].cards.push_back(c);
    ev.push_back({GameEventKind::CardMoved, c.uid(), seat, 4 + seat,
                  s.piles[static_cast<std::size_t>(4 + seat)].normX, seat, ""});
    if (lead) {
        s.extra[0] = seat;
        s.activeSeat = 1 - seat;
        s.aiTurnPending = (s.activeSeat != 0);
        return;
    }
    const int leader = s.extra[0];
    const Card leadC = s.piles[static_cast<std::size_t>(4 + leader)].cards[0];
    const Card respC = s.piles[static_cast<std::size_t>(4 + (1 - leader))].cards[0];
    const int sL = detail::briscolaCardStrength(leadC, s.trumpSuit, leadC.suit());
    const int sR = detail::briscolaCardStrength(respC, s.trumpSuit, leadC.suit());
    const int winner = (sR > sL) ? (1 - leader) : leader;
    const int pts = detail::briscolaCardPoints(leadC) + detail::briscolaCardPoints(respC);
    s.seatScores[static_cast<std::size_t>(winner)] += pts;
    s.seatTricks[static_cast<std::size_t>(winner)] += 1;
    s.score = s.seatScores[0];
    s.activeSeat = winner;
    s.internalPhase = kBrisPhaseSweep;
    s.aiTurnPending = true;
    s.statusNote = s.seatNames[static_cast<std::size_t>(winner)] + " won trick (+" +
                   std::to_string(pts) + " pts).";
}

int pickBriscolaCard(const GameState& s, int seat) {
    const auto& hand = s.piles[static_cast<std::size_t>(seat)].cards;
    const bool lead = s.piles[4].cards.empty() && s.piles[5].cards.empty();
    if (lead) {
        return static_cast<int>(std::min_element(hand.begin(), hand.end(), [&](Card a, Card b) {
            const int va = (a.suit() == s.trumpSuit ? 50 : 0) + detail::briscolaCardPoints(a);
            const int vb = (b.suit() == s.trumpSuit ? 50 : 0) + detail::briscolaCardPoints(b);
            return va < vb;
        }) - hand.begin());
    }
    const Card leadC = s.piles[static_cast<std::size_t>(4 + s.extra[0])].cards[0];
    const int leadPts = detail::briscolaCardPoints(leadC);
    const int sL = detail::briscolaCardStrength(leadC, s.trumpSuit, leadC.suit());
    int bestIdx = 0;
    int bestEval = -1000;
    for (std::size_t i = 0; i < hand.size(); ++i) {
        const Card c = hand[i];
        const bool wins = detail::briscolaCardStrength(c, s.trumpSuit, leadC.suit()) > sL;
        const int gain = leadPts + detail::briscolaCardPoints(c);
        const int cost = (c.suit() == s.trumpSuit) ? 12 : detail::briscolaCardPoints(c);
        const int eval = wins ? (gain * 4 - cost) : (-detail::briscolaCardPoints(c) * 4 - cost);
        if (eval > bestEval) {
            bestEval = eval;
            bestIdx = static_cast<int>(i);
        }
    }
    return bestIdx;
}

bool applyBriscola(GameState& s, const Move& m, std::vector<GameEvent>& ev) {
    if (s.outcome != GameOutcome::InProgress || s.aiTurnPending || s.activeSeat != 0) return false;
    const bool validDst = (m.kind != Move::Kind::Transfer || (m.dstPile == 4 || m.dstPile == 5));
    if (m.srcPile == 0 && validDst && m.cardIndex >= 0 &&
        static_cast<std::size_t>(m.cardIndex) < s.piles[0].cards.size()) {
        ++s.moves;
        playBriscolaCard(s, 0, m.cardIndex, ev);
        return true;
    }
    return false;
}

bool stepBriscolaAi(GameState& s, std::vector<GameEvent>& ev) {
    if (s.outcome != GameOutcome::InProgress || !s.aiTurnPending) return false;
    if (s.internalPhase == kBrisPhaseSweep) {
        const int winner = s.activeSeat;
        moveAllToArchive(s, 4, 6 + winner, false, ev);
        moveAllToArchive(s, 5, 6 + winner, false, ev);
        drawOneTalonOrTrump(s, winner, ev);
        drawOneTalonOrTrump(s, 1 - winner, ev);
        s.extra[1] += 1;
        if (s.extra[1] >= 20) {
            const int p0 = s.seatScores[0];
            const int p1 = s.seatScores[1];
            const GameOutcome out = (p0 >= 61) ? GameOutcome::Won : (p0 == 60 ? GameOutcome::Draw : GameOutcome::Lost);
            emitWestOutcome(s, out, "Briscola Concluded",
                            "Final score: You " + std::to_string(p0) + " vs Opponent " + std::to_string(p1) + "/120.",
                            ev);
            return true;
        }
        s.internalPhase = kBrisPhasePlay;
        s.aiTurnPending = (s.activeSeat != 0);
        return true;
    }
    playBriscolaCard(s, 1, pickBriscolaCard(s, 1), ev);
    return true;
}

std::vector<Move> legalBriscola(const GameState& s) {
    std::vector<Move> out;
    if (s.outcome != GameOutcome::InProgress || s.aiTurnPending || s.activeSeat != 0) return out;
    for (std::size_t i = 0; i < s.piles[0].cards.size(); ++i) {
        out.push_back({Move::Kind::Transfer, 0, static_cast<int>(i), 4, 0});
    }
    return out;
}

std::optional<Move> hintBriscola(const GameState& s) {
    if (s.outcome != GameOutcome::InProgress || s.aiTurnPending || s.activeSeat != 0) return std::nullopt;
    return Move{Move::Kind::Transfer, 0, pickBriscolaCard(s, 0), 4, 0};
}

// -----------------------------------------------------------------------------
// GameId 38: Schnapsen (66 — 2-player Austrian classic vs Opponent, 20 cards)
// Piles: 0=South(5), 1=Carl(5), 2=Talon(9), 3=OpenTrump(1), 4=SouthTrick,
//        5=CarlTrick, 6=YourTricks, 7=CarlTricks
// extra[0]=leader, extra[1]=talonClosed(0/1), extra[2]=closerSeat(-1/0/1),
// extra[3]=marriageMaskSeat0, extra[4]=marriageMaskSeat1, extra[5]=forcedMarriageSuit(-1..3)
// -----------------------------------------------------------------------------

constexpr int kSchnPhasePlay = 0;
constexpr int kSchnPhaseSweep = 1;

constexpr int kSchnActSwapJack = 1;
constexpr int kSchnActCloseTalon = 2;
constexpr int kSchnActMarriageBase = 10; // 10..13

bool schnapsenIsStrict(const GameState& s) noexcept {
    return s.extra[1] != 0 || (s.piles[2].cards.empty() && s.piles[3].cards.empty());
}

bool handHoldsCard(const std::vector<Card>& hand, Suit s, Rank r) noexcept {
    const Card target = Card::make(s, r);
    return std::any_of(hand.begin(), hand.end(), [target](Card c) { return c.sameIdentity(target); });
}

bool canDeclareSchnapsenMarriage(const std::vector<Card>& hand, int usedMask, Suit suit) noexcept {
    if ((usedMask & (1 << static_cast<int>(suit))) != 0) return false;
    return handHoldsCard(hand, suit, Rank::King) && handHoldsCard(hand, suit, Rank::Queen);
}

void appendSchnapsenTalonActions(GameState& s) {
    if (schnapsenIsStrict(s) || s.piles[3].cards.empty()) return;
    if (handHoldsCard(s.piles[0].cards, s.trumpSuit, Rank::Jack) &&
        s.piles[3].cards[0].rank() != Rank::Jack) {
        s.actions.push_back({"swap_jack", "Exchange Trump Jack", kSchnActSwapJack, true, false});
    }
    s.actions.push_back({"close_talon", "Close Talon", kSchnActCloseTalon, true, false});
}

void refreshSchnapsenActions(GameState& s) {
    s.actions.clear();
    if (!isWestHumanTurn(s) || s.extra[5] >= 0) return;
    if (!s.piles[4].cards.empty() || !s.piles[5].cards.empty()) return;
    appendSchnapsenTalonActions(s);
    for (int su = 0; su < 4; ++su) {
        const Suit suit = static_cast<Suit>(su);
        if (canDeclareSchnapsenMarriage(s.piles[0].cards, s.extra[3], suit)) {
            const int pts = (suit == s.trumpSuit) ? 40 : 20;
            s.actions.push_back({"marriage_" + std::to_string(su),
                                 std::string("Marriage ") + suitLabel(suit) + " (+" + std::to_string(pts) + ")",
                                 kSchnActMarriageBase + su, true, true});
        }
    }
}

void dealSchnapsen(GameState& s, GameId id, std::uint32_t seed) {
    s = GameState{};
    s.id = id;
    s.seed = seed;
    s.rng = Rng(seed ? seed : 1u);
    s.seatNames[1] = "Opponent";
    s.piles = {
        {PileRole::HandSouth, PileFan::FanHorizontal, 0.50f, 0.84f, 0.060f, 0.0f, {}, "You", 0},
        {PileRole::HandNorth, PileFan::FanHorizontal, 0.50f, 0.14f, 0.050f, 0.0f, {}, "Opponent", 1},
        {PileRole::Stock, PileFan::Stacked, 0.14f, 0.36f, 0.0f, 0.0f, {}, "Talon", -1},
        {PileRole::Reserve, PileFan::Stacked, 0.14f, 0.64f, 0.0f, 0.0f, {}, "Trump", -1},
        {PileRole::TrickCenter, PileFan::Stacked, 0.46f, 0.54f, 0.0f, 0.0f, {}, "South", 0},
        {PileRole::TrickCenter, PileFan::Stacked, 0.54f, 0.42f, 0.0f, 0.0f, {}, "North", 1},
        {PileRole::Discard, PileFan::Stacked, 0.86f, 0.80f, 0.0f, 0.0f, {}, "Your Tricks", -1},
        {PileRole::Discard, PileFan::Stacked, 0.86f, 0.20f, 0.0f, 0.0f, {}, "Opponent Tricks", -1},
    };
    auto deck = makeStrippedDeck(10, true, false, 0);
    s.rng.shuffle(deck);
    for (int i = 0; i < 10; ++i) {
        Card c = deck[static_cast<std::size_t>(i)];
        c.setFaceUp(i % 2 == 0);
        s.piles[static_cast<std::size_t>(i % 2)].cards.push_back(c);
    }
    Card up = deck[10];
    up.setFaceUp(true);
    s.piles[3].cards.push_back(up);
    for (std::size_t i = 11; i < deck.size(); ++i) s.piles[2].cards.push_back(deck[i]);
    s.trumpSuit = up.suit();
    s.hasTrump = true;
    s.piles[3].label = std::string("Trump: ") + suitLabel(s.trumpSuit);
    s.extra[2] = -1;
    s.extra[5] = -1;
    s.activeSeat = 0;
    s.phaseLabel = std::string("Schnapsen: ") + suitLabel(s.trumpSuit);
    s.statusNote = "Open Trump: " + up.formalName() + ". First to 66 points wins.";
    refreshSchnapsenActions(s);
}

bool matchesSchnapsenForcedLead(Card c, int forcedSuit) noexcept {
    if (forcedSuit < 0) return true;
    return static_cast<int>(c.suit()) == forcedSuit &&
           (c.rank() == Rank::King || c.rank() == Rank::Queen);
}

std::vector<int> legalSchnapsenIndices(const GameState& s, int seat) {
    const auto& hand = s.piles[static_cast<std::size_t>(seat)].cards;
    std::vector<int> out;
    const bool lead = s.piles[4].cards.empty() && s.piles[5].cards.empty();
    if (lead) {
        for (std::size_t i = 0; i < hand.size(); ++i) {
            if (matchesSchnapsenForcedLead(hand[i], s.extra[5])) out.push_back(static_cast<int>(i));
        }
        return out;
    }
    const bool strict = schnapsenIsStrict(s);
    const Card leadC = s.piles[static_cast<std::size_t>(4 + s.extra[0])].cards[0];
    for (std::size_t i = 0; i < hand.size(); ++i) {
        if (!strict || detail::isLegalSchnapsenClosedPlay(hand, leadC, s.trumpSuit, hand[i])) {
            out.push_back(static_cast<int>(i));
        }
    }
    return out;
}

int schnapsenStrength(Card c, Suit trump, Suit lead) noexcept {
    const int pts = detail::schnapsenCardPoints(c);
    if (c.suit() == trump) return 100 + pts;
    if (c.suit() == lead) return 10 + pts;
    return 0;
}

void declareSchnapsenMarriage(GameState& s, int seat, Suit suit, std::vector<GameEvent>& ev) {
    const int pts = (suit == s.trumpSuit) ? 40 : 20;
    s.extra[static_cast<std::size_t>(3 + seat)] |= (1 << static_cast<int>(suit));
    s.extra[5] = static_cast<int>(suit);
    s.seatScores[static_cast<std::size_t>(seat)] += pts;
    s.score = s.seatScores[0];
    s.statusNote = s.seatNames[static_cast<std::size_t>(seat)] + " declared " +
                   suitLabel(suit) + " Marriage (+" + std::to_string(pts) + " pts)!";
    if (s.seatScores[static_cast<std::size_t>(seat)] >= 66) {
        emitWestOutcome(s, (seat == 0) ? GameOutcome::Won : GameOutcome::Lost,
                        "66 Reached via Marriage", s.statusNote, ev);
        return;
    }
    refreshSchnapsenActions(s);
}

void playSchnapsenCard(GameState& s, int seat, int idx, std::vector<GameEvent>& ev) {
    const bool lead = s.piles[4].cards.empty() && s.piles[5].cards.empty();
    auto& hand = s.piles[static_cast<std::size_t>(seat)].cards;
    Card c = hand[static_cast<std::size_t>(idx)];
    hand.erase(hand.begin() + idx);
    c.setFaceUp(true);
    s.piles[static_cast<std::size_t>(4 + seat)].cards.push_back(c);
    ev.push_back({GameEventKind::CardMoved, c.uid(), seat, 4 + seat,
                  s.piles[static_cast<std::size_t>(4 + seat)].normX, seat, ""});
    s.extra[5] = -1;
    if (lead) {
        s.extra[0] = seat;
        s.activeSeat = 1 - seat;
        s.aiTurnPending = (s.activeSeat != 0);
        refreshSchnapsenActions(s);
        return;
    }
    const int leader = s.extra[0];
    const Card leadC = s.piles[static_cast<std::size_t>(4 + leader)].cards[0];
    const Card respC = s.piles[static_cast<std::size_t>(4 + (1 - leader))].cards[0];
    const int winner = (schnapsenStrength(respC, s.trumpSuit, leadC.suit()) >
                        schnapsenStrength(leadC, s.trumpSuit, leadC.suit()))
                           ? (1 - leader)
                           : leader;
    const int pts = detail::schnapsenCardPoints(leadC) + detail::schnapsenCardPoints(respC);
    s.seatScores[static_cast<std::size_t>(winner)] += pts;
    s.seatTricks[static_cast<std::size_t>(winner)] += 1;
    s.score = s.seatScores[0];
    s.activeSeat = winner;
    s.internalPhase = kSchnPhaseSweep;
    s.aiTurnPending = true;
    s.statusNote = s.seatNames[static_cast<std::size_t>(winner)] + " won trick (+" +
                   std::to_string(pts) + " pts; total " +
                   std::to_string(s.seatScores[static_cast<std::size_t>(winner)]) + "/66).";
}

bool swapSchnapsenTrumpJack(GameState& s, std::vector<GameEvent>& ev) {
    if (schnapsenIsStrict(s) || s.piles[3].cards.empty()) return false;
    auto& hand = s.piles[0].cards;
    const Card jackT = Card::make(s.trumpSuit, Rank::Jack);
    auto it = std::find_if(hand.begin(), hand.end(), [&](Card c) { return c.sameIdentity(jackT); });
    if (it == hand.end() || s.piles[3].cards[0].rank() == Rank::Jack) return false;
    Card open = s.piles[3].cards[0].flipped(true);
    Card j = it->flipped(true);
    *it = open;
    s.piles[3].cards[0] = j;
    s.statusNote = "Exchanged Jack of " + std::string(suitLabel(s.trumpSuit)) +
                   " for " + open.formalName() + ".";
    ev.push_back({GameEventKind::CardMoved, open.uid(), 3, 0, s.piles[0].normX, 0, s.statusNote});
    refreshSchnapsenActions(s);
    return true;
}

bool closeSchnapsenTalon(GameState& s, std::vector<GameEvent>& ev) {
    if (schnapsenIsStrict(s) || s.piles[3].cards.empty()) return false;
    s.extra[1] = 1;
    s.extra[2] = 0;
    s.piles[3].cards[0].setFaceUp(false);
    s.phaseLabel = "Talon Closed (Strict)";
    s.statusNote = "Talon closed! Strict follow-suit, must-head, and must-trump rules active.";
    ev.push_back({GameEventKind::PhaseChanged, 255, -1, -1, 0.5f, 0, s.statusNote});
    refreshSchnapsenActions(s);
    return true;
}

bool applySchnapsenAction(GameState& s, int code, std::vector<GameEvent>& ev) {
    if (s.extra[5] >= 0) return false;
    if (code == kSchnActSwapJack) return swapSchnapsenTrumpJack(s, ev);
    if (code == kSchnActCloseTalon) return closeSchnapsenTalon(s, ev);
    const int su = code - kSchnActMarriageBase;
    if (su >= 0 && su < 4 && canDeclareSchnapsenMarriage(s.piles[0].cards, s.extra[3], static_cast<Suit>(su))) {
        declareSchnapsenMarriage(s, 0, static_cast<Suit>(su), ev);
        return true;
    }
    return false;
}

bool applySchnapsen(GameState& s, const Move& m, std::vector<GameEvent>& ev) {
    if (!isWestHumanTurn(s)) return false;
    const bool leading = s.piles[4].cards.empty() && s.piles[5].cards.empty();
    if (m.kind == Move::Kind::Action && leading) {
        if (!applySchnapsenAction(s, m.actionCode, ev)) return false;
        ++s.moves;
        return true;
    }
    const auto legal = legalSchnapsenIndices(s, 0);
    if (isWestCardPlayTarget(s, m, 4, 5) &&
        std::find(legal.begin(), legal.end(), m.cardIndex) != legal.end()) {
        ++s.moves;
        playSchnapsenCard(s, 0, m.cardIndex, ev);
        return true;
    }
    return false;
}

bool stepSchnapsenSweep(GameState& s, std::vector<GameEvent>& ev) {
    const int w = s.activeSeat;
    moveAllToArchive(s, 4, 6 + w, false, ev);
    moveAllToArchive(s, 5, 6 + w, false, ev);
    if (s.seatScores[static_cast<std::size_t>(w)] >= 66) {
        emitWestOutcome(s, (w == 0) ? GameOutcome::Won : GameOutcome::Lost,
                        "66 Threshold Reached",
                        s.seatNames[static_cast<std::size_t>(w)] + " reached " +
                            std::to_string(s.seatScores[static_cast<std::size_t>(w)]) + " points!",
                        ev);
        return true;
    }
    if (s.extra[1] == 0) {
        drawOneTalonOrTrump(s, w, ev);
        drawOneTalonOrTrump(s, 1 - w, ev);
    }
    if (s.piles[0].cards.empty() && s.piles[1].cards.empty()) {
        const int dealWinner = (s.extra[2] >= 0) ? (1 - s.extra[2]) : w;
        emitWestOutcome(s, (dealWinner == 0) ? GameOutcome::Won : GameOutcome::Lost,
                        "Final Trick Settlement",
                        s.seatNames[static_cast<std::size_t>(dealWinner)] + " prevails on deal exhaustion.",
                        ev);
        return true;
    }
    s.internalPhase = kSchnPhasePlay;
    s.aiTurnPending = (s.activeSeat != 0);
    refreshSchnapsenActions(s);
    return true;
}

bool stepSchnapsenAi(GameState& s, std::vector<GameEvent>& ev) {
    if (s.outcome != GameOutcome::InProgress || !s.aiTurnPending) return false;
    if (s.internalPhase == kSchnPhaseSweep) return stepSchnapsenSweep(s, ev);
    if (s.piles[4].cards.empty() && s.piles[5].cards.empty() && s.extra[5] < 0) {
        for (int su = 0; su < 4; ++su) {
            const Suit suit = static_cast<Suit>(su);
            if (canDeclareSchnapsenMarriage(s.piles[1].cards, s.extra[4], suit)) {
                declareSchnapsenMarriage(s, 1, suit, ev);
                return true;
            }
        }
    }
    const auto legal = legalSchnapsenIndices(s, 1);
    playSchnapsenCard(s, 1, legal.front(), ev);
    return true;
}

std::vector<Move> legalSchnapsen(const GameState& s) {
    std::vector<Move> out;
    if (s.outcome != GameOutcome::InProgress || s.aiTurnPending || s.activeSeat != 0) return out;
    for (const auto& act : s.actions) out.push_back({Move::Kind::Action, -1, -1, -1, act.code});
    for (int idx : legalSchnapsenIndices(s, 0)) out.push_back({Move::Kind::Transfer, 0, idx, 4, 0});
    return out;
}

std::optional<Move> hintSchnapsen(const GameState& s) {
    const auto moves = legalSchnapsen(s);
    if (moves.empty()) return std::nullopt;
    for (const Move& m : moves) {
        if (m.kind == Move::Kind::Action && m.actionCode >= kSchnActMarriageBase) return m;
    }
    for (const Move& m : moves) {
        if (m.kind == Move::Kind::Transfer) return m;
    }
    return moves.front();
}

// -----------------------------------------------------------------------------
// GameId 39: Pinochle (2-player vs Opponent, 48-card double 9..A deck)
// Piles: 0=South(12), 1=Gary(12), 2=Stock(23), 3=OpenTrump(1), 4=SouthTrick,
//        5=GaryTrick, 6=YourTricks, 7=GaryTricks
// extra[0]=leader, extra[1]=tricksDone
// -----------------------------------------------------------------------------

constexpr int kPinPhaseMeld = 0;
constexpr int kPinPhasePlay = 1;
constexpr int kPinPhaseSweep = 2;

constexpr int kPinActTabulate = 1;

int pinochleRankOrder(Card c) noexcept {
    switch (c.rank()) {
    case Rank::Ace: return 6;
    case Rank::Ten: return 5;
    case Rank::King: return 4;
    case Rank::Queen: return 3;
    case Rank::Jack: return 2;
    default: return 1; // Nine
    }
}

int pinochleCounterPoints(Card c) noexcept {
    switch (c.rank()) {
    case Rank::Ace: return 11;
    case Rank::Ten: return 10;
    case Rank::King: return 4;
    case Rank::Queen: return 3;
    case Rank::Jack: return 2;
    default: return 0;
    }
}

void sortPinochleHand(std::vector<Card>& cards, Suit trump) {
    std::sort(cards.begin(), cards.end(), [trump](Card a, Card b) {
        if ((a.suit() == trump) != (b.suit() == trump)) return a.suit() != trump;
        if (a.suit() != b.suit()) return static_cast<int>(a.suit()) < static_cast<int>(b.suit());
        return pinochleRankOrder(a) < pinochleRankOrder(b);
    });
}

void dealPinochle(GameState& s, GameId id, std::uint32_t seed) {
    s = GameState{};
    s.id = id;
    s.seed = seed;
    s.rng = Rng(seed ? seed : 1u);
    s.seatNames[1] = "Opponent";
    s.piles = {
        {PileRole::HandSouth, PileFan::FanHorizontal, 0.50f, 0.84f, 0.046f, 0.0f, {}, "You", 0},
        {PileRole::HandNorth, PileFan::FanHorizontal, 0.50f, 0.14f, 0.036f, 0.0f, {}, "Opponent", 1},
        {PileRole::Stock, PileFan::Stacked, 0.13f, 0.36f, 0.0f, 0.0f, {}, "Double-Deck Stock", -1},
        {PileRole::Reserve, PileFan::Stacked, 0.13f, 0.64f, 0.0f, 0.0f, {}, "Trump", -1},
        {PileRole::TrickCenter, PileFan::Stacked, 0.46f, 0.54f, 0.0f, 0.0f, {}, "South", 0},
        {PileRole::TrickCenter, PileFan::Stacked, 0.54f, 0.42f, 0.0f, 0.0f, {}, "North", 1},
        {PileRole::Discard, PileFan::Stacked, 0.86f, 0.80f, 0.0f, 0.0f, {}, "Your Tricks", -1},
        {PileRole::Discard, PileFan::Stacked, 0.86f, 0.20f, 0.0f, 0.0f, {}, "Opponent Tricks", -1},
    };
    auto deck = makeStrippedDeck(9, true, false, 0);
    auto copy2 = makeStrippedDeck(9, true, false, 1);
    deck.insert(deck.end(), copy2.begin(), copy2.end());
    s.rng.shuffle(deck);
    for (int i = 0; i < 24; ++i) {
        Card c = deck[static_cast<std::size_t>(i)];
        c.setFaceUp(i % 2 == 0);
        s.piles[static_cast<std::size_t>(i % 2)].cards.push_back(c);
    }
    Card up = deck[24];
    up.setFaceUp(true);
    s.piles[3].cards.push_back(up);
    for (std::size_t i = 25; i < deck.size(); ++i) s.piles[2].cards.push_back(deck[i]);
    s.trumpSuit = up.suit();
    s.hasTrump = true;
    s.piles[3].label = std::string("Trump: ") + suitLabel(s.trumpSuit);
    sortPinochleHand(s.piles[0].cards, s.trumpSuit);
    s.internalPhase = kPinPhaseMeld;
    s.activeSeat = 0;
    s.phaseLabel = "Meld Tabulation";
    s.statusNote = "Trump: " + std::string(suitLabel(s.trumpSuit)) +
                   ". Click 'Tabulate Melds' to score Pinochle, Marriages, Arounds & Runs.";
    s.actions.push_back({"tabulate_melds", "Tabulate Melds", kPinActTabulate, true, true});
}

bool pinochleStockEmpty(const GameState& s) noexcept {
    return s.piles[2].cards.empty() && s.piles[3].cards.empty();
}

std::vector<int> filterPinochleStrict(const std::vector<Card>& hand, Card leadC,
                                      Suit trump, const std::vector<int>& all) {
    std::vector<int> higherSame;
    std::vector<int> same;
    std::vector<int> trumps;
    for (std::size_t i = 0; i < hand.size(); ++i) {
        const Card c = hand[i];
        if (c.suit() == leadC.suit()) {
            same.push_back(static_cast<int>(i));
            if (pinochleRankOrder(c) > pinochleRankOrder(leadC)) higherSame.push_back(static_cast<int>(i));
        }
        if (c.suit() == trump) trumps.push_back(static_cast<int>(i));
    }
    if (leadC.suit() == trump && !higherSame.empty()) return higherSame;
    return !same.empty() ? same : (!trumps.empty() ? trumps : all);
}

std::vector<int> legalPinochleIndices(const GameState& s, int seat) {
    const auto& hand = s.piles[static_cast<std::size_t>(seat)].cards;
    std::vector<int> all(hand.size());
    for (std::size_t i = 0; i < hand.size(); ++i) all[i] = static_cast<int>(i);
    const bool lead = s.piles[4].cards.empty() && s.piles[5].cards.empty();
    if (lead || !pinochleStockEmpty(s)) return all;
    const Card leadC = s.piles[static_cast<std::size_t>(4 + s.extra[0])].cards[0];
    return filterPinochleStrict(hand, leadC, s.trumpSuit, all);
}

int pinochleStrength(Card c, Suit trump, Suit lead) noexcept {
    if (c.suit() == trump) return 100 + pinochleRankOrder(c);
    if (c.suit() == lead) return 10 + pinochleRankOrder(c);
    return 0;
}

void playPinochleCard(GameState& s, int seat, int idx, std::vector<GameEvent>& ev) {
    const bool lead = s.piles[4].cards.empty() && s.piles[5].cards.empty();
    auto& hand = s.piles[static_cast<std::size_t>(seat)].cards;
    Card c = hand[static_cast<std::size_t>(idx)];
    hand.erase(hand.begin() + idx);
    c.setFaceUp(true);
    s.piles[static_cast<std::size_t>(4 + seat)].cards.push_back(c);
    ev.push_back({GameEventKind::CardMoved, c.uid(), seat, 4 + seat,
                  s.piles[static_cast<std::size_t>(4 + seat)].normX, seat, ""});
    if (lead) {
        s.extra[0] = seat;
        s.activeSeat = 1 - seat;
        s.aiTurnPending = (s.activeSeat != 0);
        return;
    }
    const int leader = s.extra[0];
    const Card leadC = s.piles[static_cast<std::size_t>(4 + leader)].cards[0];
    const Card respC = s.piles[static_cast<std::size_t>(4 + (1 - leader))].cards[0];
    // In double-deck Pinochle, identical second card does NOT beat first (> not >=)!
    const int winner = (pinochleStrength(respC, s.trumpSuit, leadC.suit()) >
                        pinochleStrength(leadC, s.trumpSuit, leadC.suit()))
                           ? (1 - leader)
                           : leader;
    const bool isLastTrick = s.piles[0].cards.empty() && s.piles[1].cards.empty() && pinochleStockEmpty(s);
    const int pts = pinochleCounterPoints(leadC) + pinochleCounterPoints(respC) + (isLastTrick ? 10 : 0);
    s.seatScores[static_cast<std::size_t>(winner)] += pts;
    s.seatTricks[static_cast<std::size_t>(winner)] += 1;
    s.score = s.seatScores[0];
    s.activeSeat = winner;
    s.internalPhase = kPinPhaseSweep;
    s.aiTurnPending = true;
    s.statusNote = s.seatNames[static_cast<std::size_t>(winner)] + " won trick (+" +
                   std::to_string(pts) + " pts).";
}

void executePinochleMeldTabulation(GameState& s, std::vector<GameEvent>& ev) {
    ++s.moves;
    const int m0 = detail::scorePinochleMelds(s.piles[0].cards, s.trumpSuit);
    const int m1 = detail::scorePinochleMelds(s.piles[1].cards, s.trumpSuit);
    s.seatScores[0] += m0;
    s.seatScores[1] += m1;
    s.score = s.seatScores[0];
    s.actions.clear();
    s.internalPhase = kPinPhasePlay;
    s.phaseLabel = std::string("Pinochle (Trump: ") + suitLabel(s.trumpSuit) + ")";
    s.statusNote = "Melds tabulated — You: +" + std::to_string(m0) +
                   ", Opponent: +" + std::to_string(m1) + ". Lead Trick 1.";
    ev.push_back({GameEventKind::PhaseChanged, 255, -1, -1, 0.5f, m0, s.statusNote});
}

bool applyPinochle(GameState& s, const Move& m, std::vector<GameEvent>& ev) {
    if (!isWestHumanTurn(s)) return false;
    if (s.internalPhase == kPinPhaseMeld) {
        if (m.kind != Move::Kind::Action || m.actionCode != kPinActTabulate) return false;
        executePinochleMeldTabulation(s, ev);
        return true;
    }
    const auto legal = legalPinochleIndices(s, 0);
    if (isWestCardPlayTarget(s, m, 4, 5) &&
        std::find(legal.begin(), legal.end(), m.cardIndex) != legal.end()) {
        ++s.moves;
        playPinochleCard(s, 0, m.cardIndex, ev);
        return true;
    }
    return false;
}

bool concludePinochleIfDone(GameState& s, std::vector<GameEvent>& ev) {
    if (!s.piles[0].cards.empty() || !s.piles[1].cards.empty() || !pinochleStockEmpty(s)) {
        return false;
    }
    const int p0 = s.seatScores[0];
    const int p1 = s.seatScores[1];
    const GameOutcome out = (p0 > p1) ? GameOutcome::Won
                                      : (p0 < p1 ? GameOutcome::Lost : GameOutcome::Draw);
    emitWestOutcome(s, out, "Pinochle Complete",
                    "Final Melds + Tricks: You " + std::to_string(p0) + " vs Opponent " + std::to_string(p1) + ".",
                    ev);
    return true;
}

bool stepPinochleAi(GameState& s, std::vector<GameEvent>& ev) {
    if (s.outcome != GameOutcome::InProgress || !s.aiTurnPending) return false;
    if (s.internalPhase == kPinPhaseSweep) {
        const int w = s.activeSeat;
        moveAllToArchive(s, 4, 6 + w, false, ev);
        moveAllToArchive(s, 5, 6 + w, false, ev);
        if (!pinochleStockEmpty(s)) {
            drawOneTalonOrTrump(s, w, ev);
            drawOneTalonOrTrump(s, 1 - w, ev);
            sortPinochleHand(s.piles[0].cards, s.trumpSuit);
        }
        s.extra[1] += 1;
        if (concludePinochleIfDone(s, ev)) return true;
        s.internalPhase = kPinPhasePlay;
        s.aiTurnPending = (s.activeSeat != 0);
        if (pinochleStockEmpty(s)) s.phaseLabel = "Post-Stock Strict Play";
        return true;
    }
    const auto legal = legalPinochleIndices(s, 1);
    playPinochleCard(s, 1, legal.back(), ev);
    return true;
}

std::vector<Move> legalPinochle(const GameState& s) {
    std::vector<Move> out;
    if (s.outcome != GameOutcome::InProgress || s.aiTurnPending || s.activeSeat != 0) return out;
    if (s.internalPhase == kPinPhaseMeld) {
        out.push_back({Move::Kind::Action, -1, -1, -1, kPinActTabulate});
        return out;
    }
    for (int idx : legalPinochleIndices(s, 0)) out.push_back({Move::Kind::Transfer, 0, idx, 4, 0});
    return out;
}

std::optional<Move> hintPinochle(const GameState& s) {
    const auto moves = legalPinochle(s);
    if (moves.empty()) return std::nullopt;
    return moves.front();
}

// -----------------------------------------------------------------------------
// West World Dispatch Table (GameId 34..39)
// -----------------------------------------------------------------------------

struct WestOps {
    void (*deal)(GameState&, GameId, std::uint32_t);
    bool (*apply)(GameState&, const Move&, std::vector<GameEvent>&);
    bool (*stepAi)(GameState&, std::vector<GameEvent>&);
    std::vector<Move> (*legal)(const GameState&);
    std::optional<Move> (*hint)(const GameState&);
};

constexpr std::array<WestOps, 6> kWestTable{{
    {dealSkat, applySkat, stepSkatAi, legalSkat, hintSkat},
    {dealBelote, applyBelote, stepBeloteAi, legalBelote, hintBelote},
    {dealScopa, applyScopa, stepScopaAi, legalScopa, hintScopa},
    {dealBriscola, applyBriscola, stepBriscolaAi, legalBriscola, hintBriscola},
    {dealSchnapsen, applySchnapsen, stepSchnapsenAi, legalSchnapsen, hintSchnapsen},
    {dealPinochle, applyPinochle, stepPinochleAi, legalPinochle, hintPinochle},
}};

std::size_t westIndex(GameId id) noexcept {
    const auto raw = static_cast<int>(id) - static_cast<int>(GameId::Skat);
    return (raw >= 0 && raw < 6) ? static_cast<std::size_t>(raw) : 0u;
}

void dealWest(GameState& s, GameId id, std::uint32_t seed) {
    kWestTable[westIndex(id)].deal(s, id, seed);
}

bool applyWest(GameState& s, const Move& m, std::vector<GameEvent>& ev) {
    return kWestTable[westIndex(s.id)].apply(s, m, ev);
}

bool stepWestAi(GameState& s, std::vector<GameEvent>& ev) {
    return kWestTable[westIndex(s.id)].stepAi(s, ev);
}

std::vector<Move> legalWest(const GameState& s) {
    return kWestTable[westIndex(s.id)].legal(s);
}

std::optional<Move> hintWest(const GameState& s) {
    return kWestTable[westIndex(s.id)].hint(s);
}

bool canAutoWest(const GameState&) { return false; }
bool stepAutoWest(GameState&, std::vector<GameEvent>&) { return false; }

const FamilyHandler kWorldWestHandler{
    dealWest, applyWest, stepWestAi, legalWest, hintWest, canAutoWest, stepAutoWest};

} // namespace

const FamilyHandler& worldWestHandler() noexcept {
    return kWorldWestHandler;
}

} // namespace bc98
