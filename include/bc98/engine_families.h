// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include "bc98/game.h"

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

// Implemented in src/engine/tricks.cpp (GameId 20..23).
const FamilyHandler& trickHandler() noexcept;

// Implemented in src/engine/melds.cpp (GameId 24..27).
const FamilyHandler& meldHandler() noexcept;

// Implemented in src/engine/world_east.cpp + src/engine/world_west.cpp (GameId 28..39).
const FamilyHandler& worldHandler() noexcept;

} // namespace bc98
