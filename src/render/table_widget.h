// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include "bc98/catalog.h"
#include "bc98/game.h"
#include "bc98/guidance.h"
#include "render/card_anim.h"

#include <nuski/gfx/atlas.h>
#include <nuski/ui/widget.h>

#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace bc98 {

class CardTableWidget : public nuski::ui::Widget {
public:
    CardTableWidget();

    void setEngine(CardEngine* engine) noexcept { engine_ = engine; }
    void setStyles(BackStyle back, FaceStyle face, FeltStyle felt);
    void setGuidedMode(bool enabled);
    void setReducedMotion(bool reduced);

    BackStyle backStyle() const noexcept { return backStyle_; }
    FaceStyle faceStyle() const noexcept { return faceStyle_; }
    FeltStyle feltStyle() const noexcept { return feltStyle_; }
    bool guidedMode() const noexcept { return guidedMode_; }

    // Synchronize after any deal, move, undo, redo, or AI step.
    void syncState(const std::vector<GameEvent>& events, bool instant = false);
    void triggerHint();
    void clearHint();
    void triggerVictoryStampDemo();

    // Returns true if another animation frame is needed (wired into WindowSession::onTick).
    bool tick(double dtSeconds);

    // Callbacks to shell/audio/persistence.
    std::function<void(const std::vector<GameEvent>&)> onGameEvents;
    std::function<void(float normX)> onCascadeBounce;
    std::function<void()> onRequestFrame;
    std::function<void()> onStateChanged;

    const GuidanceState& guidance() const noexcept { return guidance_; }

    nuski::gfx::SizeF measure(float availW, float availH) override;
    void arrange(nuski::gfx::RectF box) override;
    void paint(nuski::gfx::Painter& p, nuski::ui::UiContext& c) override;
    bool onPointer(const nuski::window::PointerButtonEvent& e, nuski::ui::UiContext& c) override;
    bool onMove(const nuski::window::PointerMoveEvent& e, nuski::ui::UiContext& c) override;
    bool onKey(const nuski::window::KeyEvent& e, nuski::ui::UiContext& c) override;

private:
    struct HitResult {
        int pileIndex{-1};
        int cardIndex{-1};
        std::uint8_t cardUid{255};
    };

    struct ActionHitRect {
        int code{0};
        nuski::gfx::RectF rect{};
        std::string label;
        bool enabled{true};
        bool primary{false};
    };

    void ensureAtlasSprites(nuski::ui::UiContext& c);
    void computeLayout();
    void computeCardDimensions(float& outW, float& outH) const noexcept;
    nuski::gfx::Vec2 pileOrigin(const Pile& pile, float cardW, float cardH) const noexcept;
    HitResult hitTestCard(float x, float y) const;
    int hitTestDropPile(float x, float y) const;
    int hitTestActionButton(float x, float y) const;
    void recomputeGuidance();
    bool tryApplyMove(const Move& m);
    bool tryDoubleClickAutoMove(int pileIdx, int cardIdx);
    void paintFeltAndVignette(nuski::gfx::Painter& p, nuski::ui::UiContext& c);
    void paintGuidanceBanner(nuski::gfx::Painter& p, nuski::ui::UiContext& c);
    void paintPileSlots(nuski::gfx::Painter& p, nuski::ui::UiContext& c);
    void paintCribbageBoard(nuski::gfx::Painter& p, nuski::ui::UiContext& c);
    void paintCards(nuski::gfx::Painter& p, nuski::ui::UiContext& c);
    void paintSingleCard(nuski::gfx::Painter& p, nuski::ui::UiContext& c, const CardVisual& v);
    void paintHoverTargetsAndHint(nuski::gfx::Painter& p, nuski::ui::UiContext& c);
    void paintActionButtons(nuski::gfx::Painter& p, nuski::ui::UiContext& c);
    void paintVictoryCascadeAndStamp(nuski::gfx::Painter& p, nuski::ui::UiContext& c);
    void paintSeatHeaders(nuski::gfx::Painter& p, nuski::ui::UiContext& c);

    CardEngine* engine_{nullptr};
    BackStyle backStyle_{BackStyle::ManilaFolder};
    FaceStyle faceStyle_{FaceStyle::Standard98};
    FeltStyle feltStyle_{FeltStyle::RegulationGreen98};
    bool guidedMode_{true};

    CardAnimController anim_;
    std::vector<std::vector<nuski::gfx::Vec2>> pileCardPositions_;
    std::vector<nuski::gfx::RectF> pileBounds_;
    std::vector<ActionHitRect> actionRects_;
    std::vector<Move> legalMoves_;
    GuidanceState guidance_;

    float cardW_{80.0f};
    float cardH_{112.0f};
    float lastLayoutW_{0.0f};
    float lastLayoutH_{0.0f};

    // Atlas cache regions (re-checked per frame against current style key).
    std::uint64_t bakedStyleKey_{0};
    std::optional<nuski::gfx::AtlasRegion> feltRegion_;
    std::optional<nuski::gfx::AtlasRegion> backRegion_;
    std::array<std::optional<nuski::gfx::AtlasRegion>, 5> slotRegions_{};
    std::array<std::optional<nuski::gfx::AtlasRegion>, 108> faceRegions_{};

    // Pointer / drag / hover state.
    int hoverPile_{-1};
    int hoverCardIdx_{-1};
    int hoverActionCode_{-1};
    bool pointerDown_{false};
    bool dragging_{false};
    int dragSrcPile_{-1};
    int dragSrcCardIdx_{-1};
    nuski::gfx::Vec2 dragStartMouse_{};
    nuski::gfx::Vec2 dragLastMouse_{};
    nuski::gfx::Vec2 dragGrabOffset_{};
    std::vector<std::uint8_t> dragUids_;
    int selectedPile_{-1};
    int selectedCardIdx_{-1};
    double lastClickTime_{0.0};
    int lastClickPile_{-1};
    int lastClickCardIdx_{-1};
    double clockSeconds_{0.0};
    double aiTimer_{0.0};
    double autoCompleteTimer_{0.0};
    bool autoCompleting_{false};
    bool peekActive_{false};
    std::uint8_t peekUid_{255};
};

} // namespace bc98
