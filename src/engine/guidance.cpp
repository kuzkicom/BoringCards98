// SPDX-License-Identifier: GPL-3.0-only
#include "bc98/guidance.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <initializer_list>
#include <string>
#include <string_view>

namespace bc98 {
namespace {

struct ManualEntry {
    const char* objective;
    const char* cardRanking;
    const char* turnFlow;
    const char* specialRules;
};

constexpr const char* kStandardControls =
    "Mouse: Click/Drag cards to valid slots; Double-click auto-moves when legal. "
    "Keys: H Supervisor Hint, Ctrl+Z Undo, Ctrl+Y Redo, F1 SOP Manual, Ctrl+Shift+B Boss Key.";

constexpr std::array<ManualEntry, static_cast<std::size_t>(GameId::Count)> kManuals{{
    // 0: KlondikeDraw1
    {"Build all 4 Foundations from Ace to King in matching suit (+10 per deposit). Clearing all 52 cards approves Form 52-B.",
     "Standard rank order: A (low) < 2 < 3 < 4 < 5 < 6 < 7 < 8 < 9 < 10 < J < Q < K (high). Alternating red/black on tableau.",
     "1) Move Aces to Foundations immediately. 2) Drag face-up cards or ordered runs onto alternating-color tableau cards one rank higher. 3) Click Stock to flip 1 card to Waste. 4) Auto-complete when all cards are face-up.",
     "Only Kings (or King-led runs) may occupy an empty tableau column. Recycle Waste back to Stock indefinitely at no penalty in Draw 1."},
    // 1: KlondikeDraw3
    {"Build all 4 Foundations from Ace to King in matching suit. Same filing target as Draw 1 under stricter batch turnover.",
     "Standard rank order: A (low) < 2 < 3 < 4 < 5 < 6 < 7 < 8 < 9 < 10 < J < Q < K (high). Alternating red/black on tableau.",
     "1) Check Waste top card first. 2) Build alternating-color descending tableau columns to uncover hidden cards. 3) Click Stock to deal batches of 3 to Waste; only the rightmost Waste card is playable.",
     "Only Kings may fill empty columns. Plan Waste parity carefully because pulling a card shifts which cards appear on subsequent Stock cycles."},
    // 2: FreeCell
    {"Move all 52 cards (all dealt face-up) onto 4 suited Foundations from Ace to King. Almost every numbered deal is solvable.",
     "Standard rank order: A (low) < 2 < ... < K (high). Tableau builds alternate color descending; Foundations build same suit ascending.",
     "1) Inspect buried Aces and 2s before committing buffers. 2) Drag single cards (or legal supermoves) across 8 cascades or into 4 FreeCells. 3) Send safe cards to Foundations.",
     "Supermove limit = (empty FreeCells + 1) x 2^(empty cascades). Empty cascades hold any card or valid run, making open columns precious."},
    // 3: Spider1Suit
    {"Assemble 8 complete same-suit runs from King down to Ace using 104 Spades across 10 columns. Completed runs clear automatically.",
     "Descending build order: K > Q > J > 10 > 9 > 8 > 7 > 6 > 5 > 4 > 3 > 2 > A. All cards are Spades in 1-Suit mode.",
     "1) Stack any card onto a card 1 rank higher. 2) Drag any descending contiguous run together. 3) Click Stock to deal 10 new cards (one per column) when moves stall.",
     "All 10 columns should ideally be occupied before dealing from Stock. Completing a K-to-A sequence removes all 13 cards (+100 bonus)."},
    // 4: Spider2Suit
    {"Assemble 8 complete same-suit King-to-Ace runs using two decks of Spades and Hearts across 10 columns.",
     "Descending order K down to A. Any suit may sit on a higher rank, but only same-suit descending runs move together or clear.",
     "1) Prefer same-suit stacks over mixed-color temporary merges. 2) Uncover face-down cards early. 3) Click Stock only after checking for suit-preserving consolidations.",
     "Mixed-suit sequences block group dragging. Empty columns serve as temporary sorting hubs to re-separate Spades and Hearts."},
    // 5: Spider4Suit
    {"Assemble 8 complete same-suit King-to-Ace runs across all 4 suits (double standard deck) for maximum clerical prestige.",
     "Descending order K down to A. Only same-suit descending runs may be dragged as a unit or cleared when reaching K-to-A.",
     "1) Expose buried cards aggressively. 2) Use empty columns to isolate single suits before building long runs. 3) Deal 10 cards from Stock when exhausted.",
     "Never bury a low card under an off-suit high card without a clear exit plan. Standard Stock rules require filling empty slots before redealing when possible."},
    // 6: Yukon
    {"Move all 52 cards onto 4 suited Foundations from Ace to King. There is no Stock pile; all information sits on the 7 columns.",
     "Standard rank order A (low) to K (high). Tableau builds alternate color descending; Foundations build same suit ascending.",
     "1) Drag ANY face-up card plus EVERY card sitting on top of it (even unordered) onto an alternating-color card 1 rank higher. 2) Move Kings into empty columns. 3) Promote Aces to Foundations.",
     "Group moves ignore internal order, allowing bold unburying maneuvers. Uncovering the leftmost deep columns early prevents late-stage deadlocks."},
    // 7: TriPeaks
    {"Clear all 28 cards forming the three overlapping triangular peaks before exhausting the Stock deck. Streak clears award escalating bonuses.",
     "Adjacent wrapping ranks: play any exposed card 1 rank higher or lower than the Waste top card. Aces wrap between 2 and K; suits do not matter.",
     "1) Click any fully uncovered peak card within +/-1 rank of Waste. 2) Chain consecutive hits to raise the streak bonus. 3) Click Stock when no peak card fits.",
     "A card is exposed only when both overlapping cards directly beneath it are removed. Prefer uncovering cards that free the most downstream peaks."},
    // 8: Pyramid
    {"Clear all 28 pyramid cards by removing Kings alone or pairing exposed cards whose numeric ranks total exactly 13.",
     "Values: A=1, 2..10=face value, J=11, Q=12, K=13. Valid pairs: K alone, Q+A, J+2, 10+3, 9+4, 8+5, 7+6.",
     "1) Select an exposed King to remove it immediately. 2) Pair two exposed cards (pyramid-pyramid, pyramid-waste, or waste-waste) summing to 13. 3) Click Stock to cycle inventory.",
     "A pyramid card unlocks only once both cards covering its lower corners are gone. Prioritize clearing blocked base rows before draining Stock."},
    // 9: Golf
    {"Clear all 35 cards from the 7 five-card tableau columns onto the single Waste pile before the Stock runs dry.",
     "Adjacent wrapping ranks +/-1 regardless of suit (K wraps to A and A wraps to K); play only the bottom card of each column.",
     "1) Click or drag any exposed column bottom card 1 rank above or below the Waste top card. 2) Click Stock to turn over a fresh Waste baseline when stuck.",
     "Because Kings and Aces wrap cleanly (K<->A), chain long descending/ascending runs across column bottoms before turning over a fresh Stock card."},
    // 10: FortyThieves
    {"Build all 8 Foundations from Ace to King by suit using two full 52-card decks (104 cards total) across 10 tableau columns.",
     "Standard rank order A (low) to K (high). Tableau builds DOWN in the SAME SUIT; Foundations build UP in the SAME SUIT.",
     "1) Move only ONE top card at a time between columns or to Foundations. 2) Place any card into an empty column. 3) Click Stock to flip cards one at a time to Waste.",
     "Empty columns act like FreeCells and are vital for temporarily parking blockers. There is only one pass through the Stock pile; count cards carefully."},
    // 11: Canfield
    {"Build all 4 Foundations up 13 cards each by suit, starting from the randomly dealt base rank (wrapping K back to A), while emptying the Reserve.",
     "Foundation base rank is set by the first Foundation card; build upward same-suit wrapping K->A. Tableau builds alternating color descending, wrapping A->K.",
     "1) Exhaust the 13-card Reserve pile as fast as possible (Reserve top refills empty tableau columns automatically). 2) Build Foundations when safe. 3) Click Stock (3-card draw) to cycle Waste.",
     "Empty tableau slots auto-fill from the Reserve until Reserve reaches 0, after which any card or run may occupy an open slot."},
    // 12: AcesUp
    {"Discard 48 cards from the 4 tableau columns so that only the 4 Aces remain standing at procedure end.",
     "Ace is HIGH (A > K > Q > J > 10 > 9 > 8 > 7 > 6 > 5 > 4 > 3 > 2). Comparisons apply only between exposed top cards of the SAME suit.",
     "1) Click or discard any top card if another column's top card shares its suit and has higher rank. 2) Drag any top card into an empty column to uncover buried cards. 3) Click Stock to deal 4 more cards.",
     "Never discard a card if doing so loses your only chance to create an empty column—open columns let you tuck Aces away or expose high blockers."},
    // 13: ClockPatience
    {"Place all 48 non-King cards under their matching clock-hour piles (A=1..Q=12) before flipping the 4th King into the center (13th) pile.",
     "Clock mapping: A=1 o'clock, 2..10=2..10, J=11, Q=12, K=Center. Zero player decisions; strictly mechanical clerical filing.",
     "1) Flip the top face-down card in the active hour pile (starting at Center). 2) Tuck that card face-up beneath its matching hour pile. 3) Repeat from the destination pile's top face-down card.",
     "Win probability is exactly 1/13 (~7.7%) because you win if and only if the 4th King is the very last card uncovered. Watch briskly."},
    // 14: Concentration
    {"Locate and clear all 12 matching pairs across the 6x4 (24-card) face-down spatial grid using minimal flip attempts.",
     "Pairs match by exact rank AND matching color (e.g., Ace of Spades + Ace of Clubs, Queen of Hearts + Queen of Diamonds).",
     "1) Click a face-down grid slot to expose the first card. 2) Click a second slot to test for a match. 3) Matched pairs clear permanently; mismatches flip back down for retention.",
     "Memorize positions row-by-row rather than clicking randomly. Fewer mismatch flips yield a higher archival efficiency score."},
    // 15: FiftyTwoPickup
    {"Retrieve all 52 scattered cards off the office floor and return every single item to the compliant neat stack.",
     "Rank and suit carry zero mechanical weight; every scattered card has equal recovery priority (1/52 of total quota).",
     "1) Click or drag any exposed card scattered on the floor to file it back into the recovery stack. 2) Repeat 52 times without sighing audibly.",
     "Overlapping cards remain clickable once uncovered. Speed and minimal wasted clicks determine your final custodial rating."},
    // 16: Blackjack
    {"Beat the Stoic Compliance Dealer's hand total without exceeding 21. Keep bankroll above zero to pass the audit.",
     "2..10 = face value; J/Q/K = 10; Ace = 11 or 1 (whichever maximizes score without busting). Natural 21 pays 3:2.",
     "1) Review your 2-card total and the dealer's up-card. 2) Choose Hit (+1 card), Stand (hold total), or Double (when eligible). 3) Dealer draws to 17 automatically and settles bets.",
     "Dealer stands on 17. Avoid hitting hard 17+; favor standing on 12-16 against dealer 2-6 bust cards when doubling is unavailable."},
    // 17: VideoPoker
    {"Form the strongest 5-card Jacks-or-Better poker hand after one draw replacement cycle to earn credit multipliers.",
     "Poker hierarchy: Royal Flush > Straight Flush > 4-of-a-Kind > Full House > Flush > Straight > 3-of-a-Kind > Two Pair > Pair of Jacks or Better.",
     "1) Click any of the 5 dealt cards to toggle HOLD status. 2) Press Draw to replace all unheld cards once. 3) Payouts settle automatically against the Jacks-or-Better paytable.",
     "Low pairs (2s-10s) do not pay on their own, yet holding a low pair still beats drawing 5 fresh cards statistically. Always hold 4-to-a-Flush or Royal."},
    // 18: Baccarat
    {"Correctly wager on whether Player, Banker, or Tie finishes closer to modulo-10 total 9 under standard Punto Banco rules.",
     "A=1; 2..9=face value; 10/J/Q/K=0. Hand value = sum mod 10 (e.g., 7+8=15 counts as 5). Natural 8 or 9 ends the coup immediately.",
     "1) Select Player, Banker, or Tie wager button. 2) Hands deal automatically and third-card tableau rules resolve without player intervention. 3) Collect payout and repeat.",
     "Banker pays 0.95:1 (5% commission) and carries the lowest house edge (~1.06%). Tie pays 8:1 but carries high variance."},
    // 19: CasinoWar
    {"Defeat the dealer's single dealt card with a strictly higher rank. Escalate ties into War or Surrender half your wager.",
     "Ace is HIGH: A > K > Q > J > 10 > 9 > 8 > 7 > 6 > 5 > 4 > 3 > 2. Suits never break ties.",
     "1) Click Deal / Compare to turn both single cards face-up. 2) Win collects 1:1 immediately; loss forfeits the bet. 3) On a tie, select War (match stake, burn 3, redraw) or Surrender (lose half).",
     "Going to War is mathematically slightly better on ties than surrendering half when a bonus applies on tie-after-tie; either action resolves cleanly."},
    // 20: Hearts
    {"Finish with the LOWEST cumulative penalty score against Gary, Brenda, and Carl. Avoid Hearts and the Queen of Spades.",
     "2 (low) < 3 < ... < K < A (high). Penalty values: each Heart = 1 pt; Queen of Spades (QS) = 13 pts (26 pts total per hand).",
     "1) Pass Phase: select 3 cards to hand to a colleague. 2) Trick Phase: follow led suit when able; highest card of led suit takes the trick and its penalties.",
     "Hearts cannot be led until broken (unless you hold only Hearts). Shoot the Moon: capture ALL 26 penalty points yourself to give 26 to every opponent instead!"},
    // 21: Spades
    {"With partner Brenda, satisfy your combined trick bid against Gary and Carl. First partnership to reach the target score wins.",
     "2 (low) < ... < K < A (high). Spades are ALWAYS trump and beat any non-Spade regardless of rank.",
     "1) Bid Phase: declare exact tricks (0=Nil) you expect to win. 2) Play Phase: follow led suit; if void, you may play any card (including trump Spades). 3) Score 10 x bid + 1 per overtrick.",
     "Nil (0 bid) awards +100 if you win zero tricks (-100 if you take even one). Accumulating 10 overtrick bags triggers a -100 sandbag penalty."},
    // 22: Euchre
    {"With partner Brenda, capture tricks using a stripped 24-card deck to be the first partnership to reach 10 points.",
     "Trump order: Right Bower (J of trump) > Left Bower (J of same color) > A > K > Q > 10 > 9. Off-suits: A > K > Q > J > 10 > 9.",
     "1) Round 1 Trump: Order Up the turned card (dealer discards 1) or Pass. 2) Round 2: Name another suit or Pass (Stick the Dealer may apply). 3) Play 5 tricks; 3-4 wins 1 pt, all 5 (march) wins 2 pts.",
     "Remember the Left Bower counts as a TRUMP card, not its printed suit—play it accordingly when following suit! Failing to take 3 tricks after calling trump is Euchred (-2 pts to defenders)."},
    // 23: OhHell
    {"Fulfill your EXACT trick bid every round across changing hand sizes. Over-winning scores zero bonus just like under-winning.",
     "2 (low) < ... < K < A (high). A turned trump suit applies each round (beats all off-suits); highest led-suit wins otherwise.",
     "1) Bid Phase: choose the exact number of tricks you expect to win. 2) Play Phase: follow led suit when held. 3) Exact bid awards 10 + bid points; missing awards 0 (or partial rule).",
     "Hook Rule: the final bidder (dealer) cannot make total bids equal the exact number of cards dealt, guaranteeing at least one colleague misses their quota."},
    // 24: GinRummy
    {"Reduce unmelded deadwood to 10 points or less and Knock (or hit 0 for Gin) to outscore your opponent over successive hands.",
     "Deadwood values: A=1, 2..10=face value, J/Q/K=10. Melds: Sets (3-4 same rank) or Runs (3+ consecutive same suit).",
     "1) Draw Phase: take the top Stock card or top Discard card. 2) Optional: Knock (deadwood <= 10) or Declare Gin (deadwood == 0). 3) Discard Phase: place 1 card onto Discard.",
     "Undercut: if you Knock and the opponent's deadwood (even after laying off) is <= yours, they gain a +25 bonus. Gin adds +25 and prevents layoffs."},
    // 25: CrazyEights
    {"Empty your hand before all 3 office colleagues by matching the top Discard's suit or rank, or by filing a wild 8.",
     "Card ranks carry nominal face order; all 8s are WILD regardless of suit and let you nominate the next active suit.",
     "1) Play any card matching the active suit OR the Discard top's rank, OR play any 8. 2) If you play an 8, click one of the 4 suit nomination buttons. 3) Otherwise draw from Stock or pass.",
     "Save wild 8s to escape dead suits or block a colleague down to 1 card. Discard cards in your longest suit first to retain flexibility."},
    // 26: GoFish
    {"Assemble the highest count of 4-of-a-kind books across the 13 ranks by requisitioning matching cards from Gary, Brenda, or Carl.",
     "Ranks A through K are equally valuable—each completed 4-card set forms 1 Book (13 Books total across the deck).",
     "1) Choose a target colleague button if desired. 2) Click 'Ask [Rank]s' for a rank you already hold at least 1 card of. 3) If they hold matches you take them and go again; otherwise click 'Go Fish'.",
     "Pay close attention to colleague requests—if Gary asks for 7s, remember to requisition 7s from him when you draw one!"},
    // 27: Cribbage
    {"First player to peg their marker to 121 points on the board wins through Phase A crib setup, Phase B pegging, and Phase C hand counting.",
     "Counting values: A=1, 2..9=face value, 10/J/Q/K=10. Runs follow natural rank order A-2-3-...-J-Q-K.",
     "1) Phase A: select 2 cards to send to the Crib (alternating owner). 2) Phase B: play cards up to running count 31 (score 15=2, pair=2, 31=2, go=1). 3) Phase C: score 15s, pairs, runs, flushes, and nobs.",
     "Nobs: holding the Jack matching the starter cut card's suit awards +1. Keep 5s for maximum 15-combos and avoid leading a 5 during pegging."},
    // 28: Durak
    {"Shed every card in your hand before the opponent. There is no winner title—only the last player stuck holding cards (the Durak).",
     "36-card deck: 6 (low) < 7 < 8 < 9 < 10 < J < Q < K < A (high). The turned bottom card designates Trump, beating every non-trump card.",
     "1) Attacking: lead any card, then throw in cards matching ANY rank already on the table. 2) Defending: beat each attack with a higher card of the SAME suit or ANY trump (or take the whole table).",
     "Podkidnoy throw-in limit cannot exceed defender's hand size (or 6 attacks). Once Stock empties, no new draws occur—hoard high trumps for the endgame."},
    // 29: Preferans
    {"Fulfill your contracted trick quota (6-10) or zero-trick Misere across a 32-card Russian classic to build Bullet credits and minimize Mountain penalties.",
     "32-card deck: 7 (low) < 8 < 9 < 10 < J < Q < K < A (high). Suits rank Spades < Clubs < Diamonds < Hearts for bidding priority.",
     "1) Bid Phase: bid 6-10 in a suit/No-Trump, Misere, or Pass. 2) Winner inspects the 2-card Talon and discards 2 back down to 10 cards. 3) Play 10 tricks following suit; trump if void.",
     "Misere bids score big if you win ZERO tricks—discard high stoppers carefully! Failing a contract adds Mountain penalty points instead of Bullet progress."},
    // 30: DouDizhu
    {"Empty your hand before the opposing side. One Landlord (20 cards) fights a 2-Peasant partnership (17 cards each); first out wins the round.",
     "54-card deck (incl. Jokers): 3 < 4 < 5 < 6 < 7 < 8 < 9 < 10 < J < Q < K < A < 2 < Small Joker (SJ) < Big Joker (BJ). Suits do not break ties.",
     "1) Bid Phase: bid 1-3 points (or Pass) to become Landlord and absorb the 3 face-up kitty cards. 2) Play Phase: lead or beat the prior combo with an identical pattern of higher rank, OR Pass.",
     "Bombs (4 of a kind) beat any non-bomb combo and double the round multiplier. The Rocket (Small Joker + Big Joker together) beats EVERYTHING—even another Bomb!"},
    // 31: BigTwo
    {"Shed all 13 cards first against 3 colleagues (Cantonese Chu Dai Di climbing game). Unplayed cards become penalty points for losers.",
     "3 (low) < 4 < 5 < 6 < 7 < 8 < 9 < 10 < J < Q < K < A < 2 (HIGHEST). Equal ranks break ties by suit: Diamonds < Clubs < Hearts < Spades.",
     "1) Player holding 3D typically opens. 2) Lead a single, pair, triple, or 5-card poker hand. 3) Subsequent players must play a HIGHER same-type combination or Pass.",
     "2 of Spades (2S) is the supreme single card. Five-card poker hierarchy: Straight < Flush < Full House < 4-of-a-Kind+1 < Straight Flush."},
    // 32: ZhengShangyou
    {"Shed your entire hand first to claim President/Upstream rank against 3 opponents in this brisk climbing shedding game.",
     "3 (low) < 4 < 5 < 6 < 7 < 8 < 9 < 10 < J < Q < K < A < 2 (SUPREME). Matching ranks are equal regardless of suit.",
     "1) Lead a single, pair, triple, or quad. 2) Each player beats the prior rank with the exact same card count of strictly higher rank, or Passes. 3) When all pass, the last player clears the trick and leads fresh.",
     "Quads (and 2s) control tempo by ending runs immediately. Clear weak low singles early when you hold the lead so you never get trapped with junk."},
    // 33: ShengJi
    {"Partnership point-trick game (You & North vs East & West): Defenders try to capture 40+ of the 100 card points; Dealers try to hold them under 40.",
     "Point cards: 5=5 pts, 10=10 pts, K=10 pts (total 100 pts in single-deck mode: 4x5 + 4x10 + 4x10). Level rank (2s) and declared trump suit outrank all off-suit cards.",
     "1) Follow the led suit if held. 2) If void, play trump to win the trick or dump junk. 3) Every trick won by defenders deposits any 5/10/K points into their counter total.",
     "Defending 0 points jumps levels; reaching 40+ swaps control. Dump 5s, 10s, and Kings onto tricks your partner is visibly winning!"},
    // 34: Skat
    {"German 3-player classic: Declarer takes the 2-card Skat talon and must capture at least 61 of the 120 total card points against the two defenders.",
     "32-card deck (7-A). Point values: A=11, 10=10, K=4, Q=3, J=2 (120 pts total). The 4 Jacks are ALWAYS the highest trumps: JC > JS > JH > JD!",
     "1) Bid Phase: win bidding, view the 2-card Skat, discard 2 cards (their points still count for you!), and declare Trump/Grand/Null. 2) Play 10 tricks following suit; Jacks belong to Trump.",
     "Remember 10 beats K, Q, and plain numbers—only Ace beats 10 in non-trump! Holding 90+ points wins Schneider bonus; all tricks wins Schwarz."},
    // 35: Belote
    {"French 4-player partnership classic (32 cards): capturing team needs 82+ of 162 points (including Dix de Der +10 for the final trick) to fulfill the contract.",
     "TRUMP order: J(20) > 9(14) > A(11) > 10(10) > K(4) > Q(3) > 8(0) > 7(0). NON-TRUMP order: A(11) > 10(10) > K(4) > Q(3) > J(2) > 9(0) > 8(0) > 7(0).",
     "1) Trump Phase: accept or pass the turned candidate suit. 2) Play Phase: follow led suit; if void and opponent leads, you must trump (and over-trump when possible). 3) Last trick adds +10 (Dix de Der).",
     "Belote-Rebelote: holding BOTH King and Queen of the trump suit scores a +20 bonus when played. Notice J and 9 jump to the top ONLY in the trump suit!"},
    // 36: Scopa
    {"Italian 40-card fishing classic: score points for Most Cards (21+), Most Diamonds/Coins (6+), Settebello (7D), Primiera, and Scopa sweeps (+1 each).",
     "Italian 40-card deck (A-7, J=8, Q=9, K=10; no 8/9/10). Numeric capture sum values: A=1, 2=2, 3=3, 4=4, 5=5, 6=6, 7=7, J=8, Q=9, K=10.",
     "1) Play 1 card from hand to the table. 2) If it matches a single table card rank, you MUST capture it; otherwise capture any subset summing to your card's value. 3) No match leaves your card on the table.",
     "Scopa! Clearing the ENTIRE table leaves it empty and scores +1 immediate bonus (except on the very last card of the deal). Always guard the 7 of Diamonds (Settebello)!"},
    // 37: Briscola
    {"Italian 40-card open-trump classic: capture at least 61 of the 120 total card points across 20 two-card tricks.",
     "Point ranking: A=11 > 3=10 > K=4 > Q=3 > J=2; plain cards 7, 6, 5, 4, 2 are worth 0 pts (120 pts total across deck). Bottom card sets open Trump (Briscola).",
     "1) No obligation to follow suit! Play any of your 3 cards. 2) Highest Trump wins the trick; otherwise highest card of the LED suit wins. 3) Both players refill to 3 cards from Stock.",
     "NEVER lead a bare Ace or 3 blindly if your opponent could slice it with a lowly 0-point Briscola (like a 2 of trumps). Save strong trumps for high-point captures."},
    // 38: Schnapsen
    {"Austrian 20-card duel (66): be the first player to reach 66 card/marriage points, or capture the final trick if the deck runs dry.",
     "20-card deck (10, J, Q, K, A only). Values: A=11, 10=10, K=4, Q=3, J=2 (120 card points total). Turned card under Talon is Trump.",
     "1) Phase 1 (open Talon): play any card freely, no follow-suit rule; may swap Trump Jack for the turned trump card or Close the Talon. 2) Phase 2 (empty/closed): MUST follow suit and try to win.",
     "Marriages: leading a K or Q while holding its matching partner scores +20 points (+40 in Trump suit!). Closing early stops drawing and forces strict follow-suit rules."},
    // 39: Pinochle
    {"48-card double-deck duel (9-A): maximize Meld bonuses plus trick points (A/10/K/Q/J counters) to beat your opponent's combined total.",
     "Double 9-A deck (2 copies each of 9, 10, J, Q, K, A). Trick values: A=11, 10=10, K=4, Q=3, J=2, 9=0; last trick adds +10.",
     "1) Meld Phase: declare qualifying combinations (scored automatically or per prompt). 2) Trick Phase: follow suit, beat the lead if holding a higher card, trump if void. 3) Tally Meld + Trick points.",
     "Key Melds: Pinochle (QS+JD)=40, Double=300; Trump Marriage (K+Q)=40, Plain Marriage=20; Trump Run (A-10-K-Q-J)=150; Dix (9 of trump)=10; 4 Aces/Kings/Queens/Jacks around."},
}};

constexpr std::array<const char*, static_cast<std::size_t>(GameId::Count)> kRuleCues{{
    "Foundations: A->K same suit | Tableau: alt-color desc | Stock: draw 1",
    "Foundations: A->K same suit | Tableau: alt-color desc | Stock: draw 3",
    "4 FreeCells buffer | Tableau: alt-color desc | Supermoves scale with empty slots",
    "Build K->A runs of Spades | Any card moves on rank+1 | Complete 8 runs",
    "Build K->A same-suit runs (S/H) | Only same-suit runs drag together",
    "Build K->A same-suit runs (all 4) | Use empty columns to isolate suits",
    "Move ANY face-up card + stack above it | Alt-color desc | Only K on empty",
    "Clear peaks with cards +/-1 from Waste | Aces wrap K<->2",
    "Remove K (13) alone or exposed pairs summing to 13 (Q+A, J+2, 10+3, 9+4, 8+5, 7+6)",
    "Clear columns with cards +/-1 from Waste | K<->A wraps",
    "Single-card moves only | Tableau: SAME-suit desc | Any card fills empty slot",
    "Foundations wrap up from base rank | Reserve refills empty tableau slots",
    "Ace HIGH | Discard top card beaten by higher same-suit top | Goal: 4 Aces",
    "Zero-decision filing: A=1..Q=12, K=Center | Finish before 4th King",
    "Match pairs sharing exact rank AND color across the grid",
    "Click or drag scattered cards back into the compliant recovery stack",
    "Target <= 21 | J/Q/K=10, A=1/11 | Dealer stands on 17",
    "Toggle Hold on keepers | Draw once | Jacks or Better pays",
    "A=1, 2-9 face, 10/J/Q/K=0 | Modulo-10 total closest to 9 wins",
    "A HIGH (A>K>Q>J>10..2) | Ties trigger War or Surrender half",
    "Avoid Hearts (1 pt) & QS (13 pts) | Follow suit | All 26 = Shoot the Moon",
    "Spades always trump | Make your exact bid | 10 bags = -100",
    "Right Bower (J trump) > Left Bower (J same color) > A > K > Q > 10 > 9",
    "Exact bids earn 10+bid | Hook rule blocks dealer from even sum",
    "Sets (3+) & Runs (3+ suited) | Knock at deadwood <= 10 | Gin = 0",
    "Match Waste suit or rank | 8s are wild & nominate next suit",
    "Ask ranks you already hold | 4 of a kind = 1 Book (13 total)",
    "15s=2, pairs=2, runs, flush, nobs=1 | First to 121 pegs wins",
    "6..A deck | Defend with higher same suit or trump | Empty hand avoids Durak",
    "7..A (32 cards) | Misere=0 tricks | Trump or No-Trump contracts",
    "3..A < 2 < SJ < BJ | Bombs (4-kind) beat combos; Rocket (SJ+BJ) beats all",
    "3..A < 2 | Suit tiebreak: D < C < H < S | Beat exact combo pattern",
    "3..A < 2 (no suit tiebreak) | Match count (1/2/3/4) with higher rank",
    "5=5 pts, 10=10 pts, K=10 pts (100 total) | Level rank 2 + trump suit",
    "Jacks top trumps: JC>JS>JH>JD | A=11,10=10,K=4,Q=3,J=2 | Goal: 61/120",
    "Trump: J(20)>9(14)>A(11)>10(10)>K(4)>Q(3) | Belote K+Q=+20 | Last=+10",
    "A=1..7=7, J=8, Q=9, K=10 | Match rank or sum subset | Clear table = Scopa +1",
    "No follow-suit! A=11, 3=10, K=4, Q=3, J=2 | Briscola beats all off-suits",
    "10-A deck | A=11,10=10,K=4,Q=3,J=2 | Marriages 20/40 | First to 66 wins",
    "Double 9-A | Pinochle QS+JD=40, Run=150, Marriage 20/40 | A/10/K tricks",
}};

constexpr std::array<const char*, 4> kSuitNames{"Spades", "Hearts", "Clubs", "Diamonds"};

constexpr std::array<const char*, 17> kRoleNames{{
    "Stock", "Waste", "Foundation", "Tableau", "FreeCell", "Reserve",
    "Your Hand", "West Hand", "North Hand", "East Hand", "Trick Center",
    "Discard", "Grid Slot", "Office Floor", "Dealer Hand", "Player Hand", "Crib",
}};

std::size_t gameIndex(GameId id) noexcept {
    const auto idx = static_cast<std::size_t>(id);
    return idx < static_cast<std::size_t>(GameId::Count) ? idx : 0u;
}

const char* suitName(Suit s) noexcept {
    return kSuitNames[static_cast<std::size_t>(s) & 3u];
}

const char* roleName(PileRole role) noexcept {
    const auto idx = static_cast<std::size_t>(role);
    return idx < kRoleNames.size() ? kRoleNames[idx] : "Pile";
}

bool isInList(GameId id, std::initializer_list<GameId> ids) noexcept {
    return std::find(ids.begin(), ids.end(), id) != ids.end();
}

bool isAltColorTableauGame(GameId id) noexcept {
    return isInList(id, {GameId::KlondikeDraw1, GameId::KlondikeDraw3,
                         GameId::FreeCell, GameId::Yukon, GameId::Canfield});
}

bool isSameSuitTableauGame(GameId id) noexcept {
    return isInList(id, {GameId::Spider1Suit, GameId::Spider2Suit,
                         GameId::Spider4Suit, GameId::FortyThieves});
}

bool isAdjacentWasteGame(GameId id) noexcept {
    return isInList(id, {GameId::TriPeaks, GameId::Golf});
}

bool isTrickGame(GameId id) noexcept {
    return isInList(id, {GameId::Hearts, GameId::Spades, GameId::Euchre,
                         GameId::OhHell, GameId::Preferans, GameId::ShengJi,
                         GameId::Skat, GameId::Belote, GameId::Briscola,
                         GameId::Schnapsen, GameId::Pinochle});
}

bool isClimbingGame(GameId id) noexcept {
    return isInList(id, {GameId::DouDizhu, GameId::BigTwo, GameId::ZhengShangyou});
}

const Pile* safePile(const GameState& s, int idx) noexcept {
    if (idx < 0 || static_cast<std::size_t>(idx) >= s.piles.size()) return nullptr;
    return &s.piles[static_cast<std::size_t>(idx)];
}

const Card* safeCard(const GameState& s, int pileIdx, int cardIdx) noexcept {
    const Pile* p = safePile(s, pileIdx);
    if (!p || p->cards.empty()) return nullptr;
    const int resolved = (cardIdx < 0) ? static_cast<int>(p->cards.size()) - 1 : cardIdx;
    if (resolved < 0 || static_cast<std::size_t>(resolved) >= p->cards.size()) return nullptr;
    return &p->cards[static_cast<std::size_t>(resolved)];
}

std::string cardDisplay(const Card& c) {
    if (!c.valid()) return "card";
    if (!c.faceUp()) return "face-down card";
    if (c.rank() == Rank::SmallJoker) return "Small Joker (SJ)";
    if (c.rank() == Rank::BigJoker) return "Big Joker (BJ)";
    return c.shortName();
}

std::string pileDisplay(const GameState& s, int idx) {
    const Pile* p = safePile(s, idx);
    if (!p) return "pile";
    if (!p->label.empty()) return p->label;
    return std::string(roleName(p->role)) + " " + std::to_string(idx + 1);
}

std::string findActionLabel(const GameState& s, int actionCode) {
    for (const auto& btn : s.actions) {
        if (btn.code == actionCode) return btn.label;
    }
    return {};
}

std::string moveCardDesc(const GameState& s, const Move& m) {
    const Pile* p = safePile(s, m.srcPile);
    const Card* c = safeCard(s, m.srcPile, m.cardIndex);
    if (!p || !c) return "card";
    std::string name = cardDisplay(*c);
    if (m.kind == Move::Kind::Transfer && m.cardIndex >= 0 && c->faceUp()) {
        const std::size_t count = p->cards.size() - static_cast<std::size_t>(m.cardIndex);
        if (count > 1) {
            name += " (+" + std::to_string(count - 1) + " atop)";
        }
    }
    return name;
}

std::string lowerAscii(std::string_view sv) {
    std::string out;
    out.reserve(sv.size());
    for (char ch : sv) {
        out.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(ch))));
    }
    return out;
}

bool containsCi(std::string_view hay, std::string_view needle) {
    return lowerAscii(hay).find(needle) != std::string::npos;
}

void pushUniqueByte(std::vector<std::uint8_t>& out, std::array<bool, 108>& seen, std::uint8_t uid) {
    if (uid < seen.size() && !seen[uid]) {
        seen[uid] = true;
        out.push_back(uid);
    }
}

void pushUniqueInt(std::vector<int>& out, int value) {
    if (std::find(out.begin(), out.end(), value) == out.end()) {
        out.push_back(value);
    }
}

void pushUniqueTip(std::vector<TargetTip>& out, int pileIndex, std::string why) {
    for (const auto& existing : out) {
        if (existing.pileIndex == pileIndex) return;
    }
    out.push_back({pileIndex, std::move(why)});
}

std::string whyForFoundation(const GameState& s) {
    if (s.id == GameId::Canfield) return "Foundation (wrap)";
    if (isInList(s.id, {GameId::KlondikeDraw1, GameId::KlondikeDraw3,
                        GameId::FreeCell, GameId::Yukon, GameId::FortyThieves})) {
        return "Foundation (+10)";
    }
    return "Foundation";
}

std::string whyForTableau(const GameState& s, const Pile& dst) {
    if (s.id == GameId::AcesUp) return "Move to empty";
    if (dst.cards.empty()) return "Move to empty";
    if (isSameSuitTableauGame(s.id)) return "Same-suit desc";
    if (isAltColorTableauGame(s.id)) return "Alt-color desc";
    return "Build column";
}

std::string whyForDiscard(const GameState& s, const Move& m) {
    if (s.id == GameId::Pyramid) {
        const Card* c = safeCard(s, m.srcPile, m.cardIndex);
        return (c && c->rank() == Rank::King) ? "Clear King (13)" : "Base-13 pair";
    }
    if (isAdjacentWasteGame(s.id)) return "Step +/-1 rank";
    if (s.id == GameId::AcesUp) return "Discard lower";
    if (s.id == GameId::Cribbage) return "Discard to crib";
    if (s.id == GameId::Scopa) return "Capture on table";
    return "Discard";
}

bool isDurakDefense(const GameState& s) {
    return containsCi(s.phaseLabel, "defen");
}

bool isFollowingLeadSuit(const GameState& s, const Move& m, const Pile& dst) {
    if (dst.cards.empty()) return false;
    const Card* src = safeCard(s, m.srcPile, m.cardIndex);
    return src && src->faceUp() && dst.cards.front().suit() == src->suit();
}

std::string whyForTrickCenter(const GameState& s, const Move& m, const Pile& dst) {
    if (s.id == GameId::Durak) {
        if (dst.cards.empty()) return "Lead attack";
        return isDurakDefense(s) ? "Beat attack" : "Throw in rank";
    }
    if (s.id == GameId::Scopa) return dst.cards.empty() ? "Play to table" : "Capture on table";
    if (isClimbingGame(s.id)) return dst.cards.empty() ? "Lead combo" : "Beat combo";
    return isFollowingLeadSuit(s, m, dst) ? "Follow suit" : "Play to trick";
}

std::string whyForTransfer(const GameState& s, const Move& m) {
    const Pile* dst = safePile(s, m.dstPile);
    if (!dst) return "Move here";
    switch (dst->role) {
    case PileRole::Foundation: return whyForFoundation(s);
    case PileRole::FreeCell: return "Free buffer";
    case PileRole::Tableau: return whyForTableau(s, *dst);
    case PileRole::Waste:
    case PileRole::Discard: return whyForDiscard(s, m);
    case PileRole::Crib: return "Discard to crib";
    case PileRole::TrickCenter: return whyForTrickCenter(s, m, *dst);
    case PileRole::ScatterFloor: return "Recover card";
    default: return "Move here";
    }
}

const char* clickRoleWhy(PileRole role) noexcept {
    static constexpr std::array<const char*, 17> kClickLabels{{
        "Draw stock", "Flip waste", "Activate pile", "Activate pile",
        "Activate pile", "Activate pile", "Activate pile", "Activate pile",
        "Activate pile", "Activate pile", "Capture on table", "Activate pile",
        "Flip card", "Recover card", "Activate pile", "Activate pile",
        "Activate pile",
    }};
    const auto idx = static_cast<std::size_t>(role);
    return idx < kClickLabels.size() ? kClickLabels[idx] : "Activate pile";
}

std::string pyramidClickWhy(const GameState& s, const Move& m) {
    const Card* c = safeCard(s, m.srcPile, m.cardIndex);
    return (c && c->rank() == Rank::King) ? "Clear King (13)" : "Base-13 pair";
}

std::string whyForClickPile(const GameState& s, const Move& m) {
    const Pile* src = safePile(s, m.srcPile);
    if (!src) return "Activate pile";
    if (s.id == GameId::Pyramid && m.cardIndex >= 0 && src->role != PileRole::Stock) {
        return pyramidClickWhy(s, m);
    }
    if (src->role == PileRole::Tableau && isAdjacentWasteGame(s.id)) return "Step +/-1 rank";
    if (src->role == PileRole::Tableau && s.id == GameId::AcesUp) return "Discard lower";
    return clickRoleWhy(src->role);
}

struct MoveSummary {
    int transfers{0};
    int clicks{0};
    int actions{0};
    int selects{0};
    bool hasStockClick{false};
    bool hasFoundationMove{false};
};

MoveSummary summarizeMoves(const GameState& s, const std::vector<Move>& moves) {
    MoveSummary sum;
    for (const auto& m : moves) {
        if (m.kind == Move::Kind::Transfer) {
            ++sum.transfers;
            const Pile* dst = safePile(s, m.dstPile);
            if (dst && dst->role == PileRole::Foundation) sum.hasFoundationMove = true;
        } else if (m.kind == Move::Kind::ClickPile) {
            ++sum.clicks;
            const Pile* src = safePile(s, m.srcPile);
            if (src && src->role == PileRole::Stock) sum.hasStockClick = true;
        } else if (m.kind == Move::Kind::Action) {
            ++sum.actions;
        } else if (m.kind == Move::Kind::SelectCard) {
            ++sum.selects;
        }
    }
    return sum;
}

std::string primaryActionPrompt(const GameState& s) {
    for (const auto& btn : s.actions) {
        if (btn.enabled && btn.primary) return btn.label;
    }
    for (const auto& btn : s.actions) {
        if (btn.enabled) return btn.label;
    }
    return {};
}

std::string directiveOutcome(const GameState& s) {
    if (s.outcome == GameOutcome::Won) return "Procedure approved. Review tally or launch a new deal.";
    if (s.outcome == GameOutcome::Lost) return "Procedure concluded short of quota. Press Ctrl+Z to undo or deal again.";
    if (s.outcome == GameOutcome::Draw) return "Audit balanced (Draw). Launch a new deal when ready.";
    return {};
}

std::string directivePatience(const GameState& s, const MoveSummary& sum) {
    if (s.id == GameId::Pyramid) return "Select an exposed King (13) or two cards summing to 13, or click Stock.";
    if (isAdjacentWasteGame(s.id)) return "Click an exposed card 1 rank above or below Waste, or draw from Stock.";
    if (s.id == GameId::AcesUp) return "Discard top cards beaten by a higher same-suit top, or click Stock to deal 4.";
    if (s.id == GameId::ClockPatience) return "Click the highlighted hour pile to tuck and flip the next card.";
    if (sum.hasFoundationMove) return "Promote an available card to a Foundation, or build tableau columns.";
    if (sum.transfers > 0) return "Drag a highlighted card to an open target, or press H for a Supervisor Hint.";
    if (sum.hasStockClick) return "No immediate board builds. Click Stock to draw fresh inventory.";
    return "Inspect highlighted piles or press Ctrl+Z to backtrack a blocked step.";
}

std::string directiveSpatial(const GameState& s) {
    if (s.id == GameId::Concentration) return "Flip two face-down grid slots to verify a rank-and-color matching pair.";
    return "Click or drag scattered cards off the office floor into the recovery stack.";
}

std::string directiveCasino(const GameState& s, const MoveSummary& sum) {
    const std::string primary = primaryActionPrompt(s);
    if (s.id == GameId::VideoPoker && sum.selects > 0) {
        return "Click cards to toggle Hold, then select 'Draw' to replace unheld slots.";
    }
    if (!primary.empty()) return "Phase: " + s.phaseLabel + ". Select '" + primary + "' or another enabled action.";
    return "Select an enabled procedure button to advance the current hand.";
}

std::string directiveSpecialPlay(const GameState& s) {
    if (s.id == GameId::Durak) {
        return isDurakDefense(s)
                   ? "Beat the attack card with a higher same-suit card or trump, or Take."
                   : "Play a highlighted card to attack (or throw in a matching rank), or Pass.";
    }
    if (s.id == GameId::Scopa) {
        return "Play a card to capture matching rank/sum on the table, or trail to leave it.";
    }
    if (isClimbingGame(s.id)) {
        return "Select cards forming a higher matching combo than the table, or Pass.";
    }
    return "Play a highlighted legal card from your hand onto the trick center.";
}

std::string directiveTrickOrWorld(const GameState& s, const MoveSummary& sum) {
    if (sum.transfers > 0) return directiveSpecialPlay(s);
    if (sum.selects > 0) return "Select required cards in your hand, then confirm the highlighted action.";
    const std::string primary = primaryActionPrompt(s);
    if (!primary.empty()) return "Phase: " + s.phaseLabel + ". Choose '" + primary + "' or an enabled option.";
    return "Follow the current phase directive (" + s.phaseLabel + ").";
}

std::string directiveMeld(const GameState& s, const MoveSummary& sum) {
    if (s.id == GameId::Cribbage && sum.selects > 0) {
        return "Select 2 cards for the Crib, then click 'Send 2 to Crib'.";
    }
    if (s.id == GameId::GoFish && sum.actions > 0) {
        return "Pick a colleague if desired, then click 'Ask [Rank]s' (or 'Go Fish' if prompted).";
    }
    if (s.id == GameId::CrazyEights && sum.transfers > 0) {
        return "Play a card matching active suit/rank (or a wild 8), or click Stock to draw.";
    }
    if (s.id == GameId::GinRummy && sum.transfers > 0) {
        return "Drag or click a card to discard (or Knock/Gin if enabled in the toolbar).";
    }
    const std::string primary = primaryActionPrompt(s);
    if (!primary.empty()) return "Phase: " + s.phaseLabel + ". Select '" + primary + "' to proceed.";
    return "Review highlighted cards or actions to continue " + s.phaseLabel + ".";
}

std::string computeDirective(const GameState& s, const std::vector<Move>& legalMoves) {
    if (std::string done = directiveOutcome(s); !done.empty()) return done;
    if (s.aiTurnPending) return "Colleague turn in progress. Awaiting opponent filing.";
    if (legalMoves.empty()) return "No legal actions available. Press Ctrl+Z to undo or launch a new deal.";
    const MoveSummary sum = summarizeMoves(s, legalMoves);
    switch (gameInfo(s.id).category) {
    case GameCategory::Patience: return directivePatience(s, sum);
    case GameCategory::Spatial: return directiveSpatial(s);
    case GameCategory::Casino: return directiveCasino(s, sum);
    case GameCategory::TrickTaking: return directiveTrickOrWorld(s, sum);
    case GameCategory::MeldAndParlor: return directiveMeld(s, sum);
    case GameCategory::WorldClassics: return directiveTrickOrWorld(s, sum);
    }
    return "Follow the highlighted cards or enabled buttons.";
}

std::string computeRuleReminder(const GameState& s) {
    std::string cue = kRuleCues[gameIndex(s.id)];
    if (s.hasTrump) {
        cue += " | Trump: ";
        cue += suitName(s.trumpSuit);
    }
    if (s.cribbage.visible) {
        cue += " | Count: " + std::to_string(s.cribbage.runningCount) + "/31";
    }
    if (s.seatBids[0] >= 0 && isTrickGame(s.id)) {
        cue += " | Bid: " + std::to_string(s.seatBids[0]) + " (Won " + std::to_string(s.seatTricks[0]) + ")";
    }
    if (gameInfo(s.id).category == GameCategory::Casino) {
        cue += " | Bankroll: $" + std::to_string(s.bankroll);
    }
    return cue;
}

std::string explainDiscardReason(const GameState& s) {
    if (s.id == GameId::Pyramid) return "reconciles a Base-13 clearance to expose higher pyramid rows.";
    if (isAdjacentWasteGame(s.id)) return "clears an exposed card within +/-1 rank of the Waste baseline.";
    if (s.id == GameId::AcesUp) return "eliminates a dominated card so only Aces remain.";
    return "completes the required turn discard and maintains hand balance.";
}

std::string explainTableauReason(const Pile& dst) {
    return dst.cards.empty()
               ? "utilizes an empty column to relieve congestion and unlock buried items."
               : "builds a compliant descending sequence and exposes underlying cards.";
}

std::string explainTransferReason(const GameState& s, const Move& m) {
    const Pile* dst = safePile(s, m.dstPile);
    if (!dst) return "satisfies the current procedure transfer criteria.";
    switch (dst->role) {
    case PileRole::Foundation: return "advances Foundation collation and opens tableau workspace.";
    case PileRole::FreeCell: return "parks a blocking card in a temporary buffer to uncover lower ranks.";
    case PileRole::Tableau: return explainTableauReason(*dst);
    case PileRole::TrickCenter:
        return s.id == GameId::Durak ? "responds directly to the active table bout under trump/suit priority."
                                     : "plays a valid card into the active trick or table comparison.";
    case PileRole::Crib: return "allocates required crib inventory before the pegging phase.";
    case PileRole::Discard:
    case PileRole::Waste: return explainDiscardReason(s);
    default: return "advances the active procedure in compliance with current rules.";
    }
}

ExplainedHint explainTransfer(const GameState& s, const Move& m) {
    const std::string cardTxt = moveCardDesc(s, m);
    const Pile* dst = safePile(s, m.dstPile);
    const Card* dstTop = (dst && !dst->cards.empty() && dst->cards.back().faceUp()) ? &dst->cards.back() : nullptr;
    const std::string target =
        dstTop ? ("onto " + cardDisplay(*dstTop)) : ("to " + pileDisplay(s, m.dstPile));
    const std::string headline = "Move " + cardTxt + " " + target;
    const std::string reason = headline + " — " + explainTransferReason(s, m);
    return {m, headline, reason};
}

ExplainedHint explainClickPile(const GameState& s, const Move& m) {
    const Pile* src = safePile(s, m.srcPile);
    const std::string label = pileDisplay(s, m.srcPile);
    if (src && src->role == PileRole::Stock) {
        return {m, "Click " + label,
                "Click " + label + " — draws fresh inventory when no priority tableau move is available."};
    }
    if (src && src->role == PileRole::ScatterFloor) {
        return {m, "Click " + label,
                "Click " + label + " (" + moveCardDesc(s, m) + ") — recovers an unfiled card to the stack."};
    }
    if (src && src->role == PileRole::GridCell) {
        return {m, "Flip " + label,
                "Click " + label + " — reveals the slot to test for a matching rank-and-color pair."};
    }
    return {m, "Click " + label,
            "Click " + label + " — " + whyForClickPile(s, m) + " to advance the current procedure."};
}

struct ActionReasonRule {
    const char* needle;
    const char* reason;
};

constexpr std::array<ActionReasonRule, 19> kActionReasons{{
    {"hit", "draws one additional card to raise your total closer to 21."},
    {"stand", "locks your current hand total and hands control to the dealer."},
    {"double", "doubles the wager in exchange for exactly one final card."},
    {"surrender", "forfeits half the stake to resolve the tie without escalation."},
    {"war", "escalates the tie into a formal redraw showdown for the pot."},
    {"banker", "places wager on Banker (lowest statistical house edge)."},
    {"player", "places wager on Player under standard Punto Banco draw rules."},
    {"tie", "places wager on an equal Player/Banker modulo-10 total."},
    {"draw stock", "replenishes your options from the remaining Stock pile."},
    {"take discard", "claims the known top discard card to assist a meld."},
    {"draw", "replaces all unheld cards (or advances inventory) per current phase."},
    {"knock", "ends the hand while unmelded deadwood sits at 10 or below."},
    {"gin", "declares zero deadwood for the maximum Gin bonus."},
    {"go fish", "draws a replacement card from the pond after a declined request."},
    {"ask ", "requisitions matching ranks from the selected colleague."},
    {"order up", "locks the turned card as trump to capitalize on holding strength."},
    {"crib", "commits the two selected cards to the crib to begin pegging."},
    {"pass", "declines to raise or play on this turn without committing extra cards."},
    {"next", "concludes bookkeeping and deals the next hand cleanly."},
}};

std::string actionReason(std::string_view label) {
    for (const auto& rule : kActionReasons) {
        if (containsCi(label, rule.needle)) return rule.reason;
    }
    return "advances the active phase using the currently authorized control.";
}

ExplainedHint explainAction(const GameState& s, const Move& m) {
    std::string label = findActionLabel(s, m.actionCode);
    if (label.empty()) label = "Action #" + std::to_string(m.actionCode);
    const std::string headline = "Select '" + label + "'";
    return {m, headline, headline + " — " + actionReason(label)};
}

ExplainedHint explainSelectCard(const GameState& s, const Move& m) {
    const std::string cardTxt = moveCardDesc(s, m);
    const std::string headline = "Select " + cardTxt;
    std::string why = "marks this card for the active phase action.";
    if (s.id == GameId::VideoPoker) why = "toggles Hold status to preserve strong hand equity before the draw.";
    else if (s.id == GameId::Hearts) why = "queues this card to pass to a colleague (shedding high penalty risks).";
    else if (s.id == GameId::Cribbage) why = "earmarks this card for the 2-card Crib prior to pegging.";
    else if (s.id == GameId::Pyramid) why = "targets an exposed card toward a Base-13 pair reconciliation.";
    else if (isClimbingGame(s.id)) why = "stages this card as part of a legal climbing combination.";
    return {m, headline, headline + " — " + why};
}

void recordPlayableCard(const GameState& state,
                        const Move& m,
                        std::array<bool, 108>& seenUids,
                        GuidanceState& out) {
    if (m.kind == Move::Kind::Action || m.srcPile < 0) return;
    const Card* c = safeCard(state, m.srcPile, m.cardIndex);
    if (c && c->valid() && c->faceUp()) pushUniqueByte(out.playableCardUids, seenUids, c->uid());
}

void recordHoverTarget(const GameState& state,
                       const Move& m,
                       int hoveredPile,
                       int hoveredCardIndex,
                       GuidanceState& out) {
    if (hoveredPile < 0 || m.srcPile != hoveredPile) return;
    if (hoveredCardIndex >= 0 && m.cardIndex >= 0 && m.cardIndex != hoveredCardIndex) return;
    if (safePile(state, m.dstPile) != nullptr) {
        pushUniqueTip(out.hoverTargets, m.dstPile, whyForTransfer(state, m));
    } else if (m.kind == Move::Kind::ClickPile && safePile(state, m.srcPile) != nullptr) {
        pushUniqueTip(out.hoverTargets, m.srcPile, whyForClickPile(state, m));
    }
}

void recordGuidanceMove(const GameState& state,
                        const Move& m,
                        int hoveredPile,
                        int hoveredCardIndex,
                        std::array<bool, 108>& seenUids,
                        GuidanceState& out) {
    if (m.kind == Move::Kind::ClickPile && safePile(state, m.srcPile) != nullptr) {
        pushUniqueInt(out.playablePileIndices, m.srcPile);
    }
    recordPlayableCard(state, m, seenUids, out);
    recordHoverTarget(state, m, hoveredPile, hoveredCardIndex, out);
}

} // namespace

GameManual gameManual(GameId id) {
    const ManualEntry& entry = kManuals[gameIndex(id)];
    return {entry.objective, entry.cardRanking, entry.turnFlow, entry.specialRules, kStandardControls};
}

GuidanceState computeGuidance(const GameState& state,
                              const std::vector<Move>& legalMoves,
                              int hoveredPile,
                              int hoveredCardIndex) {
    GuidanceState out;
    out.activeDirective = computeDirective(state, legalMoves);
    out.ruleReminder = computeRuleReminder(state);
    std::array<bool, 108> seenUids{};
    for (const auto& m : legalMoves) {
        recordGuidanceMove(state, m, hoveredPile, hoveredCardIndex, seenUids, out);
    }
    return out;
}

std::optional<ExplainedHint> explainHint(const GameState& state,
                                         const std::optional<Move>& hintMove) {
    if (!hintMove.has_value()) return std::nullopt;
    const Move& m = *hintMove;
    switch (m.kind) {
    case Move::Kind::Transfer: return explainTransfer(state, m);
    case Move::Kind::ClickPile: return explainClickPile(state, m);
    case Move::Kind::Action: return explainAction(state, m);
    case Move::Kind::SelectCard: return explainSelectCard(state, m);
    }
    return std::nullopt;
}

} // namespace bc98
