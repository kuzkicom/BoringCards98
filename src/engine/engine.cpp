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

bool CardEngine::replayTurn(const Turn& turn) {
    std::vector<GameEvent> silent;
    switch (turn.kind) {
    case Turn::Kind::Computer: return stepAi(silent);
    case Turn::Kind::Complete: return stepAutoComplete(silent);
    case Turn::Kind::Undo: return undo(silent);
    case Turn::Kind::Redo: return redo(silent);
    case Turn::Kind::Play: {
        const auto& m = turn.move;
        const auto n = static_cast<int>(state_.piles.size());
        if (m.kind > Move::Kind::SelectCard || m.srcPile < -1 || m.srcPile >= n ||
            m.dstPile < -1 || m.dstPile >= n || m.cardIndex < -1 || m.cardIndex >= 108)
            return false;
        if (m.kind != Move::Kind::Action && m.srcPile < 0) return false;
        if (m.kind == Move::Kind::Transfer && m.dstPile < 0) return false;
        return applyMove(m,silent);
    }
    }
    return false;
}

bool CardEngine::restore(GameId id, std::uint32_t seed, std::span<const Turn> turns) {
    if (id >= GameId::Count || !seed) return false;
    CardEngine candidate;
    candidate.startGame(id,seed);
    for (const auto& turn : turns)
        if (!candidate.replayTurn(turn)) return false;
    *this = std::move(candidate);
    return true;
}

void CardEngine::startGame(GameId id, std::uint32_t seed) {
    journal_.clear();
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
                                 "Illegal move."});
        }
        return false;
    }
    if (undoStack_.size() >= kMaxHistory) undoStack_.erase(undoStack_.begin());
    undoStack_.push_back(std::move(backup));
    redoStack_.clear();
    journal_.push_back({Turn::Kind::Play,move});
    return true;
}

bool CardEngine::stepAi(std::vector<GameEvent>& outEvents) {
    outEvents.clear();
    if (!handlerFor(state_.id).stepAi(state_, outEvents)) return false;
    journal_.push_back({Turn::Kind::Computer});
    return true;
}

bool CardEngine::undo(std::vector<GameEvent>& outEvents) {
    outEvents.clear();
    if (undoStack_.empty()) return false;
    redoStack_.push_back(std::move(state_));
    state_ = std::move(undoStack_.back());
    undoStack_.pop_back();
    journal_.push_back({Turn::Kind::Undo});
    outEvents.push_back({GameEventKind::PhaseChanged, 255, -1, -1, 0.5f, 0,
                         "Move undone."});
    return true;
}

bool CardEngine::redo(std::vector<GameEvent>& outEvents) {
    outEvents.clear();
    if (redoStack_.empty()) return false;
    undoStack_.push_back(std::move(state_));
    state_ = std::move(redoStack_.back());
    redoStack_.pop_back();
    journal_.push_back({Turn::Kind::Redo});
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
    journal_.push_back({Turn::Kind::Complete});
    return true;
}

} // namespace bc98
