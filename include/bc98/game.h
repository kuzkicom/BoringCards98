// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include "bc98/card.h"
#include "bc98/catalog.h"
#include <span>

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace bc98 {

enum class PileRole : std::uint8_t {
    Stock = 0,
    Waste = 1,
    Foundation = 2,
    Tableau = 3,
    FreeCell = 4,
    Reserve = 5,
    HandSouth = 6,
    HandWest = 7,
    HandNorth = 8,
    HandEast = 9,
    TrickCenter = 10,
    Discard = 11,
    GridCell = 12,
    ScatterFloor = 13,
    DealerHand = 14,
    PlayerHand = 15,
    Crib = 16,
};

enum class PileFan : std::uint8_t {
    Stacked = 0,
    Down = 1,
    Right = 2,
    FanHorizontal = 3,
    FanVertical = 4,
    Pyramid = 5,
    Scattered = 6,
};

struct Pile {
    PileRole role{PileRole::Tableau};
    PileFan fan{PileFan::Stacked};
    float normX{0.5f};
    float normY{0.5f};
    float spacingX{0.0f};
    float spacingY{0.0f};
    std::vector<Card> cards;
    std::string label;
    int seat{-1};
};

struct ActionButton {
    std::string id;
    std::string label;
    int code{0};
    bool enabled{true};
    bool primary{false};
};

enum class GameEventKind : std::uint8_t {
    CardMoved = 0,
    CardFlipped = 1,
    Dealt = 2,
    Shuffled = 3,
    FoundationDeposit = 4,
    InvalidAction = 5,
    PhaseChanged = 6,
    Victory = 7,
    Defeat = 8,
    PegMoved = 9,
    StampApproved = 10,
    HintShown = 11,
};

struct GameEvent {
    GameEventKind kind{GameEventKind::CardMoved};
    std::uint8_t cardUid{255};
    int srcPile{-1};
    int dstPile{-1};
    float normX{0.5f};
    int value{0};
    std::string note;
};

struct Move {
    enum class Kind : std::uint8_t {
        Transfer = 0,
        ClickPile = 1,
        Action = 2,
        SelectCard = 3,
    };

    Kind kind{Kind::Transfer};
    int srcPile{-1};
    int cardIndex{-1};
    int dstPile{-1};
    int actionCode{0};

    constexpr bool operator==(const Move&) const noexcept = default;
};

enum class GameOutcome : std::uint8_t {
    InProgress = 0,
    Won = 1,
    Lost = 2,
    Draw = 3,
};

struct CribbageBoard {
    bool visible{false};
    int playerScore{0};
    int aiScore{0};
    int playerPrev{0};
    int aiPrev{0};
    int runningCount{0};
};

struct GameState {
    GameId id{GameId::KlondikeDraw1};
    std::uint32_t seed{1};
    int moves{0};
    int score{0};
    int bankroll{100};
    int currentBet{10};
    int roundNumber{1};
    int activeSeat{0};
    GameOutcome outcome{GameOutcome::InProgress};
    std::array<int, 4> seatScores{};
    std::array<int, 4> seatBids{-1, -1, -1, -1};
    std::array<int, 4> seatTricks{};
    std::array<std::string, 4> seatNames{"You", "West", "North", "East"};
    Suit trumpSuit{Suit::Spades};
    bool hasTrump{false};
    bool aiTurnPending{false};
    std::string phaseLabel{"Ready"};
    std::string statusNote{"Deal ready."};
    std::vector<Pile> piles;
    // Indexed by Card::uid() (0..107, incl. Jokers 104..107) for scattered layouts.
    std::array<float, 108> scatterX{};
    std::array<float, 108> scatterY{};
    std::array<float, 108> scatterRot{};
    // Per-card selection flags indexed by Card::uid() (0..107).
    std::array<std::uint8_t, 108> selected{};
    std::vector<ActionButton> actions;
    CribbageBoard cribbage;
    Rng rng{1};
    int internalPhase{0};
    int internalAux{0};
    std::array<int, 8> extra{};
};

// Append only successful engine transitions. AI ticks and history navigation
// are explicit so playback never depends on the frame rate or a pointer path.
struct Turn {
    enum class Kind : std::uint8_t { Play, Computer, Complete, Undo, Redo };
    Kind kind{};
    Move move{};
    bool operator==(const Turn&) const = default;
};

class CardEngine {
public:
    void startGame(GameId id, std::uint32_t seed);
    bool applyMove(const Move& move, std::vector<GameEvent>& outEvents);
    bool stepAi(std::vector<GameEvent>& outEvents);
    bool canUndo() const noexcept { return !undoStack_.empty(); }
    bool canRedo() const noexcept { return !redoStack_.empty(); }
    bool undo(std::vector<GameEvent>& outEvents);
    bool redo(std::vector<GameEvent>& outEvents);
    std::vector<Move> legalMoves() const;
    std::optional<Move> hint() const;
    bool canAutoComplete() const;
    bool stepAutoComplete(std::vector<GameEvent>& outEvents);
    const GameState& state() const noexcept { return state_; }
    const std::vector<Turn>& journal() const noexcept { return journal_; }
    bool replayTurn(const Turn& turn);
    bool restore(GameId id, std::uint32_t seed, std::span<const Turn> turns);
    std::size_t undoDepth() const noexcept { return undoStack_.size(); }

private:
    static constexpr std::size_t kMaxHistory = 512;
    std::vector<Turn> journal_;

    GameState state_;
    std::vector<GameState> undoStack_;
    std::vector<GameState> redoStack_;
};

} // namespace bc98
