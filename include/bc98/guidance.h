// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include "bc98/catalog.h"
#include "bc98/game.h"

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace bc98 {

struct TargetTip {
    int pileIndex{-1};
    std::string shortWhy;
};

struct ExplainedHint {
    Move move;
    std::string headline;
    std::string explanation;
};

struct GameManual {
    std::string objective;
    std::string cardRanking;
    std::string turnFlow;
    std::string specialRules;
    std::string controls;
};

struct GuidanceState {
    std::string activeDirective;
    std::string ruleReminder;
    std::string compactReminder;
    std::vector<std::uint8_t> playableCardUids;
    std::vector<int> playablePileIndices;
    std::vector<TargetTip> hoverTargets;
    std::optional<ExplainedHint> activeHint;
};

// Complete deadpan Standard Operating Procedure (SOP) reference for every game.
GameManual gameManual(GameId id);

// Compute contextual coaching banner, playable card/pile highlights, and
// legal destination tooltips for the currently hovered/selected card (if any).
GuidanceState computeGuidance(const GameState& state,
                              const std::vector<Move>& legalMoves,
                              int hoveredPile = -1,
                              int hoveredCardIndex = -1);

// Produce a plain-English explained Supervisor Recommendation for the Hint button.
std::optional<ExplainedHint> explainHint(const GameState& state,
                                         const std::optional<Move>& hintMove);

} // namespace bc98
