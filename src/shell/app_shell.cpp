// SPDX-License-Identifier: GPL-3.0-only
#include "shell/app_shell.h"

#include "bc98/audio_cues.h"
#include "bc98/bakery.h"
#include "bc98/guidance.h"
#include "persist/form52b_pdf.h"

#include <nuski/agent/agent_bridge.h>
#include <nuski/agent/visual_diff.h>
#include <nuski/core/event_loop.h>
#include <nuski/core/fs.h>
#include <nuski/gfx/font.h>
#include <nuski/gfx/image.h>
#include <nuski/gfx/software_backend.h>
#include <nuski/ui/controls.h>
#include <nuski/ui/data_views.h>
#include <nuski/ui/icons.h>
#include <nuski/ui/layout.h>
#include <nuski/ui/scroll_area.h>
#include <nuski/ui/text_controls.h>

#include <algorithm>
#include <array>
#include <cctype>
#include <charconv>
#include <chrono>
#include <cmath>
#include <iomanip>
#include <iostream>
#include <optional>
#include <sstream>
#include <system_error>
#include <vector>

namespace bc98 {
namespace {

using nuski::WeakRef;
using nuski::gfx::AtlasRegion;
using nuski::gfx::Painter;
using nuski::gfx::RectF;
using nuski::gfx::SizeF;
using nuski::ui::Action;
using nuski::ui::ActionRegistry;
using nuski::ui::Align;
using nuski::ui::Button;
using nuski::ui::ButtonSize;
using nuski::ui::ButtonVariant;
using nuski::ui::CommandPalette;
using nuski::ui::Direction;
using nuski::ui::Divider;
using nuski::ui::FlexBox;
using nuski::ui::FlowBox;
using nuski::ui::FocusReason;
using nuski::ui::InterfaceStyle;
using nuski::ui::Label;
using nuski::ui::LineEdit;
using nuski::ui::MenuBar;
using nuski::ui::ModalDialog;
using nuski::ui::OverlayStack;
using nuski::ui::PointerMoveEvent;
using nuski::ui::PopupMenu;
using nuski::ui::ScrollArea;
using nuski::ui::StatusBar;
using nuski::ui::TableView;
using nuski::ui::ToolBar;
using nuski::ui::UiContext;
using nuski::ui::Widget;
using nuski::window::CursorShape;
using nuski::window::Key;
using nuski::window::ModCtrl;
using nuski::window::ModNone;
using nuski::window::ModShift;

constexpr std::string_view kUndoIconSvg =
    "<svg viewBox='0 0 24 24' fill='none' stroke='white' stroke-width='2' stroke-linecap='round' stroke-linejoin='round'>"
    "<path d='M 9 14 L 4 9 L 9 4'/>"
    "<path d='M 20 20 A 8 8 0 0 0 12 9 L 4 9'/>"
    "</svg>";

constexpr std::string_view kRedoIconSvg =
    "<svg viewBox='0 0 24 24' fill='none' stroke='white' stroke-width='2' stroke-linecap='round' stroke-linejoin='round'>"
    "<path d='M 15 14 L 20 9 L 15 4'/>"
    "<path d='M 4 20 A 8 8 0 0 1 12 9 L 20 9'/>"
    "</svg>";

class SurfaceBox final : public FlexBox {
public:
    explicit SurfaceBox(Direction dir = Direction::Column, float gapPx = 0.0f, float padPx = 0.0f)
        : FlexBox(dir, gapPx, padPx) {}

    void paint(Painter& p, UiContext& c) override {
        c.fill(p, bounds, c.theme.surface);
        c.fill(p, {bounds.x, bounds.y, 1.0f, bounds.height}, c.theme.border);
    }
};

class CursorOverlayRoot final : public desktop::Root {
public:
    std::function<void()> onPointerStateChanged;
    std::function<void(bool)> onOverlayChanged;
    std::function<void(PopupMenu&)> populateCursorSubmenu, populateGameMenu;

    void setCursorStyle(CursorStyle style) {
        if (style_ == style) return;
        style_ = style;
        cachedStyle_.reset();
        cachedRegion_.reset();
        hotX_ = 0;
        hotY_ = 0;
        requestFrame();
    }

    CursorStyle cursorStyle() const noexcept { return style_; }
    bool pointerInside() const noexcept { return pointerInside_; }

    Widget* hitTest(float x, float y) override {
        if (visible && nuski::ui::contains(clippedBounds, x, y)) {
            notePointer(x, y);
        }
        return OverlayStack::hitTest(x, y);
    }

    bool onMove(const PointerMoveEvent& e, UiContext& c) override {
        const bool handled = OverlayStack::onMove(e, c);
        if (nuski::ui::contains(clippedBounds, e.x, e.y)) {
            notePointer(e.x, e.y);
            return handled || (style_ != CursorStyle::SystemDefault);
        }
        return handled;
    }

    void arrange(RectF box) override {
        attachCursorSubmenuIfNeeded();
        OverlayStack::arrange(box);
        if (const bool open=top()!=nullptr; open!=overlayOpen_) {
            overlayOpen_=open;
            if (onOverlayChanged) onOverlayChanged(open);
        }
    }

protected:
    void paintForeground(Painter& p, UiContext& c) override {
        updatePointerLeaveOrBlur(c);
        if (style_ == CursorStyle::SystemDefault || !pointerInside_) return;
        ensureSprite(c);
        if (!cachedRegion_) return;
        p.setSpriteAtlas(&c.sprites.atlas);
        const RectF logical{
            pointerX_ - static_cast<float>(hotX_) * 0.5f,
            pointerY_ - static_cast<float>(hotY_) * 0.5f,
            32.0f,
            32.0f,
        };
        p.drawSprite(c.physical(logical), *cachedRegion_, {255, 255, 255, 255}, nuski::gfx::Bilinear);
    }

private:
    bool overlayOpen_{};
    void notePointer(float x, float y) {
        const bool wasInside = pointerInside_;
        const bool moved = !wasInside || std::fabs(x - pointerX_) > 0.25f ||
                           std::fabs(y - pointerY_) > 0.25f;
        pointerX_ = x;
        pointerY_ = y;
        pointerInside_ = true;
        if (!wasInside && onPointerStateChanged) onPointerStateChanged();
        if (moved && style_ != CursorStyle::SystemDefault) requestFrame();
    }

    void attachCursorSubmenuIfNeeded() {
        if (!populateCursorSubmenu) return;
        auto* menu = dynamic_cast<PopupMenu*>(top());
        if (menu && menu->semanticId=="app/menubar/game/popup" && populateGameMenu &&
            !menu->find("app/menubar/game/popup/favorites")) populateGameMenu(*menu);
        if (!menu || menu->semanticId != "app/menubar/view/popup") return;
        if (menu->find("app/menubar/view/popup/mouse_cursor") != nullptr) return;
        menu->addSeparator();
        menu->addSubmenu("mouse_cursor", "Mouse Cursor", populateCursorSubmenu);
    }

    void updatePointerLeaveOrBlur(const UiContext& c) {
        const Widget* curTop = top();
        const bool overlaySwitched = (curTop != prevTop_);
        prevTop_ = curTop;
        const bool hasLiveTarget = (c.hovered() != nullptr) || (c.captured() != nullptr);
        if (overlaySwitched && c.focused() != nullptr) {
            sawHoverSinceOverlay_ = false;
        }
        if (hasLiveTarget) {
            sawHoverSinceOverlay_ = true;
            return;
        }
        const bool lostFocus = (c.focused() == nullptr);
        if (pointerInside_ && (lostFocus || sawHoverSinceOverlay_)) {
            pointerInside_ = false;
            sawHoverSinceOverlay_ = false;
            if (onPointerStateChanged) onPointerStateChanged();
        }
    }

    void ensureSprite(UiContext& c) {
        if (cachedStyle_ == style_ && cachedRegion_ && c.sprites.atlas.valid(*cachedRegion_)) {
            return;
        }
        int hx = 0;
        int hy = 0;
        RgbaImage baked = bakeCursorSprite(style_, hx, hy);
        hotX_ = hx;
        hotY_ = hy;
        cachedStyle_ = style_;
        if (baked.width == 0u || baked.height == 0u || baked.pixels.empty()) {
            cachedRegion_.reset();
            return;
        }
        const std::string key = "bc98:cursor:" + std::to_string(static_cast<int>(style_));
        if (auto found = c.sprites.find(key)) {
            cachedRegion_ = found;
            return;
        }
        nuski::gfx::Image img{baked.width, baked.height, std::move(baked.pixels)};
        cachedRegion_ = c.sprites.get(key, img);
    }

    CursorStyle style_{CursorStyle::SystemDefault};
    std::optional<CursorStyle> cachedStyle_;
    std::optional<AtlasRegion> cachedRegion_;
    int hotX_{0};
    int hotY_{0};
    float pointerX_{0.0f};
    float pointerY_{0.0f};
    bool pointerInside_{false};
    bool sawHoverSinceOverlay_{false};
    const Widget* prevTop_{nullptr};
};

std::filesystem::path resolveAssetsDir() {
    std::error_code ec;
#ifdef __linux__
    const auto exe = std::filesystem::read_symlink("/proc/self/exe",ec);
    if (!ec) {
        auto installed = exe.parent_path().parent_path() / "share/boringcards98/assets";
        if (std::filesystem::exists(installed / "fonts/LiberationSans-Regular.ttf",ec)) return installed;
    }
#endif
#ifdef BC98_ASSETS_DIR
    const std::filesystem::path compiled(BC98_ASSETS_DIR);
    if (std::filesystem::exists(compiled, ec) && !ec) return compiled;
#endif
    const std::filesystem::path local = std::filesystem::current_path(ec) / "assets";
    if (std::filesystem::exists(local, ec) && !ec) return local;
    return {};
}

std::filesystem::path resolveAudioDir() {
    std::error_code ec;
    const auto assets = resolveAssetsDir();
    if (!assets.empty()) {
        const auto audio = assets / "audio";
        if (std::filesystem::exists(audio, ec) && !ec) return audio;
    }
    return {};
}

std::filesystem::path resolveFontPath() {
    std::error_code ec;
    const auto local = resolveAssetsDir() / "fonts/LiberationSans-Regular.ttf";
    if (std::filesystem::exists(local, ec) && !ec) return local;
#ifdef BC98_FALLBACK_FONT
    const std::filesystem::path bundled(BC98_FALLBACK_FONT);
    if (std::filesystem::exists(bundled, ec) && !ec) return bundled;
#endif
    if (auto sys = nuski::gfx::defaultSystemFont()) {
        if (sys->path.extension() == ".ttf") return sys->path;
    }
    for (const auto& info : nuski::gfx::discoverSystemFonts()) {
        if (info.path.extension() == ".ttf") return info.path;
    }
    return {};
}

std::string formatMmSs(double seconds) {
    const auto total = static_cast<std::uint64_t>(std::max(0.0, seconds));
    std::ostringstream oss;
    oss << std::setw(2) << std::setfill('0') << (total / 60u) << ':'
        << std::setw(2) << std::setfill('0') << (total % 60u);
    return oss.str();
}

std::uint32_t parseSeedOrFallback(std::string_view text, std::uint32_t fallback) noexcept {
    std::uint64_t val = 0;
    bool hasDigit = false;
    for (char ch : text) {
        if (ch >= '0' && ch <= '9') {
            hasDigit = true;
            val = std::min<std::uint64_t>(0xFFFFFFFFull, val * 10u + static_cast<std::uint64_t>(ch - '0'));
        }
    }
    return (hasDigit && val > 0u) ? static_cast<std::uint32_t>(val) : fallback;
}

std::string sanitizeFilenameToken(std::string_view text) {
    std::string out;
    out.reserve(text.size());
    for (char ch : text) {
        const bool ok = std::isalnum(static_cast<unsigned char>(ch)) != 0 || ch == '-' || ch == '_';
        out.push_back(ok ? ch : '_');
    }
    return out;
}

std::string_view bossIndustryFilename(BossIndustry industry) noexcept {
    switch (industry) {
    case BossIndustry::Finance: return "Q4_Budget.xls";
    case BossIndustry::Tech: return "Sprint_Ops.xls";
    case BossIndustry::Sales: return "Q4_Pipeline.xls";
    case BossIndustry::Education: return "Enrollment.xls";
    case BossIndustry::Automotive: return "Service_Bay.xls";
    case BossIndustry::Logistics: return "Freight_Log.xls";
    case BossIndustry::Count: break;
    }
    return "Q4_Budget.xls";
}

bool renderSettledPng(nuski::app::WindowSession& session, unsigned width, unsigned height,
                      const std::filesystem::path& outPath) {
    auto& ctx = session.context();
    auto& root = session.root();
    nuski::gfx::DrawList drawList;
    ctx.RenderFrame(root, drawList, static_cast<float>(width), static_cast<float>(height), 1.0f);
    ctx.RenderFrame(root, drawList, static_cast<float>(width), static_cast<float>(height), 1.0f);

    nuski::gfx::SoftwareBackend backend;
    if (!backend.resize(width, height, nuski::gfx::FramebufferFormat::RGBA8)) return false;
    const auto clear = nuski::gfx::Rgba8::unpack(ctx.theme.window.rgba8());
    backend.render(drawList, ctx.glyphs.atlas, ctx.sprites.atlas, clear);

    const auto image = nuski::agent::copyUnpremultipliedRgba(backend);
    const auto png = nuski::gfx::encodePng(image);
    if (png.empty()) return false;

    std::error_code ec;
    if (!outPath.parent_path().empty()) {
        std::filesystem::create_directories(outPath.parent_path(), ec);
    }
    return nuski::core::AtomicFile::write(
        outPath, std::string_view(reinterpret_cast<const char*>(png.data()), png.size()));
}

void populateMenuBar(MenuBar& bar) {
    bar.addMenu("game", "Game",
                {"game.new", "game.redeal", "game.daily", "", "game.picker", "game.unfinished",
                 "game.favorite", "", "game.quit"});
    bar.addMenu("edit", "Edit",
                {"edit.undo", "edit.redo", "", "edit.hint", "edit.autocomplete"});
    bar.addMenu("view", "View",
                {"view.manual", "view.guided", "view.reduced_motion", "",
                 "view.preferences", "view.boss_key", "view.palette", "view.devtools"});
    bar.addMenu("deck", "Deck & Table",
                {"deck.catalog", "",
                 "style.back.16", "style.back.17", "style.back.0", "style.back.1", "style.back.6", "style.back.9",
                 "", "style.face.0", "style.face.2", "style.face.8", "style.face.9",
                 "", "style.felt.0", "style.felt.5", "style.felt.6", "style.felt.8"});
    std::vector<std::string> appearance{"view.desktop", "desktop.dark", "desktop.match", ""};
    for (const auto& look : desktops) appearance.push_back("desktop." + std::string(look.code));
    bar.addMenu("desktop", "Desktop", std::move(appearance));
    bar.addMenu("audio", "Audio",
                {"audio.mute", "",
                 "audio.ambience.0", "audio.ambience.1", "audio.ambience.2",
                 "audio.ambience.3", "audio.ambience.4", "audio.ambience.5",
                 "audio.ambience.mute_all", "",
                 "audio.vol_up", "audio.vol_down"});
    bar.addMenu("reports", "Reports", {"reports.stats", "reports.results", "", "reports.calendar", "reports.preview", "reports.pdf"});
    bar.addMenu("help", "Help", {"view.manual", "help.victory_demo", "", "help.about"});
}

void configureClassicContext(UiContext& ctx) {
    ctx.followSystemTheme = false;
    if (auto bold = nuski::gfx::FontFace::loadFile(resolveAssetsDir() / "fonts/LiberationSans-Bold.ttf"))
        ctx.glyphs.fonts.addFace(std::move(*bold));
    ctx.setCompactDesktop(true);
    ctx.setInterfaceStyle(InterfaceStyle::Desktop);
}

void syncWindowTitle(nuski::app::WindowSession* session, bool bossActive,
                     const BossKeyView* bossView, GameId id) {
    if (!session || !session->context().window) return;
    desktop::setWindowIcon(session->context(), bossActive ? desktop::Icon::Sheet : desktop::Icon::Cards);
    if (bossActive) {
        const BossIndustry ind = bossView ? bossView->activeIndustry() : BossIndustry::Finance;
        session->context().window->setTitle("SheetLedger 98 - " + std::string(bossIndustryFilename(ind)));
        return;
    }
    const GameInfo& info = gameInfo(id);
    session->context().window->setTitle("BoringCards 98 - " + std::string(info.name));
}

void dismissAllOverlays(OverlayStack* root, nuski::app::WindowSession* session) {
    if (!root || !session) return;
    while (root->top() != nullptr) {
        root->close(session->context());
    }
}

void showInfoModal(OverlayStack* root, nuski::app::WindowSession* session,
                   std::string title, std::string semId, std::string bodyText, SizeF prefSize) {
    if (!root || !session) return;
    auto dlg = std::make_unique<desktop::Dialog>(std::move(title));
    dlg->semanticId = semId;
    dlg->preferred = prefSize;
    auto& bodyLbl = dlg->body.emplace<Label>(std::move(bodyText), 13.0f, false);
    bodyLbl.wordWrap = true;
    auto& okBtn = dlg->buttonBar.emplace<desktop::PushButton>("OK", ButtonVariant::Primary);
    okBtn.semanticId = semId + "_ok";
    okBtn.minSize = {80.0f, 28.0f};
    WeakRef<ModalDialog> dlgRef(*dlg);
    okBtn.keep(okBtn.clicked.connect([dlgRef]() {
        dlgRef.invoke([](ModalDialog& d) { d.accept(); });
    }));
    root->push(std::move(dlg), session->context());
    session->requestFrame();
}

void addCategoryGamesToPicker(desktop::Paper& scroll, FlexBox& container, GameCategory cat, GameId currentGame,
                              WeakRef<LineEdit> seedRef, WeakRef<ModalDialog> dlgRef,
                              std::function<void(GameId, std::uint32_t)> onChoose) {
    container.emplace<desktop::Heading>(std::string(categoryName(cat)), true);
    auto& grid = container.emplace<FlowBox>(5.0f, 1.0f);
    grid.flexShrink = 0.0f;
    for (const GameInfo& g : allGames()) {
        if (g.category != cat) continue;
        auto& btn = grid.emplace<desktop::Choice>(std::string(g.name), g.id == currentGame);
        if (g.id == currentGame)
            scroll.initialSelection = WeakRef<Widget>(btn);
        btn.tooltip = std::string(g.subtitle);
        btn.semanticId = "picker/game_" + std::to_string(static_cast<unsigned>(g.id));
        const GameId chosenId = g.id;
        btn.keep(btn.clicked.connect([seedRef, dlgRef, onChoose, chosenId]() {
            std::uint32_t seed = 1u;
            seedRef.invoke([&seed](const LineEdit& edit) {
                seed = parseSeedOrFallback(edit.text(), 1u);
            });
            dlgRef.invoke([](ModalDialog& d) { d.accept(); });
            onChoose(chosenId, seed);
        }));
    }
}

void updateColumnHighlight(const std::vector<WeakRef<Button>>& buttons, std::uint8_t idx) {
    for (std::size_t i = 0; i < buttons.size(); ++i) {
        buttons[i].invoke([i, idx](Button& b) {
            b.states.selected = i == idx;
            b.variant = (i == idx) ? ButtonVariant::Primary : ButtonVariant::Tonal;
            b.requestFrame();
        });
    }
}

void populateStyleColumn(FlexBox& parent, const std::string& title, const std::string& prefix,
                         std::span<const StyleInfo> styles, std::uint8_t activeIdx,
                         std::function<void(std::uint8_t)> onSelect) {
    auto& col = parent.emplace<FlexBox>(Direction::Column, 3.0f, 0.0f);
    col.flexGrow = 1.0f;
    col.preferred = {180.f, 300.f};
    col.minSize = {125.f, 136.f};
    col.emplace<desktop::Heading>(title);

    auto& scroll = col.emplace<desktop::Paper>();
    scroll.semanticId = "catalog/scroll_" + prefix;
    scroll.flexGrow = 1.0f;
    scroll.preferred = {160.0f, 256.f};

    auto& list = scroll.emplace<FlexBox>(Direction::Column, 0.0f, 3.0f);
    auto buttons = std::make_shared<std::vector<WeakRef<Button>>>(styles.size());
    for (std::size_t i = 0; i < styles.size(); ++i) {
        // Keep the engraved pair at the top without changing stored indices.
        const auto& info = styles[prefix == "back" ? (i + static_cast<int>(BackStyle::EngravedBlue)) % styles.size() : i];
        auto& btn = list.emplace<desktop::Choice>(std::string(info.name), info.index == activeIdx,
                                                  info.code.front(), info.index);
        if (activeIdx == info.index) scroll.initialSelection = WeakRef<Widget>(btn);
        btn.semanticId = "catalog/" + prefix + "_" + std::to_string(info.index);
        btn.tooltip = std::string(info.name) + "  /  " + std::string(info.subtitle);
        (*buttons)[info.index] = WeakRef<Button>(btn);
        const std::uint8_t idx = info.index;
        btn.keep(btn.clicked.connect([buttons, idx, onSelect]() {
            updateColumnHighlight(*buttons, idx);
            onSelect(idx);
        }));
    }
}

std::vector<TableView::Column> buildStatsColumns() {
    return {
        {"name", "Game", 218.0f, 120.0f, true, true, true, {}, false},
        {"category", "Category", 174.0f, 100.0f, true, true, true, {}, false},
        {"played", "Played", 60.0f, 48.0f, true, true, true, {}, true},
        {"won", "Won", 54.0f, 44.0f, true, true, true, {}, true},
        {"rate", "Win %", 64.0f, 54.0f, true, true, true, {}, true},
        {"moves", "Fewest", 66.f, 54.f, true, true, true, {}, true},
        {"bestTime", "Fastest", 78.f, 62.f, true, true, true, {}, true},
        {"score", "Best Score", 102.0f, 66.0f, true, true, true, {}, true},
        {"streak", "Streak", 64.0f, 48.0f, true, true, true, {}, true},
        {"longest", "Longest", 72.0f, 54.0f, true, true, true, {}, true},
        {"time", "Total Time", 102.0f, 64.0f, true, true, true, {}, true},
    };
}

std::string formatWinPct(const GameStats& st) {
    if (st.played == 0u) return "-";
    std::ostringstream oss;
    oss << std::fixed << std::setprecision(1)
        << (100.0 * static_cast<double>(st.won) / static_cast<double>(st.played)) << '%';
    return oss.str();
}

std::vector<std::vector<std::string>> buildStatsRows(const ComplianceLedger* ledger,
                                                     std::uint32_t& totalPlayed,
                                                     std::uint32_t& totalWon) {
    std::vector<std::vector<std::string>> rows;
    rows.reserve(allGames().size());
    for (const GameInfo& g : allGames()) {
        const GameStats st = ledger ? ledger->loadStats(g.id) : GameStats{};
        totalPlayed += st.played;
        totalWon += st.won;
        rows.push_back({
            std::string(g.name),
            std::string(categoryName(g.category)),
            std::to_string(st.played),
            std::to_string(st.won),
            formatWinPct(st),
            st.bestMoves ? std::to_string(st.bestMoves) : "-",
            st.bestTimeMs ? formatMmSs(st.bestTimeMs/1000.) : "-",
            std::to_string(st.bestScore),
            std::to_string(st.currentStreak),
            std::to_string(st.bestStreak),
            formatMmSs(static_cast<double>(st.totalSeconds)),
        });
    }
    return rows;
}

void syncAmbienceActionChecks(ActionRegistry& actions, std::uint8_t mask) {
    for (std::size_t i = 0; i < kAmbienceNames.size(); ++i) {
        const bool on = (mask & (1u << i)) != 0u;
        actions.setChecked("audio.ambience." + std::to_string(i), on);
    }
}

void syncCursorActionChecks(ActionRegistry& actions, CursorStyle active) {
    for (const StyleInfo& cur : allCursorStyles()) {
        const bool checked = (static_cast<CursorStyle>(cur.index) == active);
        actions.setChecked("style.cursor." + std::to_string(cur.index), checked);
    }
}

std::optional<CursorStyle> parseCursorKey(std::string_view key) noexcept {
    constexpr std::string_view kPrefix = "cursor_";
    if (!key.starts_with(kPrefix)) return std::nullopt;
    const std::string_view tail = key.substr(kPrefix.size());
    std::uint32_t val = 0u;
    const auto [ptr, ec] = std::from_chars(tail.data(), tail.data() + tail.size(), val);
    if (ec != std::errc{} || ptr != tail.data() + tail.size()) return std::nullopt;
    if (val >= static_cast<std::uint32_t>(CursorStyle::Count)) return std::nullopt;
    return static_cast<CursorStyle>(val);
}

void populateCursorPopupMenu(PopupMenu& sub, CursorStyle active,
                             std::function<void(CursorStyle)> onSelect) {
    sub.minimumWidth = 220.0f;
    for (const StyleInfo& cur : allCursorStyles()) {
        const bool checked = (static_cast<CursorStyle>(cur.index) == active);
        sub.addItem("cursor_" + std::to_string(cur.index), std::string(cur.name), true, checked);
    }
    sub.keep(sub.triggered.connect([onSelect = std::move(onSelect)](std::string key) {
        if (const auto parsed = parseCursorKey(key)) onSelect(*parsed);
    }));
}

void toggleAmbienceTrackPref(AmbienceTrack track, Preferences& prefs, ActionRegistry& actions,
                             SoundDirector* sound, ComplianceLedger* ledger) {
    const auto idx = static_cast<std::size_t>(track);
    if (idx >= kAmbienceNames.size()) return;
    const bool nextState = !((prefs.ambienceMask & (1u << idx)) != 0u);
    if (sound) {
        sound->setAmbienceTrackEnabled(track, nextState);
        prefs.ambienceMask = sound->ambienceMask();
        prefs.ambienceEnabled = sound->ambienceEnabled();
    } else {
        const auto bit = static_cast<std::uint8_t>(1u << idx);
        prefs.ambienceMask = nextState
                                 ? static_cast<std::uint8_t>(prefs.ambienceMask | bit)
                                 : static_cast<std::uint8_t>(prefs.ambienceMask & static_cast<std::uint8_t>(~bit));
        prefs.ambienceEnabled = (prefs.ambienceMask != 0u);
    }
    syncAmbienceActionChecks(actions, prefs.ambienceMask);
    if (ledger) ledger->savePreferences(prefs);
}

void muteAllAmbiencePref(Preferences& prefs, ActionRegistry& actions,
                         SoundDirector* sound, ComplianceLedger* ledger) {
    prefs.ambienceMask = 0u;
    prefs.ambienceEnabled = false;
    if (sound) sound->setAmbienceMask(0u);
    syncAmbienceActionChecks(actions, 0u);
    if (ledger) ledger->savePreferences(prefs);
}

void registerAmbienceActions(ActionRegistry& reg, Preferences& prefs,
                             SoundDirector* sound, ComplianceLedger* ledger) {
    for (std::size_t i = 0; i < kAmbienceNames.size(); ++i) {
        const auto track = static_cast<AmbienceTrack>(i);
        const bool active = (prefs.ambienceMask & (1u << i)) != 0u;
        reg.registerAction({"audio.ambience." + std::to_string(i),
                            "Ambience: " + std::string(kAmbienceNames[i]),
                            {}, {}, Key::Unknown, ModNone, true, true, active,
                            [track, &prefs, &reg, sound, ledger]() {
                                toggleAmbienceTrackPref(track, prefs, reg, sound, ledger);
                            }});
    }
    reg.registerAction({"audio.ambience.mute_all", "Mute All Ambience",
                        {}, {}, Key::Unknown, ModNone, true, false, false,
                        [&prefs, &reg, sound, ledger]() {
                            muteAllAmbiencePref(prefs, reg, sound, ledger);
                        }});
}

void registerCatalogActions(ActionRegistry& reg, CursorStyle currentCursor,
                            std::function<void(GameId)> onGame,
                            std::function<void(BackStyle)> onBack,
                            std::function<void(FaceStyle)> onFace,
                            std::function<void(FeltStyle)> onFelt,
                            std::function<void(CursorStyle)> onCursor) {
    for (const GameInfo& g : allGames()) {
        const GameId gid = g.id;
        reg.registerAction({"game." + std::to_string(static_cast<unsigned>(gid)),
                            "Game: " + std::string(g.name),
                            {}, {}, Key::Unknown, ModNone, true, false, false,
                            [onGame, gid]() { onGame(gid); }});
    }
    for (const StyleInfo& b : allBackStyles()) {
        const auto style = static_cast<BackStyle>(b.index);
        reg.registerAction({"style.back." + std::to_string(b.index),
                            "Card Back: " + std::string(b.name),
                            {}, {}, Key::Unknown, ModNone, true, true, false,
                            [onBack, style]() { onBack(style); }});
    }
    for (const StyleInfo& f : allFaceStyles()) {
        const auto style = static_cast<FaceStyle>(f.index);
        reg.registerAction({"style.face." + std::to_string(f.index),
                            "Card Face: " + std::string(f.name),
                            {}, {}, Key::Unknown, ModNone, true, true, false,
                            [onFace, style]() { onFace(style); }});
    }
    for (const StyleInfo& fl : allFeltStyles()) {
        const auto style = static_cast<FeltStyle>(fl.index);
        reg.registerAction({"style.felt." + std::to_string(fl.index),
                            "Table Surface: " + std::string(fl.name),
                            {}, {}, Key::Unknown, ModNone, true, true, false,
                            [onFelt, style]() { onFelt(style); }});
    }
    for (const StyleInfo& cur : allCursorStyles()) {
        const auto style = static_cast<CursorStyle>(cur.index);
        reg.registerAction({"style.cursor." + std::to_string(cur.index),
                            "Cursor: " + std::string(cur.name),
                            {}, {}, Key::Unknown, ModNone, true, true, (style == currentCursor),
                            [onCursor, style]() { onCursor(style); }});
    }
}

void performUndoOrRedo(bool isUndo, CardEngine& engine, CardTableWidget* table,
                       std::function<void(const std::vector<GameEvent>&)> onEvents) {
    std::vector<GameEvent> evs;
    const bool ok = isUndo ? engine.undo(evs) : engine.redo(evs);
    if (!ok) return;
    if (table) table->syncState(evs);
    onEvents(evs);
}

void adjustMasterVolume(Preferences& prefs, SoundDirector* sound,
                        ComplianceLedger* ledger, float delta) {
    prefs.masterVolume = std::clamp(prefs.masterVolume + delta, 0.0f, 1.0f);
    if (sound) sound->setMasterVolume(prefs.masterVolume);
    if (ledger) ledger->savePreferences(prefs);
}

void toggleGuidedPref(Preferences& prefs, ActionRegistry& actions,
                      CardTableWidget* table, ComplianceLedger* ledger) {
    prefs.guidedMode = !prefs.guidedMode;
    actions.setChecked("view.guided", prefs.guidedMode);
    if (table) table->setGuidedMode(prefs.guidedMode);
    if (ledger) ledger->savePreferences(prefs);
}

void toggleReducedMotionPref(Preferences& prefs, ActionRegistry& actions,
                             CardTableWidget* table, ComplianceLedger* ledger) {
    prefs.reducedMotion = !prefs.reducedMotion;
    actions.setChecked("view.reduced_motion", prefs.reducedMotion);
    if (table) table->setReducedMotion(prefs.reducedMotion);
    if (ledger) ledger->savePreferences(prefs);
}

void buildManualDrawerWidget(FlexBox& workspace, bool visible,
                             FlexBox*& outDrawer, Label*& outTitle, std::array<Label*,5>& text,
                             std::function<void()> onClose) {
    auto& drawer = workspace.emplace<SurfaceBox>(Direction::Column, 6.0f, 10.0f);
    drawer.semanticId = "app/manual_drawer";
    drawer.preferred = {300.0f, 400.0f};
    drawer.minSize = {300.0f, 200.0f};
    drawer.maxSize = {300.0f, 10000.0f};
    drawer.flexShrink = 0.0f;
    drawer.visible = visible;
    outDrawer = &drawer;

    auto& drawerHead = drawer.emplace<FlexBox>(Direction::Row, 6.0f, 0.0f);
    drawerHead.align = Align::Center;
    drawerHead.flexShrink = 0.0f;
    outTitle = &drawerHead.emplace<desktop::Heading>("Rules");
    outTitle->semanticId = "app/manual_title";
    outTitle->flexGrow = 1.0f;
    outTitle->allowElide = true;

    auto& closeBtn = drawerHead.emplace<desktop::PushButton>("Close", ButtonVariant::Tonal);
    closeBtn.semanticId = "app/manual_close";
    closeBtn.buttonSize = ButtonSize::Compact;
    closeBtn.minSize = {54.0f, 26.0f};
    closeBtn.keep(closeBtn.clicked.connect(std::move(onClose)));

    auto& scroll = drawer.emplace<desktop::Paper>();
    scroll.semanticId = "app/manual_scroll";
    scroll.flexGrow = 1.0f;
    auto& page = scroll.emplace<FlexBox>(Direction::Column, 5.f, 12.f);
    constexpr const char* headings[] = {"Objective", "Card ranking", "Turn order", "Special rules", "Controls"};
    for (std::size_t i = 0; i < text.size(); ++i) {
        page.emplace<desktop::Heading>(headings[i], true);
        auto& paragraph = page.emplace<Label>("", 13.5f, false);
        paragraph.semanticId = "app/manual_body" + (i ? std::to_string(i) : std::string{});
        paragraph.wordWrap = true;
        paragraph.flexShrink = 0;
        text[i] = &paragraph;
    }
}

nuski::window::WindowConfig buildWindowConfig(const LaunchOptions& opts, bool headless) {
    nuski::window::WindowConfig cfg =
        headless ? nuski::window::WindowConfig{} : nuski::app::defaultWindowConfig();
    cfg.title = "BoringCards 98";
    cfg.appId = "boringcards98";
    cfg.width = static_cast<std::uint32_t>(std::max(320, opts.width));
    cfg.height = static_cast<std::uint32_t>(std::max(240, opts.height));
    cfg.minWidth = 800u;
    cfg.minHeight = 560u;
    if (headless) {
        cfg.renderer = nuski::window::RendererPolicy::Software;
        cfg.visible = false;
    }
    return cfg;
}

void preLayoutFrame(nuski::app::WindowSession& session, unsigned width, unsigned height) {
    nuski::gfx::DrawList warm;
    session.context().RenderFrame(session.root(), warm,
                                  static_cast<float>(width), static_cast<float>(height), 1.0f);
}

void settleTableDemo(CardTableWidget* table, bool triggerHint, bool victoryDemo) {
    if (!table) return;
    table->setGuidedMode(true);
    table->syncState({}, true);
    if (triggerHint) table->triggerHint();
    if (victoryDemo) {
        table->triggerVictoryStampDemo();
        for (int f = 0; f < 45; ++f) table->tick(0.016);
        return;
    }
    table->tick(0.016);
}

struct GalleryShot {
    const char* filename;
    GameId game;
    std::uint32_t seed;
    BackStyle back;
    FaceStyle face;
    FeltStyle felt;
    bool triggerHint{false};
    bool openManual{false};
    bool bossKey{false};
    BossIndustry bossIndustry{BossIndustry::Finance};
    bool victoryDemo{false};
    bool openAbout{false};
    bool openCatalog{false};
    bool openGames{false};
    bool openStats{false};
};

constexpr std::array<GalleryShot, 14> kShowcaseShots{{
    {"01_klondike_engraved_greenbaize.png", GameId::KlondikeDraw1, 1u,
     BackStyle::EngravedBlue, FaceStyle::StandardClassic, FeltStyle::ClassicGreenBaize},
    {"02_freecell_blueplaid_walnut.png", GameId::FreeCell, 1u,
     BackStyle::CheapBluePlaid, FaceStyle::StandardClassic, FeltStyle::DarkWalnutWood,
     false, false, false, BossIndustry::Finance, false, false, false},
    {"03_doudizhu_reddiamond_navyclub.png", GameId::DouDizhu, 42u,
     BackStyle::CheapRedDiamond, FaceStyle::WarmIvory, FeltStyle::NavyClubFelt,
     false, true, false, BossIndustry::Finance, false, false, false},
    {"04_durak_burgundy_oakwood.png", GameId::Durak, 1998u,
     BackStyle::SolidBurgundy, FaceStyle::StandardClassic, FeltStyle::NaturalOakWood,
     false, false, false, BossIndustry::Finance, false, false, false},
    {"05_cribbage_forest_charcoal.png", GameId::Cribbage, 121u,
     BackStyle::SolidForest, FaceStyle::FourColorDeck, FeltStyle::CharcoalWoolFelt,
     false, false, false, BossIndustry::Finance, false, false, false},
    {"06_pickup52_navy_taupelinen.png", GameId::FiftyTwoPickup, 52u,
     BackStyle::SolidNavy, FaceStyle::StandardClassic, FeltStyle::WarmTaupeLinen,
     false, false, false, BossIndustry::Finance, false, false, false},
    {"07_boss_key_sheetledger98.png", GameId::KlondikeDraw1, 1u,
     BackStyle::PlainWhite, FaceStyle::StandardClassic, FeltStyle::ClassicGreenBaize,
     false, false, true, BossIndustry::Tech, false, false, false},
    {"08_victory_win98_teal98.png", GameId::KlondikeDraw1, 1u,
     BackStyle::PlainWhite, FaceStyle::StandardClassic, FeltStyle::DesktopTeal98,
     false, false, false, BossIndustry::Finance, true, false, false},
    {"09_about_kuzki_nuski.png", GameId::KlondikeDraw1, 1u,
     BackStyle::PlainWhite, FaceStyle::StandardClassic, FeltStyle::ClassicGreenBaize,
     false, false, false, BossIndustry::Finance, false, true, false},
    {"10_deck_table_cursors_catalog.png", GameId::KlondikeDraw1, 1u,
     BackStyle::EngravedRed, FaceStyle::StandardClassic, FeltStyle::ClassicGreenBaize,
     false, false, false, BossIndustry::Finance, false, false, true},
    {"11_game_picker.png", GameId::KlondikeDraw1, 1u,
     BackStyle::EngravedBlue, FaceStyle::StandardClassic, FeltStyle::ClassicGreenBaize,
     false, false, false, BossIndustry::Finance, false, false, false, true},
    {"12_statistics.png", GameId::KlondikeDraw1, 1u,
     BackStyle::EngravedBlue, FaceStyle::StandardClassic, FeltStyle::ClassicGreenBaize,
     false, false, false, BossIndustry::Finance, false, false, false, false, true},
    {"13_spider_hint.png", GameId::Spider2Suit, 42u,
     BackStyle::EngravedRed, FaceStyle::StandardClassic, FeltStyle::NavyClubFelt, true},
    {"14_poker.png", GameId::VideoPoker, 5u,
     BackStyle::EngravedBlue, FaceStyle::ClassicCream, FeltStyle::DeepForestFelt},
}};

bool isHeadlessLaunch(const LaunchOptions& opts) noexcept {
    return opts.headlessAudit || opts.agentStdio ||
           !opts.screenshotPath.empty() || !opts.showcaseDir.empty();
}

bool isNonInteractiveCli(const LaunchOptions& opts) noexcept {
    return isHeadlessLaunch(opts) || !opts.exportPdfPath.empty();
}

std::unique_ptr<ComplianceLedger> openLedgerForLaunch(const LaunchOptions& opts) {
    const auto walPath = ComplianceLedger::defaultWalPath();
    if (!isNonInteractiveCli(opts)) {
        return std::make_unique<ComplianceLedger>(walPath);
    }
    if (!opts.exportPdfPath.empty()) {
        std::error_code ec;
        if (std::filesystem::exists(walPath, ec) && !ec) {
            return std::make_unique<ComplianceLedger>(walPath);
        }
    }
    return nullptr;
}

ComplianceLedger* writableLedger(const LaunchOptions& opts, ComplianceLedger* ledger) noexcept {
    return isNonInteractiveCli(opts) ? nullptr : ledger;
}

void loadApplicationFont(nuski::app::Application& app, const std::filesystem::path& fontPath) {
    if (fontPath.empty()) return;
    if (auto face = nuski::gfx::FontFace::loadFile(fontPath)) {
        app.setFont(std::move(*face));
    }
}

void requestSessionWake(nuski::app::WindowSession* session) {
    if (!session) return;
    session->wakeTick();
    session->requestFrame();
}

void closeSessionWindow(nuski::app::WindowSession* session) {
    if (session && session->context().window) {
        session->context().window->close();
    }
}

void openPaletteOverlay(ActionRegistry& actions, OverlayStack* root,
                        nuski::app::WindowSession* session) {
    if (!root || !session) return;
    CommandPalette::open(actions, *root, session->context());
    session->requestFrame();
}

void triggerTableHint(CardTableWidget* table) {
    if (table) table->triggerHint();
}

void triggerVictoryPreview(CardTableWidget* table, nuski::app::WindowSession* session) {
    if (table) table->triggerVictoryStampDemo();
    requestSessionWake(session);
}

std::uint32_t nextDealSeed(std::uint32_t current) noexcept {
    const std::uint32_t next = current + 1u;
    return next == 0u ? 1u : next;
}

int runPdfExportOnly(CardEngine& engine, const ComplianceLedger* ledger,
                     const LaunchOptions& opts, GameId game,
                     const std::filesystem::path& fontPath) {
    engine.startGame(game, opts.initialSeed);
    const GameStats stats = ledger ? ledger->loadStats(game) : GameStats{};
    std::string err;
    const bool ok = exportForm52BPdf(opts.exportPdfPath, engine.state(), stats, 0.0, fontPath, &err);
    if (!ok) std::cerr << "Session Summary PDF export failed: " << err << '\n';
    return ok ? 0 : 1;
}

struct AppHost {
    std::unique_ptr<nuski::HeadlessEventLoop> headlessLoop;
    std::unique_ptr<nuski::app::Application> app;
};

AppHost createAppHost(bool headless) {
    AppHost host{};
    if (headless) {
        host.headlessLoop = std::make_unique<nuski::HeadlessEventLoop>();
        host.app = std::make_unique<nuski::app::Application>(*host.headlessLoop);
    } else {
        host.app = std::make_unique<nuski::app::Application>();
    }
    return host;
}

struct SessionHooks {
    const bool* bossKeyActive;
    CardTableWidget* table;
    nuski::devtools::DevToolsInspector* devTools;
    ComplianceLedger* ledger;
    const Preferences* prefs;
    std::function<void()> refreshClock, flushDeal;
    OverlayStack* overlays;
};

void installSessionHooks(nuski::app::WindowSession& session, SessionHooks h) {
    // Nuski lets the animation timer sleep as soon as the last spring settles.
    // An idle game only needs one redraw a second for the clock.
    auto* loop = session.context().loop;
    const auto timer = loop && h.refreshClock ? loop->addTimer(1000, true, h.refreshClock) : 0;
    session.onTick = [h](double dt) {
        return !*h.bossKeyActive && !h.overlays->top() && h.table && h.table->tick(dt);
    };
    session.onFrame = [h](const nuski::app::FrameReport& rep) {
        if (!h.devTools || !h.devTools->isOpen()) return;
        nuski::devtools::FrameSample s{};
        s.paintUs = rep.renderUs;
        s.presentUs = rep.presentUs;
        s.primCount = static_cast<std::uint32_t>(rep.primitives);
        h.devTools->recordFrameSample(s);
    };
    session.onClosing = [h, loop, timer]() {
        if (timer) loop->cancelTimer(timer);
        if (!h.ledger) return;
        h.flushDeal();
        h.ledger->savePreferences(*h.prefs);
        h.ledger->checkpoint();
    };
}

void applyStartupOptions(const LaunchOptions& opts, CardTableWidget* table,
                         std::function<void()> openManual,
                         std::function<void()> openBoss,
                         std::function<void()> openCatalog,
                         std::function<void()> openAbout) {
    if (opts.openManualDrawer) openManual();
    if (opts.bossKeyInitial) openBoss();
    if (opts.openCatalogModal) openCatalog();
    if (opts.openAboutDialog) openAbout();
    if (opts.victoryStampDemo) settleTableDemo(table, false, true);
}

int dispatchSessionExecution(const LaunchOptions& opts,
                             nuski::app::Application& app,
                             nuski::app::WindowSession& session,
                             std::function<int()> onAudit,
                             std::function<int()> onShot,
                             std::function<int()> onGallery,
                             std::function<int()> onStdio) {
    if (opts.headlessAudit) return onAudit();
    if (!opts.screenshotPath.empty()) return onShot();
    if (!opts.showcaseDir.empty()) return onGallery();
    if (opts.agentStdio) return onStdio();
    session.show();
    app.run();
    return 0;
}

void addWrappedLabel(FlexBox& parent, std::string text, float size, bool secondary = false) {
    auto& lbl = parent.emplace<Label>(std::move(text), size, secondary);
    lbl.wordWrap = true;
    lbl.flexShrink = 0.0f;
}

void focusActiveWorkspace(nuski::app::WindowSession* session, bool bossActive,
                          BossKeyView* bossView, CardTableWidget* table) {
    if (!session) return;
    if (bossActive && bossView) {
        Widget* sheet = bossView->find("boss/sheet");
        session->context().focus(sheet ? sheet : static_cast<Widget*>(bossView),
                                 FocusReason::Programmatic);
        return;
    }
    if (table) session->context().focus(table, FocusReason::Programmatic);
}

void applyShotDialogs(const GalleryShot& shot, std::function<void()> onAbout,
                      std::function<void()> onCatalog) {
    if (shot.openAbout) onAbout();
    if (shot.openCatalog) onCatalog();
}

bool prepareShowcaseScene(const GalleryShot& shot, BossKeyView* bossView,
                          CardTableWidget* table, nuski::app::WindowSession& session,
                          unsigned w, unsigned h,
                          std::function<void(BackStyle, FaceStyle, FeltStyle)> applyStyles,
                          std::function<void(GameId, std::uint32_t)> startGame) {
    if (shot.bossKey) {
        if (bossView) bossView->selectIndustry(shot.bossIndustry);
        return true;
    }
    applyStyles(shot.back, shot.face, shot.felt);
    startGame(shot.game, shot.seed);
    preLayoutFrame(session, w, h);
    settleTableDemo(table, shot.triggerHint, shot.victoryDemo);
    return true;
}

} // namespace

BoringCardsApp::BoringCardsApp(const LaunchOptions& opts)
    : opts_(opts),
      ledger_(openLedgerForLaunch(opts)),
      sound_(std::make_unique<SoundDirector>(resolveAudioDir())),
      fontPath_(resolveFontPath()) {
    setBakeryAssetsDir(resolveAssetsDir());
    setBakeryFontPath(resolveAssetsDir() / "fonts/LiberationSans-Bold.ttf");
    if (ledger_) prefs_ = ledger_->loadPreferences();
    if (auto* w=writableLedger(opts_,ledger_.get())) {
        for (const auto& g : allGames()) {
            auto& slot=slots_[static_cast<unsigned>(g.id)];
            slot=w->unfinished(g.id);
            if (!slot && w->hasSlot(g.id)) {
                w->preserveUnreadable(g.id);
                writeWarning_=true;
            }
        }
    }
    if (opts_.explicitGame) prefs_.lastGame = opts_.initialGame;
    if (opts_.darkMode) prefs_.darkMode = *opts_.darkMode;
    if (opts_.explicitDesktop) {
        const auto& look = desktopInfo(opts_.initialDesktop);
        prefs_.desktopStyle = look.style;
        prefs_.backStyle = look.back;
        prefs_.feltStyle = look.felt;
    }
    if (opts_.explicitBack) prefs_.backStyle = opts_.initialBack;
    if (opts_.explicitFace) prefs_.faceStyle = opts_.initialFace;
    if (opts_.explicitFelt) prefs_.feltStyle = opts_.initialFelt;
    if (opts_.explicitCursor) prefs_.cursorStyle = opts_.initialCursor;

    const std::uint8_t initialMask =
        (prefs_.ambienceMask != 0u) ? prefs_.ambienceMask
                                    : (prefs_.ambienceEnabled ? static_cast<std::uint8_t>(1u)
                                                              : static_cast<std::uint8_t>(0u));
    sound_->setMuted(prefs_.muted);
    sound_->setMasterVolume(prefs_.masterVolume);
    sound_->setSfxVolume(prefs_.sfxVolume);
    sound_->setAmbienceVolume(prefs_.ambienceVolume);
    sound_->setAmbienceMask(initialMask);
    prefs_.ambienceMask = sound_->ambienceMask();
    prefs_.ambienceEnabled = sound_->ambienceEnabled();
}

BoringCardsApp::~BoringCardsApp() {
    if (auto* w = writableLedger(opts_, ledger_.get())) {
        w->savePreferences(prefs_);
        w->checkpoint();
    }
}

void BoringCardsApp::registerActions() {
    auto onEvents = [this](const std::vector<GameEvent>& evs) { handleGameEvents(evs); };
    auto* wLedger = writableLedger(opts_, ledger_.get());
    auto whenTableActive = [this](auto fn) {
        return [this, fn = std::move(fn)]() {
            if (!bossKeyActive_) fn();
        };
    };

    actions_.registerAction({"game.new", "New Deal", "Ctrl+N", std::string(nuski::ui::icons::refresh),
                             Key::N, ModCtrl, true, false, false, whenTableActive([this]() {
                                 requestDeal(engine_.state().id,nextDealSeed(engine_.state().seed),false);
                             })});
    actions_.registerAction({"game.redeal", "Redeal Current Seed", "Ctrl+R", {},
                             Key::R, ModCtrl, true, false, false, whenTableActive([this]() {
                                 requestDeal(engine_.state().id,engine_.state().seed,false);
                             })});
    actions_.registerAction({"game.picker", "Games (40)", "F3", std::string(nuski::ui::icons::menu),
                             Key::F3, ModNone, true, false, false, whenTableActive([this]() {
                                 openProcedurePicker();
                             })});
    actions_.registerAction({"game.daily","Daily Deal",{}, {}, Key::Unknown,ModNone,true,false,false,
                             whenTableActive([this]() { dailyDeal(); })});
    actions_.registerAction({"game.unfinished","Unfinished Games...",{}, {}, Key::Unknown,ModNone,true,false,false,
                             whenTableActive([this]() { openProcedurePicker(true); })});
    actions_.registerAction({"game.favorite","Favorite This Game","Ctrl+D",{}, Key::D,ModCtrl,true,true,false,
                             whenTableActive([this]() { toggleFavorite(); })});
    actions_.registerAction({"view.preferences","Preferences...","F7",{},Key::F7,ModNone,true,false,false,
                             whenTableActive([this]() { openPreferences(); })});
    actions_.registerAction({"reports.results","Results and Replays...","F8",{},Key::F8,ModNone,true,false,false,
                             whenTableActive([this]() { openResults(); })});
    actions_.registerAction({"reports.calendar","Daily Deal Calendar...",{}, {},Key::Unknown,ModNone,true,false,false,
                             whenTableActive([this]() {openPrintPreview(int(PrintKind::Calendar));})});
    actions_.registerAction({"reports.preview","Print Preview...","Ctrl+Shift+P",{},Key::P,
                             static_cast<std::uint8_t>(ModCtrl|ModShift),true,false,false,
                             whenTableActive([this]() { openPrintPreview(); })});
    actions_.registerAction({"game.quit", "Exit", "Ctrl+Q", {}, Key::Q, ModCtrl, true, false, false,
                             [this]() { closeSessionWindow(session_); }});

    actions_.registerAction({"edit.undo", "Undo", "Ctrl+Z", std::string(kUndoIconSvg), Key::Z, ModCtrl, false, false, false,
                             whenTableActive([this, onEvents]() { performUndoOrRedo(true, engine_, table_, onEvents); })});
    actions_.registerAction({"edit.redo", "Redo", "Ctrl+Y", std::string(kRedoIconSvg), Key::Y, ModCtrl, false, false, false,
                             whenTableActive([this, onEvents]() { performUndoOrRedo(false, engine_, table_, onEvents); })});
    actions_.registerAction({"edit.hint", "Hint (H)", "H", std::string(nuski::ui::icons::info),
                             Key::H, ModNone, true, false, false, whenTableActive([this]() {
                                 triggerTableHint(table_);
                             })});
    actions_.registerAction({"edit.autocomplete", "Auto-Complete", "A", std::string(nuski::ui::icons::check),
                             Key::A, ModNone, false, false, false,
                             whenTableActive([this]() { if (table_) table_->beginAutoComplete(); })});

    actions_.registerAction({"view.manual", "Rules (F1)", "F1", std::string(nuski::ui::icons::file),
                             Key::F1, ModNone, true, true, manualVisible_, whenTableActive([this]() {
                                 toggleManualDrawer();
                             })});
    actions_.registerAction({"view.guided", "Guided Hints", "G", {},
                             Key::G, ModNone, true, true, prefs_.guidedMode, whenTableActive([this, wLedger]() {
                                 toggleGuidedPref(prefs_, actions_, table_, wLedger);
                             })});
    actions_.registerAction({"view.reduced_motion", "Reduced Motion", {}, {},
                             Key::Unknown, ModNone, true, true, prefs_.reducedMotion, [this, wLedger]() {
                                 toggleReducedMotionPref(prefs_, actions_, table_, wLedger);
                             }});
    actions_.registerAction({"view.boss_key", "Boss Key", "Ctrl+Shift+B", std::string(nuski::ui::icons::warning),
                             Key::B, static_cast<std::uint8_t>(ModCtrl | ModShift), true, true, false,
                             [this]() { toggleBossKey(); }});
    actions_.registerAction({"view.palette", "Command Palette", "Ctrl+K", std::string(nuski::ui::icons::command),
                             Key::K, ModCtrl, true, false, false, whenTableActive([this]() {
                                 openPaletteOverlay(actions_, overlayRoot_, session_);
                             })});
    actions_.registerAction({"view.devtools", "DevTools Inspector", "F12", {},
                             Key::F12, ModNone, true, true, false, [this]() { toggleDevTools(); }});

    actions_.registerAction({"view.desktop", "Desktop Styles...", "F5", {}, Key::F5, ModNone,
                             true, false, false, whenTableActive([this]() { openDesktopDialog(); })});
    actions_.registerAction({"desktop.dark", "Dark Mode", "Ctrl+Shift+D", {}, Key::D,
                             static_cast<std::uint8_t>(ModCtrl | ModShift), true, true, prefs_.darkMode,
                             whenTableActive([this,wLedger]() {
                                 prefs_.darkMode = !prefs_.darkMode;
                                 actions_.setChecked("desktop.dark",prefs_.darkMode);
                                 desktop::applyStyle(static_cast<desktop::Root&>(*overlayRoot_),
                                                     session_->context(),prefs_.desktopStyle,prefs_.darkMode);
                                 if (wLedger) wLedger->savePreferences(prefs_);
                                 sound_->playUiClick();
                                 session_->requestFrame();
                             })});
    actions_.registerAction({"desktop.match", "Match back and table on switch", {}, {},
                             Key::Unknown, ModNone, true, true, prefs_.matchDesktop,
                             whenTableActive([this,wLedger]() {
                                 prefs_.matchDesktop = !prefs_.matchDesktop;
                                 actions_.setChecked("desktop.match", prefs_.matchDesktop);
                                 if (wLedger) wLedger->savePreferences(prefs_);
                             })});
    for (const auto& look : desktops) {
        actions_.registerAction({"desktop." + std::string(look.code), std::string(look.name),
                                 {}, {}, Key::Unknown, ModNone, true, true, look.style == prefs_.desktopStyle,
                                 whenTableActive([this,style=look.style]() {
                                     selectDesktop(style,prefs_.matchDesktop);
                                 })});
    }

    actions_.registerAction({"deck.catalog", "Deck & Table (F4)", "F4", std::string(nuski::ui::icons::settings),
                             Key::F4, ModNone, true, false, false, whenTableActive([this]() {
                                 openCatalogDialog();
                             })});
    actions_.registerAction({"audio.mute", "Mute Audio", "M", {},
                             Key::M, ModNone, true, true, sound_->muted(), whenTableActive([this, wLedger]() {
                                 prefs_.muted = !sound_->muted();
                                 sound_->setMuted(prefs_.muted);
                                 actions_.setChecked("audio.mute", prefs_.muted);
                                 if (wLedger) wLedger->savePreferences(prefs_);
                             })});
    registerAmbienceActions(actions_, prefs_, sound_.get(), wLedger);
    actions_.registerAction({"audio.vol_up", "Increase Master Volume", {}, {},
                             Key::Unknown, ModNone, true, false, false, [this, wLedger]() {
                                 adjustMasterVolume(prefs_, sound_.get(), wLedger, 0.1f);
                             }});
    actions_.registerAction({"audio.vol_down", "Decrease Master Volume", {}, {},
                             Key::Unknown, ModNone, true, false, false, [this, wLedger]() {
                                 adjustMasterVolume(prefs_, sound_.get(), wLedger, -0.1f);
                             }});
    actions_.registerAction({"reports.stats", "Game Statistics", "F6", {},
                             Key::F6, ModNone, true, false, false, whenTableActive([this]() {
                                 openStatisticsDialog();
                             })});
    actions_.registerAction({"reports.pdf", "Save Report (PDF)", "Ctrl+P", std::string(nuski::ui::icons::download),
                             Key::P, ModCtrl, true, false, false, whenTableActive([this]() {
                                 exportCertificatePdf();
                             })});
    actions_.registerAction({"help.victory_demo", "Preview Victory Dialog", {}, {},
                             Key::Unknown, ModNone, true, false, false, whenTableActive([this]() {
                                 triggerVictoryPreview(table_, session_);
                             })});
    actions_.registerAction({"help.about", "About BoringCards 98...", {}, {},
                             Key::Unknown, ModNone, true, false, false, whenTableActive([this]() {
                                 openAboutDialog();
                             })});

    registerCatalogActions(
        actions_, prefs_.cursorStyle,
        [this](GameId gid) {
            if (!bossKeyActive_) requestDeal(gid,1u,true);
        },
        [this](BackStyle s) { applyVisualStyles(s, prefs_.faceStyle, prefs_.feltStyle); },
        [this](FaceStyle s) { applyVisualStyles(prefs_.backStyle, s, prefs_.feltStyle); },
        [this](FeltStyle s) { applyVisualStyles(prefs_.backStyle, prefs_.faceStyle, s); },
        [this](CursorStyle c) { applyCursorStyle(c); });
}

std::unique_ptr<OverlayStack> BoringCardsApp::buildRootUi() {
    auto root = std::make_unique<CursorOverlayRoot>();
    root->semanticId = "app/overlay_root";
    root->onPointerStateChanged = [this]() { syncCursorOverride(); };
    root->onOverlayChanged = [this](bool open) {
        if (!tableReady_) return;
        refreshStatusBar();
        // The tick pump sleeps while a menu or dialog is covering the table.
        if (!open && !bossKeyActive_) requestSessionWake(session_);
    };
    root->populateCursorSubmenu = [this](PopupMenu& sub) {
        populateCursorPopupMenu(sub, prefs_.cursorStyle,
                                [this](CursorStyle c) { applyCursorStyle(c); });
    };
    root->populateGameMenu = [this](PopupMenu& menu) {
        auto add = [this,&menu](const char* key, const char* label, const std::vector<GameId>& ids) {
            menu.addSubmenu(key,label,[this,ids](PopupMenu& sub) {
                if (ids.empty()) sub.addItem("empty","No games pinned").states.enabled=false;
                for (auto id : ids) sub.addItem(std::to_string(int(id)),std::string(gameInfo(id).name));
                sub.keep(sub.triggered.connect([this,ids](const std::string& selected) {
                    for (auto id : ids)
                        if (selected==std::to_string(int(id))) requestDeal(id,1,true);
                }));
            });
        };
        menu.addSeparator();
        add("favorites","Favorites",prefs_.favorites);
        add("recent","Recent Games",prefs_.recent);
    };
    overlayRoot_ = root.get();

    auto& shell = root->emplace<FlexBox>(Direction::Column, 0.0f, 0.0f);
    shell.semanticId = "app/shell";
    normalView_ = &shell;

    menuBar_ = &shell.emplace<desktop::MenuStrip>(&actions_);
    menuBar_->semanticId = "app/menubar";
    menuBar_->flexShrink = 0.0f;
    populateMenuBar(*menuBar_);

    desktop::finishMenu(*menuBar_, actions_);
    desktop::addToolbar(shell, actions_);

    auto& workspace = shell.emplace<FlexBox>(Direction::Row, 0.0f, 0.0f);
    workspace.semanticId = "app/workspace";
    workspace.flexGrow = 1.0f;

    table_ = &workspace.emplace<CardTableWidget>();
    table_->semanticId = "app/table";
    table_->flexGrow = 1.0f;
    table_->setEngine(&engine_);
    table_->setGuidedMode(prefs_.guidedMode);
    table_->setReducedMotion(prefs_.reducedMotion);
    table_->onGameEvents = [this](const std::vector<GameEvent>& evs) { handleGameEvents(evs); };
    table_->onCascadeBounce = [this](float normX) { sound_->playCascadeBounce(normX); };
    table_->onRequestFrame = [this]() {
        requestSessionWake(session_);
        // The stdio bridge paints directly without the native frame pump.
        // Finish the same paced moves and transitions during its next settle.
        if (!opts_.agentStdio || !session_ || settlePending_ || !session_->context().loop) return;
        settlePending_ = true;
        session_->context().loop->post(WeakRef<CardTableWidget>(*table_), [this](CardTableWidget& table) {
            for (int frame = 0; !bossKeyActive_ && frame < 600 && table.tick(.05); ++frame) {}
            settlePending_ = false;
        });
    };
    table_->onStateChanged = [this]() {
        refreshStatusBar();
        saveCurrent();
        requestSessionWake(session_);
    };

    buildManualDrawerWidget(workspace, manualVisible_, manualDrawer_, manualTitle_, manualBody_,
                            [this]() { toggleManualDrawer(); });

    statusBar_ = &shell.emplace<desktop::Status>();

    bossView_ = &root->emplace<BossKeyView>();
    bossView_->visible = false;

    devTools_ = &root->emplace<nuski::devtools::DevToolsInspector>();
    devTools_->semanticId = "app/devtools";

    return root;
}

void BoringCardsApp::startProcedure(GameId id, std::uint32_t seed) {
    saveCurrent(true);
    engine_.startGame(id, seed);
    shiftSeconds_ = 0.0;
    clockRunning_ = false;
    recordedThisDeal_ = false;

    std::vector<GameEvent> dealEvents;
    dealEvents.push_back({GameEventKind::Shuffled, 255, -1, -1, 0.5f, 0, "Deck prepared."});
    for (int i = 0; i < 6; ++i) {
        dealEvents.push_back({GameEventKind::Dealt, 255, -1, i,
                              0.2f + 0.12f * static_cast<float>(i), 0, {}});
    }

    if (table_) {
        table_->clearHint();
        table_->syncState(dealEvents, false);
    }
    if (sound_) sound_->onEvents(dealEvents);
    activateTable(false);
}

void BoringCardsApp::activateTable(bool restored) {
    const auto id=engine_.state().id;
    tableReady_=true;
    prefs_.lastGame=id;
    std::erase(prefs_.recent,id);
    prefs_.recent.insert(prefs_.recent.begin(),id);
    if (prefs_.recent.size()>8) prefs_.recent.resize(8);
    actions_.setChecked("game.favorite",std::find(prefs_.favorites.begin(),prefs_.favorites.end(),id)!=prefs_.favorites.end());
    if (restored) {
        clockRunning_=false;
        table_->clearHint();
        table_->syncState({},true);
    }
    if (auto* w = writableLedger(opts_, ledger_.get())) w->savePreferences(prefs_);
    refreshManualPanel();
    refreshStatusBar();
    saveCurrent(true);
    if (!bossKeyActive_) syncWindowTitle(session_, false, bossView_, id);
    requestSessionWake(session_);
}

void BoringCardsApp::applyVisualStyles(BackStyle back, FaceStyle face, FeltStyle felt) {
    prefs_.backStyle = back;
    prefs_.faceStyle = face;
    prefs_.feltStyle = felt;
    if (table_) table_->setStyles(back, face, felt);
    const auto checkStyle = [this](std::string_view prefix, auto styles, auto selected) {
        for (const auto& item : styles)
            actions_.setChecked(std::string(prefix) + std::to_string(item.index),
                                item.index == static_cast<std::uint8_t>(selected));
    };
    checkStyle("style.back.", allBackStyles(), back);
    checkStyle("style.face.", allFaceStyles(), face);
    checkStyle("style.felt.", allFeltStyles(), felt);
    if (auto* w = writableLedger(opts_, ledger_.get())) w->savePreferences(prefs_);
    if (sound_) sound_->playUiClick();
    if (session_) session_->requestFrame();
}

void BoringCardsApp::applyCursorStyle(CursorStyle cursor) {
    prefs_.cursorStyle = cursor;
    syncCursorActionChecks(actions_, cursor);
    if (auto* root = static_cast<CursorOverlayRoot*>(overlayRoot_)) {
        root->setCursorStyle(cursor);
    }
    syncCursorOverride();
    if (auto* w = writableLedger(opts_, ledger_.get())) w->savePreferences(prefs_);
    if (sound_) sound_->playUiClick();
    if (session_) session_->requestFrame();
}

void BoringCardsApp::syncCursorOverride() {
    if (!session_ || !overlayRoot_) return;
    const auto* root = static_cast<const CursorOverlayRoot*>(overlayRoot_);
    const bool hideOs = (prefs_.cursorStyle != CursorStyle::SystemDefault) && root->pointerInside();
    session_->context().setCursorOverride(
        hideOs ? std::optional<CursorShape>{CursorShape::Hidden} : std::nullopt);
}

void BoringCardsApp::toggleBossKey() {
    bossKeyActive_ = !bossKeyActive_;
    refreshStatusBar();
    if (bossKeyActive_ && table_) table_->onCancel();
    if (bossKeyActive_) dismissAllOverlays(overlayRoot_, session_);
    if (normalView_) normalView_->visible = !bossKeyActive_;
    if (bossView_) bossView_->visible = bossKeyActive_;
    actions_.setChecked("view.boss_key", bossKeyActive_);
    if (sound_) sound_->playBossKeyToggle(bossKeyActive_);
    syncWindowTitle(session_, bossKeyActive_, bossView_, engine_.state().id);
    focusActiveWorkspace(session_, bossKeyActive_, bossView_, table_);
    if (!bossKeyActive_) requestSessionWake(session_);
    else if (session_) session_->requestFrame();
}

void BoringCardsApp::toggleManualDrawer() {
    manualVisible_ = !manualVisible_;
    if (manualDrawer_) manualDrawer_->visible = manualVisible_;
    actions_.setChecked("view.manual", manualVisible_);
    refreshManualPanel();
    if (sound_) sound_->playUiClick();
    if (session_) session_->requestFrame();
}

void BoringCardsApp::toggleDevTools() {
    if (!devTools_) return;
    devTools_->toggle();
    actions_.setChecked("view.devtools", devTools_->isOpen());
    if (session_) session_->requestFrame();
}

void BoringCardsApp::openProcedurePicker(bool unfinished) {
    if (!overlayRoot_ || !session_) return;
    if (bossKeyActive_) toggleBossKey();

    auto dlg = std::make_unique<desktop::Dialog>("Select Game", desktop::Icon::Folder);
    dlg->semanticId = "modal/games";
    dlg->preferred = {960.0f, 668.0f};
    WeakRef<ModalDialog> dlgRef(*dlg);

    auto& tabs = dlg->body.emplace<FlexBox>(Direction::Row,5.f);
    tabs.flexShrink=0;
    auto& games = tabs.emplace<desktop::PushButton>("All Games");
    games.minSize={112,28};
    games.semanticId="picker/all";
    auto& resume = tabs.emplace<desktop::PushButton>("Unfinished Games");
    resume.minSize={150,28};
    resume.semanticId="picker/unfinished";
    auto& seedRow = dlg->body.emplace<FlexBox>(Direction::Row, 8.0f, 0.0f);
    seedRow.align = Align::Center;
    seedRow.flexShrink = 0.0f;
    seedRow.emplace<desktop::Heading>("Deal number").minSize.width = 94;

    auto& seedEdit = seedRow.emplace<LineEdit>(std::to_string(engine_.state().seed));
    seedEdit.semanticId = "picker/seed_input";
    seedEdit.placeholder = "Enter seed (e.g. 1)";
    seedEdit.compact = true;
    seedEdit.preferred = {150.0f, 28.0f};
    WeakRef<LineEdit> seedRef(seedEdit);

    auto& randBtn = seedRow.emplace<desktop::PushButton>("Random Seed", ButtonVariant::Tonal);
    randBtn.semanticId = "picker/random_seed";
    randBtn.buttonSize = ButtonSize::Compact;
    randBtn.minSize = {104.0f, 28.0f};
    randBtn.keep(randBtn.clicked.connect([seedRef]() {
        const auto now = std::chrono::steady_clock::now().time_since_epoch().count();
        const auto rnd = static_cast<std::uint32_t>((now & 0x7FFF) + 1);
        seedRef.invoke([rnd](LineEdit& e) { e.setText(std::to_string(rnd)); });
    }));

    auto& scroll = dlg->body.emplace<desktop::Paper>();
    scroll.semanticId = "picker/scroll";
    scroll.flexGrow = 1.0f;
    scroll.preferred = {720.0f, 400.0f};

    auto& content = scroll.emplace<FlexBox>(Direction::Column, 6.0f, 10.0f);
    static constexpr std::array<GameCategory, 6> kCats{
        GameCategory::Patience,      GameCategory::Spatial,
        GameCategory::Casino,        GameCategory::TrickTaking,
        GameCategory::MeldAndParlor, GameCategory::WorldClassics,
    };
    auto changed=std::make_shared<bool>(false);
    seedEdit.keep(seedEdit.changed.connect([changed](const std::string&) { *changed=true; }));
    auto onChoose = [this,changed](GameId gid, std::uint32_t seed) { requestDeal(gid,seed,!*changed); };
    for (GameCategory cat : kCats) {
        addCategoryGamesToPicker(scroll, content, cat, engine_.state().id, seedRef, dlgRef, onChoose);
    }

    int pending=0;
    for (auto g:allGames()) {
        const auto& slot=slots_[static_cast<unsigned>(g.id)];
        const bool unfinished=slot && slot->progressed();
        const bool favorite=std::find(prefs_.favorites.begin(),prefs_.favorites.end(),g.id)!=prefs_.favorites.end();
        if (!favorite && !unfinished) continue;
        auto* item=content.find("picker/game_"+std::to_string(int(g.id)));
        if (!item) continue;
        if (favorite) {
            item->value="Favorite";
            item->tooltip+="    /    Favorite";
        }
        if (unfinished) {
            ++pending;
            item->value="Unfinished";
            item->tooltip+="    /    Resume deal #"+std::to_string(slot->seed);
        }
    }
    if (pending) resume.accessibleName+=" ("+std::to_string(pending)+")";
    tabs.emplace<Widget>().flexGrow=1;
    auto& help=tabs.emplace<Label>("",13,true);
    auto& saved=dlg->body.emplace<desktop::Paper>();
    saved.semanticId="picker/unfinished_list";
    saved.flexGrow=1;
    saved.preferred={720,400};
    populateUnfinished(saved,*dlg);
    auto select=[&games,&resume,&seedRow,&scroll,&saved,&help](bool open) {
        help.accessibleName=open ? "Select a saved hand to resume." : "Enter a number to start a specific deal.";
        games.states.selected=!open;
        games.variant=open ? ButtonVariant::Tonal : ButtonVariant::Primary;
        resume.states.selected=open;
        resume.variant=!open ? ButtonVariant::Tonal : ButtonVariant::Primary;
        scroll.visible=seedRow.visible=!open;
        saved.visible=open;
        resume.requestFrame();
    };
    select(unfinished);
    games.keep(games.clicked.connect([select]() { select(false); }));
    resume.keep(resume.clicked.connect([select]() { select(true); }));
    auto& cancelBtn = dlg->buttonBar.emplace<desktop::PushButton>("Close", ButtonVariant::Tonal);
    cancelBtn.semanticId = "picker/close";
    cancelBtn.keep(cancelBtn.clicked.connect([dlgRef]() {
        dlgRef.invoke([](ModalDialog& d) { d.reject(); });
    }));

    overlayRoot_->push(std::move(dlg), session_->context());
    session_->requestFrame();
}

void BoringCardsApp::previewDesktop(DesktopStyle style, BackStyle back, FeltStyle felt, bool dark) {
    if (!session_ || !overlayRoot_) return;
    menuBar_->insets = {style == DesktopStyle::Mac ? 32.f : 4.f,0,5,0};
    desktop::applyStyle(static_cast<desktop::Root&>(*overlayRoot_),session_->context(),style,dark);
    table_->setDesktop(style);
    sound_->setDesktop(style);
    table_->setStyles(back,prefs_.faceStyle,felt);
    session_->requestFrame();
}

void BoringCardsApp::selectDesktop(DesktopStyle style, bool match) {
    const auto& look = desktopInfo(style);
    prefs_.desktopStyle = look.style;
    prefs_.matchDesktop = match;
    actions_.setChecked("desktop.match",match);
    for (const auto& item : desktops)
        actions_.setChecked("desktop." + std::string(item.code),item.style == look.style);
    const auto back = match ? look.back : prefs_.backStyle;
    const auto felt = match ? look.felt : prefs_.feltStyle;
    previewDesktop(look.style,back,felt,prefs_.darkMode);
    applyVisualStyles(back,prefs_.faceStyle,felt);
}

void BoringCardsApp::openDesktopDialog() {
    if (!overlayRoot_ || !session_ || bossKeyActive_) return;
    // Preview only in the renderer. The ledger, engine and undo history stay untouched.
    auto dlg = desktop::styleChooser(prefs_.desktopStyle,prefs_.matchDesktop,prefs_.darkMode,
        [this](DesktopStyle style, bool match, bool dark) {
            const auto& look = desktopInfo(style);
            const bool pair = match && (style != prefs_.desktopStyle || !prefs_.matchDesktop);
            previewDesktop(style, pair ? look.back : prefs_.backStyle, pair ? look.felt : prefs_.feltStyle,dark);
        },
        [this](bool commit, DesktopStyle style, bool match, bool dark) {
            if (commit) {
                prefs_.darkMode=dark;
                actions_.setChecked("desktop.dark",dark);
                if (style!=prefs_.desktopStyle || match!=prefs_.matchDesktop) {
                    selectDesktop(style,match);
                    return;
                }
                if (auto* w=writableLedger(opts_,ledger_.get())) w->savePreferences(prefs_);
                sound_->playUiClick();
            }
            previewDesktop(prefs_.desktopStyle,prefs_.backStyle,prefs_.feltStyle,prefs_.darkMode);
        });
    overlayRoot_->push(std::move(dlg),session_->context());
    session_->requestFrame();
}

void BoringCardsApp::openCatalogDialog() {
    if (!overlayRoot_ || !session_) return;
    if (bossKeyActive_) toggleBossKey();

    auto dlg = std::make_unique<desktop::Dialog>("Deck & Table", desktop::Icon::Swatches);
    dlg->semanticId = "modal/catalog";
    dlg->preferred = {1010.0f, 650.0f};
    desktop::addSample(dlg->body, prefs_);
    WeakRef<ModalDialog> dlgRef(*dlg);

    auto& columns = dlg->body.emplace<FlexBox>(Direction::Row, 10.0f, 0.0f);
    columns.flexGrow = 1.0f;

    populateStyleColumn(
        columns, "Card Backs (" + std::to_string(allBackStyles().size()) + ")", "back", allBackStyles(),
        static_cast<std::uint8_t>(prefs_.backStyle), [this](std::uint8_t idx) {
            applyVisualStyles(static_cast<BackStyle>(idx), prefs_.faceStyle, prefs_.feltStyle);
        });
    populateStyleColumn(
        columns, "Card Faces (10)", "face", allFaceStyles(),
        static_cast<std::uint8_t>(prefs_.faceStyle), [this](std::uint8_t idx) {
            applyVisualStyles(prefs_.backStyle, static_cast<FaceStyle>(idx), prefs_.feltStyle);
        });
    populateStyleColumn(
        columns, "Table Surfaces (" + std::to_string(allFeltStyles().size()) + ")", "felt", allFeltStyles(),
        static_cast<std::uint8_t>(prefs_.feltStyle), [this](std::uint8_t idx) {
            applyVisualStyles(prefs_.backStyle, prefs_.faceStyle, static_cast<FeltStyle>(idx));
        });
    populateStyleColumn(
        columns, "Mouse Cursors (10)", "cursor", allCursorStyles(),
        static_cast<std::uint8_t>(prefs_.cursorStyle), [this](std::uint8_t idx) {
            applyCursorStyle(static_cast<CursorStyle>(idx));
        });

    auto& doneBtn = dlg->buttonBar.emplace<desktop::PushButton>("OK", ButtonVariant::Primary);
    doneBtn.isDefault = true;
    doneBtn.semanticId = "catalog/done";
    doneBtn.minSize = {80.0f, 28.0f};
    doneBtn.keep(doneBtn.clicked.connect([dlgRef]() {
        dlgRef.invoke([](ModalDialog& d) { d.accept(); });
    }));

    overlayRoot_->push(std::move(dlg), session_->context());
    session_->requestFrame();
}

void BoringCardsApp::openStatisticsDialog() {
    if (!overlayRoot_ || !session_) return;
    if (bossKeyActive_) toggleBossKey();

    auto dlg = std::make_unique<desktop::Dialog>("Game Statistics", desktop::Icon::Chart);
    dlg->semanticId = "modal/stats";
    dlg->preferred = {1130.0f, 610.0f};
    WeakRef<ModalDialog> dlgRef(*dlg);

    std::uint32_t totalPlayed = 0u;
    std::uint32_t totalWon = 0u;
    auto rows = buildStatsRows(ledger_.get(), totalPlayed, totalWon);

    dlg->body.emplace<desktop::Heading>(
        "All games     /     Played  " + std::to_string(totalPlayed) + "      Won  " + std::to_string(totalWon));

    auto& tbl = dlg->body.emplace<TableView>();
    tbl.semanticId = "stats/table";
    tbl.flexGrow = 1.0f;
    tbl.preferred = {720.0f, 360.0f};
    tbl.setHeaderHeight(28.0f);
    tbl.setRowHeight(24.0f);
    tbl.setColumns(buildStatsColumns());
    tbl.setRows(std::move(rows));

    auto& results=dlg->buttonBar.emplace<desktop::PushButton>("Results and Replays...");
    results.semanticId="stats/results";
    results.keep(results.clicked.connect([this]{openResults();}));
    auto& pdfBtn = dlg->buttonBar.emplace<desktop::PushButton>("Save Report (PDF)", ButtonVariant::Primary);
    pdfBtn.semanticId = "stats/export_pdf";
    pdfBtn.minSize = {148,30};
    pdfBtn.keep(pdfBtn.clicked.connect([this, dlgRef]() {
        dlgRef.invoke([](ModalDialog& d) { d.accept(); });
        exportCertificatePdf();
    }));

    auto& closeBtn = dlg->buttonBar.emplace<desktop::PushButton>("Close", ButtonVariant::Tonal);
    closeBtn.semanticId = "stats/close";
    closeBtn.keep(closeBtn.clicked.connect([dlgRef]() {
        dlgRef.invoke([](ModalDialog& d) { d.reject(); });
    }));

    overlayRoot_->push(std::move(dlg), session_->context());
    session_->requestFrame();
}

void BoringCardsApp::openAboutDialog() {
    if (!overlayRoot_ || !session_) return;
    if (bossKeyActive_) toggleBossKey();

    auto dlg = std::make_unique<desktop::Dialog>("About BoringCards 98");
    dlg->semanticId = "modal/about";
    dlg->preferred = {540.0f, 330.0f};
    WeakRef<ModalDialog> dlgRef(*dlg);

    desktop::addSample(dlg->body, prefs_, true);
    addWrappedLabel(dlg->body, "A thoroughly ordinary desktop utility for 40 classic card games.", 14, false);
    addWrappedLabel(dlg->body, "Made by Kuzki.com with the Nuski C++20 desktop framework.", 13, false);
    dlg->body.emplace<Divider>();
    addWrappedLabel(dlg->body, "Includes Liberation Sans and Unicode data. See THIRD_PARTY_NOTICES.md for licenses.", 12, true);

    auto& okBtn = dlg->buttonBar.emplace<desktop::PushButton>("OK", ButtonVariant::Primary);
    okBtn.semanticId = "about/ok";
    okBtn.minSize = {84.0f, 28.0f};
    okBtn.isDefault = true;
    okBtn.keep(okBtn.clicked.connect([dlgRef]() {
        dlgRef.invoke([](ModalDialog& d) { d.accept(); });
    }));

    overlayRoot_->push(std::move(dlg), session_->context());
    session_->requestFrame();
}

void BoringCardsApp::exportCertificatePdf() {
    const GameState& st = engine_.state();
    const GameInfo& info = gameInfo(st.id);
    const GameStats stats = ledger_ ? ledger_->loadStats(st.id) : GameStats{};
    const std::filesystem::path outPath =
        ComplianceLedger::defaultWalPath().parent_path() / "exports" /
        ("SessionSummary_" + sanitizeFilenameToken(info.name) + "_Deal" + std::to_string(st.seed) + ".pdf");

    std::string err;
    refreshStatusBar();
    const bool ok = exportForm52BPdf(outPath, st, stats, shiftSeconds_, fontPath_, &err);
    showInfoModal(overlayRoot_, session_,
                  ok ? "Session Summary Saved" : "PDF Export Error",
                  "modal/pdf_result",
                  ok ? ("Session Summary Report (PDF 1.4) written to:\n" + outPath.string())
                     : ("Unable to save Session Summary Report PDF:\n" + err),
                  {520.0f, 200.0f});
}

void BoringCardsApp::refreshStatusBar() {
    if (!statusBar_) return;
    const GameState& st = engine_.state();
    const GameInfo& info = gameInfo(st.id);
    const auto now = std::chrono::steady_clock::now();
    if (clockRunning_) shiftSeconds_ += std::chrono::duration<double>(now - lastSample_).count();
    lastSample_ = now;
    clockRunning_ = !bossKeyActive_ && !(overlayRoot_ && overlayRoot_->top()) && st.outcome == GameOutcome::InProgress && !isHeadlessLaunch(opts_);

    const bool casino = info.category == GameCategory::Casino;
    const auto& guidance = table_->guidance();
    const auto& text = (casino || st.outcome != GameOutcome::InProgress) && !st.statusNote.empty()
        ? st.statusNote : guidance.activeDirective;
    statusBar_->set(text, st.moves, casino ? st.bankroll : st.score, formatMmSs(shiftSeconds_), casino);

    actions_.setEnabled("edit.undo", engine_.canUndo());
    actions_.setEnabled("edit.redo", engine_.canRedo());
    actions_.setEnabled("edit.autocomplete", engine_.canAutoComplete());
}

void BoringCardsApp::refreshManualPanel() {
    if (!manualTitle_ || !manualBody_[0]) return;
    const auto id = engine_.state().id;
    manualTitle_->accessibleName = std::string(gameInfo(id).name);
    manualTitle_->tooltip = manualTitle_->accessibleName;
    const auto m = gameManual(id);
    const std::array<std::string_view,5> parts{m.objective, m.cardRanking, m.turnFlow, m.specialRules, m.controls};
    for (std::size_t i = 0; i < parts.size(); ++i) {
        manualBody_[i]->accessibleName = parts[i];
    }
    auto* page = manualBody_[0]->parent();
    static_cast<ScrollArea*>(page->parent())->scrollTo(0);
    manualDrawer_->requestFrame();
}

void BoringCardsApp::handleGameEvents(const std::vector<GameEvent>& events) {
    if (sound_ && !events.empty()) sound_->onEvents(events);
    refreshStatusBar();
    saveCurrent();
}

int BoringCardsApp::runHeadlessAudit(nuski::app::WindowSession& session) {
    const auto w = static_cast<unsigned>(std::max(320, opts_.width));
    const auto h = static_cast<unsigned>(std::max(240, opts_.height));
    nuski::agent::AgentBridge bridge(session.root(), session.context(), w, h, false);
    bridge.settle();
    const auto report = bridge.auditPassive();
    std::cout << report.toJson().serialize(2) << '\n';
    return report.passed ? 0 : 1;
}

int BoringCardsApp::runScreenshot(nuski::app::WindowSession& session,
                                  const std::filesystem::path& path) {
    const auto w = static_cast<unsigned>(std::max(320, opts_.width));
    const auto h = static_cast<unsigned>(std::max(240, opts_.height));
    preLayoutFrame(session, w, h);
    settleTableDemo(table_, false, opts_.victoryStampDemo);
    return renderSettledPng(session, w, h, path) ? 0 : 1;
}

int BoringCardsApp::runShowcaseGallery(nuski::app::WindowSession& session,
                                       const std::filesystem::path& outDir) {
    std::error_code ec;
    std::filesystem::create_directories(outDir, ec);
    if (ec) return 1;

    const auto w = static_cast<unsigned>(std::max(320, opts_.width));
    const auto h = static_cast<unsigned>(std::max(240, opts_.height));
    bool allOk = true;

    for (const GalleryShot& shot : kShowcaseShots) {
        dismissAllOverlays(overlayRoot_, &session);
        if (bossKeyActive_ != shot.bossKey) toggleBossKey();
        if (manualVisible_ != shot.openManual) toggleManualDrawer();
        prepareShowcaseScene(
            shot, bossView_, table_, session, w, h,
            [this](BackStyle b, FaceStyle f, FeltStyle fl) { applyVisualStyles(b, f, fl); },
            [this](GameId g, std::uint32_t s) { startProcedure(g, s); });
        if (shot.openGames) openProcedurePicker();
        if (shot.openStats) openStatisticsDialog();
        applyShotDialogs(shot, [this]() { openAboutDialog(); }, [this]() { openCatalogDialog(); });
        refreshStatusBar();
        if (!renderSettledPng(session, w, h, outDir / shot.filename)) allOk = false;
    }
    return allOk ? 0 : 1;
}

int BoringCardsApp::runAgentStdio(nuski::app::WindowSession& session) {
    const auto w = static_cast<unsigned>(std::max(320, opts_.width));
    const auto h = static_cast<unsigned>(std::max(240, opts_.height));
    nuski::agent::AgentBridge bridge(session.root(), session.context(), w, h, false);
    bridge.settle();
    bridge.serveStdio(std::cin, std::cout);
    return 0;
}

int BoringCardsApp::run() {
    if (!opts_.exportPdfPath.empty()) {
        return runPdfExportOnly(engine_, ledger_.get(), opts_, prefs_.lastGame, fontPath_);
    }

    const bool headless = isHeadlessLaunch(opts_);
    auto host = createAppHost(headless);
    loadApplicationFont(*host.app, fontPath_);
    registerActions();
    auto root = buildRootUi();
    const auto cfg = buildWindowConfig(opts_, headless);
    const auto handle = headless ? host.app->createHeadless(std::move(root), cfg)
                                 : host.app->createWindow(std::move(root), cfg);
    session_ = host.app->session(handle);
    if (!session_) {
        std::cerr << "Failed to create BoringCards 98 window session: " << host.app->lastError() << '\n';
        return 1;
    }

    configureClassicContext(session_->context());
    previewDesktop(prefs_.desktopStyle, prefs_.backStyle, prefs_.feltStyle, prefs_.darkMode);
    actions_.bindShortcuts(session_->context(), *overlayRoot_);
    session_->context().shortcut(Key::F2, ModNone, [this]() {
        if (!bossKeyActive_) requestDeal(engine_.state().id,nextDealSeed(engine_.state().seed),false);
    });
    session_->context().shortcut(Key::Pause, ModNone, [this]() { toggleBossKey(); });

    applyVisualStyles(prefs_.backStyle, prefs_.faceStyle, prefs_.feltStyle);
    applyCursorStyle(prefs_.cursorStyle);
    const auto initial = prefs_.lastGame;
    requestDeal(initial,opts_.initialSeed,true);
    focusActiveWorkspace(session_,false,bossView_,table_);
    if (opts_.explicitSeed && engine_.state().seed!=opts_.initialSeed)
        requestDeal(initial,opts_.initialSeed,false);
    if (writeWarning_) notice("An incompatible save was set aside. Your other games are unchanged.");
    applyStartupOptions(
        opts_, table_,
        [this]() { toggleManualDrawer(); },
        [this]() { toggleBossKey(); },
        [this]() { openCatalogDialog(); },
        [this]() { openAboutDialog(); });

    if (opts_.openDesktops && !bossKeyActive_) openDesktopDialog();

    if (opts_.initialPanel=="games") openProcedurePicker();
    else if (opts_.initialPanel=="unfinished") openProcedurePicker(true);
    else if (opts_.initialPanel=="results") openResults();
    else if (opts_.initialPanel=="stats") openStatisticsDialog();
    else if (opts_.initialPanel=="preferences") openPreferences();
    else if (opts_.initialPanel=="print") openPrintPreview();
    SessionHooks hooks{&bossKeyActive_, table_, devTools_, writableLedger(opts_, ledger_.get()), &prefs_, {},
                       [this]() { refreshStatusBar(); saveCurrent(true); },overlayRoot_};
    if (!headless) hooks.refreshClock = [this] { refreshStatusBar(); };
    installSessionHooks(*session_, std::move(hooks));

    return dispatchSessionExecution(
        opts_, *host.app, *session_,
        [this]() { return runHeadlessAudit(*session_); },
        [this]() { return runScreenshot(*session_, opts_.screenshotPath); },
        [this]() { return runShowcaseGallery(*session_, opts_.showcaseDir); },
        [this]() { return runAgentStdio(*session_); });
}

} // namespace bc98
