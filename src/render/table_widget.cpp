// SPDX-License-Identifier: GPL-3.0-only
#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wshadow"
#if !defined(__clang__)
#pragma GCC diagnostic ignored "-Woverloaded-virtual"
#endif
#endif
#include "render/table_widget.h"

#include "bc98/bakery.h"
#include "bc98/engine_families.h"
#include "render/print_cache.h"
#include "shell/desktop.h"

#include <nuski/ui/ui_context.h>
#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif

#include <algorithm>
#include <array>
#include <chrono>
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
constexpr int kVictoryDismissCode = -9998;
constexpr int kAutoCompleteCode = -9999;
constexpr float kBannerHeight = 28.0f;
constexpr float kActionBtnH = 30.0f;
constexpr float kActionGapX = 6.0f;
constexpr float kActionGapY = 5.0f;
constexpr float kActionBottomPad = 14.0f;
constexpr double kAiStepDelay = 0.42;
constexpr double kAutoCompleteDelay = 0.075;
constexpr double kDoubleClickWindow = 0.38;
constexpr float kDragThresholdPx = 5.0f;

constexpr nuski::Color kWin98Face{0xD4, 0xD0, 0xC8, 255};
constexpr nuski::Color kWin98Light{0xFF, 0xFF, 0xFF, 255};
constexpr nuski::Color kWin98Shadow{0x80, 0x80, 0x80, 255};
constexpr nuski::Color kWin98DarkShadow{0x40, 0x40, 0x40, 255};
constexpr nuski::Color kWin98Black{0x00, 0x00, 0x00, 255};

constexpr nuski::Color kSlotWellFill{0, 8, 7, 48};
constexpr nuski::Color kSlotInnerRim{242, 250, 233, 91};
constexpr nuski::Color kSlotOuterBorder{4, 17, 13, 145};

float effectiveW(const nuski::gfx::RectF& b) noexcept {
    return b.width > 1.0f ? b.width : 1280.0f;
}

float effectiveH(const nuski::gfx::RectF& b) noexcept {
    return b.height > 1.0f ? b.height : 720.0f;
}

float logicalCardCornerPx(float cardW) noexcept {
    return std::round(.059f * cardW);
}

float physicalCardCornerPx(float cardW, float scale) noexcept {
    return logicalCardCornerPx(cardW) * scale;
}

nuski::gfx::RectF shiftRect(nuski::gfx::RectF r, float dx, float dy) noexcept {
    return {r.x + dx, r.y + dy, r.width, r.height};
}

RgbaImage bakeTableVignette(std::uint8_t) {
    constexpr unsigned kW = 128u;
    constexpr unsigned kH = 72u;
    RgbaImage img;
    img.width = kW;
    img.height = kH;
    img.pixels.assign(kW * kH * 4u, 0u);
    for (unsigned y = 0; y < kH; ++y) {
        const float ny = (static_cast<float>(y) + 0.5f) / static_cast<float>(kH) * 2.0f - 1.0f;
        for (unsigned x = 0; x < kW; ++x) {
            const float nx = (static_cast<float>(x) + 0.5f) / static_cast<float>(kW) * 2.0f - 1.0f;
            const float r2 = std::min(1.5f, nx * nx * 0.82f + (ny + .18f) * (ny + .18f) * 0.95f);
            const float t = std::clamp((r2 - 0.12f) / 1.38f, 0.0f, 1.0f);
            const std::uint8_t alpha = static_cast<std::uint8_t>(std::lround((t + t * t) * 45.f));
            const std::size_t idx = (static_cast<std::size_t>(y) * kW + x) * 4u;
            img.pixels[idx + 3u] = alpha;
        }
    }
    return img;
}

std::uint8_t vignetteStrengthForFelt(FeltStyle felt) noexcept {
    if (felt >= FeltStyle::PacificBlue) return 160u;
    if (felt == FeltStyle::DesktopTeal98 || felt == FeltStyle::DesktopBlueSlate) return 72u;
    return 240u;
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

template <typename StyleEnum>
bool syncStyleTag(std::optional<StyleEnum>& cached, StyleEnum current) noexcept {
    if (cached == current) return false;
    cached = current;
    return true;
}

bool regionValid(const nuski::ui::UiContext& c,
                 const std::optional<nuski::gfx::AtlasRegion>& reg) noexcept {
    if (!reg || !c.sprites.atlas.valid(*reg)) return false;
    c.sprites.atlas.touchPage(reg->page);
    return true;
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

bool isTenColumnGame(GameId id) noexcept {
    return id == GameId::Spider1Suit || id == GameId::Spider2Suit ||
           id == GameId::Spider4Suit || id == GameId::FortyThieves;
}

bool isKingOnlyTableauGame(GameId id) noexcept {
    return id == GameId::KlondikeDraw1 || id == GameId::KlondikeDraw3 || id == GameId::Yukon;
}

std::uint8_t slotVariantForPile(GameId id, const Pile& pile) noexcept {
    if (pile.role == PileRole::Foundation) {
        if (isTenColumnGame(id) && id != GameId::FortyThieves) return 4u;
        if (isKingOnlyTableauGame(id) || id == GameId::FreeCell || id == GameId::FortyThieves) return 1u;
    }
    if (pile.role == PileRole::FreeCell || pile.role == PileRole::Crib) return 2u;
    if (pile.role == PileRole::Stock) return 3u;
    if (pile.role == PileRole::Tableau && isKingOnlyTableauGame(id)) return 4u;
    return 0u;
}

bool isHandRole(PileRole role) noexcept {
    return role == PileRole::HandNorth || role == PileRole::HandWest ||
           role == PileRole::HandEast || role == PileRole::HandSouth;
}

bool shouldPaintEmptySlot(GameId id, const Pile& pile) noexcept {
    if (pile.role == PileRole::ScatterFloor || isHandRole(pile.role)) return false;
    if (pile.fan == PileFan::Pyramid && pile.cards.empty()) return false;
    if (pile.role == PileRole::TrickCenter && pile.cards.empty()) {
        if (id == GameId::Durak || pile.seat >= 0) return false;
    }
    return true;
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
    if (engine->canAutoComplete() && s.outcome == GameOutcome::InProgress) {
        const char* label = autoCompleting ? "Stop [Esc]" : "Auto-Complete [Space]";
        buttons.push_back({"auto_complete", label, kAutoCompleteCode, true, true});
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
    if (buttons.empty()) return 18.0f;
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
        const float lift = static_cast<float>(2u * std::min<std::size_t>(i / 7u, 3u));
        out[i] = {origin.x, origin.y - lift};
    }
    return out;
}

std::vector<nuski::gfx::Vec2> layoutDownPile(const Pile& pile, nuski::gfx::Vec2 origin,
                                             float playTop, float playH, float cardH) {
    std::vector<nuski::gfx::Vec2> out;
    const std::size_t n = pile.cards.size();
    out.reserve(n);
    if (n == 0) return out;

    const float room = std::max(0.f, playTop + playH - cardH - origin.y - 6.f);
    const auto up = std::count_if(pile.cards.begin(), pile.cards.end() - 1, [](Card c) { return c.faceUp(); });
    const auto down = n - 1 - up;
    // Give exposed ranks and suits priority over the edges of hidden cards.
    const float normal = cardH * .273f;
    const float closed = std::clamp((room - up * normal) / std::max<float>(1.f, down),
                                    cardH * .049f, cardH * .14f);
    const float open = std::clamp((room - closed * down) / std::max<float>(1.f, up), 1.f, normal);
    const float squeeze = std::min(1.f, room / std::max(1.f, open * up + closed * down));
    float y = origin.y;
    for (Card card : pile.cards) {
        out.push_back({origin.x, std::round(y)});
        y += (card.faceUp() ? open : closed) * squeeze;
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
            out[i] = {origin.x, origin.y - lift};
        } else {
            out[i] = {origin.x + static_cast<float>(i - fanStart) * stepX, origin.y};
        }
    }
    return out;
}

float maxHorizontalFanSpan(const Pile& pile, float tableW, float cardW) noexcept {
    if (pile.role == PileRole::HandSouth || pile.role == PileRole::HandNorth) {
        return std::max(cardW, tableW * 0.62f - cardW);
    }
    if (pile.role == PileRole::PlayerHand && pile.normX == .5f)
        return std::max(cardW, tableW * .67f - cardW);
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
    if (pile.role == PileRole::PlayerHand || pile.role == PileRole::DealerHand ||
        pile.role == PileRole::HandSouth) {
        stepX = std::clamp(stepX * 1.34f, .42f * cardW, 1.10f * cardW);
    }
    if (n > 1u) {
        const float maxSpan = maxHorizontalFanSpan(pile, tableW, cardW);
        stepX = std::min(stepX, maxSpan / static_cast<float>(n - 1u));
    }
    if (pile.role == PileRole::HandNorth) stepX = std::min(stepX, .44f * cardW);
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
        const float maxSpan = std::max(cardH * 0.5f, playH * 0.408f - cardH);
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
    // Hover lift and feedback wiggles must not move the hit target.
    const float cx = v.curX + cardW * 0.5f;
    const float cy = v.curY + cardH * 0.5f;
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
        if (ev.kind == GameEventKind::Shuffled && ev.srcPile < 0) anim.reset();
        if (ev.kind == GameEventKind::Victory || ev.kind == GameEventKind::StampApproved) {
            sawVictory = true;
        } else if (ev.kind == GameEventKind::InvalidAction && ev.cardUid < 108u) {
            anim.triggerWiggle(ev.cardUid);
        }
    }
    return sawVictory;
}

void drawBevelRaised(nuski::gfx::Painter& p, nuski::ui::UiContext& c, nuski::gfx::RectF box,
                     nuski::Color fillCol = kWin98Face) {
    if (desktop::isDark(c)) {
        c.fill(p,box,fillCol);
        desktop::bevel(p,c,box,false);
        return;
    }
    if (box.width <= 1.0f || box.height <= 1.0f) return;
    c.fill(p, box, fillCol, 0.0f);
    c.fill(p, {box.x, box.y, box.width - 1.0f, 1.0f}, kWin98Light);
    c.fill(p, {box.x, box.y, 1.0f, box.height - 1.0f}, kWin98Light);
    c.fill(p, {box.x, box.bottom() - 1.0f, box.width, 1.0f}, kWin98DarkShadow);
    c.fill(p, {box.right() - 1.0f, box.y, 1.0f, box.height}, kWin98DarkShadow);
    if (box.width > 3.0f && box.height > 3.0f) {
        c.fill(p, {box.x + 1.0f, box.bottom() - 2.0f, box.width - 2.0f, 1.0f}, kWin98Shadow);
        c.fill(p, {box.right() - 2.0f, box.y + 1.0f, 1.0f, box.height - 2.0f}, kWin98Shadow);
    }
}

void drawBevelSunken(nuski::gfx::Painter& p, nuski::ui::UiContext& c, nuski::gfx::RectF box,
                     nuski::Color fillCol = kWin98Face) {
    if (desktop::isDark(c)) {
        c.fill(p,box,fillCol);
        desktop::bevel(p,c,box,true);
        return;
    }
    if (box.width <= 1.0f || box.height <= 1.0f) return;
    c.fill(p, box, fillCol, 0.0f);
    c.fill(p, {box.x, box.y, box.width - 1.0f, 1.0f}, kWin98Shadow);
    c.fill(p, {box.x, box.y, 1.0f, box.height - 1.0f}, kWin98Shadow);
    c.fill(p, {box.x, box.bottom() - 1.0f, box.width, 1.0f}, kWin98Light);
    c.fill(p, {box.right() - 1.0f, box.y, 1.0f, box.height}, kWin98Light);
    if (box.width > 3.0f && box.height > 3.0f) {
        c.fill(p, {box.x + 1.0f, box.y + 1.0f, box.width - 2.0f, 1.0f}, kWin98DarkShadow);
        c.fill(p, {box.x + 1.0f, box.y + 1.0f, 1.0f, box.height - 2.0f}, kWin98DarkShadow);
    }
}

void drawRoundedLandingTarget(nuski::gfx::Painter& p, nuski::ui::UiContext& c,
                              nuski::gfx::RectF box, float cardW, bool dashed) {
    const float px = c.scale;
    const auto phys = c.physical(box);
    const auto radii = nuski::gfx::CornerRadii::uniform(physicalCardCornerPx(cardW, px));
    p.fillRoundedRect(phys, radii, {255, 255, 255, 28});
    if (dashed) {
        p.strokeDashedRoundedRect(phys, radii, {248, 246, 232, 235}, 1.75f * px, 5.0f * px, 4.0f * px);
    } else {
        p.strokeRoundedRect(phys, radii, 1.5f * px, {246, 244, 232, 210});
    }
}

void drawActionFocusOutline(nuski::gfx::Painter& p, nuski::ui::UiContext& c, nuski::gfx::RectF box) {
    const auto phys = c.physical(box);
    const float px = c.scale;
    p.strokeRoundedRect(phys,{},2.0f*px,nuski::gfx::Rgba8::unpack(c.theme.focusRing.rgba8()));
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
    const float sz = front ? 6.0f : 5.0f;
    const float half = std::floor(sz * 0.5f);
    const nuski::gfx::RectF box{std::round(pt.x - half), std::round(pt.y - half), sz, sz};
    c.fill(p, shiftRect(box, 1.0f, 1.0f), {0, 0, 0, 140}, 0.0f);
    c.surface(p, box, head, 0.0f, kWin98Black, 1.0f);
    if (front) c.fill(p, {box.x + 1.0f, box.y + 1.0f, 1.0f, 1.0f}, kWin98Light, 0.0f);
}

std::string formatSeatStats(const GameState& s, const Pile& hand) {
    if (gameInfo(s.id).category == GameCategory::Casino) return visibleHandValue(s.id, hand);
    const auto i = static_cast<std::size_t>(hand.seat);
    if (s.cribbage.visible) return std::to_string(i ? s.cribbage.aiScore : s.cribbage.playerScore) + " pts";
    std::string info = std::to_string(s.seatScores[i]) + " pts";
    if (gameInfo(s.id).category == GameCategory::TrickTaking || s.seatTricks[i] > 0) {
        info += "    " + std::to_string(s.seatTricks[i]);
        if (s.seatBids[i] >= 0) info += "/" + std::to_string(s.seatBids[i]);
        info += s.seatTricks[i] == 1 && s.seatBids[i] < 0 ? " trick" : " tricks";
    } else if (s.seatBids[i] >= 0) {
        info += "    Bid " + std::to_string(s.seatBids[i]);
    }
    return info;
}

void paintOneSeatBadge(nuski::gfx::Painter& p, nuski::ui::UiContext& c, const GameState& s,
                       const Pile& pile, nuski::gfx::RectF hand, nuski::gfx::RectF table) {
    const bool active = s.outcome == GameOutcome::InProgress && s.activeSeat == pile.seat &&
                        s.id != GameId::Baccarat && s.id != GameId::CasinoWar;
    const auto& name = pile.label.empty() ? s.seatNames[pile.seat] : pile.label;
    const auto stats = formatSeatStats(s, pile);
    const float size = table.width < 850.f || table.height < 540.f ? 11.f : 13.f;
    const float label = std::ceil(c.width(name, size, 700)) + 2;
    const float points = stats.empty() ? 0.f : std::ceil(c.width(stats, size)) + 2;
    const float width = label + points + (points ? 34 : 18) + (active ? 10 : 0);
    const float height = size + 9;
    const float x = std::clamp(hand.x + (hand.width-width)/2, 6.f, std::max(6.f, table.width-width-6));
    // Leave the selected cards (and the poker HOLD tags) room to rise.
    const float gap = s.id == GameId::VideoPoker ? 29.f : pile.role == PileRole::HandSouth ? 16.f : 6.f;
    const float y = std::max(kBannerHeight + 3, hand.y - height - gap);
    const nuski::gfx::RectF box{std::round(x+table.x),std::round(y+table.y),width,height};
    c.surface(p, box, active ? c.theme.selection : nuski::Color{5,22,29,198}, 3,
              active ? nuski::Color{205,219,255,240} : nuski::Color{220,241,243,105}, 1);
    float left = box.x + 9;
    if (active) {
        for (int j = 0; j < 5; ++j)
            c.fill(p,{left+j, box.y + height/2 - 4 + j,1,9.f - j*2}, {255,224,104,255});
        left += 10;
    }
    c.text(p, {left,box.y,label,height}, name, kWin98Light, size, false, true, 700);
    if (!points) return;
    c.fill(p,{left+label+7,box.y+5,1,height-10},{240,244,239,124});
    c.text(p,{left+label+16,box.y,points,height},stats,kWin98Light,size);
}

void paintPokerSchedule(nuski::gfx::Painter& p, nuski::ui::UiContext& c, const GameState& s,
                        nuski::gfx::RectF area) {
    const float w = std::min(area.width * .54f, 620.f);
    const float size = w < 490.f ? 11.f : 13.f;
    if (w < 390 || area.height < 320.f) return;
    const float line = size + 9;
    const float h = line * 4 + 12;
    const nuski::gfx::RectF box{std::round(area.x+(area.width-w)/2),
                                std::round(area.y + area.height * .26f - h/2),w,h};
    c.surface(p, box, {1,21,27,175}, 4, {230,227,186,156}, 1);
    const auto title = "PAYOUTS     /     BET  $" + std::to_string(s.currentBet);
    c.text(p, {box.x,box.y+3,w,line},title,{255,231,170,255},size,true,true,700);
    c.fill(p, {box.x+6,box.y+line+4,w-12,1}, {235,238,209,94});
    const float col = (w-8)/3;
    for (int i = 0; i < 9; ++i) {
        const auto& [mult, name] = pokerAwards[i];
        const float x = box.x + 4 + col * (i/3);
        const float y = box.y + 7 + line * (1+i%3);
        if (i == 3 || i == 6) c.fill(p,{x,y,1,3*line}, {235,238,209,94});
        c.text(p, {x+7,y,col-49,line}, name, kWin98Light,size);
        const auto award = std::to_string(mult * s.currentBet);
        c.text(p,{x + col - c.width(award,size,700)-9,y,40,line},award,{255,231,170,255},size,false,true,700);
    }
}

bool shouldShowPileLabel(GameId id, const Pile& pile) noexcept {
    if (pile.label.empty() || pile.seat >= 0 || pile.fan == PileFan::Pyramid ||
        pile.role == PileRole::GridCell) return false;
    return pile.role != PileRole::Tableau || id == GameId::ClockPatience;
}

void drawCardMatchedContour(nuski::gfx::Painter& p, nuski::gfx::RectF physRect,
                            nuski::gfx::CornerRadii radii, float pxScale, float rot,
                            nuski::gfx::Rgba8 col, float width) {
    p.drawRoundedRectRotated(physRect, radii, {0, 0, 0, 0}, width * pxScale, col, rot);
}

void paintCardOutlineOverlay(nuski::gfx::Painter& p, nuski::ui::UiContext& c, const CardVisual& v,
                             nuski::gfx::RectF physRect, nuski::gfx::CornerRadii cardRadii,
                             float cx, float cy, float cardH,
                             bool stackSelected, bool isVideoPoker) {
    const float pxScale = c.scale;
    if (v.isSelected || stackSelected) {
        drawCardMatchedContour(p, physRect, cardRadii, pxScale, v.curRot, {20, 66, 146, 240}, 2.0f);
        if (v.isSelected && isVideoPoker) {
            const nuski::gfx::RectF holdBox{std::round(cx - 23.0f),
                                            std::round(cy - cardH * 0.5f - 11.0f), 46.0f, 18.0f};
            drawBevelRaised(p, c, holdBox, c.theme.surface);
            c.outline(p, nuski::ui::inset(holdBox, 2.0f, 2.0f), c.theme.accent, 0.0f, 1.0f);
            c.text(p, holdBox, "HOLD", c.theme.accent, 10.5f, true, false, 700);
        }
        return;
    }
    if (v.isHinted) {
        const auto innerRadii = nuski::gfx::CornerRadii::uniform(std::max(0.0f, cardRadii.tl - 1.0f * pxScale));
        drawCardMatchedContour(p, expandRect(physRect, -1.0f * pxScale), innerRadii,
                               pxScale, v.curRot, {255, 255, 255, 210}, 1.0f);
        drawCardMatchedContour(p, physRect, cardRadii, pxScale, v.curRot, {22, 74, 158, 245}, 2.0f);
        return;
    }
    if (v.isHovered && v.isPlayable && !v.isDragged) {
        drawCardMatchedContour(p, physRect, cardRadii, pxScale, v.curRot, {255, 255, 255, 160}, 1.25f);
    }
}

bool isSouthPlayerHand(const GameState* s, int pileIndex) noexcept {
    if (s == nullptr || pileIndex < 0 || static_cast<std::size_t>(pileIndex) >= s->piles.size()) return false;
    const auto role = s->piles[static_cast<std::size_t>(pileIndex)].role;
    return role == PileRole::HandSouth || role == PileRole::PlayerHand;
}

bool handHasPartialPlayables(const GameState* s,
                             const std::array<CardVisual, CardAnimController::kMaxCards>& visuals) noexcept {
    if (s == nullptr) return false;
    int total = 0;
    int playable = 0;
    for (const auto& v : visuals) {
        if (!v.present || !isSouthPlayerHand(s, v.pileIndex)) continue;
        ++total;
        if (v.isPlayable) ++playable;
    }
    return playable > 0 && playable < total;
}

bool inDurakCenterZone(float x, float y, float w, float h) noexcept {
    const bool inX = (x >= w * 0.22f) & (x <= w * 0.78f);
    const bool inY = (y >= kBannerHeight + h * 0.18f) & (y <= h * 0.74f);
    return inX & inY;
}

bool isDurakTransferForCard(const Move& m, int cardIdx) noexcept {
    return (m.kind == Move::Kind::Transfer) & (m.srcPile == 0) & (m.cardIndex == cardIdx) & (m.dstPile >= 5);
}

int resolveDurakCenterDrop(const GameState& s, const std::vector<Move>& legalMoves,
                           int dragSrcPile, int dragSrcCardIdx,
                           float x, float y, float w, float h) noexcept {
    if ((s.id != GameId::Durak) | (dragSrcPile != 0) | !inDurakCenterZone(x, y, w, h)) return -1;
    for (const auto& m : legalMoves) {
        if (isDurakTransferForCard(m, dragSrcCardIdx)) return m.dstPile;
    }
    return -1;
}

bool isSkippableDropPile(const GameState& s, int p, int dragSrcPile) noexcept {
    if (p == dragSrcPile) return true;
    const auto& pile = s.piles[static_cast<std::size_t>(p)];
    if (pile.role == PileRole::ScatterFloor) return true;
    return (s.id == GameId::Durak) & (pile.role == PileRole::TrickCenter) & pile.cards.empty();
}

nuski::gfx::Rgba8 cardSpriteTint(float scaleX, bool isSel) noexcept {
    const float shade = 0.88f + 0.12f * scaleX;
    const float rBase = isSel ? 230.0f : 255.0f;
    const float gBase = isSel ? 239.0f : 255.0f;
    return {
        static_cast<std::uint8_t>(std::clamp(static_cast<int>(rBase * shade), 0, 255)),
        static_cast<std::uint8_t>(std::clamp(static_cast<int>(gBase * shade), 0, 255)),
        static_cast<std::uint8_t>(std::clamp(static_cast<int>(255.0f * shade), 0, 255)),
        255u,
    };
}

bool pileHasVisibleCards(const GameState& s, int pileIdx) noexcept {
    if (pileIdx < 0 || static_cast<std::size_t>(pileIdx) >= s.piles.size()) return false;
    return !s.piles[static_cast<std::size_t>(pileIdx)].cards.empty();
}

nuski::gfx::RectF pileHighlightRect(const GameState& s,
                                    const std::vector<nuski::gfx::RectF>& pileBounds,
                                    const std::vector<std::vector<nuski::gfx::Vec2>>& pilePos,
                                    int pIdx, float cardW, float cardH,
                                    nuski::gfx::RectF tableBounds) noexcept {
    if (pIdx < 0 || pIdx >= static_cast<int>(pileBounds.size())) return {};
    const auto u = static_cast<std::size_t>(pIdx);
    const auto box = shiftRect(pileLandingRect(s.piles[u], pileBounds[u], pilePos[u], cardW, cardH),
                               tableBounds.x, tableBounds.y);
    return expandRect(box, 3.0f);
}

nuski::gfx::RectF victoryDialogRect(nuski::gfx::RectF bounds) noexcept {
    const float dlgW = std::min(std::max(280.0f, bounds.width - 24.0f), 420.0f);
    const float dlgH = 150.f;
    return {std::round(bounds.x+(bounds.width-dlgW)*.5f),std::round(bounds.y+(bounds.height-dlgH)*.5f),dlgW,dlgH};
}

nuski::gfx::RectF victoryOkButtonRect(nuski::gfx::RectF dlg) noexcept {
    return {dlg.right()-99, dlg.bottom()-40, 86, 28};
}

nuski::gfx::RectF victoryCloseButtonRect(nuski::gfx::RectF dlg, DesktopStyle style) noexcept {
    return {desktop::closeOnLeft(style) ? dlg.x+6 : dlg.right()-27, dlg.y+5, 21, 21};
}

void paintVictoryNoticeDialog(nuski::gfx::Painter& p, nuski::ui::UiContext& c,
                              nuski::gfx::RectF bounds, const GameState& state, float prog, bool pressed, DesktopStyle style) {
    if (prog <= .01f) return;
    const auto dlg = victoryDialogRect(bounds);
    p.drawShadow(c.physical(dlg), {}, {3*c.scale, 5*c.scale}, 8*c.scale, {0,0,0,138});
    drawBevelRaised(p,c,dlg,c.theme.surface);
    const nuski::gfx::RectF band{dlg.x+3,dlg.y+3,dlg.width-6,25};
    desktop::titleBand(p,c,band,style,desktop::Icon::Cards,"BoringCards 98",{},{},false,
                       {victoryCloseButtonRect(dlg,style)});
    desktop::icon(p,c,desktop::Icon::Trophy,dlg.x+20,dlg.y+50,false,32);
    const bool preview = state.outcome != GameOutcome::Won;
    constexpr std::array<std::string_view,desktops.size()> messages{
        "Deal completed.", "All done!", "The game is won.", "A winning hand!", "Session complete.",
        "Game won.", "Deal complete.", "Congratulations!", "You won!", "Hand complete."};
    const auto title = preview ? std::string_view("Victory preview") : messages[static_cast<unsigned>(style)];
    c.text(p,{dlg.x+68,dlg.y+41,dlg.width-80,22},title,c.theme.text,16,false,true,700);
    auto line = "Moves  " + std::to_string(state.moves) + "      Score  " + std::to_string(state.score);
    if (preview) line = std::string(desktopInfo(style).name)+"    /    Your deal is unchanged.";
    c.text(p,{dlg.x+68,dlg.y+65,dlg.width-80,21},line,c.theme.text,13);
    const auto meter=std::round((dlg.width-22)*prog);
    desktop::bevel(p,c,{dlg.x+10,dlg.y+95,dlg.width-20,7},true);
    const auto fill=style==DesktopStyle::BeOS ? nuski::Color{255,192,0,255} : c.theme.accent;
    if (style==DesktopStyle::Win98 || style==DesktopStyle::Win31 || style==DesktopStyle::KDE) {
        for (float x=0;x<meter;x+=10) c.fill(p,{dlg.x+11+x,dlg.y+96,std::min(8.f,meter-x),5},fill);
    } else c.fill(p,{dlg.x+11,dlg.y+96,meter,5},fill);
    c.text(p,{dlg.x+16,dlg.y+110,dlg.width-124,28},"F2    New deal",c.theme.text,13);
    desktop::paintButton(p,c,victoryOkButtonRect(dlg),style,"OK",true,true,false,pressed);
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
         "That card cannot be moved right now."}});
}

const CardVisual* topCardAtPoint(const std::array<CardVisual, CardAnimController::kMaxCards>& visuals,
                                 float x, float y, float cardW, float cardH) noexcept {
    const CardVisual* best = nullptr;
    float bestZ = -1.0e9f;
    for (const auto& v : visuals) {
        if (!v.present || v.isDragged || v.posElapsed < 0) continue;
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
    const bool isDbl = hitPile >= 0 && same && (clickCount >= 2u || (now - lastTime) <= kDoubleClickWindow);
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

void updateRightPeek(bool pressed, std::uint8_t uid,
                     const std::array<CardVisual, CardAnimController::kMaxCards>& visuals,
                     bool& peekActive, std::uint8_t& peekUid) noexcept {
    const bool validFaceUp = (uid < 108u) && visuals[uid].present && visuals[uid].displayFaceUp;
    peekActive = pressed & validFaceUp;
    peekUid = peekActive ? uid : 255u;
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
        if (pile.fan != PileFan::Down) break;
    }
    return !outUids.empty();
}

void setHoveredUid(std::array<CardVisual, CardAnimController::kMaxCards>& visuals,
                   std::uint8_t uid) noexcept {
    for (auto& v : visuals) v.isHovered = (v.present && v.card.uid() == uid);
}

void paintEmptySlotWell(nuski::gfx::Painter& p, nuski::ui::UiContext& c,
                        nuski::gfx::RectF slotBox,
                        const std::optional<nuski::gfx::AtlasRegion>& slotRegion) {
    const float r = logicalCardCornerPx(slotBox.width);
    c.outline(p, shiftRect(slotBox, 0, 1.f), {245, 249, 235, 75}, r, 1.0f);
    c.fill(p, slotBox, kSlotWellFill, r);
    if (slotRegion) {
        nuski::gfx::SpriteOptions opts{};
        opts.tint = {255, 255, 255, 235};
        opts.flags = nuski::gfx::Bilinear;
        opts.cornerRadius = r * c.scale;
        p.drawSpriteEx(c.physical(slotBox), *slotRegion, opts);
    }
    const auto inner = nuski::ui::inset(slotBox, 1.0f, 1.0f);
    c.outline(p, inner, kSlotInnerRim, std::max(0.0f, r - 1.0f), 1.0f);
    c.outline(p, slotBox, kSlotOuterBorder, r, 1.0f);
}

void paintPileLabel(nuski::gfx::Painter& p, nuski::ui::UiContext& c,
                    std::string label, nuski::gfx::RectF box, nuski::gfx::RectF tableBounds,
                    bool group = false) {
    for (char& ch : label) if (ch >= 'a' && ch <= 'z') ch -= 'a' - 'A';
    const float size = tableBounds.width < 880.f ? 10.f : 12.f;
    const float w = std::min(std::ceil(c.width(label, size, 600)) + 4.f, tableBounds.width - 12.f);
    const float center = box.x + box.width * .5f;
    const float t = std::max(tableBounds.y + kBannerHeight + 2.f, box.y - 27.f);
    const nuski::gfx::RectF textBox{std::round(std::clamp(center - w * .5f, tableBounds.x + 6.f,
                                                           tableBounds.right() - w - 6.f)), t, w, 18.f};
    if (group && w + 36.f < box.width) {
        const float len = std::floor((box.width - w) * .5f) - 11.f;
        for (const float x : {box.x, box.right() - len})
            c.fill(p, {x, t + 9.f, len, 1.f}, {228, 247, 230, 90});
    }
    c.text(p, textBox, label, desktop::isDark(c) ? nuski::Color{201,218,221,255} : kWin98Light, size, true, true, 600);
}

float computeCardEffectiveElev(const CardVisual& v) noexcept {
    if (v.isDragged || v.posElapsed < 0.0) return std::clamp(v.curElev, 0.0f, 1.0f);
    const auto dst = v.pos.target();
    const float dist = std::hypot(v.curX - dst.x, v.curY - dst.y);
    return std::clamp(v.curElev + std::min(0.55f, dist / 160.0f), 0.0f, 1.0f);
}

bool isCardInSelectedStack(const CardVisual& v, int selPile, int selCardIdx, const CardEngine* engine) noexcept {
    if (selPile < 0 || selCardIdx < 0) return false;
    if (!engine || v.pileIndex != selPile || v.indexInPile < selCardIdx) return false;
    return v.indexInPile == selCardIdx || engine->state().piles[selPile].fan == PileFan::Down;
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
        drawRoundedLandingTarget(p, c, expandRect(winSlot, 3.f), cardW, true);
    }
}

std::string formatHintTooltipText(const ExplainedHint& hint) {
    std::string body = hint.headline;
    if (!hint.explanation.empty() && hint.explanation != hint.headline) {
        if (hint.explanation.rfind(hint.headline, 0) == 0) {
            body = hint.explanation;
        } else {
            body = body.empty() ? hint.explanation : (body + " \xE2\x80\x94 " + hint.explanation);
        }
    }
    if (body.rfind("Hint:", 0) == 0) return body;
    return "Hint: " + body;
}

void notifyFrame(const std::function<void()>& cb) {
    if (cb) cb();
}

bool isPointOnVictoryButtons(nuski::gfx::RectF tableBounds, DesktopStyle style, float gx, float gy) noexcept {
    const auto dlg = victoryDialogRect(tableBounds);
    return nuski::ui::contains(victoryOkButtonRect(dlg), gx, gy) ||
           nuski::ui::contains(victoryCloseButtonRect(dlg,style), gx, gy);
}

bool isHoverTargetPlayable(const CardEngine* engine, const std::vector<Move>& legalMoves,
                           const std::vector<int>& playablePiles,
                           int selectedPile, int selectedCardIdx,
                           int hoverPile, int hoverCardIdx) {
    if (engine == nullptr || hoverPile < 0) return false;
    const auto& s = engine->state();
    if (static_cast<std::size_t>(hoverPile) >= s.piles.size()) return false;
    if (s.piles[static_cast<std::size_t>(hoverPile)].cards.empty() &&
        std::find(playablePiles.begin(), playablePiles.end(), hoverPile) != playablePiles.end()) {
        return true;
    }
    return resolvePileClick(s, legalMoves, selectedPile, selectedCardIdx,
                            hoverPile, hoverCardIdx).kind != ClickOutcome::Invalid;
}

void paintCascadeTrails(nuski::gfx::Painter& p, const std::vector<TrailStamp>& stamps,
                        const std::array<std::optional<nuski::gfx::AtlasRegion>, 108>& faces,
                        nuski::gfx::RectF bounds, float cardW, float cardH,
                        float pxScale, float cornerPx) {
    const auto radii = nuski::gfx::CornerRadii::uniform(cornerPx);
    for (const auto& st : stamps) {
        const std::uint8_t uid = st.card.faceId();
        if (uid >= 108u || !faces[uid]) continue;
        const nuski::gfx::RectF phys{
            (bounds.x + st.x) * pxScale, (bounds.y + st.y) * pxScale, cardW * pxScale, cardH * pxScale};
        nuski::gfx::SpriteOptions opts{};
        opts.tint = {248, 247, 244, 248};
        opts.flags = nuski::gfx::Bilinear;
        opts.rotationRadians = st.rot;
        opts.cornerRadius = cornerPx;
        p.drawSpriteEx(phys, *faces[uid], opts);
        p.drawRoundedRectRotated(phys, radii, {0, 0, 0, 0}, 1.0f * pxScale, {28, 32, 36, 175}, st.rot);
    }
}

void paintCascadeLiveCards(nuski::gfx::Painter& p, const std::vector<CascadeCard>& cards,
                           const std::array<std::optional<nuski::gfx::AtlasRegion>, 108>& faces,
                           nuski::gfx::RectF bounds, float cardW, float cardH,
                           float pxScale, float cornerPx) {
    const auto radii = nuski::gfx::CornerRadii::uniform(cornerPx);
    for (const auto& cc : cards) {
        if (!cc.active) continue;
        const std::uint8_t uid = cc.card.faceId();
        if (uid >= 108u || !faces[uid]) continue;
        const nuski::gfx::RectF phys{
            (bounds.x + cc.x) * pxScale, (bounds.y + cc.y) * pxScale, cardW * pxScale, cardH * pxScale};
        p.drawShadowRotated(phys, radii, {2.0f * pxScale, 3.0f * pxScale}, 3.0f * pxScale,
                            {0, 0, 0, 85}, cc.rot);
        nuski::gfx::SpriteOptions opts{};
        opts.tint = {255, 255, 255, 255};
        opts.flags = nuski::gfx::Bilinear;
        opts.rotationRadians = cc.rot;
        opts.cornerRadius = cornerPx;
        p.drawSpriteEx(phys, *faces[uid], opts);
        p.drawRoundedRectRotated(phys, radii, {0, 0, 0, 0}, 1.0f * pxScale, {24, 28, 32, 200}, cc.rot);
    }
}

} // namespace

CardTableWidget::CardTableWidget()
    : Widget(nuski::ui::SemanticRole::Panel, "Card Table") {
    semanticId = "bc98.card_table";
    accessibleName = "Card Table";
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

void CardTableWidget::resetInteraction() {
    keyIndex_=-1;
    value.clear();
    if (dragging_) anim_.clearDragOverride();
    pointerDown_ = dragging_ = peekActive_ = false;
    dragUids_.clear();
    dragSrcPile_ = dragSrcCardIdx_ = -1;
    selectedPile_ = selectedCardIdx_ = -1;
    hoverPile_ = hoverCardIdx_ = -1;
    lastClickPile_ = lastClickCardIdx_ = -1;
    hoverActionCode_ = pressedAction_ = kNoActionCode;
    peekUid_ = 255u;
    guidance_.activeHint.reset();
    for (auto& v : anim_.visuals()) v.isHovered = v.isHinted = false;
}

void CardTableWidget::onCancel() {
    Widget::onCancel();
    const bool resettle = dragging_ || autoCompleting_;
    resetInteraction();
    autoCompleting_ = false;
    if (resettle && engine_) {
        computeLayout();
        anim_.syncFromState(engine_->state(), pileCardPositions_, false);
    }
    recomputeGuidance();
    requestFrame();
    if (resettle) notifyFrame(onRequestFrame);
}

void CardTableWidget::onFocus(bool focused) {
    if (!focused && (pointerDown_ || peekActive_)) onCancel();
}

void CardTableWidget::beginAutoComplete() {
    if (!engine_ || !engine_->canAutoComplete() || autoCompleting_ || anim_.cascadeActive()) return;
    onCancel();
    autoCompleting_ = true;
    computeLayout();
    autoCompleteTimer_ = kAutoCompleteDelay;
    requestFrame();
    notifyFrame(onRequestFrame);
}

void CardTableWidget::syncState(const std::vector<GameEvent>& events, bool instant) {
    syncFromEngine(events, instant, false);
}

void CardTableWidget::syncFromEngine(const std::vector<GameEvent>& events, bool instant, bool continuing) {
    if (!engine_) return;
    const auto& s = engine_->state();
    const bool sawVictory = scanSyncEvents(events, anim_);
    if (s.outcome != GameOutcome::Won) anim_.stopVictoryCascade();
    autoCompleting_ = continuing && engine_->canAutoComplete() && s.outcome == GameOutcome::InProgress;
    aiTimer_ = 0;
    resetInteraction();
    computeLayout();
    anim_.syncFromState(s, pileCardPositions_, instant || lastLayoutW_ <= 1.0f);
    legalMoves_ = engine_->legalMoves();
    recomputeGuidance();

    const bool startCascade = !readOnly_ && (sawVictory || (s.outcome == GameOutcome::Won && !anim_.cascadeActive()));
    if (startCascade) {
        anim_.startVictoryCascade(s, effectiveW(bounds), effectiveH(bounds), cardW_, cardH_);
        autoCompleting_ = false;
    }

    requestFrame();
    if (onRequestFrame) onRequestFrame();
}

void CardTableWidget::triggerHint() {
    if (!engine_ || anim_.cascadeActive() || autoCompleting_) return;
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
    onCancel();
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
    const bool resizing = resizeWait_ > 0.0;
    if (resizing) {
        resizeWait_ -= dt;
        if (resizeWait_ <= 0) requestFrame();
    }

    std::vector<float> bounces;
    const bool animating = anim_.tick(dt, effectiveW(bounds), effectiveH(bounds), cardW_, cardH_, &bounces);
    emitBounces(onCascadeBounce, bounces);

    if (anim_.cascadeActive() || (autoCompleting_ && pointerDown_)) return animating || resizing;
    if (!hovered && contextPtr() && !pointerDown_ && (hoverPile_ >= 0 || hoverActionCode_ != kNoActionCode)) {
        hoverPile_ = hoverCardIdx_ = -1;
        hoverActionCode_ = kNoActionCode;
        setHoveredUid(anim_.visuals(), 255);
        recomputeGuidance();
        requestFrame();
    }
    const PacedMode mode = activePacedMode(engine_, autoCompleting_);
    if (mode == PacedMode::Idle) {
        autoCompleting_ = false;
        aiTimer_ = 0.0;
        return animating || resizing;
    }

    const bool isAi = (mode == PacedMode::AiTurn);
    double& timer = isAi ? aiTimer_ : autoCompleteTimer_;
    const double baseDelay = isAi ? kAiStepDelay : kAutoCompleteDelay;
    const double threshold = anim_.reducedMotion() ? (baseDelay * 0.18) : baseDelay;
    std::vector<GameEvent> ev;
    if (stepEnginePaced(*engine_, isAi, dt, threshold, timer, ev)) {
        syncFromEngine(ev, false, !isAi);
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
        if (pointerDown_ || peekActive_) onCancel();
        const bool firstRealLayout = (lastLayoutW_ <= 1.0f);
        // Reuse the previous print while the window edge is moving.
        if (!firstRealLayout && !anim_.reducedMotion()) {
            resizeWait_ = 0.095;
            notifyFrame(onRequestFrame);
        }
        lastLayoutW_ = box.width;
        lastLayoutH_ = box.height;
        computeLayout();
        if (engine_ != nullptr) {
            anim_.syncFromState(engine_->state(), pileCardPositions_, true);
            recomputeGuidance();
        }
    }
}

nuski::window::CursorShape CardTableWidget::cursorShape() const {
    if (dragging_) return nuski::window::CursorShape::Grabbing;
    if (hoverActionCode_ != kNoActionCode) return nuski::window::CursorShape::Pointer;
    if (isHoverTargetPlayable(engine_, legalMoves_, guidance_.playablePileIndices,
                              selectedPile_, selectedCardIdx_, hoverPile_, hoverCardIdx_)) {
        return nuski::window::CursorShape::Pointer;
    }
    return nuski::window::CursorShape::Default;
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
    drawKeyboardFocus(p,c);
    paintVictoryCascadeAndStamp(p, c);

    p.popClip();
}

bool CardTableWidget::onPointer(const nuski::window::PointerButtonEvent& e, nuski::ui::UiContext& c) {
    if (engine_ == nullptr) return false;
    if (readOnly_) return true;
    if (e.pressed) { keyIndex_=-1; value.clear(); c.focus(this, nuski::ui::FocusReason::Pointer); }
    if (anim_.cascadeActive()) {
        if (e.button == nuski::window::MouseButton::Left) {
            const bool button = isPointOnVictoryButtons(bounds,desktop::styleOf(*this),e.x,e.y);
            if (e.pressed) pressedAction_ = button ? kVictoryDismissCode : kNoActionCode;
            else {
                if (button && pressedAction_ == kVictoryDismissCode) anim_.stopVictoryCascade();
                pressedAction_ = hoverActionCode_ = kNoActionCode;
            }
            requestFrame();
        }
        return true;
    }
    const float lx = e.x - bounds.x;
    const float ly = e.y - bounds.y;
    if (autoCompleting_) {
        if (e.button != nuski::window::MouseButton::Left) return true;
        const bool stop = hitTestActionButton(lx,ly) == kAutoCompleteCode;
        if (e.pressed && stop) {
            pointerDown_ = true;
            pressedAction_ = hoverActionCode_ = kAutoCompleteCode;
        } else if (!e.pressed && pointerDown_) {
            if (stop) onCancel();
            pointerDown_ = false;
            pressedAction_ = kNoActionCode;
            notifyFrame(onRequestFrame);
        }
        requestFrame();
        return true;
    }
    const auto hit = hitTestCard(lx, ly);

    if (e.button == nuski::window::MouseButton::Right) {
        updateRightPeek(e.pressed, hit.cardUid, anim_.visuals(), peekActive_, peekUid_);
        requestFrame();
        return true;
    }
    if (e.button != nuski::window::MouseButton::Left) return false;

    const int action = hitTestActionButton(lx, ly);
    if (e.pressed) {
        clearHint();
        pointerDown_ = true;
        pressedAction_ = hoverActionCode_ = action;
        dragging_ = false;
        dragSrcPile_ = action == kNoActionCode ? hit.pileIndex : -1;
        dragSrcCardIdx_ = hit.cardIndex;
        dragStartMouse_ = dragLastMouse_ = {lx, ly};
        dragGrabOffset_ = computeGrabOffset(anim_.visuals(), hit.cardUid, lx, ly, cardW_, cardH_);
        dragUids_.clear();
        requestFrame();
        return true;
    }
    if (!pointerDown_) return true;
    const bool wasDragging = dragging_;
    pointerDown_ = dragging_ = false;
    if (pressedAction_ != kNoActionCode) {
        const int pressed = std::exchange(pressedAction_, kNoActionCode);
        if (pressed == action) {
            if (action == kAutoCompleteCode) beginAutoComplete();
            else tryApplyMove({Move::Kind::Action, -1, -1, -1, action});
        }
        onMove({e.x, e.y, e.mods}, c);
        requestFrame();
        return true;
    }
    if (!wasDragging && (hit.pileIndex != dragSrcPile_ || hit.cardIndex != dragSrcCardIdx_)) {
        onMove({e.x, e.y, e.mods}, c);
        return true;
    }
    const auto now = std::chrono::steady_clock::now().time_since_epoch();
    const bool isDbl = !wasDragging &&
        checkDoubleClick(e.clickCount, hit.pileIndex, hit.cardIndex, lastClickPile_,
                         lastClickCardIdx_, std::chrono::duration<double>(now).count(), lastClickTime_);
    if (isDbl && tryDoubleClickAutoMove(hit.pileIndex, hit.cardIndex)) {
        lastClickPile_ = -1;
        onMove({e.x, e.y, e.mods}, c);
        return true;
    }
    if (auto pending = dispatchReleaseMove(wasDragging, engine_->state(), legalMoves_,
                                           pileCardPositions_, dragSrcPile_, dragSrcCardIdx_,
                                           hitTestDropPile(lx, ly), hit.pileIndex, hit.cardIndex,
                                           hit.cardUid, selectedPile_, selectedCardIdx_,
                                           anim_, dragUids_, onGameEvents)) {
        const bool ok = tryApplyMove(*pending);
        onMove({e.x, e.y, e.mods}, c);
        return ok;
    }

    onMove({e.x, e.y, e.mods}, c);
    recomputeGuidance();
    requestFrame();
    notifyFrame(onRequestFrame);
    return true;
}

bool CardTableWidget::onMove(const nuski::window::PointerMoveEvent& e, nuski::ui::UiContext&) {
    if (engine_ == nullptr) return false;
    if (readOnly_) return false;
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
        notifyFrame(onRequestFrame);
        return true;
    }

    const bool victory = anim_.cascadeActive();
    const int nextAct = victory ? (isPointOnVictoryButtons(bounds,desktop::styleOf(*this),e.x,e.y) ? kVictoryDismissCode : kNoActionCode)
                                : hitTestActionButton(lx,ly);
    const auto hit = victory || autoCompleting_ || nextAct != kNoActionCode ? HitResult{} : hitTestCard(lx, ly);
    if ((nextAct != hoverActionCode_) | (hit.pileIndex != hoverPile_) | (hit.cardIndex != hoverCardIdx_)) {
        hoverActionCode_ = nextAct;
        hoverPile_ = hit.pileIndex;
        hoverCardIdx_ = hit.cardIndex;
        setHoveredUid(anim_.visuals(), hit.cardUid);
        recomputeGuidance();
        requestFrame();
        notifyFrame(onRequestFrame);
    }
    return false;
}

bool CardTableWidget::onKey(const nuski::window::KeyEvent& e, nuski::ui::UiContext&) {
    if (!e.pressed || !engine_ || readOnly_) return false;
    if (anim_.cascadeActive()) {
        if (e.key == nuski::window::Key::Escape || e.key == nuski::window::Key::Return ||
            e.key == nuski::window::Key::Space) {
            anim_.stopVictoryCascade();
            onCancel();
            return true;
        }
        return false;
    }
    if ((e.key == nuski::window::Key::H) & ((e.mods & nuski::window::ModCtrl) == 0u)) {
        triggerHint();
        return true;
    }
    if (e.key == nuski::window::Key::Escape) {
        onCancel();
        return true;
    }
    if (keyboardMove(e)) return true;
    const bool confirmKey = (e.key == nuski::window::Key::Space) | (e.key == nuski::window::Key::Return);
    if (!confirmKey) return false;
    if (engine_->canAutoComplete()) {
        beginAutoComplete();
        return true;
    }
    const auto mv = findPrimaryKeyMove(engine_->state(), legalMoves_);
    return mv.has_value() ? tryApplyMove(*mv) : false;
}

// Keyboard focus visits every legal source and action. Once a stack is
// lifted, visit only its legal destinations, including empty slots.
void CardTableWidget::rebuildStops() {
    stops_.clear();
    const auto& state=engine_->state();
    for (const auto& m : legalMoves_) {
        if (m.kind==Move::Kind::Action) continue;
        const bool dropping=selectedPile_>=0;
        if (dropping && (m.kind!=Move::Kind::Transfer || m.srcPile!=selectedPile_ ||
            !matchesCardSlot(m.cardIndex,selectedCardIdx_,int(state.piles[m.srcPile].cards.size())))) continue;
        const int pile=dropping ? m.dstPile : m.srcPile;
        if (pile<0 || pile>=int(pileBounds_.size())) continue;
        const auto& positions=pileCardPositions_[pile];
        const int card=dropping || m.cardIndex<0 ? int(positions.size())-1 : m.cardIndex;
        if (std::any_of(stops_.begin(),stops_.end(),[&](const auto& s){return s.pile==pile && s.card==card;})) continue;
        auto box=pileBounds_[pile];
        if (card>=0 && card<int(positions.size())) {
            const auto origin=positions[card];
            box={origin.x,origin.y,cardW_,cardH_};
            if (card+1<int(positions.size()) && !dropping) {
                auto delta=positions[card+1];
                if (delta.x-origin.x>5) box.width=std::min(box.width,delta.x-origin.x);
                if (delta.y-origin.y>5) box.height=std::min(box.height,delta.y-origin.y);
            }
        }
        stops_.push_back({pile,card,-1,box});
    }
    std::stable_sort(stops_.begin(),stops_.end(),[](const auto& a,const auto& b) {
        if (a.box.y!=b.box.y) return a.box.y<b.box.y;
        return a.box.x<b.box.x;
    });
    if (selectedPile_<0) {
        for (int i=0;i<int(actionRects_.size());++i)
            if (actionRects_[i].enabled) stops_.push_back({-1,-1,i,actionRects_[i].rect});
    }
}

bool CardTableWidget::keyboardMove(const nuski::window::KeyEvent& e) {
    using nuski::window::Key;
    const bool confirm=e.key==Key::Return || e.key==Key::Space || e.key==Key::KpEnter;
    if (e.mods || pointerDown_ || autoCompleting_) return false;
    if (confirm && keyIndex_<0) return false;
    if (!confirm && e.key!=Key::Left && e.key!=Key::Right && e.key!=Key::Up && e.key!=Key::Down &&
        e.key!=Key::Home && e.key!=Key::End) return false;
    rebuildStops();
    if (stops_.empty()) return false;
    clearHint();
    const int n=int(stops_.size());
    if (confirm && keyIndex_<n) {
        if (e.repeat) return true;
        const auto chosen=stops_[keyIndex_];
        if (chosen.action>=0) {
            const auto code=actionRects_[chosen.action].code;
            if (code==kAutoCompleteCode) beginAutoComplete();
            else tryApplyMove({Move::Kind::Action,-1,-1,-1,code});
            return true;
        }
        auto m=handleTableReleaseClick(engine_->state(),legalMoves_,chosen.pile,chosen.card,
            lookupUid(engine_->state(),chosen.pile,chosen.card),selectedPile_,selectedCardIdx_,anim_,onGameEvents);
        if (m) { tryApplyMove(*m); return true; }
        rebuildStops();
        keyIndex_=0;
        if (stops_.empty()) { onCancel(); return true; }
    } else if (e.key==Key::Home || keyIndex_>=n) keyIndex_=0;
    else if (e.key==Key::End) keyIndex_=n-1;
    else if (e.key==Key::Left || e.key==Key::Up) keyIndex_=keyIndex_<=0 ? n-1 : keyIndex_-1;
    else keyIndex_=(keyIndex_+1)%n;
    const auto& s=stops_[keyIndex_];
    if (s.action>=0) value=actionRects_[s.action].label;
    else {
        const auto& pile=engine_->state().piles[s.pile];
        value=pile.label.empty() ? "Pile "+std::to_string(s.pile+1) : pile.label;
        if (s.card>=0 && s.card<int(pile.cards.size()) && pile.cards[s.card].faceUp())
            value+="  "+pile.cards[s.card].formalName();
    }
    value+=selectedPile_>=0 ? "    Enter to place    Esc to cancel" : "    Enter to select";
    recomputeGuidance();
    requestFrame();
    return true;
}

void CardTableWidget::drawKeyboardFocus(nuski::gfx::Painter& p,nuski::ui::UiContext& c) {
    if (keyIndex_<0 || !engine_) return;
    rebuildStops();
    if (keyIndex_>=int(stops_.size())) return;
    const auto rect=shiftRect(stops_[keyIndex_].box,bounds.x,bounds.y);
    c.outline(p,expandRect(rect,4),{20,20,20,255},3,3);
    c.outline(p,expandRect(rect,3),{255,236,90,255},3,2);
}

void CardTableWidget::ensureAtlasSprites(nuski::ui::UiContext& c) {
    if (darkPrint_!=desktop::isDark(c)) {
        darkPrint_=desktop::isDark(c);
        faceRegions_.fill({});
        bandRegions_.fill({});
        backRegion_.reset();
    }
    if (syncStyleTag(bakedFeltStyle_, feltStyle_)) feltRegion_.reset();
    if (syncStyleTag(bakedBackStyle_, backStyle_)) backRegion_.reset();
    if (syncStyleTag(bakedFaceStyle_, faceStyle_)) {
        faceRegions_.fill({});
        bandRegions_.fill({});
    }

    ensureCachedRegion(c, feltRegion_, "bc98:table:" + std::to_string(static_cast<int>(feltStyle_)),
                       bakeFeltAdapter, static_cast<std::uint8_t>(feltStyle_));
    ensureCachedRegion(c, vignetteRegion_, "bc98:table_vignette", bakeTableVignette, 0u);
    const auto width = std::clamp(std::lround(cardW_ * c.scale), 20L, 320L);
    const auto height = std::clamp(std::lround(cardH_ * c.scale), 28L, 448L);
    if ((printWidth_ != width || printHeight_ != height) && (printWidth_ == 0 || resizeWait_ <= 0)) {
        printWidth_ = width;
        printHeight_ = height;
        faceRegions_.fill({});
        bandRegions_.fill({});
        backRegion_.reset();
    }
    if (!regionValid(c, backRegion_))
        backRegion_ = cardSprite(c, {}, faceStyle_, backStyle_, printWidth_, printHeight_);
    for (std::uint8_t v = 0; v < 5u; ++v) {
        ensureCachedRegion(c, slotRegions_[v], "bc98:slot:" + std::to_string(v), bakeEmptySlot, v);
    }
    const auto ensureFace = [&](Card card) {
        if (!card.valid()) return;
        auto& region = faceRegions_[card.faceId()];
        if (!regionValid(c, region))
            region = cardSprite(c, card, faceStyle_, backStyle_, printWidth_, printHeight_);
    };
    for (const auto& v : anim_.visuals())
        if (v.present && v.displayFaceUp) ensureFace(v.card);
    for (const auto& st : anim_.trailStamps()) ensureFace(st.card);
    for (const auto& cc : anim_.cascadeCards()) if (cc.active) ensureFace(cc.card);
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
        auto pos = dispatchPileFanLayout(s, pile, origin, pile.fan == PileFan::Scattered ? w : std::min(w, playH * 2.30f), playTop, playH, cardW_, cardH_);
        for (auto& pt : pos) {
            pt.x = std::round(pt.x);
            pt.y = std::round(pt.y);
        }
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
    float playTop, playH;
    computePlayVertical(engine_, autoCompleting_, w, h, playTop, playH);
    // Width and height constraints for the densest region in each layout.
    float x = .103f, y = .149f;
    if (isTenColumnGame(id)) { x = .083f; y = .176f; }
    else if (id == GameId::FreeCell) { x = .098f; y = .166f; }
    else if (id == GameId::KlondikeDraw1 || id == GameId::KlondikeDraw3 ||
             id == GameId::Canfield) { x = .108f; y = .199f; }
    else if (id == GameId::Yukon) { x = .107f; y = .158f; }
    else if (id == GameId::TriPeaks) { x = .084f; y = .165f; }
    else if (id == GameId::Pyramid) { x = .099f; y = .128f; }
    else if (id == GameId::Golf) { x = .111f; y = .170f; }
    else if (id == GameId::ClockPatience) { x = .097f; y = .114f; }
    else if (id == GameId::Concentration) { x = .116f; y = .148f; }
    else if (id == GameId::FiftyTwoPickup) { x = .088f; y = .126f; }
    else if (id == GameId::AcesUp) { x = .102f; y = .210f; }
    else if (gameInfo(id).category == GameCategory::Casino) {
        x = id == GameId::Baccarat ? .100f : .121f;
        y = id == GameId::VideoPoker ? .241f : .201f;
    }
    else if (gameInfo(id).seats == 2) { x = .105f; y = .163f; }
    outW = std::round(std::clamp(std::min(w * x, playH * y), 24.f, 320.f));
    outH = std::round(outW * 1.4f);
}

nuski::gfx::Vec2 CardTableWidget::pileOrigin(const Pile& pile, float cardW, float cardH) const noexcept {
    const float w = effectiveW(bounds);
    float top, h;
    computePlayVertical(engine_, autoCompleting_, w, effectiveH(bounds), top, h);
    const auto id = engine_->state().id;
    const int columns = isTenColumnGame(id) ? 10 : id == GameId::FreeCell ? 8 : 7;
    const bool grid = columns != 7 || isKingOnlyTableauGame(id) || id == GameId::Canfield;
    const bool row = pile.role == PileRole::Tableau;
    const float width = std::min(w, h * 2.30f);
    float x = w * .5f + (pile.normX - .5f) * width;
    float y = top + h * pile.normY - cardH * .5f;
    if (grid) {
        const auto i = static_cast<int>(&pile - engine_->state().piles.data());
        const float dx = std::min((width - cardW) * .915f / (columns - 1), cardW * 1.48f);
        const int start = static_cast<int>(engine_->state().piles.size()) - columns;
        // The stock, waste, open cells and foundations snap to the same
        // column centres as the tableau, including on very wide monitors.
        float col = static_cast<float>(row ? i - start : i);
        if (!row && id == GameId::Canfield) col = i < 2 ? 0.f : i == 2 ? 1.f : i;
        if (!row && id == GameId::Yukon) col += 1.5f;
        if (!row && (id == GameId::KlondikeDraw1 || id == GameId::KlondikeDraw3) && i >= 2) col += 1;
        if (columns == 10 && id != GameId::FortyThieves && !row && i > 0) col += 1;
        x = w * .5f + (col - .5f * (columns - 1)) * dx;
        y = top + std::clamp(.059f * h, 29.f, 74.f);
        if (row || pile.role == PileRole::Reserve) y += cardH + std::clamp(.060f * h, 26.f, 76.f);
    } else if (id == GameId::Concentration && pile.role == PileRole::GridCell) {
        y = top + h * (.025f + (pile.normY - .18f) * .245f / .205f);
    } else if (id == GameId::Golf || id == GameId::TriPeaks || id == GameId::Pyramid) {
        if (!row) y = top + h - cardH - 8.f;
        else if (id == GameId::Golf) y = top + h * .043f;
        else if (id == GameId::TriPeaks) y = top + h * (.039f + (pile.normY - .17f) * 1.18f);
        else y = top + h * (.025f + (pile.normY - .13f) * .993f);
    } else if (id == GameId::VideoPoker && pile.role == PileRole::PlayerHand) {
        y = top + h * .71f - cardH * .5f;
    } else if (pile.role == PileRole::HandWest || pile.role == PileRole::HandEast) {
        y = top + h * .442f - cardH * .5f;
    } else if (pile.role == PileRole::HandSouth) {
        y = top + h - cardH - std::max(h * .026f, 8.f);
    } else if (pile.role == PileRole::HandNorth || pile.normY <= .15f) {
        y = std::max(y, top + 26.f);
    }
    if (gameInfo(id).seats >= 3) {
        if (pile.role == PileRole::Discard && pile.normY > .7f) {
            x = w * (pile.normX < .5f ? .102f : .898f);
            y = top + h * .855f - cardH * .5f;
        }
        if (pile.role == PileRole::Stock && (id == GameId::Euchre || id == GameId::OhHell ||
                                              id == GameId::Belote)) x = w * .244f;
        if (id == GameId::Belote && pile.role == PileRole::Reserve) x = w * .756f;
        if (pile.role == PileRole::TrickCenter && pile.seat >= 0 && pile.normY > .55f)
            y = top + h * .563f - cardH * .5f;
    } else if (gameInfo(id).seats == 2 && pile.role == PileRole::Reserve && pile.normY > .6f) {
        y = top + h * .679f - cardH * .5f;
    }
    if (id == GameId::GinRummy && (pile.role == PileRole::Stock || pile.role == PileRole::Waste))
        y = top + h * .5f - cardH * .5f;
    if (id == GameId::Cribbage && pile.role == PileRole::TrickCenter)
        y = top + h * .5f - cardH * .5f;
    return {std::round(x - cardW * .5f), std::round(y)};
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
    const auto& s = engine_->state();
    int bestPile = -1;
    float bestDist = 1.0e9f;
    const nuski::gfx::RectF dropCard{x - cardW_ * 0.45f, y - cardH_ * 0.45f, cardW_ * 0.9f, cardH_ * 0.9f};
    for (std::size_t p = 0; p < pileBounds_.size(); ++p) {
        if (isSkippableDropPile(s, static_cast<int>(p), dragSrcPile_)) continue;
        if (expandRect(pileBounds_[p], 12.0f).intersected(dropCard).empty()) continue;
        const auto landing = pileLandingRect(s.piles[p], pileBounds_[p], pileCardPositions_[p], cardW_, cardH_);
        const float cx = landing.x + landing.width * .5f;
        const float cy = landing.y + landing.height * .5f;
        // A tall column's midpoint may be farther away than an unrelated
        // neighbouring pile. Prioritize explicit hits and legal destinations.
        const bool direct = nuski::ui::contains(pileBounds_[p], x, y);
        const bool legal = resolveDropTransfer(s, legalMoves_, dragSrcPile_, dragSrcCardIdx_, static_cast<int>(p)).has_value();
        const float d = std::hypot(x - cx, y - cy) + (direct ? 0 : bounds.height) + (legal ? 0 : bounds.height);
        if (d < bestDist) {
            bestDist = d;
            bestPile = static_cast<int>(p);
        }
    }
    if (bestPile >= 0) return bestPile;
    return resolveDurakCenterDrop(s, legalMoves_, dragSrcPile_, dragSrcCardIdx_,
                                  x, y, effectiveW(bounds), effectiveH(bounds));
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
    const nuski::gfx::RectF playArea{bounds.x, bounds.y + kBannerHeight,
                                     bounds.width, std::max(1.0f, bounds.height - kBannerHeight)};
    const auto phys = c.physical(playArea);
    if (feltRegion_) {
        nuski::gfx::SpriteOptions opts{};
        opts.tint = desktop::feltTint(c,feltStyle_);
        opts.flags = static_cast<std::uint16_t>(nuski::gfx::Bilinear | nuski::gfx::TileRepeat);
        opts.tileWidth = static_cast<float>(CardMetrics::kTableWidth);
        opts.tileHeight = static_cast<float>(CardMetrics::kTableHeight);
        p.drawSpriteEx(phys, *feltRegion_, opts);
    } else {
        p.fillRoundedRect(phys, {}, {0x1E, 0x5A, 0x34, 255});
    }
    if (vignetteRegion_) {
        const std::uint8_t vigAlpha = vignetteStrengthForFelt(feltStyle_);
        p.drawSprite(phys, *vignetteRegion_, {255, 255, 255, vigAlpha}, nuski::gfx::Bilinear);
    }

    if (feltStyle_ >= FeltStyle::PacificBlue) {
        const auto edge = nuski::ui::inset(playArea,5,5);
        c.outline(p,edge,{0,0,0,68},0,1);
        c.outline(p,shiftRect(edge,1,1),{255,255,255,52},0,1);
    } else if (feltStyle_ != FeltStyle::DesktopTeal98 && feltStyle_ != FeltStyle::DesktopBlueSlate) {
        const auto hem = nuski::ui::inset(playArea, 10.f, 10.f);
        c.outline(p, hem, {6, 15, 11, 80}, 6.f, 1.f);
        c.outline(p, shiftRect(hem, 0.f, 1.f), {225, 238, 199, 40}, 6.f, 1.f);
    }
    if (desktop::isDark(c)) {
        desktop::bevel(p,c,playArea,true);
        c.outline(p,nuski::ui::inset(playArea,1,1),{5,10,16,176},0,1);
        return;
    }
    c.fill(p, {playArea.x, playArea.y, playArea.width, 1.0f}, kWin98Shadow);
    c.fill(p, {playArea.x, playArea.y, 1.0f, playArea.height}, kWin98Shadow);
    c.fill(p, {playArea.x + 1.0f, playArea.y + 1.0f, std::max(0.0f, playArea.width - 2.0f), 1.0f},
           kWin98DarkShadow);
    c.fill(p, {playArea.x + 1.0f, playArea.y + 1.0f, 1.0f, std::max(0.0f, playArea.height - 2.0f)},
           kWin98DarkShadow);
    c.fill(p, {playArea.x, playArea.bottom() - 1.0f, playArea.width, 1.0f}, kWin98Light);
    c.fill(p, {playArea.right() - 1.0f, playArea.y, 1.0f, playArea.height}, kWin98Light);
}

void CardTableWidget::paintGuidanceBanner(nuski::gfx::Painter& p, nuski::ui::UiContext& c) {
    if (!engine_) return;
    const auto& state = engine_->state();
    const nuski::gfx::RectF bar{bounds.x, bounds.y, bounds.width, kBannerHeight};
    const auto title = gameInfo(state.id).name;
    const auto deal = "Deal #" + std::to_string(state.seed);
    const float available = bar.width - std::ceil(c.width(title,14,700)) - std::ceil(c.width(deal,13)) - 96;
    const auto style = desktop::styleOf(*this);
    if (guidance_.activeHint) {
        const auto& hint = *guidance_.activeHint;
        auto text = formatHintTooltipText(hint);
        if (c.width(text,13) + 34 > available) text = hint.headline;
        desktop::titleBand(p,c,bar,style,desktop::Icon::Cards,title,deal,text,true);
        return;
    }
    std::string rule = guidedMode_ ? guidance_.ruleReminder : std::string{};
    if (autoCompleting_) rule = "Auto-completing    |    Esc to stop";
    else if (guidedMode_ && !guidance_.hoverTargets.empty()) {
        const int pile = dragging_ ? dragSrcPile_ : selectedPile_ >= 0 ? selectedPile_ : hoverPile_;
        const int card = dragging_ ? dragSrcCardIdx_ : selectedPile_ >= 0 ? selectedCardIdx_ : hoverCardIdx_;
        const auto uid = lookupUid(state,pile,card);
        if (uid < anim_.visuals().size()) {
            const auto& v = anim_.visuals()[uid];
            if (v.card.faceUp() && v.displayFaceUp)
                rule = v.card.formalName() + "    |    " + guidance_.hoverTargets.front().shortWhy;
        }
    }
    if (rule == guidance_.ruleReminder && c.width(rule,12.5f)+3 > available)
        rule = guidance_.compactReminder;
    if (keyIndex_>=0 && !value.empty()) rule=value;
    desktop::titleBand(p,c,bar,style,desktop::Icon::Cards,title,deal,rule);
}

void CardTableWidget::paintPileSlots(nuski::gfx::Painter& p, nuski::ui::UiContext& c) {
    if (engine_ == nullptr) return;
    const auto& s = engine_->state();
    const std::size_t count = std::min(s.piles.size(), pileBounds_.size());

    for (std::size_t i = 0; i < count; ++i) {
        const auto& pile = s.piles[i];
        if (!shouldPaintEmptySlot(s.id, pile)) continue;
        const auto origin = pileOrigin(pile, cardW_, cardH_);
        const nuski::gfx::RectF slotBox{std::round(bounds.x + origin.x),
                                        std::round(bounds.y + origin.y), cardW_, cardH_};
        if (pile.cards.empty()) paintEmptySlotWell(p, c, slotBox, slotRegions_[slotVariantForPile(s.id, pile)]);
        if (!shouldShowPileLabel(s.id, pile)) continue;
        if (gameInfo(s.id).category == GameCategory::Patience &&
            (pile.role == PileRole::FreeCell || pile.role == PileRole::Foundation) && s.id != GameId::Pyramid) {
            if (i > 0 && s.piles[i - 1].role == pile.role) continue;
            std::size_t end = i;
            while (end + 1 < count && s.piles[end + 1].role == pile.role) ++end;
            auto group = slotBox;
            group.width += pileOrigin(s.piles[end], cardW_, cardH_).x - origin.x;
            const bool runs = isTenColumnGame(s.id) && s.id != GameId::FortyThieves;
            paintPileLabel(p, c, pile.role == PileRole::FreeCell ? "Free cells" :
                           runs ? "Completed runs" : "Foundations", group, bounds, true);
        } else {
            std::string name = pile.label;
            if (pile.role == PileRole::Stock && name == "Stock")
                name += "  " + std::to_string(pile.cards.size());
            if (s.id == GameId::Canfield && pile.role == PileRole::Reserve)
                name = "Reserve  " + std::to_string(pile.cards.size());
            paintPileLabel(p, c, name, slotBox, bounds);
        }
    }
}

void CardTableWidget::paintCribbageBoard(nuski::gfx::Painter& p, nuski::ui::UiContext& c) {
    if (engine_ == nullptr || !engine_->state().cribbage.visible) return;
    const auto& cb = engine_->state().cribbage;
    if (bounds.width < 705) {
        const auto count = "Count  " + std::to_string(cb.runningCount) + "/31";
        c.text(p, {bounds.right()-108,bounds.y+50,100,23},count,kWin98Light,12,true,true,700);
        return;
    }
    const nuski::gfx::RectF board{bounds.right() - 252.0f, bounds.y + kBannerHeight + 10.0f, 240.0f, 124.0f};

    drawBevelRaised(p, c, board, c.theme.surface);

    const nuski::gfx::RectF headerBox{board.x + 5.0f, board.y + 5.0f, board.width - 10.0f, 20.0f};
    drawBevelSunken(p, c, headerBox, c.theme.surfaceSunken);
    const std::string hdrText = "Cribbage Board   Count: " + std::to_string(cb.runningCount) + "/31";
    c.text(p, {headerBox.x + 6.0f, headerBox.y + 2.0f, headerBox.width - 12.0f, 16.0f},
           hdrText, c.theme.text, 11.0f, false, true, 700);

    const std::string scoreLine = "You: " + std::to_string(cb.playerScore) +
                                  "/121   Opponent: " + std::to_string(cb.aiScore) + "/121";
    c.text(p, {board.x + 7.0f, board.y + 28.0f, board.width - 14.0f, 15.0f},
           scoreLine, c.theme.text, 11.0f, false, true, 400);

    const nuski::gfx::RectF walnutTrack{board.x + 5.0f, board.y + 46.0f, board.width - 10.0f, 73.0f};
    drawBevelSunken(p, c, walnutTrack, {110, 78, 50, 255});

    for (int hole = 1; hole <= 120; ++hole) {
        const auto hp = cribbageHolePos(board, hole, true);
        const auto ha = cribbageHolePos(board, hole, false);
        c.fill(p, {std::round(hp.x - 1.0f), std::round(hp.y - 1.0f), 2.0f, 2.0f},
               {32, 18, 10, 235}, 0.0f);
        c.fill(p, {std::round(ha.x - 1.0f), std::round(ha.y - 1.0f), 2.0f, 2.0f},
               {32, 18, 10, 235}, 0.0f);
    }
    const auto fin = cribbageHolePos(board, 121, true);
    c.fill(p, {std::round(fin.x - 2.0f), std::round(fin.y - 2.0f), 4.0f, 4.0f},
           {208, 178, 96, 255}, 0.0f);

    drawPegPin(p, c, cribbageHolePos(board, cb.playerPrev, true), {148, 36, 32, 255}, false);
    drawPegPin(p, c, cribbageHolePos(board, cb.playerScore, true), {196, 44, 38, 255}, true);
    drawPegPin(p, c, cribbageHolePos(board, cb.aiPrev, false), {24, 52, 124, 255}, false);
    drawPegPin(p, c, cribbageHolePos(board, cb.aiScore, false), {36, 84, 172, 255}, true);
}

void CardTableWidget::paintCards(nuski::gfx::Painter& p, nuski::ui::UiContext& c) {
    std::vector<const CardVisual*> ordered;
    ordered.reserve(CardAnimController::kMaxCards);
    for (const auto& v : anim_.visuals()) {
        if (v.present && v.posElapsed >= 0) ordered.push_back(&v);
    }
    const std::uint8_t activePeek = peekActive_ ? peekUid_ : 255u;
    std::sort(ordered.begin(), ordered.end(), [activePeek](const CardVisual* a, const CardVisual* b) {
        return effectiveZOrder(*a, activePeek) < effectiveZOrder(*b, activePeek);
    });
    // A pile casts one soft shadow. Retain just the exposed paper edges
    // and any moving cards, including a card revealed during a drag.
    const CardVisual* last = nullptr;
    bool inStack = false;
    for (std::size_t i = 0; i < ordered.size(); ++i) {
        const auto& v = *ordered[i];
        const bool fixed = !v.isDragged && v.curRot == 0.f && v.scaleX > .9999f &&
                           v.curX == v.pos.target().x && v.curY == v.pos.target().y &&
                           !v.isHovered && !v.isSelected && !v.isHinted && v.card.uid() != activePeek;
        const bool stacked = fixed && engine_ &&
            engine_->state().piles[v.pileIndex].fan == PileFan::Stacked;
        if (stacked && i + 1 < ordered.size()) {
            const auto& above = *ordered[i + 1];
            if (above.pileIndex == v.pileIndex && !above.isDragged && !above.isHovered &&
                above.scaleX > .9999f && above.curX == v.curX && above.curY == v.curY) continue;
        }
        const bool layered = stacked && inStack && last && v.pileIndex == last->pileIndex;
        paintSingleCard(p, c, v, layered);
        inStack = stacked;
        last = &v;
    }
}

void CardTableWidget::paintSingleCard(nuski::gfx::Painter& p, nuski::ui::UiContext& c, const CardVisual& v, bool layered) {
    const float pxScale = c.scale;
    const bool stackSel = isCardInSelectedStack(v, selectedPile_, selectedCardIdx_, engine_);
    const bool isSel = v.isSelected | stackSel;
    const bool peekThis = peekActive_ & (peekUid_ == v.card.uid()) & v.displayFaceUp;
    const GameState* st = (engine_ != nullptr) ? &engine_->state() : nullptr;
    const bool handNudge = guidedMode_ & v.isPlayable & !v.isDragged & !isSel &
                           isSouthPlayerHand(st, v.pileIndex) &
                           handHasPartialPlayables(st, anim_.visuals());
    const float bonusElev = (peekThis ? 0.55f : 0.0f) + (isSel ? 0.35f : 0.0f);
    const float elev = std::clamp(computeCardEffectiveElev(v) + bonusElev, 0.0f, 1.0f);
    const float cx = bounds.x + v.curX + v.curWiggle + cardW_ * 0.5f;
    const float cy = bounds.y + v.curY - v.hoverPop - (handNudge ? 4.0f : 0.0f) - elev * 4.0f + cardH_ * 0.5f;
    const float drawW = std::max(3.0f, cardW_ * v.scaleX);
    nuski::gfx::RectF physRect{
        (cx - drawW * 0.5f) * pxScale, (cy - cardH_ * 0.5f) * pxScale, drawW * pxScale, cardH_ * pxScale};
    if (v.curRot == 0.f && v.scaleX > .9999f && !v.isDragged) {
        physRect = {std::round(physRect.x), std::round(physRect.y),
                    std::round(physRect.width), std::round(physRect.height)};
    }
    const float cornerPx = physicalCardCornerPx(cardW_, pxScale);
    const auto cardRadii = nuski::gfx::CornerRadii::uniform(cornerPx);

    if (!layered) {
        const float s = std::clamp(cardW_ / 104.f, .7f, 1.6f) * pxScale;
        p.drawShadowRotated(physRect, cardRadii, {(.8f + 4.f * elev) * s, (2.6f + 8.f * elev) * s},
                            (3.2f + 5.5f * elev) * s, {1, 8, 12, 100}, v.curRot);
        const auto contact = static_cast<std::uint8_t>(114.f * (1.f - elev));
        p.drawShadowRotated(physRect, cardRadii, {0.f, 1.f * s}, 1.f * s, {0, 0, 0, contact}, v.curRot);
    }

    const bool showFace = v.displayFaceUp & (v.card.uid() < 108u);
    auto regOpt = showFace ? faceRegions_[v.card.faceId()] : backRegion_;
    auto inkRect = physRect;
    if (showFace && st && !peekThis && !v.isDragged && v.scaleX > .9999f &&
        v.pileIndex >= 0 && v.indexInPile >= 0 && static_cast<std::size_t>(v.pileIndex) < st->piles.size()) {
        const auto& pile = st->piles[v.pileIndex];
        const auto next = static_cast<std::size_t>(v.indexInPile + 1);
        if (pile.fan == PileFan::Down && next < pile.cards.size()) {
            const auto& above = anim_.visuals()[pile.cards[next].uid()];
            const float step = above.curY - v.curY;
            if (!above.isDragged && above.scaleX > .9999f && std::abs(above.curX - v.curX) < .5f &&
                step > 0 && step < cardH_ * .28f && std::abs(v.curRot) < .001f && std::abs(above.curRot) < .001f) {
                auto& band = bandRegions_[v.card.faceId()];
                if (!regionValid(c,band)) {
                    const auto height = std::lround(printHeight_ * (90.f / 280.f));
                    band = cardSprite(c, v.card, faceStyle_, backStyle_, printWidth_, height, true);
                }
                if (band) {
                    regOpt = band;
                    inkRect.height = std::round(std::min(physRect.height * (90.f / 280.f),
                        std::max(2.f * cornerPx, step * pxScale * 1.52f)));
                }
            }
        }
    }
    if (regOpt) {
        nuski::gfx::SpriteOptions opts{};
        opts.tint = cardSpriteTint(v.scaleX, isSel);
        opts.flags = nuski::gfx::Bilinear;
        opts.rotationRadians = v.curRot;
        opts.cornerRadius = cornerPx;
        p.drawSpriteEx(inkRect, *regOpt, opts);
    }

    const auto edge = darkPrint_ ? nuski::gfx::Rgba8{170,195,225,155} : nuski::gfx::Rgba8{16,22,32,142};
    p.drawRoundedRectRotated(physRect,cardRadii,{0,0,0,0},pxScale,edge,v.curRot);

    const bool isVp = (st != nullptr) && (st->id == GameId::VideoPoker);
    paintCardOutlineOverlay(p, c, v, physRect, cardRadii, cx, cy, cardH_, stackSel, isVp);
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
    if (!pileHasVisibleCards(s, hint.move.srcPile)) {
        const auto srcBox = pileHighlightRect(s, pileBounds_, pileCardPositions_, hint.move.srcPile,
                                              cardW_, cardH_, bounds);
        if (!srcBox.empty()) drawRoundedLandingTarget(p, c, srcBox, cardW_, false);
    }

    const auto dstBox = pileHighlightRect(s, pileBounds_, pileCardPositions_, hint.move.dstPile,
                                          cardW_, cardH_, bounds);
    if (!dstBox.empty()) drawRoundedLandingTarget(p, c, dstBox, cardW_, true);

    for (const auto& ar : actionRects_) {
        if ((hint.move.kind == Move::Kind::Action) & (ar.code == hint.move.actionCode)) {
            drawActionFocusOutline(p, c, expandRect(shiftRect(ar.rect, bounds.x, bounds.y), 2.0f));
        }
    }
}

void CardTableWidget::paintActionButtons(nuski::gfx::Painter& p, nuski::ui::UiContext& c) {
    for (const auto& ar : actionRects_) {
        const auto winRect = shiftRect(ar.rect, bounds.x, bounds.y);
        const bool isHoverBtn = (hoverActionCode_ == ar.code);
        const bool isPressedBtn = pointerDown_ && pressedAction_ == ar.code && isHoverBtn && ar.enabled;
        desktop::paintButton(p,c,winRect,desktop::styleOf(*this),ar.label,ar.enabled,ar.primary,isHoverBtn,isPressedBtn,12);
    }
}

void CardTableWidget::paintVictoryCascadeAndStamp(nuski::gfx::Painter& p, nuski::ui::UiContext& c) {
    if (!anim_.cascadeActive()) return;
    const float pxScale = c.scale;
    const float cornerPx = physicalCardCornerPx(cardW_, pxScale);
    paintCascadeTrails(p, anim_.trailStamps(), faceRegions_, bounds, cardW_, cardH_, pxScale, cornerPx);
    paintCascadeLiveCards(p, anim_.cascadeCards(), faceRegions_, bounds, cardW_, cardH_, pxScale, cornerPx);
    const GameState dummy{};
    const GameState& st = (engine_ != nullptr) ? engine_->state() : dummy;
    paintVictoryNoticeDialog(p,c,bounds,st,anim_.stampProgress(),pressedAction_ == kVictoryDismissCode,desktop::styleOf(*this));
}

void CardTableWidget::paintSeatHeaders(nuski::gfx::Painter& p, nuski::ui::UiContext& c) {
    if (engine_ == nullptr) return;
    const auto& s = engine_->state();
    float top, h;
    computePlayVertical(engine_, autoCompleting_, effectiveW(bounds), effectiveH(bounds), top, h);
    if (s.id == GameId::VideoPoker) {
        paintPokerSchedule(p,c,s,{bounds.x,bounds.y+top,bounds.width,h});
    } else if (gameInfo(s.id).seats < 2u) return;
    if (gameInfo(s.id).category == GameCategory::TrickTaking &&
        std::none_of(s.piles.begin(), s.piles.end(), [](const auto& pile) {
            return pile.role == PileRole::TrickCenter && !pile.cards.empty();
        })) {
        const auto text = "Round " + std::to_string(s.roundNumber) + "    /    " + s.phaseLabel;
        const float width = std::min(360.f, bounds.width * .36f);
        const float mid = std::round(bounds.y + top + h * .48f);
        const float x = std::round(bounds.x + (bounds.width - width) * .5f);
        const float size = bounds.width < 800 ? 12 : 14;
        c.text(p, {x,mid-13,width,26},text,kWin98Light,size,true,true,700);
        for (const auto y : {mid-17,mid+17}) c.fill(p,{x,y,width,1},{247,241,197,95});
    }
    std::array<bool, 4> drawn{};
    const std::size_t count = std::min(s.piles.size(), pileBounds_.size());
    for (std::size_t i = 0; i < count; ++i) {
        const auto& pile = s.piles[i];
        if (pile.seat < 0 || pile.seat >= 4 || pile.role == PileRole::TrickCenter) continue;
        if (drawn[static_cast<std::size_t>(pile.seat)]) continue;
        drawn[static_cast<std::size_t>(pile.seat)] = true;
        paintOneSeatBadge(p, c, s, pile, pileBounds_[i], bounds);
    }
}

} // namespace bc98
