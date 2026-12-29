// SPDX-License-Identifier: GPL-3.0-only
#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wshadow"
#endif
#include "render/card_anim.h"
#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace bc98 {
namespace {

constexpr float kPi = 3.14159265358979323846f;
constexpr float kHalfPi = kPi * 0.5f;
constexpr float kTwoPi = kPi * 2.0f;

constexpr float kPosOmega = 28.0f;
constexpr float kPosDamping = 0.84f;
constexpr float kRotOmega = 24.0f;
constexpr float kRotDamping = 0.72f;
constexpr float kElevOmega = 30.0f;
constexpr float kElevDamping = 0.82f;
constexpr float kFlipOmega = 26.0f;
constexpr float kFlipDamping = 0.92f;
constexpr float kWiggleOmega = 44.0f;
constexpr float kWiggleDamping = 0.48f;

constexpr float kRestJitterMax = 0.0f;
constexpr float kMaxDragTiltRad = 4.0f * (kPi / 180.0f);
constexpr float kHoverLiftPx = 2.0f;
constexpr float kCascadeGravity = 1180.0f;
constexpr float kCascadeRestitution = 0.78f;
constexpr float kCascadeSpawnStep = 0.105f;
constexpr float kTrailStepSeconds = 0.030f;

float deterministicRestJitter(std::uint32_t seed, std::uint8_t uid) noexcept {
    std::uint32_t h = seed ^ (static_cast<std::uint32_t>(uid) * 0x9E3779B9u + 0x7F4A7C15u);
    h ^= h >> 16u;
    h *= 0x85EBCA6Bu;
    h ^= h >> 13u;
    h *= 0xC2B2AE35u;
    h ^= h >> 16u;
    const float unit = static_cast<float>(h & 0xFFFFu) / 32767.5f - 1.0f;
    return unit * kRestJitterMax;
}

nuski::gfx::Vec2 findDealOrigin(const GameState& state,
                                const std::vector<std::vector<nuski::gfx::Vec2>>& cardPositions) noexcept {
    for (std::size_t p = 0; p < state.piles.size() && p < cardPositions.size(); ++p) {
        if (state.piles[p].role == PileRole::Stock && !cardPositions[p].empty()) {
            return cardPositions[p].front();
        }
    }
    for (const auto& pilePos : cardPositions) {
        if (!pilePos.empty()) return {pilePos.front().x, std::max(16.0f, pilePos.front().y - 64.0f)};
    }
    return {64.0f, 48.0f};
}

float targetCardRotation(const GameState& state, const Pile& pile, std::uint8_t uid, float jitter) noexcept {
    if (pile.fan == PileFan::Scattered || state.id == GameId::FiftyTwoPickup) {
        if (pile.role == PileRole::ScatterFloor || pile.fan == PileFan::Scattered) {
            return state.scatterRot[uid];
        }
    }
    return jitter;
}

nuski::gfx::Vec2 adjustedTargetPos(const Pile& pile, nuski::gfx::Vec2 basePos, bool selected) noexcept {
    if (!selected) return basePos;
    if (pile.role == PileRole::HandSouth || pile.role == PileRole::PlayerHand) {
        return {basePos.x, basePos.y - 10.0f};
    }
    return basePos;
}

void snapVisualImmediate(CardVisual& v, nuski::gfx::Vec2 pos, float rot, float elev, float flip) noexcept {
    v.pos = nuski::ui::Spring2D(pos, pos, {}, kPosOmega, kPosDamping);
    v.posElapsed = 0.0;
    v.rot = nuski::ui::SpringSolver(rot, rot, 0.0f, kRotOmega, kRotDamping);
    v.rotElapsed = 0.0;
    v.elevation = nuski::ui::SpringSolver(elev, elev, 0.0f, kElevOmega, kElevDamping);
    v.elevElapsed = 0.0;
    v.flip = nuski::ui::SpringSolver(flip, flip, 0.0f, kFlipOmega, kFlipDamping);
    v.flipElapsed = 0.0;
    v.wiggle = nuski::ui::SpringSolver(0.0f, 0.0f, 0.0f, kWiggleOmega, kWiggleDamping);
    v.wiggleElapsed = 0.0;
    v.curX = pos.x;
    v.curY = pos.y;
    v.curRot = rot;
    v.curElev = elev;
    v.curFlip = flip;
    v.curWiggle = 0.0f;
    v.displayFaceUp = (flip >= kHalfPi);
    v.scaleX = std::max(0.04f, std::abs(std::cos(flip)));
}

void initDealtVisual(CardVisual& v, nuski::gfx::Vec2 dealOrigin, nuski::gfx::Vec2 targetPos,
                     float targetRot, float targetElev, float targetFlip, std::size_t dealOrder) noexcept {
    const double delay = std::min(.42, static_cast<double>(dealOrder) * .010);
    v.pos = nuski::ui::Spring2D(dealOrigin, targetPos, {}, kPosOmega, kPosDamping);
    v.posElapsed = -delay;
    v.rot = nuski::ui::SpringSolver(targetRot * 0.25f, targetRot, 0.0f, kRotOmega, kRotDamping);
    v.rotElapsed = -delay;
    v.elevation = nuski::ui::SpringSolver(0.35f, targetElev, 0.0f, kElevOmega, kElevDamping);
    v.elevElapsed = -delay;
    // Leave the shoe face down, turning the card in flight on its way to the table.
    v.flip = nuski::ui::SpringSolver(0.f, targetFlip, 0.f, kFlipOmega, kFlipDamping);
    v.flipElapsed = targetFlip > 0 ? -delay - .022 : 0.;
    v.wiggle = nuski::ui::SpringSolver(0.0f, 0.0f, 0.0f, kWiggleOmega, kWiggleDamping);
    v.wiggleElapsed = 0.0;
    v.curX = dealOrigin.x;
    v.curY = dealOrigin.y;
    v.curRot = targetRot * 0.25f;
    v.curElev = 0.35f;
    v.curFlip = 0.f;
    v.curWiggle = 0.0f;
    v.displayFaceUp = false;
    v.scaleX = 1.0f;
}

void retargetExistingVisual(CardVisual& v, nuski::gfx::Vec2 targetPos, float targetRot,
                            float targetElev, float targetFlip) {
    if (!v.isDragged) {
        const auto curTarget = v.pos.target();
        if (std::hypot(curTarget.x - targetPos.x, curTarget.y - targetPos.y) > 0.25f) {
            v.pos.retarget(std::max(0.0, v.posElapsed), targetPos, kPosOmega, kPosDamping);
            v.posElapsed = 0.0;
        }
        if (std::abs(v.rot.target() - targetRot) > 0.0005f) {
            v.rot.retarget(std::max(0.0, v.rotElapsed), targetRot, kRotOmega, kRotDamping);
            v.rotElapsed = 0.0;
        }
        if (std::abs(v.elevation.target() - targetElev) > 0.005f) {
            v.elevation.retarget(std::max(0.0, v.elevElapsed), targetElev, kElevOmega, kElevDamping);
            v.elevElapsed = 0.0;
        }
    }
    if (std::abs(v.flip.target() - targetFlip) > 0.005f) {
        v.flip.retarget(std::max(0.0, v.flipElapsed), targetFlip, kFlipOmega, kFlipDamping);
        v.flipElapsed = 0.0;
    }
}

bool stepScalarSpring(nuski::ui::SpringSolver& solver, double& elapsed, double dt, float& outVal) noexcept {
    elapsed += dt;
    if (elapsed < 0.0) {
        outVal = solver.initialPosition();
        return true;
    }
    const auto st = solver.evaluate(elapsed);
    if (st.settled || elapsed >= solver.maxSettleSeconds()) {
        outVal = solver.target();
        return false;
    }
    outVal = st.position;
    return true;
}

bool stepPosSpring(nuski::ui::Spring2D& solver, double& elapsed, double dt,
                   float& outX, float& outY) noexcept {
    elapsed += dt;
    if (elapsed < 0.0) {
        const auto init = solver.initialPosition();
        outX = init.x;
        outY = init.y;
        return true;
    }
    const auto st = solver.evaluate(elapsed);
    if (st.settled || elapsed >= solver.maxSettleSeconds()) {
        const auto dst = solver.target();
        outX = dst.x;
        outY = dst.y;
        return false;
    }
    outX = st.position.x;
    outY = st.position.y;
    return true;
}

bool stepHoverPop(CardVisual& v, float dtF, bool reduced) noexcept {
    const float target = (v.isHovered && v.isPlayable && !v.isDragged) ? kHoverLiftPx : 0.0f;
    if (reduced || std::abs(v.hoverPop - target) < 0.04f) {
        v.hoverPop = target;
        return false;
    }
    const float alpha = 1.0f - std::exp(-24.0f * dtF);
    v.hoverPop += (target - v.hoverPop) * alpha;
    return true;
}

std::vector<Card> collectCascadeCards(const GameState& state) {
    std::vector<Card> cards;
    cards.reserve(54);
    for (int pass = 0; pass < 2; ++pass) {
        for (const auto& pile : state.piles) {
            const bool isFound = (pile.role == PileRole::Foundation);
            if ((pass == 0) != isFound) continue;
            for (auto it = pile.cards.rbegin(); it != pile.cards.rend(); ++it) {
                if (!it->faceUp()) continue;
                cards.push_back(*it);
                if (cards.size() >= 54) return cards;
            }
        }
    }
    if (cards.empty()) cards = makeStandardDeck(true, 0);
    return cards;
}

std::vector<Card> previewDeck() {
    std::vector<Card> cards;
    cards.reserve(52);
    for (int rank = 13; rank > 0; --rank) {
        for (auto suit : {Suit::Spades, Suit::Hearts, Suit::Clubs, Suit::Diamonds})
            cards.push_back(Card::make(suit, static_cast<Rank>(rank), true));
    }
    return cards;
}

CascadeCard buildCascadeCard(Card c, std::size_t idx, const std::array<CardVisual, 108>& visuals,
                             bool preview,
                             float tableW, float tableH, float cardW, float cardH) noexcept {
    CascadeCard cc{};
    cc.card = c;
    const std::uint8_t uid = c.uid();
    if (!preview && uid < visuals.size() && visuals[uid].present && visuals[uid].displayFaceUp &&
        visuals[uid].card.sameIdentity(c)) {
        cc.x = std::clamp(visuals[uid].curX, 8.0f, std::max(8.0f, tableW - cardW - 8.0f));
        cc.y = std::clamp(visuals[uid].curY, 8.0f, std::max(8.0f, tableH - cardH - 8.0f));
    } else {
        const float slotX = (0.48f + static_cast<float>(idx % 4u) * 0.12f) * std::max(320.0f, tableW);
        cc.x = std::clamp(slotX - cardW * 0.5f, 8.0f, std::max(8.0f, tableW - cardW - 8.0f));
        cc.y = std::max(36.0f, tableH * 0.14f - cardH * 0.5f);
    }
    const float dir = (idx % 2u == 0u) ? -1.0f : 1.0f;
    const float speedX = 115.0f + static_cast<float>((idx * 47u) % 165u);
    cc.vx = dir * speedX;
    cc.vy = -125.0f - static_cast<float>((idx * 61u) % 155u);
    cc.rot = 0.0f;
    cc.vrot = 0.0f;
    return cc;
}

bool stepOneCascadeCard(CascadeCard& cc, float dtF, float tableW, float floorY, float cardW,
                        std::vector<float>* outBounceNormX) {
    if (!cc.active) return false;
    cc.vy += kCascadeGravity * dtF;
    cc.x += cc.vx * dtF;
    cc.y += cc.vy * dtF;
    cc.rot += cc.vrot * dtF;
    if (cc.y >= floorY && cc.vy > 0.0f) {
        cc.y = floorY;
        cc.vy = -cc.vy * kCascadeRestitution;
        if (std::abs(cc.vy) < 75.0f) cc.vy = -165.0f;
        if (outBounceNormX != nullptr && tableW > 1.0f) {
            const float normX = std::clamp((cc.x + cardW * 0.5f) / tableW, 0.0f, 1.0f);
            outBounceNormX->push_back(normX);
        }
    }
    if (cc.x < -cardW * 1.6f || cc.x > tableW + cardW * 1.6f) {
        cc.active = false;
        return false;
    }
    return true;
}

void appendCascadeTrails(const std::vector<CascadeCard>& cascade, std::vector<TrailStamp>& stamps,
                         std::size_t maxStamps) {
    for (const auto& cc : cascade) {
        if (!cc.active) continue;
        if (stamps.size() >= maxStamps) stamps.erase(stamps.begin());
        stamps.push_back({cc.card, cc.x, cc.y, cc.rot});
    }
}

void syncOneCardVisual(CardVisual& v, const GameState& state, const Pile& pile, int pileIdx,
                       int idxInPile, Card c, nuski::gfx::Vec2 basePos, nuski::gfx::Vec2 dealOrigin,
                       bool snap, std::size_t& dealOrder) {
    const std::uint8_t uid = c.uid();
    const bool wasPresent = v.present;
    v.present = true;
    v.card = c;
    v.pileIndex = pileIdx;
    v.indexInPile = idxInPile;
    v.zOrder = (pile.fan == PileFan::Scattered)
                   ? static_cast<float>(idxInPile)
                   : static_cast<float>(pileIdx * 128 + idxInPile);
    v.isSelected = (state.selected[uid] != 0u);
    v.restJitter = deterministicRestJitter(state.seed, uid);

    const auto targetPos = adjustedTargetPos(pile, basePos, v.isSelected);
    const float targetRot = targetCardRotation(state, pile, uid, v.restJitter);
    const float targetElev = v.isSelected ? 0.22f : 0.0f;
    const float targetFlip = c.faceUp() ? kPi : 0.0f;

    if (snap || (!wasPresent && pile.role == PileRole::Stock && !c.faceUp())) {
        snapVisualImmediate(v, targetPos, targetRot, targetElev, targetFlip);
    } else if (!wasPresent) {
        initDealtVisual(v, dealOrigin, targetPos, targetRot, targetElev, targetFlip, dealOrder++);
    } else {
        retargetExistingVisual(v, targetPos, targetRot, targetElev, targetFlip);
    }
}

void clearUnseenVisuals(std::array<CardVisual, CardAnimController::kMaxCards>& visuals,
                        const std::array<bool, CardAnimController::kMaxCards>& seen) noexcept {
    for (std::size_t uid = 0; uid < CardAnimController::kMaxCards; ++uid) {
        if (seen[uid]) continue;
        visuals[uid].present = false;
        visuals[uid].isDragged = false;
        visuals[uid].isHovered = false;
        visuals[uid].isHinted = false;
    }
}

} // namespace

void CardAnimController::reset() noexcept {
    for (auto& v : visuals_) v = CardVisual{};
    trailStamps_.clear();
    cascade_.clear();
    cascadeActive_ = false;
    cascadeSpawnTimer_ = 0.0f;
    cascadeNextIdx_ = 0;
    stampProgress_ = 0.0f;
    pulsePhase_ = 0.0f;
    trailAccum_ = 0.0f;
}

void CardAnimController::syncFromState(const GameState& state,
                                       const std::vector<std::vector<nuski::gfx::Vec2>>& cardPositions,
                                       bool instant) {
    std::array<bool, kMaxCards> seen{};
    const bool snap = instant || reducedMotion_;
    const auto dealOrigin = findDealOrigin(state, cardPositions);
    std::size_t dealOrder = 0;
    const std::size_t pileCount = std::min(state.piles.size(), cardPositions.size());

    for (std::size_t p = 0; p < pileCount; ++p) {
        const auto& pile = state.piles[p];
        const auto& posList = cardPositions[p];
        const std::size_t cardCount = std::min(pile.cards.size(), posList.size());
        for (std::size_t i = 0; i < cardCount; ++i) {
            const Card c = pile.cards[i];
            const std::uint8_t uid = c.uid();
            if (uid >= kMaxCards) continue;
            seen[uid] = true;
            syncOneCardVisual(visuals_[uid], state, pile, static_cast<int>(p), static_cast<int>(i),
                              c, posList[i], dealOrigin, snap, dealOrder);
        }
    }
    clearUnseenVisuals(visuals_, seen);
}

void CardAnimController::triggerWiggle(std::uint8_t cardUid, float strength) {
    if (reducedMotion_ || cardUid >= kMaxCards || !visuals_[cardUid].present) return;
    auto& v = visuals_[cardUid];
    v.wiggle = nuski::ui::SpringSolver(v.curWiggle, 0.0f, 360.0f * strength, kWiggleOmega, kWiggleDamping);
    v.wiggleElapsed = 0.0;
}

void CardAnimController::triggerHintPulse(std::uint8_t cardUid) {
    if (cardUid >= kMaxCards || !visuals_[cardUid].present) return;
    auto& v = visuals_[cardUid];
    v.isHinted = true;
    if (reducedMotion_) return;
    v.elevation = nuski::ui::SpringSolver(v.curElev, v.isSelected ? 0.22f : 0.0f, 3.2f, kElevOmega, 0.76f);
    v.elevElapsed = 0.0;
    triggerWiggle(cardUid, 0.35f);
}

void CardAnimController::startVictoryCascade(const GameState& state, float tableW, float tableH,
                                             float cardW, float cardH) {
    trailStamps_.clear();
    cascade_.clear();
    cascadeSpawnTimer_ = 0.0f;
    cascadeNextIdx_ = 0;
    trailAccum_ = 0.0f;
    cascadeActive_ = true;

    if (reducedMotion_) {
        stampProgress_ = 1.0f;
        return;
    }

    stampProgress_ = 0.0f;
    // A preview must never disclose the order or position of a hidden card.
    const bool preview = state.outcome != GameOutcome::Won;
    const auto cards = preview ? previewDeck() : collectCascadeCards(state);
    cascade_.reserve(cards.size());
    for (std::size_t i = 0; i < cards.size(); ++i) {
        auto cc=buildCascadeCard(cards[i],i,visuals_,preview,tableW,tableH,cardW,cardH);
        const float sign=i%2 ? 1.f : -1.f;
        const float lane=static_cast<float>(i%7)/6;
        switch (desktop_) {
        case DesktopStyle::BeOS: cc.vrot=sign*2.6f; cc.vy-=150; cc.vx*=1.4f; break;
        case DesktopStyle::Mac: cc.vx=-155.f-lane*165; cc.vy=-130.f; cc.vrot=-.25f; break;
        case DesktopStyle::KDE: cc.vrot=sign*4.6f; cc.vx=sign*(210+lane*160); break;
        case DesktopStyle::CDE: cc.vx=sign*(90+lane*190); cc.vy=-260-lane*140; cc.vrot=sign*.6f; break;
        case DesktopStyle::NeXT: cc.vx=-265; cc.vy=0; cc.rot=-.09f*lane; break;
        case DesktopStyle::Warp: cc.vx*=1.85f; cc.vrot=sign*1.1f; break;
        case DesktopStyle::Win31: cc.vx=-110-lane*70; cc.vy=20; break;
        case DesktopStyle::Gnome: cc.vy=-400; cc.vrot=sign*1.75f; break;
        case DesktopStyle::Solaris: cc.vx=sign*245; cc.vy=-100-220*lane; cc.vrot=sign*3.14f; break;
        default: break;
        }
        cascade_.push_back(cc);
    }
    if (!cascade_.empty()) {
        cascade_[0].active = true;
        cascadeNextIdx_ = 1;
    }
}

void CardAnimController::stopVictoryCascade() noexcept {
    cascadeActive_ = false;
    trailStamps_.clear();
    cascade_.clear();
    cascadeSpawnTimer_ = 0.0f;
    cascadeNextIdx_ = 0;
    stampProgress_ = 0.0f;
    trailAccum_ = 0.0f;
}

bool CardAnimController::tick(double dtSeconds, float tableW, float tableH, float cardW, float cardH,
                              std::vector<float>* outBounceNormX) {
    const double dt = std::clamp(dtSeconds, 0.0, 0.1);
    if (!reducedMotion_) {
        pulsePhase_ = std::fmod(pulsePhase_ + static_cast<float>(dt) * 3.4f, kTwoPi);
    }

    bool active = false;
    for (auto& v : visuals_) {
        if (v.present && tickSingleCard(v, dt)) active = true;
    }
    if (cascadeActive_ && tickCascade(dt, tableW, tableH, cardW, cardH, outBounceNormX)) {
        active = true;
    }
    return active;
}

void CardAnimController::setDragOverride(const std::vector<std::uint8_t>& uids,
                                         const std::vector<nuski::gfx::Vec2>& positions,
                                         float velocityX) {
    const std::size_t count = std::min(uids.size(), positions.size());
    const float tilt = reducedMotion_
                           ? 0.0f
                           : std::clamp(velocityX * 0.00022f, -kMaxDragTiltRad, kMaxDragTiltRad);
    for (std::size_t i = 0; i < count; ++i) {
        const std::uint8_t uid = uids[i];
        if (uid >= kMaxCards || !visuals_[uid].present) continue;
        auto& v = visuals_[uid];
        v.isDragged = true;
        v.pos = nuski::ui::Spring2D(positions[i], positions[i], {}, kPosOmega, kPosDamping);
        v.posElapsed = 0.0;
        v.curX = positions[i].x;
        v.curY = positions[i].y;
        if (reducedMotion_) {
            v.curElev = 1.0f;
            v.curRot = 0.0f;
            continue;
        }
        if (std::abs(v.elevation.target() - 1.0f) > 0.01f) {
            v.elevation.retarget(std::max(0.0, v.elevElapsed), 1.0f, kElevOmega, kElevDamping);
            v.elevElapsed = 0.0;
        }
        if (std::abs(v.rot.target() - tilt) > 0.003f) {
            v.rot.retarget(std::max(0.0, v.rotElapsed), tilt, 32.0f, 0.80f);
            v.rotElapsed = 0.0;
        }
    }
}

void CardAnimController::clearDragOverride() {
    for (auto& v : visuals_) {
        if (!v.isDragged) continue;
        v.isDragged = false;
        const float restElev = v.isSelected ? 0.22f : 0.0f;
        if (reducedMotion_) {
            v.curElev = restElev;
            v.curRot = v.restJitter;
            continue;
        }
        v.elevation.retarget(std::max(0.0, v.elevElapsed), restElev, kElevOmega, kElevDamping);
        v.elevElapsed = 0.0;
        v.rot.retarget(std::max(0.0, v.rotElapsed), v.restJitter, kRotOmega, kRotDamping);
        v.rotElapsed = 0.0;
    }
}

bool CardAnimController::tickSingleCard(CardVisual& v, double dt) {
    if (reducedMotion_) {
        snapVisualImmediate(v, v.pos.target(), v.rot.target(), v.elevation.target(), v.flip.target());
        stepHoverPop(v, 0.0f, true);
        return false;
    }

    unsigned movingMask = 0u;
    if (!v.isDragged) movingMask |= static_cast<unsigned>(stepPosSpring(v.pos, v.posElapsed, dt, v.curX, v.curY));
    movingMask |= static_cast<unsigned>(stepScalarSpring(v.rot, v.rotElapsed, dt, v.curRot));
    movingMask |= static_cast<unsigned>(stepScalarSpring(v.elevation, v.elevElapsed, dt, v.curElev));
    movingMask |= static_cast<unsigned>(stepScalarSpring(v.flip, v.flipElapsed, dt, v.curFlip));
    movingMask |= static_cast<unsigned>(stepScalarSpring(v.wiggle, v.wiggleElapsed, dt, v.curWiggle));
    movingMask |= static_cast<unsigned>(stepHoverPop(v, static_cast<float>(dt), false));

    v.displayFaceUp = (v.curFlip >= kHalfPi);
    v.scaleX = std::max(0.04f, std::abs(std::cos(v.curFlip)));
    return movingMask != 0u;
}

bool CardAnimController::tickCascade(double dt, float tableW, float tableH, float cardW, float cardH,
                                     std::vector<float>* outBounceNormX) {
    if (reducedMotion_) {
        stampProgress_ = 1.0f;
        return false;
    }
    const float dtF = static_cast<float>(dt);
    const bool stampMoving = (stampProgress_ < 1.0f);
    stampProgress_ = std::min(1.0f, stampProgress_ + dtF * 2.25f);

    cascadeSpawnTimer_ += dtF;
    const float delay = desktop_==DesktopStyle::Mac || desktop_==DesktopStyle::NeXT ? .17f :
                        desktop_==DesktopStyle::Warp || desktop_==DesktopStyle::KDE ? .076f : kCascadeSpawnStep;
    while (cascadeSpawnTimer_ >= delay && cascadeNextIdx_ < cascade_.size()) {
        cascadeSpawnTimer_ -= delay;
        cascade_[cascadeNextIdx_++].active = true;
    }

    const float floorY = std::max(0.0f, tableH - cardH);
    bool anyCardLive = (cascadeNextIdx_ < cascade_.size());
    for (auto& cc : cascade_) {
        if (stepOneCascadeCard(cc, dtF, tableW, floorY, cardW, outBounceNormX)) anyCardLive = true;
    }

    trailAccum_ += dtF;
    while (trailAccum_ >= kTrailStepSeconds) {
        trailAccum_ -= kTrailStepSeconds;
        const auto limit=desktop_==DesktopStyle::NeXT ? 12u : desktop_==DesktopStyle::Mac ? 42u :
                         desktop_==DesktopStyle::BeOS ? 95u : kMaxTrailStamps;
        appendCascadeTrails(cascade_, trailStamps_, limit);
    }
    return stampMoving || anyCardLive;
}

} // namespace bc98
