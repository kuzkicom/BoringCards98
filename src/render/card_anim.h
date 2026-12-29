// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include "bc98/card.h"
#include "bc98/desktops.h"
#include "bc98/game.h"

#include <nuski/ui/animation.h>

#include <array>
#include <cstdint>
#include <vector>

namespace bc98 {

struct CardVisual {
    bool present{false};
    Card card{};
    bool displayFaceUp{false};
    int pileIndex{-1};
    int indexInPile{-1};
    float zOrder{0.0f};

    nuski::ui::Spring2D pos;
    double posElapsed{0.0};
    nuski::ui::SpringSolver rot;
    double rotElapsed{0.0};
    nuski::ui::SpringSolver elevation;
    double elevElapsed{0.0};
    nuski::ui::SpringSolver flip;
    double flipElapsed{0.0};
    nuski::ui::SpringSolver wiggle;
    double wiggleElapsed{0.0};

    float scaleX{1.0f};
    float curX{0.0f};
    float curY{0.0f};
    float curRot{0.0f};
    float curElev{0.0f};
    float curFlip{0.0f};
    float curWiggle{0.0f};
    float restJitter{0.0f};
    float hoverPop{0.0f};
    bool isHovered{false};
    bool isDragged{false};
    bool isPlayable{false};
    bool isHinted{false};
    bool isSelected{false};
};

struct TrailStamp {
    Card card{};
    float x{0.0f};
    float y{0.0f};
    float rot{0.0f};
};

struct CascadeCard {
    bool active{false};
    Card card{};
    float x{0.0f};
    float y{0.0f};
    float vx{0.0f};
    float vy{0.0f};
    float rot{0.0f};
    float vrot{0.0f};
};

class CardAnimController {
public:
    static constexpr std::size_t kMaxCards = 108;
    static constexpr std::size_t kMaxTrailStamps = 360;

    void setDesktop(DesktopStyle style) { desktop_=style; }
    void reset() noexcept;
    void setReducedMotion(bool reduced) noexcept {
        reducedMotion_ = reduced;
        if (reduced && cascadeActive_) {
            trailStamps_.clear();
            cascade_.clear();
            stampProgress_ = 1.f;
        }
    }
    bool reducedMotion() const noexcept { return reducedMotion_; }

    // Synchronize visual targets to the authoritative GameState and layout positions.
    void syncFromState(const GameState& state,
                       const std::vector<std::vector<nuski::gfx::Vec2>>& cardPositions,
                       bool instant);

    void triggerWiggle(std::uint8_t cardUid, float strength = 1.0f);
    void triggerHintPulse(std::uint8_t cardUid);
    void startVictoryCascade(const GameState& state, float tableW, float tableH, float cardW, float cardH);
    void stopVictoryCascade() noexcept;

    // Advance all active springs, flips, wiggles, and cascade physics. Returns true while animating.
    bool tick(double dtSeconds, float tableW, float tableH, float cardW, float cardH,
              std::vector<float>* outBounceNormX = nullptr);

    void setDragOverride(const std::vector<std::uint8_t>& uids,
                         const std::vector<nuski::gfx::Vec2>& positions,
                         float velocityX);
    void clearDragOverride();

    const std::array<CardVisual, kMaxCards>& visuals() const noexcept { return visuals_; }
    std::array<CardVisual, kMaxCards>& visuals() noexcept { return visuals_; }
    const std::vector<TrailStamp>& trailStamps() const noexcept { return trailStamps_; }
    const std::vector<CascadeCard>& cascadeCards() const noexcept { return cascade_; }
    bool cascadeActive() const noexcept { return cascadeActive_; }
    float stampProgress() const noexcept { return stampProgress_; }
    float pulsePhase() const noexcept { return pulsePhase_; }

private:
    bool tickSingleCard(CardVisual& v, double dt);
    bool tickCascade(double dt, float tableW, float tableH, float cardW, float cardH,
                     std::vector<float>* outBounceNormX);

    std::array<CardVisual, kMaxCards> visuals_{};
    std::vector<TrailStamp> trailStamps_;
    std::vector<CascadeCard> cascade_;
    bool reducedMotion_{false};
    DesktopStyle desktop_{};
    bool cascadeActive_{false};
    float cascadeSpawnTimer_{0.0f};
    std::size_t cascadeNextIdx_{0};
    float stampProgress_{0.0f};
    float pulsePhase_{0.0f};
    float trailAccum_{0.0f};
};

} // namespace bc98
