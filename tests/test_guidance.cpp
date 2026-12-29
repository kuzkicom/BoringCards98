// SPDX-License-Identifier: GPL-3.0-only
#include "bc98/guidance.h"

#include <algorithm>
#undef NDEBUG
#include <cassert>
#include <iostream>
#include <string_view>

namespace {

using namespace bc98;

bool hasText(std::string_view hay, std::string_view needle) {
    return hay.find(needle) != std::string_view::npos;
}

bool containsUid(const std::vector<std::uint8_t>& uids, std::uint8_t target) {
    return std::find(uids.begin(), uids.end(), target) != uids.end();
}

bool containsPile(const std::vector<int>& piles, int target) {
    return std::find(piles.begin(), piles.end(), target) != piles.end();
}

std::string findTipWhy(const std::vector<TargetTip>& tips, int pileIdx) {
    for (const auto& tip : tips) {
        if (tip.pileIndex == pileIdx) return tip.shortWhy;
    }
    return {};
}

Pile makePile(PileRole role, std::string label, std::initializer_list<Card> cards) {
    Pile p;
    p.role = role;
    p.label = std::move(label);
    p.cards.assign(cards.begin(), cards.end());
    return p;
}

void assertNoJargon(std::string_view text) {
    assert(!hasText(text, "Form 52-B"));
    assert(!hasText(text, "PROC-"));
    assert(!hasText(text, "Compliance"));
    assert(!hasText(text, "Supervisor"));
    assert(!hasText(text, "SOP Manual"));
    assert(!hasText(text, "Department of Standardized Recreation"));
    assert(!hasText(text, "Gary"));
    assert(!hasText(text, "Brenda"));
    assert(!hasText(text, "Carl"));
    assert(!hasText(text, "ISO-9001"));
    assert(!hasText(text, "Operator"));
    assert(!hasText(text, "Colleague"));
    assert(!hasText(text, "colleague"));
    assert(!hasText(text, "Bito Archive"));
    assert(!hasText(text, "Unstructured Floor"));
    assert(!hasText(text, "Procedure "));
}

void testCatalogAndStylesClean() {
    assert(allGames().size() == static_cast<std::size_t>(GameId::Count));
    assert(allBackStyles().size() == static_cast<std::size_t>(BackStyle::Count));
    assert(allFaceStyles().size() == static_cast<std::size_t>(FaceStyle::Count));
    assert(allFeltStyles().size() == static_cast<std::size_t>(FeltStyle::Count));
    assert(allCursorStyles().size() == 10);
    for (const auto& g : allGames()) {
        assertNoJargon(g.code);
        assertNoJargon(g.name);
        assertNoJargon(g.subtitle);
        assertNoJargon(g.summary);
        assert(g.code.size() >= 3 && g.code[0] == 'G');
    }
    for (const auto& s : allBackStyles()) {
        assertNoJargon(s.code);
        assertNoJargon(s.name);
        assertNoJargon(s.subtitle);
    }
    for (const auto& s : allFaceStyles()) {
        assertNoJargon(s.code);
        assertNoJargon(s.name);
        assertNoJargon(s.subtitle);
    }
    for (const auto& s : allFeltStyles()) {
        assertNoJargon(s.code);
        assertNoJargon(s.name);
        assertNoJargon(s.subtitle);
    }
    for (const auto& s : allCursorStyles()) {
        assertNoJargon(s.code);
        assertNoJargon(s.name);
        assertNoJargon(s.subtitle);
    }
    assert(!hasText(categoryName(GameCategory::TrickTaking), "Colleague"));
    assert(!hasText(categoryName(GameCategory::Spatial), "Floor Recovery"));
}

void assertCoreManualFields(GameId id) {
    const GameManual m = gameManual(id);
    assert(m.objective.size() >= 30);
    assert(m.cardRanking.size() >= 30);
    assert(m.turnFlow.size() >= 30);
    assert(m.specialRules.size() >= 30);
    assert(hasText(m.controls, "H"));
    assert(hasText(m.controls, "Ctrl+Z"));
    assert(hasText(m.controls, "F1"));
    assert(hasText(m.controls, "Ctrl+Shift+B"));
    assertNoJargon(m.objective);
    assertNoJargon(m.cardRanking);
    assertNoJargon(m.turnFlow);
    assertNoJargon(m.specialRules);
    assertNoJargon(m.controls);
}

void testManualSignatureFacts() {
    const auto ddz = gameManual(GameId::DouDizhu);
    assert(hasText(ddz.cardRanking, "Small Joker") && hasText(ddz.cardRanking, "Big Joker"));
    assert(hasText(ddz.specialRules, "Rocket") && hasText(ddz.specialRules, "Bomb"));

    const auto big2 = gameManual(GameId::BigTwo);
    assert(hasText(big2.cardRanking, "Diamonds < Clubs < Hearts < Spades"));

    const auto skat = gameManual(GameId::Skat);
    assert(hasText(skat.cardRanking, "JC > JS > JH > JD") && hasText(skat.objective, "61"));

    const auto belote = gameManual(GameId::Belote);
    assert(hasText(belote.cardRanking, "J(20)") && hasText(belote.cardRanking, "9(14)"));
    assert(hasText(belote.specialRules, "Belote"));

    const auto briscola = gameManual(GameId::Briscola);
    assert(hasText(briscola.cardRanking, "A=11") && hasText(briscola.cardRanking, "3=10"));

    const auto euchre = gameManual(GameId::Euchre);
    assert(hasText(euchre.cardRanking, "Right Bower") && hasText(euchre.cardRanking, "Left Bower"));

    const auto scopa = gameManual(GameId::Scopa);
    assert(hasText(scopa.cardRanking, "J=8") && hasText(scopa.cardRanking, "K=10"));
    assert(hasText(scopa.specialRules, "Scopa"));

    const auto schnapsen = gameManual(GameId::Schnapsen);
    assert(hasText(schnapsen.specialRules, "Marriages") && hasText(schnapsen.objective, "66"));

    const auto pinochle = gameManual(GameId::Pinochle);
    assert(hasText(pinochle.specialRules, "QS+JD") && hasText(pinochle.specialRules, "Run"));

    assert(hasText(gameManual(GameId::FreeCell).specialRules, "Supermove"));
    assert(hasText(gameManual(GameId::Hearts).specialRules, "Shoot the Moon"));
    assert(hasText(gameManual(GameId::Cribbage).specialRules, "Nobs"));
    assert(hasText(gameManual(GameId::Pyramid).objective, "13"));
    assert(hasText(gameManual(GameId::ShengJi).cardRanking, "100 pts"));
    assert(hasText(gameManual(GameId::Golf).cardRanking, "K wraps to A"));
    assert(hasText(gameManual(GameId::Concentration).objective, "12 matching pairs"));
    GameState shengJi;
    shengJi.id = GameId::ShengJi;
    assert(hasText(computeGuidance(shengJi, {}).ruleReminder, "100 total"));
    GameState golf;
    golf.id = GameId::Golf;
    assert(hasText(computeGuidance(golf, {}).ruleReminder, "K<->A wraps"));
}

void testAll40Manuals() {
    for (int i = 0; i < static_cast<int>(GameId::Count); ++i) {
        assertCoreManualFields(static_cast<GameId>(i));
    }
    testManualSignatureFacts();
    const GameManual clamped = gameManual(static_cast<GameId>(250));
    assert(clamped.objective == gameManual(GameId::KlondikeDraw1).objective);
}

void testKlondikeGuidance() {
    const Card c2c = Card::make(Suit::Clubs, Rank::Two, false);
    const Card c7h = Card::make(Suit::Hearts, Rank::Seven, true);
    const Card c8s = Card::make(Suit::Spades, Rank::Eight, true);
    const Card cAs = Card::make(Suit::Spades, Rank::Ace, true);
    const Card stockTop = Card::make(Suit::Diamonds, Rank::Four, false);

    GameState s;
    s.id = GameId::KlondikeDraw1;
    s.piles.push_back(makePile(PileRole::Stock, "Stock", {stockTop}));
    s.piles.push_back(makePile(PileRole::Tableau, "Col 1", {c2c, c7h}));
    s.piles.push_back(makePile(PileRole::Tableau, "Col 2", {c8s}));
    s.piles.push_back(makePile(PileRole::Foundation, "Found S", {}));
    s.piles.push_back(makePile(PileRole::Tableau, "Col 3", {cAs}));

    const std::vector<Move> moves{
        {Move::Kind::ClickPile, 0, -1, -1, 0},
        {Move::Kind::ClickPile, 0, -1, -1, 0},
        {Move::Kind::Transfer, 1, 1, 2, 0},
        {Move::Kind::Transfer, 4, 0, 3, 0},
        {Move::Kind::SelectCard, 1, 0, -1, 0},
    };
    const GuidanceState g = computeGuidance(s, moves, 1, 1);
    assert(!g.activeDirective.empty());
    assert(!g.ruleReminder.empty());
    assert(g.playablePileIndices.size() == 1 && containsPile(g.playablePileIndices, 0));
    assert(g.playableCardUids.size() == 2);
    assert(containsUid(g.playableCardUids, c7h.uid()));
    assert(containsUid(g.playableCardUids, cAs.uid()));
    assert(!containsUid(g.playableCardUids, c2c.uid()));
    assert(!containsUid(g.playableCardUids, stockTop.uid()));
    assert(findTipWhy(g.hoverTargets, 2) == "Alt-color desc");

    const GuidanceState gAce = computeGuidance(s, moves, 4, 0);
    assert(findTipWhy(gAce.hoverTargets, 3) == "Foundation (+10)");

    // Hovering a concrete card index on Stock still surfaces pile-level ClickPile (cardIndex == -1).
    const GuidanceState gStockTop = computeGuidance(s, moves, 0, 0);
    assert(findTipWhy(gStockTop.hoverTargets, 0) == "Draw stock");
}

void testSpecialPatienceAndSpatial() {
    GameState fc;
    fc.id = GameId::FreeCell;
    const Card c9d = Card::make(Suit::Diamonds, Rank::Nine, true);
    fc.piles.push_back(makePile(PileRole::Tableau, "Col 1", {c9d}));
    fc.piles.push_back(makePile(PileRole::FreeCell, "Buffer 1", {}));
    const GuidanceState gFc = computeGuidance(fc, {{Move::Kind::Transfer, 0, 0, 1, 0}}, 0, 0);
    assert(findTipWhy(gFc.hoverTargets, 1) == "Free cell");

    GameState pyr;
    pyr.id = GameId::Pyramid;
    const Card cK = Card::make(Suit::Spades, Rank::King, true);
    const Card cQ = Card::make(Suit::Hearts, Rank::Queen, true);
    pyr.piles.push_back(makePile(PileRole::Tableau, "Peak", {cK, cQ}));
    pyr.piles.push_back(makePile(PileRole::Discard, "Cleared", {}));
    const std::vector<Move> pMoves{
        {Move::Kind::Transfer, 0, 0, 1, 0},
        {Move::Kind::Transfer, 0, 1, 1, 0},
    };
    assert(findTipWhy(computeGuidance(pyr, pMoves, 0, 0).hoverTargets, 1) == "Clear King (13)");
    assert(findTipWhy(computeGuidance(pyr, pMoves, 0, 1).hoverTargets, 1) == "Base-13 pair");

    GameState p52;
    p52.id = GameId::FiftyTwoPickup;
    const Card floorCard = Card::make(Suit::Clubs, Rank::Five, true);
    p52.piles.push_back(makePile(PileRole::ScatterFloor, "Table", {floorCard}));
    const GuidanceState g52 = computeGuidance(p52, {{Move::Kind::ClickPile, 0, 0, -1, 0}}, 0, 0);
    assert(containsPile(g52.playablePileIndices, 0));
    assert(findTipWhy(g52.hoverTargets, 0) == "Recover card");
}

void testWorldAndTrickGuidance() {
    GameState durak;
    durak.id = GameId::Durak;
    durak.hasTrump = true;
    durak.trumpSuit = Suit::Hearts;
    durak.phaseLabel = "Defense Phase";
    const Card atk = Card::make(Suit::Spades, Rank::Ten, true);
    const Card def = Card::make(Suit::Hearts, Rank::Six, true);
    durak.piles.push_back(makePile(PileRole::HandSouth, "Hand", {def}));
    durak.piles.push_back(makePile(PileRole::TrickCenter, "Bout", {atk}));
    const GuidanceState gd = computeGuidance(durak, {{Move::Kind::Transfer, 0, 0, 1, 0}}, 0, 0);
    assert(hasText(gd.ruleReminder, "Trump: Hearts"));
    assert(findTipWhy(gd.hoverTargets, 1) == "Beat attack");
    assert(hasText(gd.activeDirective, "Beat"));

    GameState ddz;
    ddz.id = GameId::DouDizhu;
    const Card sj = Card::make(Suit::Spades, Rank::SmallJoker, true);
    const Card bj = Card::make(Suit::Hearts, Rank::BigJoker, true);
    ddz.piles.push_back(makePile(PileRole::HandSouth, "Hand", {sj, bj}));
    ddz.piles.push_back(makePile(PileRole::TrickCenter, "Table", {}));
    const std::vector<Move> ddzMoves{
        {Move::Kind::Transfer, 0, 0, 1, 0},
        {Move::Kind::Transfer, 0, 1, 1, 0},
    };
    const GuidanceState gDdz = computeGuidance(ddz, ddzMoves, 0, 0);
    assert(containsUid(gDdz.playableCardUids, sj.uid()));
    assert(containsUid(gDdz.playableCardUids, bj.uid()));
    const auto hSj = explainHint(ddz, ddzMoves[0]);
    const auto hBj = explainHint(ddz, ddzMoves[1]);
    assert(hSj && hasText(hSj->headline, "Small Joker (SJ)"));
    assert(hBj && hasText(hBj->headline, "Big Joker (BJ)"));

    GameState scopa;
    scopa.id = GameId::Scopa;
    const Card s7 = Card::make(Suit::Diamonds, Rank::Seven, true);
    scopa.piles.push_back(makePile(PileRole::HandSouth, "Hand", {s7}));
    scopa.piles.push_back(makePile(PileRole::TrickCenter, "Table", {Card::make(Suit::Clubs, Rank::Seven, true)}));
    assert(findTipWhy(computeGuidance(scopa, {{Move::Kind::Transfer, 0, 0, 1, 0}}, 0, 0).hoverTargets, 1) ==
           "Capture on table");

    GameState oh;
    oh.id = GameId::OhHell;
    oh.seatBids[0] = 3;
    oh.seatTricks[0] = 1;
    assert(hasText(computeGuidance(oh, {}).ruleReminder, "Bid: 3 (Won 1)"));
}

void testCasinoMeldAndHints() {
    GameState bj;
    bj.id = GameId::Blackjack;
    bj.phaseLabel = "Your Turn";
    bj.bankroll = 140;
    bj.actions.push_back({"hit", "Hit", 1, true, true});
    bj.actions.push_back({"stand", "Stand", 2, true, false});
    const Move hitMove{Move::Kind::Action, -1, -1, -1, 1};
    const GuidanceState gBj = computeGuidance(bj, {hitMove});
    assert(hasText(gBj.activeDirective, "Hit"));
    assert(hasText(gBj.ruleReminder, "Bankroll: $140"));
    const auto hHit = explainHint(bj, hitMove);
    assert(hHit && hasText(hHit->headline, "Hit") && hasText(hHit->explanation, "21"));

    GameState crib;
    crib.id = GameId::Cribbage;
    crib.cribbage.visible = true;
    crib.cribbage.runningCount = 15;
    const Card c5 = Card::make(Suit::Hearts, Rank::Five, true);
    crib.piles.push_back(makePile(PileRole::HandSouth, "Hand", {c5}));
    const Move selMove{Move::Kind::SelectCard, 0, 0, -1, 0};
    const GuidanceState gCrib = computeGuidance(crib, {selMove});
    assert(hasText(gCrib.ruleReminder, "Count: 15/31"));
    const auto hSel = explainHint(crib, selMove);
    assert(hSel && hasText(hSel->explanation, "Crib"));
}

void testHintEdgeCases() {
    assert(!explainHint(GameState{}, std::nullopt).has_value());

    GameState s;
    s.id = GameId::KlondikeDraw1;
    const Card c7h = Card::make(Suit::Hearts, Rank::Seven, true);
    const Card c6c = Card::make(Suit::Clubs, Rank::Six, true);
    const Card c8s = Card::make(Suit::Spades, Rank::Eight, true);
    const Card hidden = Card::make(Suit::Clubs, Rank::Ten, false);
    s.piles.push_back(makePile(PileRole::Stock, "Stock", {hidden}));
    s.piles.push_back(makePile(PileRole::Tableau, "Col 1", {c7h, c6c}));
    s.piles.push_back(makePile(PileRole::Tableau, "Col 2", {c8s}));

    const auto hStack = explainHint(s, Move{Move::Kind::Transfer, 1, 0, 2, 0});
    assert(hStack && hasText(hStack->headline, "7H (+1 atop)") && hasText(hStack->headline, "8S"));

    const auto hStock = explainHint(s, Move{Move::Kind::ClickPile, 0, -1, -1, 0});
    assert(hStock && hasText(hStock->headline, "Stock") && hasText(hStock->explanation, "stock"));
    assertNoJargon(hStock->headline);
    assertNoJargon(hStock->explanation);

    const auto hUnknownAct = explainHint(s, Move{Move::Kind::Action, -1, -1, -1, 99});
    assert(hUnknownAct && hasText(hUnknownAct->headline, "Action #99"));

    const auto hHidden = explainHint(s, Move{Move::Kind::SelectCard, 0, 0, -1, 0});
    assert(hHidden && hasText(hHidden->headline, "face-down card") && !hasText(hHidden->headline, "10C"));

    s.outcome = GameOutcome::Won;
    const auto gWon = computeGuidance(s, {});
    assert(hasText(gWon.activeDirective, "completed"));
    assertNoJargon(gWon.activeDirective);
    s.outcome = GameOutcome::InProgress;
    s.aiTurnPending = true;
    const auto gAi = computeGuidance(s, {});
    assert(hasText(gAi.activeDirective, "opponent"));
    assertNoJargon(gAi.activeDirective);
}

} // namespace

int main() {
    testCatalogAndStylesClean();
    testAll40Manuals();
    testKlondikeGuidance();
    testSpecialPatienceAndSpatial();
    testWorldAndTrickGuidance();
    testCasinoMeldAndHints();
    testHintEdgeCases();
    std::cout << "test_guidance: ALL PASSED (40 manuals, guidance, hints)\n";
    return 0;
}
