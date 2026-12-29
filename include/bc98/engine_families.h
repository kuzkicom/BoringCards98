// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include "bc98/game.h"

#include <utility>

namespace bc98 {

struct FamilyHandler {
    void (*deal)(GameState& state, GameId id, std::uint32_t seed);
    bool (*apply)(GameState& state, const Move& move, std::vector<GameEvent>& events);
    bool (*stepAi)(GameState& state, std::vector<GameEvent>& events);
    std::vector<Move> (*legal)(const GameState& state);
    std::optional<Move> (*hint)(const GameState& state);
    bool (*canAutoComplete)(const GameState& state);
    bool (*stepAutoComplete)(GameState& state, std::vector<GameEvent>& events);
};

// Implemented in src/engine/solitaire.cpp + src/engine/spatial.cpp (GameId 0..15).
const FamilyHandler& patienceSpatialHandler() noexcept;

// Implemented in src/engine/casino.cpp (GameId 16..19).
const FamilyHandler& casinoHandler() noexcept;

// Shared by the payout calculation and the table's printed schedule.
using PokerAward = std::pair<int, const char*>;
inline constexpr std::array<PokerAward, 9> pokerAwards{{
    {250, "Royal Flush"}, {50, "Straight Flush"}, {25, "Four of a Kind"},
    {9, "Full House"}, {6, "Flush"}, {4, "Straight"},
    {3, "Three of a Kind"}, {2, "Two Pair"}, {1, "Jacks or Better"}
}};
std::string visibleHandValue(GameId id, const Pile& hand);

// Implemented in src/engine/tricks.cpp (GameId 20..23).
const FamilyHandler& trickHandler() noexcept;

// Implemented in src/engine/melds.cpp (GameId 24..27).
const FamilyHandler& meldHandler() noexcept;

// Implemented in src/engine/world_east.cpp + src/engine/world_west.cpp (GameId 28..39).
const FamilyHandler& worldHandler() noexcept;

} // namespace bc98
