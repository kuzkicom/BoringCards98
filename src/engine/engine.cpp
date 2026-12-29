// SPDX-License-Identifier: GPL-3.0-only
#include "bc98/engine_families.h"

namespace bc98 {
namespace {

const FamilyHandler& handlerFor(GameId id) noexcept {
    const auto v = static_cast<std::uint8_t>(id);
    if (v <= static_cast<std::uint8_t>(GameId::FiftyTwoPickup)) return patienceSpatialHandler();
    if (v <= static_cast<std::uint8_t>(GameId::CasinoWar)) return casinoHandler();
    if (v <= static_cast<std::uint8_t>(GameId::OhHell)) return trickHandler();
    if (v <= static_cast<std::uint8_t>(GameId::Cribbage)) return meldHandler();
    return worldHandler();
}

} // namespace

void CardEngine::pushUndoSnapshot() {
    if (undoStack_.size() >= kMaxHistory) {
        undoStack_.erase(undoStack_.begin());
    }
    undoStack_.push_back(state_);
    redoStack_.clear();
}

void CardEngine::startGame(GameId id, std::uint32_t seed) {
    undoStack_.clear();
    redoStack_.clear();
    state_ = GameState{};
    state_.id = id;
    state_.seed = seed;
    handlerFor(id).deal(state_, id, seed);
}

bool CardEngine::applyMove(const Move& move, std::vector<GameEvent>& outEvents) {
    outEvents.clear();
    GameState backup = state_;
    if (!handlerFor(state_.id).apply(state_, move, outEvents)) {
        state_ = std::move(backup);
        if (outEvents.empty()) {
            outEvents.push_back({GameEventKind::InvalidAction, 255, move.srcPile, move.dstPile, 0.5f, 0,
                                 "Notice: Placement does not satisfy current procedure rules."});
        }
        return false;
    }
    if (undoStack_.size() >= kMaxHistory) undoStack_.erase(undoStack_.begin());
    undoStack_.push_back(std::move(backup));
    redoStack_.clear();
    return true;
}

bool CardEngine::stepAi(std::vector<GameEvent>& outEvents) {
    outEvents.clear();
    return handlerFor(state_.id).stepAi(state_, outEvents);
}

bool CardEngine::undo(std::vector<GameEvent>& outEvents) {
    outEvents.clear();
    if (undoStack_.empty()) return false;
    redoStack_.push_back(std::move(state_));
    state_ = std::move(undoStack_.back());
    undoStack_.pop_back();
    outEvents.push_back({GameEventKind::PhaseChanged, 255, -1, -1, 0.5f, 0,
                         "Clerical correction applied (Undo)."});
    return true;
}

bool CardEngine::redo(std::vector<GameEvent>& outEvents) {
    outEvents.clear();
    if (redoStack_.empty()) return false;
    undoStack_.push_back(std::move(state_));
    state_ = std::move(redoStack_.back());
    redoStack_.pop_back();
    outEvents.push_back({GameEventKind::PhaseChanged, 255, -1, -1, 0.5f, 0,
                         "Previous entry reinstated (Redo)."});
    return true;
}

std::vector<Move> CardEngine::legalMoves() const {
    return handlerFor(state_.id).legal(state_);
}

std::optional<Move> CardEngine::hint() const {
    return handlerFor(state_.id).hint(state_);
}

bool CardEngine::canAutoComplete() const {
    return handlerFor(state_.id).canAutoComplete(state_);
}

bool CardEngine::stepAutoComplete(std::vector<GameEvent>& outEvents) {
    outEvents.clear();
    GameState backup = state_;
    if (!handlerFor(state_.id).stepAutoComplete(state_, outEvents)) {
        state_ = std::move(backup);
        return false;
    }
    if (undoStack_.size() >= kMaxHistory) undoStack_.erase(undoStack_.begin());
    undoStack_.push_back(std::move(backup));
    redoStack_.clear();
    return true;
}

} // namespace bc98
