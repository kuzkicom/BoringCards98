// SPDX-License-Identifier: GPL-3.0-only
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Woverloaded-virtual"
#endif
#include "render/table_widget.h"
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC diagnostic pop
#endif

#include "bc98/bakery.h"

#include <nuski/ui/ui_context.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace bc98 {
namespace {

constexpr int kNoActionCode = -1;
constexpr int kAutoCompleteCode = -9999;
constexpr float kBannerHeight = 32.0f;
constexpr float kActionBtnH = 27.0f;
constexpr float kActionGapX = 6.0f;
constexpr float kActionGapY = 5.0f;
constexpr float kActionBottomPad = 6.0f;
constexpr double kAiStepDelay = 0.42;
constexpr double kAutoCompleteDelay = 0.075;
constexpr double kDoubleClickWindow = 0.38;
constexpr float kDragThresholdPx = 5.0f;

float effectiveW(const nuski::gfx::RectF& b) noexcept {
    return b.width > 1.0f ? b.width : 1280.0f;
}

float effectiveH(const nuski::gfx::RectF& b) noexcept {
    return b.height > 1.0f ? b.height : 720.0f;
}

float easeBackOut(float t) noexcept {
    const float clamped = std::clamp(t, 0.0f, 1.0f);
    constexpr float c1 = 1.70158f;
    constexpr float c3 = c1 + 1.0f;
    const float u = clamped - 1.0f;
    return 1.0f + c3 * u * u * u + c1 * u * u;
}

nuski::gfx::RectF shiftRect(nuski::gfx::RectF r, float dx, float dy) noexcept {
    return {r.x + dx, r.y + dy, r.width, r.height};
}

nuski::gfx::RectF expandRect(nuski::gfx::RectF r, float pad) noexcept {
    return {r.x - pad, r.y - pad, r.width + pad * 2.0f, r.height + pad * 2.0f};
}

nuski::gfx::Image toNuskiImage(RgbaImage&& src) noexcept {
    nuski::gfx::Image dst;
    dst.width = src.width;
    dst.height = src.height;
    dst.pixels = std::move(src.pixels);
    return dst;
}

std::uint64_t packStyleKey(BackStyle back, FaceStyle face, FeltStyle felt) noexcept {
    return (1ull << 32u) |
           (static_cast<std::uint64_t>(felt) << 16u) |
           (static_cast<std::uint64_t>(back) << 8u) |
           static_cast<std::uint64_t>(face);
}

bool regionValid(const nuski::ui::UiContext& c,
                 const std::optional<nuski::gfx::AtlasRegion>& reg) noexcept {
    return reg.has_value() && c.sprites.atlas.valid(*reg);
}

void ensureCachedRegion(nuski::ui::UiContext& c, std::optional<nuski::gfx::AtlasRegion>& slot,
                        const std::string& key, RgbaImage (*baker)(std::uint8_t), std::uint8_t arg) {
    if (regionValid(c, slot)) return;
    if (auto found = c.sprites.find(key)) {
        slot = found;
        return;
    }
    slot = c.sprites.get(key, toNuskiImage(baker(arg)));
}

RgbaImage bakeFeltAdapter(std::uint8_t s) { return bakeFeltTile(static_cast<FeltStyle>(s)); }
RgbaImage bakeBackAdapter(std::uint8_t s) { return bakeCardBack(static_cast<BackStyle>(s)); }

void ensureCachedFace(nuski::ui::UiContext& c,
                      std::array<std::optional<nuski::gfx::AtlasRegion>, 108>& faces,
                      Card card, FaceStyle face) {
    if (!card.valid()) return;
    const std::uint8_t uid = card.uid();
    if (uid >= 108u || regionValid(c, faces[uid])) return;
    const Card canonical = Card::make(card.suit(), card.rank(), true, 0);
    const std::string key = "bc98:face:" + std::to_string(static_cast<int>(face)) +
                            ":" + std::to_string(canonical.uid());
    if (auto found = c.sprites.find(key)) {
        faces[uid] = found;
        return;
    }
    faces[uid] = c.sprites.get(key, toNuskiImage(bakeCardFace(canonical, face)));
}

bool isTenColumnGame(GameId id) noexcept {
    return id == GameId::Spider1Suit || id == GameId::Spider2Suit ||
           id == GameId::Spider4Suit || id == GameId::FortyThieves;
}

bool isKingOnlyTableauGame(GameId id) noexcept {
    return id == GameId::KlondikeDraw1 || id == GameId::KlondikeDraw3 || id == GameId::Yukon;
}

std::uint8_t slotVariantForPile(GameId id, const Pile& pile) noexcept {
    if (pile.role == PileRole::Foundation) return 1u;
    if (pile.role == PileRole::FreeCell || pile.role == PileRole::Crib) return 2u;
    if (pile.role == PileRole::Stock) return 3u;
    if (pile.role == PileRole::Tableau && isKingOnlyTableauGame(id)) return 4u;
    return 0u;
}

bool isHandRole(PileRole role) noexcept {
    return role == PileRole::HandNorth || role == PileRole::HandWest ||
           role == PileRole::HandEast || role == PileRole::HandSouth;
}

bool shouldPaintEmptySlot(const Pile& pile) noexcept {
    if (pile.role == PileRole::ScatterFloor || isHandRole(pile.role)) return false;
    return !(pile.fan == PileFan::Pyramid && pile.cards.empty());
}

float actionButtonWidth(std::string_view label, float maxRowW) noexcept {
    const float raw = std::round(static_cast<float>(label.size()) * 7.4f + 20.0f);
    return std::clamp(raw, 48.0f, std::min(220.0f, maxRowW));
}

struct ActionRowSpan {
    std::size_t first{0};
    std::size_t count{0};
    float width{0.0f};
};

std::vector<ActionButton> gatherActionButtons(const CardEngine* engine, bool autoCompleting) {
    if (engine == nullptr) return {};
    const auto& s = engine->state();
    std::vector<ActionButton> buttons = s.actions;
    if (engine->canAutoComplete() && !autoCompleting && s.outcome == GameOutcome::InProgress) {
        buttons.push_back({"auto_complete", "Auto-Complete [Space]", kAutoCompleteCode, true, true});
    }
    return buttons;
}

std::vector<ActionRowSpan> packActionRows(const std::vector<ActionButton>& buttons, float maxRowW) {
    std::vector<ActionRowSpan> rows;
    for (std::size_t i = 0; i < buttons.size(); ++i) {
        const float bw = actionButtonWidth(buttons[i].label, maxRowW);
        if (rows.empty() || (rows.back().width + kActionGapX + bw > maxRowW)) {
            rows.push_back({i, 1u, bw});
        } else {
            rows.back().count += 1u;
            rows.back().width += kActionGapX + bw;
        }
    }
    return rows;
}

float measureActionBarReserve(const CardEngine* engine, bool autoCompleting, float tableW) {
    const auto buttons = gatherActionButtons(engine, autoCompleting);
    if (buttons.empty()) return 10.0f;
    const float maxRowW = std::max(120.0f, tableW - 16.0f);
    const auto rows = packActionRows(buttons, maxRowW);
    return static_cast<float>(rows.size()) * (kActionBtnH + kActionGapY) + kActionBottomPad + 6.0f;
}

void computePlayVertical(const CardEngine* engine, bool autoCompleting, float tableW, float tableH,
                         float& outTop, float& outH) noexcept {
    outTop = kBannerHeight + 6.0f;
    const float bottomPad = measureActionBarReserve(engine, autoCompleting, tableW);
    outH = std::max(120.0f, tableH - outTop - bottomPad);
}

std::vector<nuski::gfx::Vec2> layoutStackedPile(const Pile& pile, nuski::gfx::Vec2 origin) {
    std::vector<nuski::gfx::Vec2> out(pile.cards.size(), origin);
    const bool thick = (pile.role == PileRole::Stock || pile.role == PileRole::Foundation ||
                        pile.role == PileRole::Discard || pile.role == PileRole::Reserve);
    if (!thick) return out;
    for (std::size_t i = 0; i < out.size(); ++i) {
        const float lift = static_cast<float>(std::min<std::size_t>(i / 2u, 10u)) * 0.45f;
        out[i] = {origin.x + lift, origin.y - lift};
    }
    return out;
}

std::vector<nuski::gfx::Vec2> layoutDownPile(const Pile& pile, nuski::gfx::Vec2 origin,
                                             float playTop, float playH, float cardH) {
    std::vector<nuski::gfx::Vec2> out;
    const std::size_t n = pile.cards.size();
    out.reserve(n);
    if (n == 0) return out;

    const float baseStep = (pile.spacingY > 0.0f ? pile.spacingY * playH : cardH * 0.24f);
    float totalUnscaled = 0.0f;
    for (std::size_t i = 0; i + 1 < n; ++i) {
        totalUnscaled += pile.cards[i].faceUp() ? baseStep : baseStep * 0.56f;
    }
    const float maxAllowed = std::max(28.0f, (playTop + playH - cardH - 4.0f) - origin.y);
    const float compress = (totalUnscaled > maxAllowed && totalUnscaled > 0.0f)
                               ? (maxAllowed / totalUnscaled)
                               : 1.0f;

    float y = origin.y;
    for (std::size_t i = 0; i < n; ++i) {
        out.push_back({origin.x, y});
        const float step = (pile.cards[i].faceUp() ? baseStep : baseStep * 0.56f) * compress;
        y += step;
    }
    return out;
}

std::vector<nuski::gfx::Vec2> layoutRightPile(const Pile& pile, nuski::gfx::Vec2 origin,
                                              float tableW, float cardW) {
    const std::size_t n = pile.cards.size();
    std::vector<nuski::gfx::Vec2> out(n, origin);
    if (n == 0) return out;
    const float stepX = (pile.spacingX > 0.0f ? pile.spacingX * tableW : cardW * 0.28f);
    const std::size_t fanStart = (n > 3u) ? (n - 3u) : 0u;
    for (std::size_t i = 0; i < n; ++i) {
        if (i <= fanStart) {
            const float lift = static_cast<float>(std::min<std::size_t>(i / 3u, 6u)) * 0.35f;
            out[i] = {origin.x + lift, origin.y - lift};
        } else {
            out[i] = {origin.x + static_cast<float>(i - fanStart) * stepX, origin.y};
        }
    }
    return out;
}

float maxHorizontalFanSpan(const Pile& pile, float tableW, float cardW) noexcept {
    if (pile.role == PileRole::HandSouth || pile.role == PileRole::HandNorth) {
        return std::max(cardW, tableW * 0.66f - cardW);
    }
    if (pile.role == PileRole::Crib) return std::max(cardW * 0.8f, tableW * 0.16f);
    return std::max(cardW, tableW * 0.36f - cardW);
}

std::vector<nuski::gfx::Vec2> layoutHorizontalFan(const Pile& pile, nuski::gfx::Vec2 origin,
                                                  float tableW, float cardW) {
    const std::size_t n = pile.cards.size();
    std::vector<nuski::gfx::Vec2> out;
    out.reserve(n);
    if (n == 0) return out;
    float stepX = (pile.spacingX > 0.0f ? pile.spacingX * tableW : cardW * 0.42f);
    if (n > 1u) {
        const float maxSpan = maxHorizontalFanSpan(pile, tableW, cardW);
        stepX = std::min(stepX, maxSpan / static_cast<float>(n - 1u));
    }
    const float mid = static_cast<float>(n - 1u) * 0.5f;
    for (std::size_t i = 0; i < n; ++i) {
        out.push_back({origin.x + (static_cast<float>(i) - mid) * stepX, origin.y});
    }
    return out;
}

std::vector<nuski::gfx::Vec2> layoutVerticalFan(const Pile& pile, nuski::gfx::Vec2 origin,
                                                float playH, float cardH) {
    const std::size_t n = pile.cards.size();
    std::vector<nuski::gfx::Vec2> out;
    out.reserve(n);
    if (n == 0) return out;
    float stepY = (pile.spacingY > 0.0f ? pile.spacingY * playH : cardH * 0.24f);
    if (n > 1u) {
        const float maxSpan = std::max(cardH * 0.5f, playH * 0.48f - cardH * 0.5f);
        stepY = std::min(stepY, maxSpan / static_cast<float>(n - 1u));
    }
    const float mid = static_cast<float>(n - 1u) * 0.5f;
    for (std::size_t i = 0; i < n; ++i) {
        out.push_back({origin.x, origin.y + (static_cast<float>(i) - mid) * stepY});
    }
    return out;
}

std::vector<nuski::gfx::Vec2> layoutScatteredPile(const GameState& state, const Pile& pile,
                                                  float tableW, float playTop, float playH,
                                                  float cardW, float cardH) {
    std::vector<nuski::gfx::Vec2> out;
    out.reserve(pile.cards.size());
    for (Card c : pile.cards) {
        const std::uint8_t u = c.uid();
        const float cx = std::clamp(state.scatterX[u], 0.08f, 0.92f) * tableW;
        const float cy = playTop + std::clamp(state.scatterY[u], 0.10f, 0.88f) * playH;
        out.push_back({cx - cardW * 0.5f, cy - cardH * 0.5f});
    }
    return out;
}

std::vector<nuski::gfx::Vec2> dispatchPileFanLayout(const GameState& state, const Pile& pile,
                                                    nuski::gfx::Vec2 origin, float tableW,
                                                    float playTop, float playH, float cardW, float cardH) {
    switch (pile.fan) {
    case PileFan::Stacked:
    case PileFan::Pyramid:
        return layoutStackedPile(pile, origin);
    case PileFan::Down:
        return layoutDownPile(pile, origin, playTop, playH, cardH);
    case PileFan::Right:
        return layoutRightPile(pile, origin, tableW, cardW);
    case PileFan::FanHorizontal:
        return layoutHorizontalFan(pile, origin, tableW, cardW);
    case PileFan::FanVertical:
        return layoutVerticalFan(pile, origin, playH, cardH);
    case PileFan::Scattered:
        return layoutScatteredPile(state, pile, tableW, playTop, playH, cardW, cardH);
    }
    return layoutStackedPile(pile, origin);
}

nuski::gfx::RectF buildPileBounds(const Pile& pile, nuski::gfx::Vec2 origin,
                                  const std::vector<nuski::gfx::Vec2>& pos,
                                  float cardW, float cardH) noexcept {
    nuski::gfx::RectF box{origin.x, origin.y, cardW, cardH};
    if (pile.fan == PileFan::Scattered || pos.empty()) return box;
    float minX = box.x;
    float minY = box.y;
    float maxR = box.right();
    float maxB = box.bottom();
    for (const auto& pt : pos) {
        minX = std::min(minX, pt.x);
        minY = std::min(minY, pt.y);
        maxR = std::max(maxR, pt.x + cardW);
        maxB = std::max(maxB, pt.y + cardH);
    }
    return {minX, minY, maxR - minX, maxB - minY};
}

nuski::gfx::RectF pileLandingRect(const Pile& pile, nuski::gfx::RectF bounds,
                                  const std::vector<nuski::gfx::Vec2>& pos,
                                  float cardW, float cardH) noexcept {
    if (pos.empty() || pile.fan == PileFan::Scattered) return bounds;
    if (pile.fan == PileFan::Down || pile.fan == PileFan::Right || pile.fan == PileFan::Stacked) {
        return {pos.back().x, pos.back().y, cardW, cardH};
    }
    return bounds;
}

float effectiveZOrder(const CardVisual& v, std::uint8_t peekUid = 255u) noexcept {
    if (v.isDragged) return 50000.0f + v.zOrder;
    if ((v.card.uid() == peekUid) & v.displayFaceUp) return 45000.0f + v.zOrder;
    const auto dst = v.pos.target();
    if (v.posElapsed >= 0.0 && std::hypot(v.curX - dst.x, v.curY - dst.y) > 3.0f) {
        return 20000.0f + v.zOrder;
    }
    return v.zOrder;
}

bool pointInCardObb(float px, float py, const CardVisual& v, float cardW, float cardH) noexcept {
    const float cx = v.curX + v.curWiggle + cardW * 0.5f;
    const float cy = v.curY - v.hoverPop + cardH * 0.5f;
    const float dx = px - cx;
    const float dy = py - cy;
    const float cs = std::cos(v.curRot);
    const float sn = std::sin(v.curRot);
    const float lx = dx * cs + dy * sn;
    const float ly = dy * cs - dx * sn;
    return std::abs(lx) <= cardW * 0.5f && std::abs(ly) <= cardH * 0.5f;
}

bool matchesCardSlot(int moveCardIdx, int clickedIdx, int pileSize) noexcept {
    if (moveCardIdx == clickedIdx) return true;
    return moveCardIdx == -1 && (clickedIdx == -1 || clickedIdx == pileSize - 1);
}

std::optional<Move> findMoveByKind(const std::vector<Move>& legal, Move::Kind kind, int pileIdx,
                                   int cardIdx, int pileSize) {
    for (const auto& m : legal) {
        if (m.kind == kind && m.srcPile == pileIdx && matchesCardSlot(m.cardIndex, cardIdx, pileSize)) {
            return m;
        }
    }
    return std::nullopt;
}

std::optional<Move> findSelectOrClickMove(const std::vector<Move>& legal, int pileIdx,
                                          int cardIdx, int pileSize) {
    if (auto sel = findMoveByKind(legal, Move::Kind::SelectCard, pileIdx, cardIdx, pileSize)) return sel;
    return findMoveByKind(legal, Move::Kind::ClickPile, pileIdx, cardIdx, pileSize);
}

std::vector<Move> collectTransfersFrom(const std::vector<Move>& legal, int srcPile,
                                       int cardIdx, int pileSize) {
    std::vector<Move> out;
    for (const auto& m : legal) {
        if (m.kind != Move::Kind::Transfer || m.srcPile != srcPile) continue;
        if (matchesCardSlot(m.cardIndex, cardIdx, pileSize)) out.push_back(m);
    }
    return out;
}

std::optional<Move> findTransferBetween(const std::vector<Move>& legal, int srcPile, int cardIdx,
                                        int dstPile, int srcSize) {
    for (const auto& m : legal) {
        if (m.kind != Move::Kind::Transfer || m.srcPile != srcPile || m.dstPile != dstPile) continue;
        if (matchesCardSlot(m.cardIndex, cardIdx, srcSize)) return m;
    }
    return std::nullopt;
}

bool prefersImmediateClickTransfer(const GameState& s, const Pile& src) noexcept {
    if (src.role == PileRole::ScatterFloor || src.role == PileRole::HandSouth ||
        src.role == PileRole::PlayerHand) {
        return true;
    }
    return s.id == GameId::TriPeaks || s.id == GameId::Golf ||
           s.id == GameId::AcesUp || s.id == GameId::ClockPatience;
}

std::optional<Move> findPrimaryKeyMove(const GameState& s, const std::vector<Move>& legal) {
    for (const auto& act : s.actions) {
        if (act.enabled && act.primary) return Move{Move::Kind::Action, -1, -1, -1, act.code};
    }
    for (const auto& m : legal) {
        if (m.kind != Move::Kind::ClickPile || m.srcPile < 0) continue;
        if (s.piles[static_cast<std::size_t>(m.srcPile)].role == PileRole::Stock) return m;
    }
    return std::nullopt;
}

std::uint8_t lookupUid(const GameState& s, int pileIdx, int cardIdx) noexcept {
    if (pileIdx < 0 || pileIdx >= static_cast<int>(s.piles.size())) return 255u;
    const auto& cards = s.piles[static_cast<std::size_t>(pileIdx)].cards;
    if (cards.empty()) return 255u;
    const int idx = (cardIdx >= 0 && cardIdx < static_cast<int>(cards.size()))
                        ? cardIdx
                        : static_cast<int>(cards.size()) - 1;
    return cards[static_cast<std::size_t>(idx)].uid();
}

bool scanSyncEvents(const std::vector<GameEvent>& events, CardAnimController& anim) {
    bool sawVictory = false;
    for (const auto& ev : events) {
        if (ev.kind == GameEventKind::Victory || ev.kind == GameEventKind::StampApproved) {
            sawVictory = true;
        } else if (ev.kind == GameEventKind::InvalidAction && ev.cardUid < 108u) {
            anim.triggerWiggle(ev.cardUid);
        }
    }
    return sawVictory;
}

void drawCalloutPill(nuski::gfx::Painter& p, nuski::ui::UiContext& c, float centerX, float topY,
                     std::string_view text, nuski::Color bg, nuski::Color fg, nuski::Color border,
                     float minX, float maxX) {
    if (text.empty()) return;
    const float fontSize = 11.5f;
    const float textW = c.width(text, fontSize, 600);
    const float pillW = std::min(std::max(44.0f, textW + 16.0f), std::max(60.0f, maxX - minX - 8.0f));
    const float pillH = 20.0f;
    const float x = std::clamp(centerX - pillW * 0.5f, minX + 4.0f, std::max(minX + 4.0f, maxX - pillW - 4.0f));
    const nuski::gfx::RectF box{x, topY, pillW, pillH};
    c.surface(p, box, bg, 10.0f, border, 1.0f);
    c.text(p, {box.x + 6.0f, box.y + 1.0f, box.width - 12.0f, box.height - 2.0f},
           text, fg, fontSize, true, true, 600);
}

nuski::Color win98ButtonFace(bool enabled, bool hovered, bool pressed) noexcept {
    if (!enabled) return {196, 194, 188, 225};
    if (pressed) return {194, 190, 182, 255};
    if (hovered) return {236, 233, 222, 255};
    return {216, 212, 204, 252};
}

nuski::Color win98ButtonInk(bool enabled, bool primary) noexcept {
    if (!enabled) return {116, 116, 112, 230};
    return primary ? nuski::Color{16, 34, 74, 255} : nuski::Color{24, 26, 28, 255};
}

void paintWin98Button(nuski::gfx::Painter& p, nuski::ui::UiContext& c, nuski::gfx::RectF box,
                      std::string_view label, bool enabled, bool primary, bool hovered, bool pressed) {
    const bool strong = primary && enabled;
    const nuski::Color outer = strong ? nuski::Color{24, 48, 92, 255} : nuski::Color{44, 46, 48, 240};
    c.surface(p, box, win98ButtonFace(enabled, hovered, pressed), 2.0f, outer, strong ? 1.5f : 1.0f);

    const nuski::Color hi = pressed ? nuski::Color{116, 114, 108, 255} : nuski::Color{252, 250, 246, 245};
    const nuski::Color lo = pressed ? nuski::Color{248, 246, 240, 245} : nuski::Color{124, 120, 114, 255};
    c.fill(p, {box.x + 1.5f, box.y + 1.5f, box.width - 3.0f, 1.0f}, hi);
    c.fill(p, {box.x + 1.5f, box.y + 1.5f, 1.0f, box.height - 3.0f}, hi);
    c.fill(p, {box.x + 1.5f, box.bottom() - 2.5f, box.width - 3.0f, 1.0f}, lo);
    c.fill(p, {box.right() - 2.5f, box.y + 1.5f, 1.0f, box.height - 3.0f}, lo);

    const float shift = pressed ? 1.0f : 0.0f;
    c.text(p, {box.x + 8.0f + shift, box.y + 2.0f + shift, box.width - 16.0f, box.height - 4.0f},
           label, win98ButtonInk(enabled, primary), 12.5f, true, true, primary ? 700 : 600);
}

nuski::gfx::Vec2 cribbageHolePos(nuski::gfx::RectF board, int score, bool isPlayer) noexcept {
    const int clamped = std::clamp(score, 0, 121);
    const float leftX = board.x + 16.0f;
    const float spanW = board.width - 32.0f;
    if (clamped >= 121) return {board.right() - 14.0f, board.y + 84.0f};
    if (clamped == 0) return {leftX, board.y + (isPlayer ? 66.0f : 102.0f)};
    const int idx = clamped - 1;
    const bool secondLap = (idx >= 60);
    const int col = secondLap ? (119 - idx) : idx;
    const float t = (static_cast<float>(col) + static_cast<float>(col / 5) * 0.35f) / 71.0f;
    const float x = leftX + 6.0f + t * (spanW - 22.0f);
    const float y = isPlayer ? (secondLap ? board.y + 76.0f : board.y + 62.0f)
                             : (secondLap ? board.y + 92.0f : board.y + 106.0f);
    return {x, y};
}

void drawPegPin(nuski::gfx::Painter& p, nuski::ui::UiContext& c, nuski::gfx::Vec2 pt,
                nuski::Color head, bool front) {
    const float r = front ? 4.2f : 3.1f;
    const nuski::gfx::RectF box{pt.x - r, pt.y - r, r * 2.0f, r * 2.0f};
    c.fill(p, shiftRect(box, 1.0f, 1.5f), {0, 0, 0, 120}, r);
    c.surface(p, box, head, r, {255, 255, 255, front ? std::uint8_t(220) : std::uint8_t(130)}, 1.0f);
}

std::string formatSeatStats(const GameState& s, int seat) {
    std::string info = "Pts " + std::to_string(s.seatScores[static_cast<std::size_t>(seat)]);
    if (s.seatBids[static_cast<std::size_t>(seat)] >= 0) {
        info += " | Bid " + std::to_string(s.seatBids[static_cast<std::size_t>(seat)]);
    }
    const auto cat = gameInfo(s.id).category;
    if (cat == GameCategory::TrickTaking || s.seatTricks[static_cast<std::size_t>(seat)] > 0) {
        info += " | Trk " + std::to_string(s.seatTricks[static_cast<std::size_t>(seat)]);
    }
    return info;
}

nuski::gfx::RectF seatBadgeRect(const Pile& pile, nuski::gfx::RectF pBox, float badgeW, float badgeH,
                                float tableW, float tableH, float bottomReserve) noexcept {
    (void)bottomReserve;
    float x = pBox.x + (pBox.width - badgeW) * 0.5f;
    float y = pBox.y - badgeH - 6.0f;
    if (pile.role == PileRole::HandNorth || pile.role == PileRole::DealerHand) {
        y = std::max(kBannerHeight + 4.0f, pBox.y - badgeH - 4.0f);
    } else if (pile.role == PileRole::HandSouth || pile.role == PileRole::PlayerHand) {
        x = std::max(8.0f, pBox.x);
        y = std::max(kBannerHeight + 4.0f, pBox.y - badgeH - 8.0f);
    } else if (pile.role == PileRole::HandWest) {
        x = 8.0f;
        y = std::max(kBannerHeight + 6.0f, pBox.y - badgeH - 6.0f);
    } else if (pile.role == PileRole::HandEast) {
        x = tableW - badgeW - 8.0f;
        y = std::max(kBannerHeight + 6.0f, pBox.y - badgeH - 6.0f);
    }
    x = std::clamp(x, 6.0f, std::max(6.0f, tableW - badgeW - 6.0f));
    y = std::clamp(y, kBannerHeight + 4.0f, std::max(kBannerHeight + 4.0f, tableH - badgeH - 6.0f));
    return {x, y, badgeW, badgeH};
}

void paintOneSeatBadge(nuski::gfx::Painter& p, nuski::ui::UiContext& c, const GameState& s,
                       const Pile& pile, nuski::gfx::RectF pBound, nuski::gfx::RectF tableBounds,
                       float bottomReserve) {
    const float w = effectiveW(tableBounds);
    const float h = effectiveH(tableBounds);
    const bool isTurn = (s.outcome == GameOutcome::InProgress && s.activeSeat == pile.seat);
    const std::string& name = !pile.label.empty()
                                  ? pile.label
                                  : s.seatNames[static_cast<std::size_t>(pile.seat)];
    auto localBox = seatBadgeRect(pile, pBound, 178.0f, 36.0f, w, h, bottomReserve);
    if (s.cribbage.visible && localBox.right() > w - 258.0f && localBox.y < 170.0f) {
        localBox.x = std::max(8.0f, w - 258.0f - localBox.width - 8.0f);
    }
    const auto box = shiftRect(localBox, tableBounds.x, tableBounds.y);
    const nuski::Color bg = isTurn ? nuski::Color{246, 238, 206, 238} : nuski::Color{226, 224, 216, 216};
    const nuski::Color border = isTurn ? nuski::Color{188, 134, 24, 245} : nuski::Color{62, 68, 74, 190};
    const nuski::Color led = isTurn ? nuski::Color{46, 184, 72, 255} : nuski::Color{136, 140, 138, 190};

    c.surface(p, box, bg, 4.0f, border, isTurn ? 1.6f : 1.0f);
    c.fill(p, {box.x + 7.0f, box.y + 8.0f, 7.0f, 7.0f}, led, 3.5f);
    c.text(p, {box.x + 18.0f, box.y + 3.0f, box.width - 24.0f, 16.0f},
           name, {20, 26, 32, 255}, 11.0f, false, true, 700);
    c.text(p, {box.x + 18.0f, box.y + 18.0f, box.width - 24.0f, 15.0f},
           formatSeatStats(s, pile.seat), {64, 72, 80, 245}, 10.2f, false, true, 500);
}

bool shouldShowPileLabel(GameId id, const Pile& pile) noexcept {
    if (pile.label.empty() || pile.seat >= 0 || pile.fan == PileFan::Pyramid) return false;
    return pile.role != PileRole::Tableau || id == GameId::ClockPatience;
}

void paintCardOutlineOverlay(nuski::gfx::Painter& p, nuski::ui::UiContext& c, const CardVisual& v,
                             nuski::gfx::RectF physRect, float cx, float cy, float cardH,
                             bool stackSelected, bool isVideoPoker, bool guidedMode, float pulsePhase) {
    const float s = c.scale;
    if (v.isSelected || stackSelected) {
        p.drawRoundedRectRotated(expandRect(physRect, 1.5f * s),
                                 nuski::gfx::CornerRadii::uniform(9.5f * s),
                                 {0, 0, 0, 0}, 2.5f * s, {56, 216, 248, 245}, v.curRot);
        if (v.isSelected && isVideoPoker) {
            const nuski::gfx::RectF holdBox{cx - 22.0f, cy - cardH * 0.5f - 10.0f, 44.0f, 17.0f};
            c.surface(p, holdBox, {188, 34, 34, 248}, 3.0f, {252, 232, 168, 245}, 1.0f);
            c.text(p, holdBox, "HELD", {255, 250, 238, 255}, 10.5f, true, false, 700);
        }
        return;
    }
    if (v.isHinted) {
        p.drawRoundedRectRotated(expandRect(physRect, 2.0f * s),
                                 nuski::gfx::CornerRadii::uniform(10.0f * s),
                                 {0, 0, 0, 0}, 2.8f * s, {255, 198, 48, 250}, v.curRot);
        return;
    }
    if (guidedMode && v.isPlayable && !v.isDragged) {
        const auto alpha = static_cast<std::uint8_t>(112.0f + 56.0f * std::sin(pulsePhase));
        p.drawRoundedRectRotated(expandRect(physRect, 1.2f * s),
                                 nuski::gfx::CornerRadii::uniform(9.0f * s),
                                 {0, 0, 0, 0}, 1.8f * s, {240, 208, 108, alpha}, v.curRot);
    }
}

void strokeDashedPileHighlight(nuski::gfx::Painter& p, nuski::ui::UiContext& c,
                               const GameState& s,
                               const std::vector<nuski::gfx::RectF>& pileBounds,
                               const std::vector<std::vector<nuski::gfx::Vec2>>& pilePos,
                               int pIdx, float cardW, float cardH,
                               nuski::gfx::RectF tableBounds, nuski::Color col) {
    if (pIdx < 0 || pIdx >= static_cast<int>(pileBounds.size())) return;
    const auto u = static_cast<std::size_t>(pIdx);
    const auto box = shiftRect(pileLandingRect(s.piles[u], pileBounds[u], pilePos[u], cardW, cardH),
                               tableBounds.x, tableBounds.y);
    p.strokeDashedRoundedRect(c.physical(expandRect(box, 4.0f)),
                              nuski::gfx::CornerRadii::uniform(10.0f * c.scale),
                              col, 2.5f * c.scale, 9.0f * c.scale, 5.0f * c.scale);
}

void paintVictoryRubberStamp(nuski::gfx::Painter& p, nuski::ui::UiContext& c,
                             nuski::gfx::RectF bounds, float prog) {
    if (prog <= 0.01f) return;
    const float s = c.scale;
    const float eased = easeBackOut(prog);
    const float slamScale = std::max(0.75f, 1.85f - 0.85f * eased);
    const auto alpha = static_cast<std::uint8_t>(std::clamp(prog * 2.2f, 0.0f, 1.0f) * 244.0f);
    const float stampW = std::min(bounds.width * 0.82f, 564.0f) * slamScale;
    const float stampH = 114.0f * slamScale;
    const float cx = bounds.x + bounds.width * 0.5f;
    const float cy = bounds.y + bounds.height * 0.50f;
    const nuski::gfx::RectF outerLog{cx - stampW * 0.5f, cy - stampH * 0.5f, stampW, stampH};
    const nuski::gfx::RectF innerLog = nuski::ui::inset(outerLog, 7.0f * slamScale, 7.0f * slamScale);
    constexpr float kStampRot = -0.078f;

    p.drawShadowRotated(c.physical(outerLog), nuski::gfx::CornerRadii::uniform(6.0f * s),
                        {3.0f * s, 4.0f * s}, 8.0f * s,
                        {0, 0, 0, static_cast<std::uint8_t>(alpha / 3u)}, kStampRot);
    p.fillRoundedRectRotated(c.physical(outerLog), nuski::gfx::CornerRadii::uniform(6.0f * s),
                             {246, 239, 224, static_cast<std::uint8_t>((alpha * 228u) / 244u)}, kStampRot);
    p.drawRoundedRectRotated(c.physical(outerLog), nuski::gfx::CornerRadii::uniform(6.0f * s),
                             {0, 0, 0, 0}, 4.2f * s, {168, 24, 28, alpha}, kStampRot);
    p.drawRoundedRectRotated(c.physical(innerLog), nuski::gfx::CornerRadii::uniform(3.5f * s),
                             {0, 0, 0, 0}, 1.8f * s, {168, 24, 28, alpha}, kStampRot);

    const nuski::Color crimson{158, 20, 24, alpha};
    c.text(p, {cx - stampW * 0.42f, cy - 34.0f, stampW * 0.84f, 16.0f},
           "DEPT. OF RECREATIONAL COMPLIANCE // AUDIT DIVISION 98", crimson, 10.5f, true, true, 700);
    c.text(p, {cx - stampW * 0.45f, cy - 13.0f, stampW * 0.90f, 26.0f},
           "FORM 52-B: PROCEDURE SATISFACTORILY CONCLUDED", crimson, 15.5f, true, true, 700);
    c.text(p, {cx - stampW * 0.42f, cy + 16.0f, stampW * 0.84f, 16.0f},
           "FILED IN PERMANENT RECORD // RETURN TO ASSIGNED WORKSTATION", crimson, 10.0f, true, true, 600);
}

std::vector<nuski::gfx::Vec2> buildDraggedStackPositions(
    const std::vector<nuski::gfx::Vec2>& basePos, int srcIdx, std::size_t count,
    float lx, float ly, nuski::gfx::Vec2 grabOffset) {
    const auto anchor = basePos[static_cast<std::size_t>(srcIdx)];
    std::vector<nuski::gfx::Vec2> out;
    out.reserve(count);
    for (std::size_t i = 0; i < count; ++i) {
        const auto slot = basePos[static_cast<std::size_t>(srcIdx) + i];
        out.push_back({lx - grabOffset.x + (slot.x - anchor.x),
                       ly - grabOffset.y + (slot.y - anchor.y)});
    }
    return out;
}

void emitBounces(const std::function<void(float)>& cb, const std::vector<float>& bounces) {
    if (!cb) return;
    for (float nx : bounces) cb(nx);
}

bool stepEnginePaced(CardEngine& engine, bool aiPending, double dt, double threshold,
                     double& timer, std::vector<GameEvent>& outEvents) {
    timer += dt;
    if (timer < threshold) return false;
    timer = 0.0;
    return aiPending ? engine.stepAi(outEvents) : engine.stepAutoComplete(outEvents);
}

enum class PacedMode : std::uint8_t { Idle, AiTurn, AutoComplete };

PacedMode activePacedMode(const CardEngine* engine, bool autoCompleting) noexcept {
    if (engine == nullptr || engine->state().outcome != GameOutcome::InProgress) return PacedMode::Idle;
    if (engine->state().aiTurnPending) return PacedMode::AiTurn;
    if (autoCompleting && engine->canAutoComplete()) return PacedMode::AutoComplete;
    return PacedMode::Idle;
}

void updateSelectionToggle(int hitPile, int hitCard, int& selPile, int& selCard) noexcept {
    const bool same = (selPile == hitPile) & (selCard == hitCard);
    selPile = same ? -1 : hitPile;
    selCard = same ? -1 : hitCard;
}

void emitInvalidNotice(const std::function<void(const std::vector<GameEvent>&)>& cb,
                       std::uint8_t uid, int pileIdx) {
    if (!cb) return;
    cb({{GameEventKind::InvalidAction, uid, pileIdx, -1, 0.5f, 0,
         "Notice: Item has no compliant move in current phase."}});
}

const CardVisual* topCardAtPoint(const std::array<CardVisual, CardAnimController::kMaxCards>& visuals,
                                 float x, float y, float cardW, float cardH) noexcept {
    const CardVisual* best = nullptr;
    float bestZ = -1.0e9f;
    for (const auto& v : visuals) {
        if (!v.present || v.isDragged) continue;
        if (!pointInCardObb(x, y, v, cardW, cardH)) continue;
        const float z = effectiveZOrder(v);
        if (z >= bestZ) {
            bestZ = z;
            best = &v;
        }
    }
    return best;
}

int findEmptyPileAtPoint(const GameState& s, const std::vector<nuski::gfx::RectF>& pileBounds,
                         float x, float y) noexcept {
    for (std::size_t p = 0; p < pileBounds.size(); ++p) {
        if (s.piles[p].role == PileRole::ScatterFloor) continue;
        if (nuski::ui::contains(pileBounds[p], x, y)) return static_cast<int>(p);
    }
    return -1;
}

nuski::gfx::Vec2 computeGrabOffset(const std::array<CardVisual, CardAnimController::kMaxCards>& visuals,
                                   std::uint8_t uid, float lx, float ly, float cardW, float cardH) noexcept {
    if (uid < 108u && visuals[uid].present) {
        return {lx - visuals[uid].curX, ly - visuals[uid].curY};
    }
    return {cardW * 0.5f, cardH * 0.5f};
}

std::optional<Move> resolveDropTransfer(const GameState& s, const std::vector<Move>& legal,
                                        int srcPile, int srcCardIdx, int dstPile) {
    if (srcPile < 0 || dstPile < 0 || dstPile == srcPile) return std::nullopt;
    const int srcSize = static_cast<int>(s.piles[static_cast<std::size_t>(srcPile)].cards.size());
    return findTransferBetween(legal, srcPile, srcCardIdx, dstPile, srcSize);
}

bool checkDoubleClick(std::uint8_t clickCount, int hitPile, int hitCard,
                      int& lastPile, int& lastCard, double now, double& lastTime) noexcept {
    const bool same = (hitPile == lastPile) && (hitCard == lastCard);
    const bool isDbl = (clickCount >= 2u) || (same && (now - lastTime) <= kDoubleClickWindow);
    lastTime = now;
    lastPile = hitPile;
    lastCard = hitCard;
    return isDbl;
}

enum class ClickOutcome : std::uint8_t { ApplyMove, ToggleSelect, Invalid };

struct ClickResolution {
    ClickOutcome kind{ClickOutcome::Invalid};
    Move move{};
};

ClickResolution resolvePileClick(const GameState& s, const std::vector<Move>& legal,
                                 int selectedPile, int selectedCardIdx,
                                 int hitPile, int hitCard) {
    if (auto armed = resolveDropTransfer(s, legal, selectedPile, selectedCardIdx, hitPile)) {
        return {ClickOutcome::ApplyMove, *armed};
    }
    const auto& pile = s.piles[static_cast<std::size_t>(hitPile)];
    const int pileSize = static_cast<int>(pile.cards.size());
    if (auto direct = findSelectOrClickMove(legal, hitPile, hitCard, pileSize)) {
        return {ClickOutcome::ApplyMove, *direct};
    }
    const auto transfers = collectTransfersFrom(legal, hitPile, hitCard, pileSize);
    if (transfers.size() == 1u && prefersImmediateClickTransfer(s, pile)) {
        return {ClickOutcome::ApplyMove, transfers.front()};
    }
    if (!transfers.empty()) return {ClickOutcome::ToggleSelect, {}};
    return {ClickOutcome::Invalid, {}};
}

std::optional<Move> handleTableReleaseClick(
    const GameState& state, const std::vector<Move>& legal,
    int hitPile, int hitCard, std::uint8_t hitUid,
    int& selectedPile, int& selectedCardIdx, CardAnimController& anim,
    const std::function<void(const std::vector<GameEvent>&)>& onEvents) {
    if (hitPile < 0) {
        selectedPile = -1;
        selectedCardIdx = -1;
        return std::nullopt;
    }
    const auto res = resolvePileClick(state, legal, selectedPile, selectedCardIdx, hitPile, hitCard);
    if (res.kind == ClickOutcome::ApplyMove) return res.move;
    if (res.kind == ClickOutcome::ToggleSelect) {
        updateSelectionToggle(hitPile, hitCard, selectedPile, selectedCardIdx);
        return std::nullopt;
    }
    selectedPile = -1;
    selectedCardIdx = -1;
    anim.triggerWiggle(hitUid);
    emitInvalidNotice(onEvents, hitUid, hitPile);
    return std::nullopt;
}

std::optional<Move> finishDragRelease(
    const GameState& state, const std::vector<Move>& legal,
    const std::vector<std::vector<nuski::gfx::Vec2>>& positions,
    int dragSrcPile, int dragSrcCardIdx, int dstPile,
    CardAnimController& anim, std::vector<std::uint8_t>& dragUids) {
    anim.clearDragOverride();
    dragUids.clear();
    if (auto mv = resolveDropTransfer(state, legal, dragSrcPile, dragSrcCardIdx, dstPile)) {
        return mv;
    }
    anim.triggerWiggle(lookupUid(state, dragSrcPile, dragSrcCardIdx), 0.8f);
    anim.syncFromState(state, positions, false);
    return std::nullopt;
}

struct DragPressState {
    bool pointerDown{false};
    int srcPile{-1};
    int srcCard{-1};
    nuski::gfx::Vec2 startMouse{};
    nuski::gfx::Vec2 lastMouse{};
    nuski::gfx::Vec2 grabOffset{};
};

void updateRightPeek(bool pressed, std::uint8_t uid,
                     const std::array<CardVisual, CardAnimController::kMaxCards>& visuals,
                     bool& peekActive, std::uint8_t& peekUid) noexcept {
    const bool validFaceUp = (uid < 108u) && visuals[uid].present && visuals[uid].displayFaceUp;
    peekActive = pressed & validFaceUp;
    peekUid = peekActive ? uid : 255u;
}

std::optional<Move> processLeftPress(int actCode, int pileIdx, int cardIdx, std::uint8_t uid,
                                     float lx, float ly, float cardW, float cardH,
                                     const std::array<CardVisual, CardAnimController::kMaxCards>& visuals,
                                     DragPressState& outDrag, bool& autoCompleting) noexcept {
    outDrag.pointerDown = (actCode == kNoActionCode);
    outDrag.srcPile = pileIdx;
    outDrag.srcCard = cardIdx;
    outDrag.startMouse = {lx, ly};
    outDrag.lastMouse = {lx, ly};
    outDrag.grabOffset = computeGrabOffset(visuals, uid, lx, ly, cardW, cardH);
    if (actCode == kAutoCompleteCode) {
        autoCompleting = true;
        return std::nullopt;
    }
    if (actCode != kNoActionCode) return Move{Move::Kind::Action, -1, -1, -1, actCode};
    return std::nullopt;
}

std::optional<Move> dispatchReleaseMove(
    bool wasDragging, const GameState& state, const std::vector<Move>& legal,
    const std::vector<std::vector<nuski::gfx::Vec2>>& positions,
    int dragSrcPile, int dragSrcCardIdx, int dropPile,
    int hitPile, int hitCard, std::uint8_t hitUid,
    int& selectedPile, int& selectedCardIdx,
    CardAnimController& anim, std::vector<std::uint8_t>& dragUids,
    const std::function<void(const std::vector<GameEvent>&)>& onEvents) {
    if (wasDragging) {
        return finishDragRelease(state, legal, positions, dragSrcPile, dragSrcCardIdx,
                                 dropPile, anim, dragUids);
    }
    return handleTableReleaseClick(state, legal, hitPile, hitCard, hitUid,
                                   selectedPile, selectedCardIdx, anim, onEvents);
}

bool tryBeginDragStack(const GameState& s, const std::vector<Move>& legal,
                       int srcPile, int srcCardIdx, std::vector<std::uint8_t>& outUids) {
    const auto& pile = s.piles[static_cast<std::size_t>(srcPile)];
    const auto transfers = collectTransfersFrom(legal, srcPile, srcCardIdx,
                                                static_cast<int>(pile.cards.size()));
    if (transfers.empty()) return false;
    outUids.clear();
    for (std::size_t i = static_cast<std::size_t>(srcCardIdx); i < pile.cards.size(); ++i) {
        outUids.push_back(pile.cards[i].uid());
    }
    return !outUids.empty();
}

void setHoveredUid(std::array<CardVisual, CardAnimController::kMaxCards>& visuals,
                   std::uint8_t uid) noexcept {
    for (auto& v : visuals) v.isHovered = (v.present && v.card.uid() == uid);
}

std::array<bool, 64> buildPlayablePileMask(bool guided, const std::vector<int>& indices) noexcept {
    std::array<bool, 64> mask{};
    if (!guided) return mask;
    for (int idx : indices) {
        if (idx >= 0 && idx < 64) mask[static_cast<std::size_t>(idx)] = true;
    }
    return mask;
}

void paintOnePileSlot(nuski::gfx::Painter& p, nuski::ui::UiContext& c, GameId gameId,
                      const Pile& pile, nuski::gfx::RectF slotBox,
                      const std::array<std::optional<nuski::gfx::AtlasRegion>, 5>& slotRegions,
                      bool playableEmpty, float pulsePhase) {
    const std::uint8_t variant = slotVariantForPile(gameId, pile);
    if (pile.cards.empty() && slotRegions[variant]) {
        nuski::gfx::SpriteOptions opts{};
        opts.tint = {255, 255, 255, 215};
        opts.flags = nuski::gfx::Bilinear;
        opts.cornerRadius = 8.0f * c.scale;
        p.drawSpriteEx(c.physical(slotBox), *slotRegions[variant], opts);
    }
    if (playableEmpty && pile.cards.empty()) {
        const auto pulseAlpha = static_cast<std::uint8_t>(140.0f + 55.0f * std::sin(pulsePhase));
        p.strokeDashedRoundedRect(c.physical(expandRect(slotBox, 2.0f)),
                                  nuski::gfx::CornerRadii::uniform(9.0f * c.scale),
                                  nuski::Color{242, 212, 116, pulseAlpha},
                                  2.0f * c.scale, 7.0f * c.scale, 5.0f * c.scale);
    }
    if (shouldShowPileLabel(gameId, pile)) {
        c.text(p, {slotBox.x - 14.0f, slotBox.y - 16.0f, slotBox.width + 28.0f, 14.0f},
               pile.label, {236, 240, 236, 200}, 10.5f, true, true, 600);
    }
}

float computeCardEffectiveElev(const CardVisual& v) noexcept {
    if (v.isDragged || v.posElapsed < 0.0) return std::clamp(v.curElev, 0.0f, 1.0f);
    const auto dst = v.pos.target();
    const float dist = std::hypot(v.curX - dst.x, v.curY - dst.y);
    return std::clamp(v.curElev + std::min(0.55f, dist / 160.0f), 0.0f, 1.0f);
}

bool isCardInSelectedStack(const CardVisual& v, int selPile, int selCardIdx) noexcept {
    if (selPile < 0 || selCardIdx < 0) return false;
    return v.pileIndex == selPile && v.indexInPile >= selCardIdx;
}

void paintHoverDestinationTips(nuski::gfx::Painter& p, nuski::ui::UiContext& c,
                               const GameState& s, const std::vector<TargetTip>& tips,
                               const std::vector<nuski::gfx::RectF>& pileBounds,
                               const std::vector<std::vector<nuski::gfx::Vec2>>& pilePos,
                               float cardW, float cardH, nuski::gfx::RectF bounds) {
    for (const auto& tip : tips) {
        if (tip.pileIndex < 0 || tip.pileIndex >= static_cast<int>(pileBounds.size())) continue;
        const auto idx = static_cast<std::size_t>(tip.pileIndex);
        const auto winSlot = shiftRect(pileLandingRect(s.piles[idx], pileBounds[idx],
                                                       pilePos[idx], cardW, cardH),
                                       bounds.x, bounds.y);
        p.strokeDashedRoundedRect(c.physical(expandRect(winSlot, 3.0f)),
                                  nuski::gfx::CornerRadii::uniform(10.0f * c.scale),
                                  nuski::Color{132, 242, 168, 240},
                                  2.2f * c.scale, 8.0f * c.scale, 5.0f * c.scale);
        drawCalloutPill(p, c, winSlot.x + winSlot.width * 0.5f, winSlot.y - 23.0f,
                        tip.shortWhy, {20, 44, 32, 238}, {182, 250, 204, 255},
                        {116, 224, 152, 220}, bounds.x, bounds.right());
    }
}

void paintHintCalloutCard(nuski::gfx::Painter& p, nuski::ui::UiContext& c,
                          const ExplainedHint& hint, float bottomReserve, nuski::gfx::RectF bounds) {
    const float cardW = std::min(bounds.width - 28.0f, 540.0f);
    const nuski::gfx::RectF box{bounds.x + (bounds.width - cardW) * 0.5f,
                                bounds.bottom() - bottomReserve - 54.0f, cardW, 50.0f};
    c.shadow(p, box, 6.0f, nuski::ui::Elevation::Menu);
    c.surface(p, box, {250, 245, 224, 246}, 6.0f, {168, 128, 34, 240}, 1.5f);
    c.text(p, {box.x + 12.0f, box.y + 5.0f, box.width - 24.0f, 18.0f},
           "SUPERVISOR HINT: " + hint.headline, {84, 52, 8, 255}, 12.0f, false, true, 700);
    c.text(p, {box.x + 12.0f, box.y + 24.0f, box.width - 24.0f, 20.0f},
           hint.explanation, {44, 42, 36, 245}, 11.5f, false, true, 500);
}

} // namespace

CardTableWidget::CardTableWidget()
    : Widget(nuski::ui::SemanticRole::Panel, "Card Table") {
    semanticId = "bc98.card_table";
    accessibleName = "Card Procedure Table";
    states.focusable = true;
    focusPolicy = nuski::ui::FocusPolicy::PointerAndKeyboard;
    focusVisual = nuski::ui::FocusVisual::Never;
    flexGrow = 1.0f;
}

void CardTableWidget::setStyles(BackStyle back, FaceStyle face, FeltStyle felt) {
    if (backStyle_ == back && faceStyle_ == face && feltStyle_ == felt) return;
    backStyle_ = back;
    faceStyle_ = face;
    feltStyle_ = felt;
    bakedStyleKey_ = 0;
    requestFrame();
    if (onRequestFrame) onRequestFrame();
}

void CardTableWidget::setGuidedMode(bool enabled) {
    guidedMode_ = enabled;
    recomputeGuidance();
    requestFrame();
    if (onRequestFrame) onRequestFrame();
}

void CardTableWidget::setReducedMotion(bool reduced) {
    anim_.setReducedMotion(reduced);
    requestFrame();
    if (onRequestFrame) onRequestFrame();
}

void CardTableWidget::syncState(const std::vector<GameEvent>& events, bool instant) {
    if (engine_ == nullptr) return;
    const auto& s = engine_->state();
    const bool sawVictory = scanSyncEvents(events, anim_);

    if (s.outcome != GameOutcome::Won) {
        anim_.stopVictoryCascade();
        autoCompleting_ = false;
    }

    selectedPile_ = -1;
    selectedCardIdx_ = -1;
    hoverActionCode_ = kNoActionCode;
    peekActive_ = false;
    peekUid_ = 255u;
    computeLayout();
    anim_.syncFromState(s, pileCardPositions_, instant || lastLayoutW_ <= 1.0f);
    legalMoves_ = engine_->legalMoves();
    recomputeGuidance();

    const bool startCascade = sawVictory || (s.outcome == GameOutcome::Won && !anim_.cascadeActive());
    if (startCascade) {
        anim_.startVictoryCascade(s, effectiveW(bounds), effectiveH(bounds), cardW_, cardH_);
        autoCompleting_ = false;
    }

    requestFrame();
    if (onRequestFrame) onRequestFrame();
}

void CardTableWidget::triggerHint() {
    if (engine_ == nullptr) return;
    const auto hintMove = engine_->hint();
    guidance_.activeHint = explainHint(engine_->state(), hintMove);
    for (auto& v : anim_.visuals()) v.isHinted = false;

    if (guidance_.activeHint.has_value()) {
        const Move& m = guidance_.activeHint->move;
        const std::uint8_t uid = lookupUid(engine_->state(), m.srcPile, m.cardIndex);
        if (uid < 108u) anim_.triggerHintPulse(uid);
        if (onGameEvents) {
            onGameEvents({{GameEventKind::HintShown, uid, m.srcPile, m.dstPile, 0.5f, 0,
                           guidance_.activeHint->headline}});
        }
    }
    requestFrame();
    if (onRequestFrame) onRequestFrame();
}

void CardTableWidget::clearHint() {
    guidance_.activeHint.reset();
    for (auto& v : anim_.visuals()) v.isHinted = false;
    requestFrame();
}

void CardTableWidget::triggerVictoryStampDemo() {
    const GameState dummy{};
    const GameState& s = (engine_ != nullptr) ? engine_->state() : dummy;
    const float w = effectiveW(bounds);
    const float h = effectiveH(bounds);
    anim_.startVictoryCascade(s, w, h, cardW_, cardH_);
    if (!anim_.reducedMotion()) {
        for (int i = 0; i < 28; ++i) anim_.tick(0.04, w, h, cardW_, cardH_, nullptr);
    }
    requestFrame();
    if (onRequestFrame) onRequestFrame();
}

bool CardTableWidget::tick(double dtSeconds) {
    const double dt = std::clamp(dtSeconds, 0.0, 0.1);
    clockSeconds_ += dt;

    std::vector<float> bounces;
    const bool animating = anim_.tick(dt, effectiveW(bounds), effectiveH(bounds), cardW_, cardH_, &bounces);
    emitBounces(onCascadeBounce, bounces);

    const PacedMode mode = activePacedMode(engine_, autoCompleting_);
    if (mode == PacedMode::Idle) {
        autoCompleting_ = false;
        aiTimer_ = 0.0;
        return animating;
    }

    const bool isAi = (mode == PacedMode::AiTurn);
    double& timer = isAi ? aiTimer_ : autoCompleteTimer_;
    const double baseDelay = isAi ? kAiStepDelay : kAutoCompleteDelay;
    const double threshold = anim_.reducedMotion() ? (baseDelay * 0.18) : baseDelay;
    std::vector<GameEvent> ev;
    if (stepEnginePaced(*engine_, isAi, dt, threshold, timer, ev)) {
        syncState(ev, false);
        if (onGameEvents) onGameEvents(ev);
        if (onStateChanged) onStateChanged();
    }
    return true;
}

nuski::gfx::SizeF CardTableWidget::measure(float availW, float availH) {
    const float w = std::isfinite(availW) && availW > 0.0f ? availW : 960.0f;
    const float h = std::isfinite(availH) && availH > 0.0f ? availH : 640.0f;
    return sized({w, h});
}

void CardTableWidget::arrange(nuski::gfx::RectF box) {
    setBounds(box);
    if (std::abs(box.width - lastLayoutW_) > 0.5f || std::abs(box.height - lastLayoutH_) > 0.5f) {
        const bool firstRealLayout = (lastLayoutW_ <= 1.0f);
        lastLayoutW_ = box.width;
        lastLayoutH_ = box.height;
        computeLayout();
        if (engine_ != nullptr) {
            anim_.syncFromState(engine_->state(), pileCardPositions_, firstRealLayout);
            recomputeGuidance();
        }
    }
}

void CardTableWidget::paint(nuski::gfx::Painter& p, nuski::ui::UiContext& c) {
    if (bounds.empty()) return;
    ensureAtlasSprites(c);
    p.setSpriteAtlas(&c.sprites.atlas);
    p.pushClip(c.physical(bounds));

    paintFeltAndVignette(p, c);
    paintGuidanceBanner(p, c);
    paintSeatHeaders(p, c);
    paintPileSlots(p, c);
    paintCribbageBoard(p, c);
    paintCards(p, c);
    paintHoverTargetsAndHint(p, c);
    paintActionButtons(p, c);
    paintVictoryCascadeAndStamp(p, c);

    p.popClip();
}

bool CardTableWidget::onPointer(const nuski::window::PointerButtonEvent& e, nuski::ui::UiContext& c) {
    if (engine_ == nullptr) return false;
    c.focus(this, nuski::ui::FocusReason::Pointer);
    const float lx = e.x - bounds.x;
    const float ly = e.y - bounds.y;
    const auto hit = hitTestCard(lx, ly);

    if (e.button == nuski::window::MouseButton::Right) {
        updateRightPeek(e.pressed, hit.cardUid, anim_.visuals(), peekActive_, peekUid_);
        requestFrame();
        return true;
    }
    if (e.button != nuski::window::MouseButton::Left) return false;

    if (e.pressed) {
        clearHint();
        DragPressState ps{};
        const auto mv = processLeftPress(hitTestActionButton(lx, ly), hit.pileIndex, hit.cardIndex,
                                         hit.cardUid, lx, ly, cardW_, cardH_, anim_.visuals(),
                                         ps, autoCompleting_);
        pointerDown_ = ps.pointerDown;
        dragging_ = false;
        dragSrcPile_ = ps.srcPile;
        dragSrcCardIdx_ = ps.srcCard;
        dragStartMouse_ = ps.startMouse;
        dragLastMouse_ = ps.lastMouse;
        dragGrabOffset_ = ps.grabOffset;
        dragUids_.clear();
        requestFrame();
        if (mv) return tryApplyMove(*mv);
        return true;
    }

    const bool wasDragging = dragging_;
    pointerDown_ = false;
    dragging_ = false;
    const bool isDbl = (!wasDragging) &
                       checkDoubleClick(e.clickCount, hit.pileIndex, hit.cardIndex, lastClickPile_,
                                        lastClickCardIdx_, clockSeconds_, lastClickTime_);
    if (isDbl && tryDoubleClickAutoMove(hit.pileIndex, hit.cardIndex)) {
        lastClickPile_ = -1;
        return true;
    }
    if (auto pending = dispatchReleaseMove(wasDragging, engine_->state(), legalMoves_,
                                           pileCardPositions_, dragSrcPile_, dragSrcCardIdx_,
                                           hitTestDropPile(lx, ly), hit.pileIndex, hit.cardIndex,
                                           hit.cardUid, selectedPile_, selectedCardIdx_,
                                           anim_, dragUids_, onGameEvents)) {
        return tryApplyMove(*pending);
    }

    recomputeGuidance();
    requestFrame();
    if (onRequestFrame) onRequestFrame();
    return true;
}

bool CardTableWidget::onMove(const nuski::window::PointerMoveEvent& e, nuski::ui::UiContext&) {
    if (engine_ == nullptr) return false;
    const float lx = e.x - bounds.x;
    const float ly = e.y - bounds.y;

    const bool canDrag = pointerDown_ & (dragSrcPile_ >= 0) & (dragSrcCardIdx_ >= 0);
    if (canDrag && !dragging_ && std::hypot(lx - dragStartMouse_.x, ly - dragStartMouse_.y) >= kDragThresholdPx) {
        dragging_ = tryBeginDragStack(engine_->state(), legalMoves_, dragSrcPile_, dragSrcCardIdx_, dragUids_);
        if (dragging_) recomputeGuidance();
    }
    if (dragging_) {
        const float vx = (lx - dragLastMouse_.x) * 60.0f;
        dragLastMouse_ = {lx, ly};
        const auto& basePos = pileCardPositions_[static_cast<std::size_t>(dragSrcPile_)];
        anim_.setDragOverride(dragUids_,
                              buildDraggedStackPositions(basePos, dragSrcCardIdx_, dragUids_.size(),
                                                         lx, ly, dragGrabOffset_),
                              vx);
        requestFrame();
        if (onRequestFrame) onRequestFrame();
        return true;
    }

    const int nextAct = hitTestActionButton(lx, ly);
    const auto hit = hitTestCard(lx, ly);
    if ((nextAct != hoverActionCode_) | (hit.pileIndex != hoverPile_) | (hit.cardIndex != hoverCardIdx_)) {
        hoverActionCode_ = nextAct;
        hoverPile_ = hit.pileIndex;
        hoverCardIdx_ = hit.cardIndex;
        setHoveredUid(anim_.visuals(), hit.cardUid);
        recomputeGuidance();
        requestFrame();
        if (onRequestFrame) onRequestFrame();
    }
    return false;
}

bool CardTableWidget::onKey(const nuski::window::KeyEvent& e, nuski::ui::UiContext&) {
    if (!e.pressed | (engine_ == nullptr)) return false;
    if ((e.key == nuski::window::Key::H) & ((e.mods & nuski::window::ModCtrl) == 0u)) {
        triggerHint();
        return true;
    }
    if (e.key == nuski::window::Key::Escape) {
        selectedPile_ = -1;
        selectedCardIdx_ = -1;
        clearHint();
        recomputeGuidance();
        return true;
    }
    const bool confirmKey = (e.key == nuski::window::Key::Space) | (e.key == nuski::window::Key::Return);
    if (!confirmKey) return false;
    if (engine_->canAutoComplete() & !autoCompleting_) {
        autoCompleting_ = true;
        autoCompleteTimer_ = kAutoCompleteDelay;
        if (onRequestFrame) onRequestFrame();
        return true;
    }
    const auto mv = findPrimaryKeyMove(engine_->state(), legalMoves_);
    return mv.has_value() ? tryApplyMove(*mv) : false;
}

void CardTableWidget::ensureAtlasSprites(nuski::ui::UiContext& c) {
    const std::uint64_t key = packStyleKey(backStyle_, faceStyle_, feltStyle_);
    if (bakedStyleKey_ != key) {
        feltRegion_.reset();
        backRegion_.reset();
        for (auto& r : faceRegions_) r.reset();
        bakedStyleKey_ = key;
    }

    ensureCachedRegion(c, feltRegion_, "bc98:felt:" + std::to_string(static_cast<int>(feltStyle_)),
                       bakeFeltAdapter, static_cast<std::uint8_t>(feltStyle_));
    ensureCachedRegion(c, backRegion_, "bc98:back:" + std::to_string(static_cast<int>(backStyle_)),
                       bakeBackAdapter, static_cast<std::uint8_t>(backStyle_));
    for (std::uint8_t v = 0; v < 5u; ++v) {
        ensureCachedRegion(c, slotRegions_[v], "bc98:slot:" + std::to_string(v), bakeEmptySlot, v);
    }

    for (const auto& v : anim_.visuals()) {
        if (v.present && v.displayFaceUp) ensureCachedFace(c, faceRegions_, v.card, faceStyle_);
    }
    for (const auto& st : anim_.trailStamps()) ensureCachedFace(c, faceRegions_, st.card, faceStyle_);
    for (const auto& cc : anim_.cascadeCards()) ensureCachedFace(c, faceRegions_, cc.card, faceStyle_);
}

void CardTableWidget::computeLayout() {
    computeCardDimensions(cardW_, cardH_);
    const float w = effectiveW(bounds);
    const float h = effectiveH(bounds);
    float playTop = 0.0f;
    float playH = 0.0f;
    computePlayVertical(engine_, autoCompleting_, w, h, playTop, playH);

    pileCardPositions_.clear();
    pileBounds_.clear();
    actionRects_.clear();
    if (engine_ == nullptr) return;

    const auto& s = engine_->state();
    pileCardPositions_.reserve(s.piles.size());
    pileBounds_.reserve(s.piles.size());

    for (const auto& pile : s.piles) {
        const auto origin = pileOrigin(pile, cardW_, cardH_);
        auto pos = dispatchPileFanLayout(s, pile, origin, w, playTop, playH, cardW_, cardH_);
        pileBounds_.push_back(buildPileBounds(pile, origin, pos, cardW_, cardH_));
        pileCardPositions_.push_back(std::move(pos));
    }

    const auto buttons = gatherActionButtons(engine_, autoCompleting_);
    if (buttons.empty()) return;

    const float maxRowW = std::max(120.0f, w - 16.0f);
    const auto rows = packActionRows(buttons, maxRowW);
    const float totalH = static_cast<float>(rows.size()) * kActionBtnH +
                         static_cast<float>(rows.size() - 1u) * kActionGapY;
    const float baseTopY = h - kActionBottomPad - totalH;

    for (std::size_t r = 0; r < rows.size(); ++r) {
        float curX = std::max(8.0f, (w - rows[r].width) * 0.5f);
        const float y = baseTopY + static_cast<float>(r) * (kActionBtnH + kActionGapY);
        for (std::size_t k = 0; k < rows[r].count; ++k) {
            const auto& b = buttons[rows[r].first + k];
            const float bw = actionButtonWidth(b.label, maxRowW);
            actionRects_.push_back({b.code, {curX, y, bw, kActionBtnH}, b.label, b.enabled, b.primary});
            curX += bw + kActionGapX;
        }
    }
}

void CardTableWidget::computeCardDimensions(float& outW, float& outH) const noexcept {
    const float w = effectiveW(bounds);
    const float h = effectiveH(bounds);
    const GameId id = (engine_ != nullptr) ? engine_->state().id : GameId::KlondikeDraw1;
    const float maxByW = isTenColumnGame(id) ? (w * 0.074f)
                         : (id == GameId::Pyramid || id == GameId::TriPeaks) ? (w * 0.076f)
                                                                             : (w * 0.081f);
    const float maxByH = (id == GameId::Pyramid) ? ((h * 0.146f) / 1.4f) : ((h * 0.156f) / 1.4f);
    outW = std::round(std::clamp(std::min(maxByW, maxByH), 44.0f, 114.0f));
    outH = std::round(outW * 1.4f);
}

nuski::gfx::Vec2 CardTableWidget::pileOrigin(const Pile& pile, float cardW, float cardH) const noexcept {
    const float w = effectiveW(bounds);
    const float h = effectiveH(bounds);
    float playTop = 0.0f;
    float playH = 0.0f;
    computePlayVertical(engine_, autoCompleting_, w, h, playTop, playH);
    const float cx = pile.normX * w;
    const float cy = playTop + pile.normY * playH;
    return {cx - cardW * 0.5f, cy - cardH * 0.5f};
}

CardTableWidget::HitResult CardTableWidget::hitTestCard(float x, float y) const {
    if (const CardVisual* v = topCardAtPoint(anim_.visuals(), x, y, cardW_, cardH_)) {
        return {v->pileIndex, v->indexInPile, v->card.uid()};
    }
    if (engine_ == nullptr) return {};
    const int p = findEmptyPileAtPoint(engine_->state(), pileBounds_, x, y);
    return p >= 0 ? HitResult{p, -1, 255u} : HitResult{};
}

int CardTableWidget::hitTestDropPile(float x, float y) const {
    if (engine_ == nullptr) return -1;
    int bestPile = -1;
    float bestDist = 1.0e9f;
    const nuski::gfx::RectF dropCard{x - cardW_ * 0.45f, y - cardH_ * 0.45f, cardW_ * 0.9f, cardH_ * 0.9f};
    for (std::size_t p = 0; p < pileBounds_.size(); ++p) {
        if (static_cast<int>(p) == dragSrcPile_) continue;
        const auto& pile = engine_->state().piles[p];
        if (pile.role == PileRole::ScatterFloor) continue;
        const auto target = expandRect(pileBounds_[p], 12.0f);
        if (target.intersected(dropCard).empty()) continue;
        const float cx = pileBounds_[p].x + pileBounds_[p].width * 0.5f;
        const float cy = pileBounds_[p].y + pileBounds_[p].height * 0.5f;
        const float d = std::hypot(x - cx, y - cy);
        if (d < bestDist) {
            bestDist = d;
            bestPile = static_cast<int>(p);
        }
    }
    return bestPile;
}

int CardTableWidget::hitTestActionButton(float x, float y) const {
    for (const auto& ar : actionRects_) {
        if (ar.enabled && nuski::ui::contains(ar.rect, x, y)) return ar.code;
    }
    return kNoActionCode;
}

void CardTableWidget::recomputeGuidance() {
    if (engine_ == nullptr) return;
    int focusPile = hoverPile_;
    int focusCard = hoverCardIdx_;
    if (dragging_ && dragSrcPile_ >= 0) {
        focusPile = dragSrcPile_;
        focusCard = dragSrcCardIdx_;
    } else if (selectedPile_ >= 0) {
        focusPile = selectedPile_;
        focusCard = selectedCardIdx_;
    }

    const auto prevHint = guidance_.activeHint;
    guidance_ = computeGuidance(engine_->state(), legalMoves_, focusPile, focusCard);
    guidance_.activeHint = prevHint;

    std::array<bool, 108> playable{};
    for (std::uint8_t uid : guidance_.playableCardUids) {
        if (uid < 108u) playable[uid] = true;
    }
    for (std::size_t uid = 0; uid < 108u; ++uid) {
        anim_.visuals()[uid].isPlayable = guidedMode_ && playable[uid];
    }
}

bool CardTableWidget::tryApplyMove(const Move& m) {
    if (engine_ == nullptr) return false;
    clearHint();
    std::vector<GameEvent> events;
    const bool ok = engine_->applyMove(m, events);
    syncState(events, false);
    if (onGameEvents && !events.empty()) onGameEvents(events);
    if (ok && onStateChanged) onStateChanged();
    return ok;
}

bool CardTableWidget::tryDoubleClickAutoMove(int pileIdx, int cardIdx) {
    if (engine_ == nullptr || pileIdx < 0 || cardIdx < 0) return false;
    const auto& s = engine_->state();
    const int pileSize = static_cast<int>(s.piles[static_cast<std::size_t>(pileIdx)].cards.size());
    const auto transfers = collectTransfersFrom(legalMoves_, pileIdx, cardIdx, pileSize);
    for (PileRole prefRole : {PileRole::Foundation, PileRole::FreeCell}) {
        for (const auto& m : transfers) {
            if (m.dstPile >= 0 && s.piles[static_cast<std::size_t>(m.dstPile)].role == prefRole) {
                return tryApplyMove(m);
            }
        }
    }
    return !transfers.empty() ? tryApplyMove(transfers.front()) : false;
}

void CardTableWidget::paintFeltAndVignette(nuski::gfx::Painter& p, nuski::ui::UiContext& c) {
    const auto phys = c.physical(bounds);
    if (feltRegion_) {
        nuski::gfx::SpriteOptions opts{};
        opts.tint = {255, 255, 255, 255};
        opts.flags = static_cast<std::uint16_t>(nuski::gfx::Bilinear | nuski::gfx::TileRepeat);
        opts.tileWidth = static_cast<float>(CardMetrics::kFeltTileSize) * c.scale;
        opts.tileHeight = static_cast<float>(CardMetrics::kFeltTileSize) * c.scale;
        p.drawSpriteEx(phys, *feltRegion_, opts);
    } else {
        p.fillRoundedRect(phys, {}, {34, 96, 58, 255});
    }

    const nuski::gfx::RectF warmPool{
        phys.x + phys.width * 0.22f, phys.y + phys.height * 0.14f,
        phys.width * 0.56f, phys.height * 0.50f};
    p.drawShadow(warmPool, nuski::gfx::CornerRadii::uniform(96.0f * c.scale),
                 {0.0f, 0.0f}, 76.0f * c.scale, {255, 250, 226, 22});
    p.fillVerticalGradient({phys.x, phys.y, phys.width, phys.height * 0.13f},
                           {}, {0, 0, 0, 46}, {0, 0, 0, 0});
    p.fillVerticalGradient({phys.x, phys.bottom() - phys.height * 0.18f, phys.width, phys.height * 0.18f},
                           {}, {0, 0, 0, 0}, {0, 0, 0, 58});
    p.strokeRoundedRect(phys, {}, 1.0f * c.scale, {0, 0, 0, 76});
}

void CardTableWidget::paintGuidanceBanner(nuski::gfx::Painter& p, nuski::ui::UiContext& c) {
    const nuski::gfx::RectF strip{bounds.x + 6.0f, bounds.y + 4.0f, bounds.width - 12.0f, kBannerHeight - 4.0f};
    c.surface(p, strip, {236, 233, 220, 232}, 3.0f, {58, 66, 72, 195}, 1.0f);

    const nuski::gfx::RectF badge{strip.x + 5.0f, strip.y + 5.0f, 42.0f, strip.height - 10.0f};
    c.surface(p, badge, {30, 58, 96, 245}, 2.0f);
    c.text(p, badge, "SOP", {245, 242, 232, 255}, 10.5f, true, false, 700);

    const float remW = guidance_.ruleReminder.empty()
                           ? 0.0f
                           : std::min(strip.width * 0.44f, c.width(guidance_.ruleReminder, 11.5f, 500) + 16.0f);
    const float dirX = badge.right() + 8.0f;
    const float dirW = std::max(80.0f, strip.right() - remW - dirX - 10.0f);
    c.text(p, {dirX, strip.y + 2.0f, dirW, strip.height - 4.0f},
           guidance_.activeDirective, {20, 28, 36, 255}, 12.5f, false, true, 700);

    if (remW > 0.0f) {
        c.text(p, {strip.right() - remW - 6.0f, strip.y + 2.0f, remW, strip.height - 4.0f},
               guidance_.ruleReminder, {72, 82, 92, 255}, 11.5f, false, true, 500);
    }
}

void CardTableWidget::paintPileSlots(nuski::gfx::Painter& p, nuski::ui::UiContext& c) {
    if (engine_ == nullptr) return;
    const auto& s = engine_->state();
    const auto playablePiles = buildPlayablePileMask(guidedMode_, guidance_.playablePileIndices);
    const std::size_t count = std::min(s.piles.size(), pileBounds_.size());

    for (std::size_t i = 0; i < count; ++i) {
        const auto& pile = s.piles[i];
        if (!shouldPaintEmptySlot(pile)) continue;
        const auto origin = pileOrigin(pile, cardW_, cardH_);
        const nuski::gfx::RectF slotBox{bounds.x + origin.x, bounds.y + origin.y, cardW_, cardH_};
        const bool playable = (i < 64u) && playablePiles[i];
        paintOnePileSlot(p, c, s.id, pile, slotBox, slotRegions_, playable, anim_.pulsePhase());
    }
}

void CardTableWidget::paintCribbageBoard(nuski::gfx::Painter& p, nuski::ui::UiContext& c) {
    if (engine_ == nullptr || !engine_->state().cribbage.visible) return;
    const auto& cb = engine_->state().cribbage;
    const nuski::gfx::RectF board{bounds.right() - 252.0f, bounds.y + kBannerHeight + 10.0f, 240.0f, 124.0f};

    c.shadow(p, board, 6.0f, nuski::ui::Elevation::Raised);
    c.surface(p, board, {92, 62, 38, 248}, 6.0f, {42, 26, 14, 255}, 1.5f);
    c.surface(p, nuski::ui::inset(board, 5.0f, 5.0f), {112, 78, 48, 255}, 4.0f, {168, 134, 92, 160}, 1.0f);

    c.text(p, {board.x + 10.0f, board.y + 8.0f, 148.0f, 15.0f},
           "FORM CB-121 PEG LEDGER", {244, 232, 206, 245}, 10.5f, false, false, 700);
    const std::string cnt = "CNT " + std::to_string(cb.runningCount) + "/31";
    const nuski::gfx::RectF lcd{board.right() - 78.0f, board.y + 7.0f, 68.0f, 18.0f};
    c.surface(p, lcd, {28, 38, 30, 250}, 2.0f, {164, 146, 108, 180}, 1.0f);
    c.text(p, lcd, cnt, {168, 238, 174, 255}, 10.5f, true, false, 700);

    const std::string scoreLine = "You: " + std::to_string(cb.playerScore) +
                                  "/121   Brenda: " + std::to_string(cb.aiScore) + "/121";
    c.text(p, {board.x + 10.0f, board.y + 28.0f, board.width - 20.0f, 15.0f},
           scoreLine, {236, 224, 198, 235}, 11.0f, false, true, 600);

    for (int s = 1; s <= 120; ++s) {
        const auto hp = cribbageHolePos(board, s, true);
        const auto ha = cribbageHolePos(board, s, false);
        c.fill(p, {hp.x - 1.0f, hp.y - 1.0f, 2.0f, 2.0f}, {32, 18, 10, 220}, 1.0f);
        c.fill(p, {ha.x - 1.0f, ha.y - 1.0f, 2.0f, 2.0f}, {32, 18, 10, 220}, 1.0f);
    }
    const auto fin = cribbageHolePos(board, 121, true);
    c.fill(p, {fin.x - 2.5f, fin.y - 2.5f, 5.0f, 5.0f}, {228, 198, 112, 240}, 2.5f);

    drawPegPin(p, c, cribbageHolePos(board, cb.playerPrev, true), {186, 52, 52, 235}, false);
    drawPegPin(p, c, cribbageHolePos(board, cb.playerScore, true), {238, 76, 72, 255}, true);
    drawPegPin(p, c, cribbageHolePos(board, cb.aiPrev, false), {56, 126, 178, 235}, false);
    drawPegPin(p, c, cribbageHolePos(board, cb.aiScore, false), {88, 178, 242, 255}, true);
}

void CardTableWidget::paintCards(nuski::gfx::Painter& p, nuski::ui::UiContext& c) {
    std::vector<const CardVisual*> ordered;
    ordered.reserve(CardAnimController::kMaxCards);
    for (const auto& v : anim_.visuals()) {
        if (v.present) ordered.push_back(&v);
    }
    const std::uint8_t activePeek = peekActive_ ? peekUid_ : 255u;
    std::sort(ordered.begin(), ordered.end(), [activePeek](const CardVisual* a, const CardVisual* b) {
        return effectiveZOrder(*a, activePeek) < effectiveZOrder(*b, activePeek);
    });
    for (const CardVisual* v : ordered) {
        paintSingleCard(p, c, *v);
    }
}

void CardTableWidget::paintSingleCard(nuski::gfx::Painter& p, nuski::ui::UiContext& c, const CardVisual& v) {
    const float s = c.scale;
    const bool peekThis = peekActive_ & (peekUid_ == v.card.uid()) & v.displayFaceUp;
    const float elev = std::clamp(computeCardEffectiveElev(v) + (peekThis ? 0.55f : 0.0f), 0.0f, 1.0f);
    const float cx = bounds.x + v.curX + v.curWiggle + cardW_ * 0.5f;
    const float cy = bounds.y + v.curY - v.hoverPop - elev * 4.0f + cardH_ * 0.5f;
    const float drawW = std::max(3.0f, cardW_ * v.scaleX);
    const nuski::gfx::RectF physRect{
        (cx - drawW * 0.5f) * s, (cy - cardH_ * 0.5f) * s, drawW * s, cardH_ * s};
    const auto cardRadii = nuski::gfx::CornerRadii::uniform(8.0f * s);

    const nuski::gfx::Vec2 shadowOff{(2.0f + 9.0f * elev) * s, (3.0f + 12.0f * elev) * s};
    const auto shadowAlpha = static_cast<std::uint8_t>(std::clamp(112.0f - 24.0f * elev, 48.0f, 140.0f));
    p.drawShadowRotated(physRect, cardRadii, shadowOff, (3.0f + 9.0f * elev) * s,
                        {0, 0, 0, shadowAlpha}, v.curRot);

    const bool showFace = v.displayFaceUp & (v.card.uid() < 108u);
    const auto& regOpt = showFace ? faceRegions_[v.card.uid()] : backRegion_;
    if (regOpt) {
        const auto ch = static_cast<std::uint8_t>(std::clamp(static_cast<int>(255.0f * (0.86f + 0.14f * v.scaleX)), 0, 255));
        nuski::gfx::SpriteOptions opts{};
        opts.tint = {ch, ch, ch, 255};
        opts.flags = nuski::gfx::Bilinear;
        opts.rotationRadians = v.curRot;
        opts.cornerRadius = 8.0f * s;
        p.drawSpriteEx(physRect, *regOpt, opts);
    }

    p.drawRoundedRectRotated(physRect, cardRadii, {0, 0, 0, 0}, 1.0f * s, {26, 30, 34, 180}, v.curRot);

    const bool stackSel = isCardInSelectedStack(v, selectedPile_, selectedCardIdx_);
    const bool isVp = (engine_ != nullptr) && (engine_->state().id == GameId::VideoPoker);
    paintCardOutlineOverlay(p, c, v, physRect, cx, cy, cardH_, stackSel, isVp,
                            guidedMode_, anim_.pulsePhase());
}

void CardTableWidget::paintHoverTargetsAndHint(nuski::gfx::Painter& p, nuski::ui::UiContext& c) {
    if (engine_ == nullptr) return;
    const auto& s = engine_->state();

    if (guidedMode_ | dragging_ | (selectedPile_ >= 0)) {
        paintHoverDestinationTips(p, c, s, guidance_.hoverTargets, pileBounds_, pileCardPositions_,
                                  cardW_, cardH_, bounds);
    }
    if (!guidance_.activeHint.has_value()) return;

    const auto& hint = *guidance_.activeHint;
    strokeDashedPileHighlight(p, c, s, pileBounds_, pileCardPositions_, hint.move.srcPile,
                              cardW_, cardH_, bounds, {255, 208, 64, 248});
    strokeDashedPileHighlight(p, c, s, pileBounds_, pileCardPositions_, hint.move.dstPile,
                              cardW_, cardH_, bounds, {124, 238, 255, 248});

    for (const auto& ar : actionRects_) {
        if ((hint.move.kind == Move::Kind::Action) & (ar.code == hint.move.actionCode)) {
            p.strokeDashedRoundedRect(c.physical(expandRect(shiftRect(ar.rect, bounds.x, bounds.y), 3.0f)),
                                      nuski::gfx::CornerRadii::uniform(5.0f * c.scale),
                                      nuski::Color{255, 208, 64, 248},
                                      2.4f * c.scale, 7.0f * c.scale, 4.0f * c.scale);
        }
    }
    const float bottomReserve = measureActionBarReserve(engine_, autoCompleting_, effectiveW(bounds));
    paintHintCalloutCard(p, c, hint, bottomReserve, bounds);
}

void CardTableWidget::paintActionButtons(nuski::gfx::Painter& p, nuski::ui::UiContext& c) {
    for (const auto& ar : actionRects_) {
        const auto winRect = shiftRect(ar.rect, bounds.x, bounds.y);
        const bool isHoverBtn = (hoverActionCode_ == ar.code);
        paintWin98Button(p, c, winRect, ar.label, ar.enabled, ar.primary, isHoverBtn, false);
    }
}

void CardTableWidget::paintVictoryCascadeAndStamp(nuski::gfx::Painter& p, nuski::ui::UiContext& c) {
    if (!anim_.cascadeActive()) return;
    const float s = c.scale;
    const auto radii = nuski::gfx::CornerRadii::uniform(8.0f * s);

    for (const auto& st : anim_.trailStamps()) {
        const std::uint8_t uid = st.card.uid();
        if (uid >= 108u || !faceRegions_[uid]) continue;
        const nuski::gfx::RectF phys{
            (bounds.x + st.x) * s, (bounds.y + st.y) * s, cardW_ * s, cardH_ * s};
        nuski::gfx::SpriteOptions opts{};
        opts.tint = {244, 243, 238, 236};
        opts.flags = nuski::gfx::Bilinear;
        opts.rotationRadians = st.rot;
        opts.cornerRadius = 8.0f * s;
        p.drawSpriteEx(phys, *faceRegions_[uid], opts);
        p.drawRoundedRectRotated(phys, radii, {0, 0, 0, 0}, 1.0f * s, {32, 36, 40, 150}, st.rot);
    }

    for (const auto& cc : anim_.cascadeCards()) {
        if (!cc.active) continue;
        const std::uint8_t uid = cc.card.uid();
        if (uid >= 108u || !faceRegions_[uid]) continue;
        const nuski::gfx::RectF phys{
            (bounds.x + cc.x) * s, (bounds.y + cc.y) * s, cardW_ * s, cardH_ * s};
        p.drawShadowRotated(phys, radii, {5.0f * s, 7.0f * s}, 6.0f * s, {0, 0, 0, 110}, cc.rot);
        nuski::gfx::SpriteOptions opts{};
        opts.tint = {255, 255, 255, 255};
        opts.flags = nuski::gfx::Bilinear;
        opts.rotationRadians = cc.rot;
        opts.cornerRadius = 8.0f * s;
        p.drawSpriteEx(phys, *faceRegions_[uid], opts);
        p.drawRoundedRectRotated(phys, radii, {0, 0, 0, 0}, 1.0f * s, {26, 30, 34, 185}, cc.rot);
    }

    paintVictoryRubberStamp(p, c, bounds, anim_.stampProgress());
}

void CardTableWidget::paintSeatHeaders(nuski::gfx::Painter& p, nuski::ui::UiContext& c) {
    if (engine_ == nullptr) return;
    const auto& s = engine_->state();
    if (gameInfo(s.id).seats < 2u) return;

    const float bottomReserve = measureActionBarReserve(engine_, autoCompleting_, effectiveW(bounds));
    std::array<bool, 4> drawn{};
    const std::size_t count = std::min(s.piles.size(), pileBounds_.size());
    for (std::size_t i = 0; i < count; ++i) {
        const auto& pile = s.piles[i];
        if (pile.seat < 0 || pile.seat >= 4 || pile.role == PileRole::TrickCenter) continue;
        if (drawn[static_cast<std::size_t>(pile.seat)]) continue;
        drawn[static_cast<std::size_t>(pile.seat)] = true;
        paintOneSeatBadge(p, c, s, pile, pileBounds_[i], bounds, bottomReserve);
    }
}

} // namespace bc98
