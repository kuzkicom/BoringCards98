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
#include <chrono>
#include <cmath>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <system_error>
#include <vector>

namespace bc98 {
namespace {

using nuski::Color;
using nuski::ThemeTokens;
using nuski::WeakRef;
using nuski::gfx::Painter;
using nuski::gfx::SizeF;
using nuski::ui::Action;
using nuski::ui::ActionRegistry;
using nuski::ui::Align;
using nuski::ui::Button;
using nuski::ui::ButtonSize;
using nuski::ui::ButtonStylePreset;
using nuski::ui::ButtonVariant;
using nuski::ui::CommandPalette;
using nuski::ui::Direction;
using nuski::ui::Divider;
using nuski::ui::FlexBox;
using nuski::ui::FlowBox;
using nuski::ui::InterfaceStyle;
using nuski::ui::Label;
using nuski::ui::LineEdit;
using nuski::ui::MenuBar;
using nuski::ui::ModalDialog;
using nuski::ui::OverlayStack;
using nuski::ui::ScrollArea;
using nuski::ui::StatusBar;
using nuski::ui::TableView;
using nuski::ui::ToolBar;
using nuski::ui::UiContext;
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

ThemeTokens makeClassicWin98Theme() noexcept {
    nuski::SystemPalette pal{};
    pal.dark = false;
    pal.window = {212, 208, 200, 255};        // #D4D0C8
    pal.surface = {212, 208, 200, 255};       // #D4D0C8
    pal.text = {0, 0, 0, 255};                // #000000
    pal.muted = {72, 72, 72, 255};            // #484848
    pal.accent = {0, 0, 128, 255};            // #000080
    pal.windowText = Color{0, 0, 0, 255};     // #000000
    pal.button = Color{212, 208, 200, 255};   // #D4D0C8
    pal.buttonText = Color{0, 0, 0, 255};     // #000000
    pal.alternateBase = Color{242, 240, 234, 255};

    ThemeTokens t = nuski::themeTokensFromPalette(pal);
    t.window = {212, 208, 200, 255};          // #D4D0C8
    t.surface = {212, 208, 200, 255};         // #D4D0C8
    t.surfaceRaised = {228, 225, 218, 255};   // #E4E1DA
    t.surfaceSunken = {255, 255, 255, 255};   // #FFFFFF
    t.surfaceHover = {200, 196, 188, 255};    // #C8C4BC
    t.surfacePressed = {184, 180, 172, 255};  // #B8B4AC
    t.text = {0, 0, 0, 255};                  // #000000
    t.textSecondary = {32, 32, 32, 255};      // #202020
    t.textMuted = {72, 72, 72, 255};          // #484848
    t.accent = {0, 0, 128, 255};              // #000080
    t.accentHover = {0, 0, 152, 255};
    t.accentPressed = {0, 0, 104, 255};
    t.onAccent = {255, 255, 255, 255};        // #FFFFFF
    t.selection = {0, 0, 128, 255};           // #000080
    t.onSelection = {255, 255, 255, 255};     // #FFFFFF
    t.border = {128, 128, 128, 255};          // #808080
    t.borderStrong = {64, 64, 64, 255};       // #404040
    t.divider = {128, 128, 128, 255};         // #808080
    t.focusRing = {0, 0, 128, 255};           // #000080
    t.button = {212, 208, 200, 255};          // #D4D0C8
    t.buttonText = {0, 0, 0, 255};            // #000000
    t.windowText = {0, 0, 0, 255};            // #000000
    t.tooltip = {255, 255, 225, 255};         // #FFFFE1
    t.onTooltip = {0, 0, 0, 255};             // #000000

    const std::array<Color, 5> lightBgs{
        t.window, t.surface, t.surfaceRaised, t.surfaceSunken, t.surfaceHover};
    t.textDisabled = nuski::ensureContrastOnAll(Color{72, 72, 72, 255}, lightBgs, 4.6);
    return t;
}

std::filesystem::path resolveAssetsDir() {
    std::error_code ec;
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

void addToolbarActionButton(ToolBar& bar, std::string id) {
    auto& btn = bar.addAction(std::move(id));
    btn.showTextBesideIcon = true;
    btn.minSize = {28.0f, 28.0f};
}

void populateMenuBar(MenuBar& bar) {
    bar.addMenu("game", "Game",
                {"game.new", "game.redeal", "game.picker", "", "game.quit"});
    bar.addMenu("edit", "Edit",
                {"edit.undo", "edit.redo", "", "edit.hint", "edit.autocomplete"});
    bar.addMenu("view", "View",
                {"view.manual", "view.guided", "view.reduced_motion", "",
                 "view.boss_key", "view.palette", "view.devtools"});
    bar.addMenu("deck", "Deck & Table",
                {"deck.catalog", "", "style.back.0", "style.back.6", "style.back.9", "style.back.10",
                 "", "style.face.0", "style.face.2", "style.face.5",
                 "", "style.felt.0", "style.felt.1", "style.felt.2"});
    bar.addMenu("audio", "Audio",
                {"audio.mute", "",
                 "audio.ambience.0", "audio.ambience.1", "audio.ambience.2",
                 "audio.ambience.3", "audio.ambience.4", "audio.ambience.5",
                 "audio.ambience.mute_all", "",
                 "audio.vol_up", "audio.vol_down"});
    bar.addMenu("reports", "Reports", {"reports.stats", "reports.pdf"});
    bar.addMenu("help", "Help", {"view.manual", "help.victory_demo", "", "help.about"});
}

void populateToolBar(ToolBar& bar) {
    addToolbarActionButton(bar, "game.new");
    addToolbarActionButton(bar, "game.picker");
    bar.addSeparator();
    addToolbarActionButton(bar, "edit.undo");
    addToolbarActionButton(bar, "edit.redo");
    addToolbarActionButton(bar, "edit.hint");
    addToolbarActionButton(bar, "edit.autocomplete");
    bar.addSeparator();
    addToolbarActionButton(bar, "view.manual");
    addToolbarActionButton(bar, "deck.catalog");
    addToolbarActionButton(bar, "reports.pdf");
    bar.addSeparator();
    addToolbarActionButton(bar, "view.boss_key");
}

void configureClassicContext(UiContext& ctx) {
    ctx.followSystemTheme = false;
    ctx.setTheme(makeClassicWin98Theme());
    ctx.setCompactDesktop(true);
    ctx.setButtonStyle(ButtonStylePreset::Square);
    ctx.setInterfaceStyle(InterfaceStyle::Desktop);
}

void syncWindowTitle(nuski::app::WindowSession* session, bool bossActive, GameId id) {
    if (!session || !session->context().window) return;
    if (bossActive) {
        session->context().window->setTitle("VisiLedger 98 - Q4_Stationery_Reconciliation.xls");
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
    auto dlg = std::make_unique<ModalDialog>(std::move(title));
    dlg->semanticId = semId;
    dlg->preferred = prefSize;
    auto& bodyLbl = dlg->body.emplace<Label>(std::move(bodyText), 13.0f, false);
    bodyLbl.wordWrap = true;
    auto& okBtn = dlg->buttonBar.emplace<Button>("OK", ButtonVariant::Primary);
    okBtn.semanticId = semId + "_ok";
    okBtn.minSize = {80.0f, 28.0f};
    WeakRef<ModalDialog> dlgRef(*dlg);
    okBtn.keep(okBtn.clicked.connect([dlgRef]() {
        dlgRef.invoke([](ModalDialog& d) { d.accept(); });
    }));
    root->push(std::move(dlg), session->context());
    session->requestFrame();
}

std::string buildManualText(GameId id) {
    const GameInfo& info = gameInfo(id);
    const GameManual manual = gameManual(id);
    std::ostringstream oss;
    oss << info.name << " (" << categoryName(info.category) << ")\n\n"
        << "OBJECTIVE:\n" << manual.objective << "\n\n"
        << "CARD RANKING:\n" << manual.cardRanking << "\n\n"
        << "TURN FLOW:\n" << manual.turnFlow << "\n\n"
        << "SPECIAL RULES:\n" << manual.specialRules << "\n\n"
        << "CONTROLS:\n" << manual.controls;
    return oss.str();
}

void addCategoryGamesToPicker(FlexBox& container, GameCategory cat, GameId currentGame,
                              WeakRef<LineEdit> seedRef, WeakRef<ModalDialog> dlgRef,
                              std::function<void(GameId, std::uint32_t)> onChoose) {
    auto& heading = container.emplace<Label>(std::string(categoryName(cat)), 13.5f, false);
    heading.flexShrink = 0.0f;

    auto& grid = container.emplace<FlowBox>(6.0f, 6.0f);
    grid.flexShrink = 0.0f;
    for (const GameInfo& g : allGames()) {
        if (g.category != cat) continue;
        const ButtonVariant variant =
            (g.id == currentGame) ? ButtonVariant::Primary : ButtonVariant::Tonal;
        auto& btn = grid.emplace<Button>(std::string(g.name), variant);
        btn.semanticId = "picker/game_" + std::to_string(static_cast<unsigned>(g.id));
        btn.buttonSize = ButtonSize::Compact;
        btn.minSize = {224.0f, 28.0f};
        btn.centered = false;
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
            b.variant = (i == idx) ? ButtonVariant::Primary : ButtonVariant::Tonal;
            b.requestFrame();
        });
    }
}

void populateStyleColumn(FlexBox& parent, const std::string& title, const std::string& prefix,
                         std::span<const StyleInfo> styles, std::uint8_t activeIdx,
                         std::function<void(std::uint8_t)> onSelect) {
    auto& col = parent.emplace<FlexBox>(Direction::Column, 6.0f, 0.0f);
    col.flexGrow = 1.0f;
    col.minSize = {230.0f, 200.0f};
    col.emplace<Label>(title, 13.0f, false).flexShrink = 0.0f;

    auto& scroll = col.emplace<ScrollArea>();
    scroll.semanticId = "catalog/scroll_" + prefix;
    scroll.flexGrow = 1.0f;
    scroll.preferred = {250.0f, 390.0f};

    auto& list = scroll.emplace<FlexBox>(Direction::Column, 4.0f, 4.0f);
    auto buttons = std::make_shared<std::vector<WeakRef<Button>>>();
    buttons->reserve(styles.size());

    for (const StyleInfo& info : styles) {
        const ButtonVariant var =
            (info.index == activeIdx) ? ButtonVariant::Primary : ButtonVariant::Tonal;
        auto& btn = list.emplace<Button>(std::string(info.name), var);
        btn.semanticId = "catalog/" + prefix + "_" + std::to_string(info.index);
        btn.tooltip = std::string(info.subtitle);
        btn.buttonSize = ButtonSize::Compact;
        btn.minSize = {210.0f, 28.0f};
        btn.centered = false;
        buttons->emplace_back(btn);
        const std::uint8_t idx = info.index;
        btn.keep(btn.clicked.connect([buttons, idx, onSelect]() {
            updateColumnHighlight(*buttons, idx);
            onSelect(idx);
        }));
    }
}

std::vector<TableView::Column> buildStatsColumns() {
    return {
        {"name", "Game", 200.0f, 120.0f, true, true, true, {}, false},
        {"category", "Category", 150.0f, 100.0f, true, true, true, {}, false},
        {"played", "Played", 60.0f, 48.0f, true, true, true, {}, true},
        {"won", "Won", 54.0f, 44.0f, true, true, true, {}, true},
        {"rate", "Win %", 64.0f, 54.0f, true, true, true, {}, true},
        {"score", "Best Score", 80.0f, 66.0f, true, true, true, {}, true},
        {"streak", "Streak", 58.0f, 48.0f, true, true, true, {}, true},
        {"time", "Total Time", 78.0f, 64.0f, true, true, true, {}, true},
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
            std::to_string(st.bestScore),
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

void registerCatalogActions(ActionRegistry& reg,
                            std::function<void(GameId)> onGame,
                            std::function<void(BackStyle)> onBack,
                            std::function<void(FaceStyle)> onFace,
                            std::function<void(FeltStyle)> onFelt) {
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
                            {}, {}, Key::Unknown, ModNone, true, false, false,
                            [onBack, style]() { onBack(style); }});
    }
    for (const StyleInfo& f : allFaceStyles()) {
        const auto style = static_cast<FaceStyle>(f.index);
        reg.registerAction({"style.face." + std::to_string(f.index),
                            "Card Face: " + std::string(f.name),
                            {}, {}, Key::Unknown, ModNone, true, false, false,
                            [onFace, style]() { onFace(style); }});
    }
    for (const StyleInfo& fl : allFeltStyles()) {
        const auto style = static_cast<FeltStyle>(fl.index);
        reg.registerAction({"style.felt." + std::to_string(fl.index),
                            "Table Felt: " + std::string(fl.name),
                            {}, {}, Key::Unknown, ModNone, true, false, false,
                            [onFelt, style]() { onFelt(style); }});
    }
}

void performAutoComplete(CardEngine& engine, CardTableWidget* table,
                         std::function<void(const std::vector<GameEvent>&)> onEvents) {
    std::vector<GameEvent> allEvs;
    std::vector<GameEvent> stepEvs;
    for (int i = 0; i < 64 && engine.stepAutoComplete(stepEvs); ++i) {
        allEvs.insert(allEvs.end(), stepEvs.begin(), stepEvs.end());
    }
    if (allEvs.empty()) return;
    if (table) table->syncState(allEvs);
    onEvents(allEvs);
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
                             FlexBox*& outDrawer, Label*& outTitle, Label*& outBody,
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
    outTitle = &drawerHead.emplace<Label>("Rules", 13.5f, false);
    outTitle->semanticId = "app/manual_title";
    outTitle->flexGrow = 1.0f;
    outTitle->allowElide = true;

    auto& closeBtn = drawerHead.emplace<Button>("Close", ButtonVariant::Tonal);
    closeBtn.semanticId = "app/manual_close";
    closeBtn.buttonSize = ButtonSize::Compact;
    closeBtn.minSize = {54.0f, 26.0f};
    closeBtn.keep(closeBtn.clicked.connect(std::move(onClose)));

    drawer.emplace<Divider>();

    auto& scroll = drawer.emplace<ScrollArea>();
    scroll.semanticId = "app/manual_scroll";
    scroll.flexGrow = 1.0f;
    outBody = &scroll.emplace<Label>("", 12.5f, false);
    outBody->semanticId = "app/manual_body";
    outBody->wordWrap = true;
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
    bool victoryDemo{false};
    bool openAbout{false};
    bool openCatalog{false};
};

constexpr std::array<GalleryShot, 10> kShowcaseShots{{
    {"01_klondike_manila_green.png", GameId::KlondikeDraw1, 1u,
     BackStyle::ManilaFolder, FaceStyle::Standard98, FeltStyle::RegulationGreen98,
     true, false, false, false, false, false},
    {"02_freecell_blueplaid_cubicle.png", GameId::FreeCell, 1u,
     BackStyle::CheapBluePlaid, FaceStyle::Standard98, FeltStyle::CubicleGrayFabric,
     false, false, false, false, false, false},
    {"03_doudizhu_reddiamond_rules.png", GameId::DouDizhu, 42u,
     BackStyle::CheapRedDiamond, FaceStyle::Standard98, FeltStyle::RegulationGreen98,
     false, true, false, false, false, false},
    {"04_durak_legalpad_linoleum.png", GameId::Durak, 1998u,
     BackStyle::YellowLegalPad, FaceStyle::Standard98, FeltStyle::DmvBeigeLinoleum,
     false, false, false, false, false, false},
    {"05_cribbage_greenlattice_blotter.png", GameId::Cribbage, 121u,
     BackStyle::CheapGreenLattice, FaceStyle::Standard98, FeltStyle::AuditGreenBlotter,
     false, false, false, false, false, false},
    {"06_pickup52_rotated_carpet.png", GameId::FiftyTwoPickup, 52u,
     BackStyle::PlainBack, FaceStyle::Standard98, FeltStyle::OfficeCarpetBlueGray,
     false, false, false, false, false, false},
    {"07_boss_key_visiledger98.png", GameId::KlondikeDraw1, 1u,
     BackStyle::ManilaFolder, FaceStyle::Standard98, FeltStyle::RegulationGreen98,
     false, false, true, false, false, false},
    {"08_victory_win98_dialog.png", GameId::KlondikeDraw1, 1u,
     BackStyle::ManilaFolder, FaceStyle::Standard98, FeltStyle::RegulationGreen98,
     false, false, false, true, false, false},
    {"09_about_kuzki_nuski.png", GameId::KlondikeDraw1, 1u,
     BackStyle::ManilaFolder, FaceStyle::Standard98, FeltStyle::RegulationGreen98,
     false, false, false, false, true, false},
    {"10_deck_and_table_catalog.png", GameId::KlondikeDraw1, 1u,
     BackStyle::ManilaFolder, FaceStyle::Standard98, FeltStyle::RegulationGreen98,
     false, false, false, false, false, true},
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

void toggleMuteState(SoundDirector* sound, ActionRegistry& actions) {
    if (!sound) return;
    sound->setMuted(!sound->muted());
    actions.setChecked("audio.mute", sound->muted());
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
    const CardEngine* engine;
    CardTableWidget* table;
    double* shiftSeconds;
    double* lastRenderMs;
    nuski::devtools::DevToolsInspector* devTools;
    ComplianceLedger* ledger;
    const Preferences* prefs;
    std::function<void()> refreshStatus;
};

void installSessionHooks(nuski::app::WindowSession& session, SessionHooks h) {
    int lastShownSec = -1;
    session.onTick = [h, lastShownSec](double dt) mutable -> bool {
        if (!(*h.bossKeyActive) && h.engine->state().outcome == GameOutcome::InProgress) {
            *h.shiftSeconds += dt;
            const int wholeSec = static_cast<int>(*h.shiftSeconds);
            if (wholeSec != lastShownSec) {
                lastShownSec = wholeSec;
                h.refreshStatus();
            }
        }
        return h.table ? h.table->tick(dt) : false;
    };
    session.onFrame = [h](const nuski::app::FrameReport& rep) {
        *h.lastRenderMs = rep.renderUs / 1000.0;
        if (!h.devTools || !h.devTools->isOpen()) return;
        nuski::devtools::FrameSample s{};
        s.paintUs = rep.renderUs;
        s.presentUs = rep.presentUs;
        s.primCount = static_cast<std::uint32_t>(rep.primitives);
        h.devTools->recordFrameSample(s);
    };
    session.onClosing = [h]() {
        if (!h.ledger) return;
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

} // namespace

BoringCardsApp::BoringCardsApp(const LaunchOptions& opts)
    : opts_(opts),
      ledger_(openLedgerForLaunch(opts)),
      sound_(std::make_unique<SoundDirector>(resolveAudioDir())),
      fontPath_(resolveFontPath()) {
    setBakeryAssetsDir(resolveAssetsDir());
    if (ledger_) prefs_ = ledger_->loadPreferences();
    if (opts_.explicitGame) prefs_.lastGame = opts_.initialGame;
    if (opts_.explicitBack) prefs_.backStyle = opts_.initialBack;
    if (opts_.explicitFace) prefs_.faceStyle = opts_.initialFace;
    if (opts_.explicitFelt) prefs_.feltStyle = opts_.initialFelt;

    const std::uint8_t initialMask =
        (prefs_.ambienceMask != 0u) ? prefs_.ambienceMask
                                    : (prefs_.ambienceEnabled ? static_cast<std::uint8_t>(1u)
                                                              : static_cast<std::uint8_t>(0u));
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

    actions_.registerAction({"game.new", "New Deal", "Ctrl+N", std::string(nuski::ui::icons::refresh),
                             Key::N, ModCtrl, true, false, false, [this]() {
                                 startProcedure(engine_.state().id, nextDealSeed(engine_.state().seed));
                             }});
    actions_.registerAction({"game.redeal", "Redeal Current Seed", "Ctrl+R", {},
                             Key::R, ModCtrl, true, false, false, [this]() {
                                 startProcedure(engine_.state().id, engine_.state().seed);
                             }});
    actions_.registerAction({"game.picker", "Games (40)", "F3", std::string(nuski::ui::icons::menu),
                             Key::F3, ModNone, true, false, false, [this]() { openProcedurePicker(); }});
    actions_.registerAction({"game.quit", "Exit", "Ctrl+Q", {}, Key::Q, ModCtrl, true, false, false,
                             [this]() { closeSessionWindow(session_); }});

    actions_.registerAction({"edit.undo", "Undo", "Ctrl+Z", std::string(kUndoIconSvg), Key::Z, ModCtrl, false, false, false,
                             [this, onEvents]() { performUndoOrRedo(true, engine_, table_, onEvents); }});
    actions_.registerAction({"edit.redo", "Redo", "Ctrl+Y", std::string(kRedoIconSvg), Key::Y, ModCtrl, false, false, false,
                             [this, onEvents]() { performUndoOrRedo(false, engine_, table_, onEvents); }});
    actions_.registerAction({"edit.hint", "Hint (H)", "H", std::string(nuski::ui::icons::info),
                             Key::H, ModNone, true, false, false, [this]() { triggerTableHint(table_); }});
    actions_.registerAction({"edit.autocomplete", "Auto-Complete", "A", std::string(nuski::ui::icons::check),
                             Key::A, ModNone, false, false, false,
                             [this, onEvents]() { performAutoComplete(engine_, table_, onEvents); }});

    actions_.registerAction({"view.manual", "Rules (F1)", "F1", std::string(nuski::ui::icons::file),
                             Key::F1, ModNone, true, true, manualVisible_, [this]() { toggleManualDrawer(); }});
    actions_.registerAction({"view.guided", "Guided Hints", "G", {},
                             Key::G, ModNone, true, true, prefs_.guidedMode, [this, wLedger]() {
                                 toggleGuidedPref(prefs_, actions_, table_, wLedger);
                             }});
    actions_.registerAction({"view.reduced_motion", "Reduced Motion", {}, {},
                             Key::Unknown, ModNone, true, true, prefs_.reducedMotion, [this, wLedger]() {
                                 toggleReducedMotionPref(prefs_, actions_, table_, wLedger);
                             }});
    actions_.registerAction({"view.boss_key", "Boss Key", "Ctrl+Shift+B", std::string(nuski::ui::icons::warning),
                             Key::B, static_cast<std::uint8_t>(ModCtrl | ModShift), true, true, false,
                             [this]() { toggleBossKey(); }});
    actions_.registerAction({"view.palette", "Command Palette", "Ctrl+K", std::string(nuski::ui::icons::command),
                             Key::K, ModCtrl, true, false, false, [this]() {
                                 openPaletteOverlay(actions_, overlayRoot_, session_);
                             }});
    actions_.registerAction({"view.devtools", "DevTools Inspector", "F12", {},
                             Key::F12, ModNone, true, true, false, [this]() { toggleDevTools(); }});

    actions_.registerAction({"deck.catalog", "Deck & Table (F4)", "F4", std::string(nuski::ui::icons::settings),
                             Key::F4, ModNone, true, false, false, [this]() { openCatalogDialog(); }});
    actions_.registerAction({"audio.mute", "Mute Audio", "M", {},
                             Key::M, ModNone, true, true, sound_->muted(), [this]() {
                                 toggleMuteState(sound_.get(), actions_);
                             }});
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
                             Key::F6, ModNone, true, false, false, [this]() { openStatisticsDialog(); }});
    actions_.registerAction({"reports.pdf", "Save Report (PDF)", "Ctrl+P", std::string(nuski::ui::icons::download),
                             Key::P, ModCtrl, true, false, false, [this]() { exportCertificatePdf(); }});
    actions_.registerAction({"help.victory_demo", "Preview Victory Dialog", {}, {},
                             Key::Unknown, ModNone, true, false, false, [this]() {
                                 triggerVictoryPreview(table_, session_);
                             }});
    actions_.registerAction({"help.about", "About BoringCards 98...", {}, {},
                             Key::Unknown, ModNone, true, false, false, [this]() {
                                 openAboutDialog();
                             }});

    registerCatalogActions(
        actions_,
        [this](GameId gid) { startProcedure(gid, 1u); },
        [this](BackStyle s) { applyVisualStyles(s, prefs_.faceStyle, prefs_.feltStyle); },
        [this](FaceStyle s) { applyVisualStyles(prefs_.backStyle, s, prefs_.feltStyle); },
        [this](FeltStyle s) { applyVisualStyles(prefs_.backStyle, prefs_.faceStyle, s); });
}

std::unique_ptr<OverlayStack> BoringCardsApp::buildRootUi() {
    auto root = std::make_unique<OverlayStack>();
    root->semanticId = "app/overlay_root";
    overlayRoot_ = root.get();

    auto& shell = root->emplace<FlexBox>(Direction::Column, 0.0f, 0.0f);
    shell.semanticId = "app/shell";
    normalView_ = &shell;

    menuBar_ = &shell.emplace<MenuBar>(&actions_);
    menuBar_->semanticId = "app/menubar";
    menuBar_->flexShrink = 0.0f;
    populateMenuBar(*menuBar_);

    toolBar_ = &shell.emplace<ToolBar>(&actions_);
    toolBar_->semanticId = "app/toolbar";
    toolBar_->flexShrink = 0.0f;
    populateToolBar(*toolBar_);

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
    table_->onRequestFrame = [this]() { requestSessionWake(session_); };
    table_->onStateChanged = [this]() {
        refreshStatusBar();
        requestSessionWake(session_);
    };

    buildManualDrawerWidget(workspace, manualVisible_, manualDrawer_, manualTitle_, manualBody_,
                            [this]() { toggleManualDrawer(); });

    statusBar_ = &shell.emplace<StatusBar>();
    statusBar_->semanticId = "app/statusbar";
    statusBar_->flexShrink = 0.0f;

    bossView_ = &root->emplace<BossKeyView>();
    bossView_->visible = false;

    devTools_ = &root->emplace<nuski::devtools::DevToolsInspector>();
    devTools_->semanticId = "app/devtools";

    return root;
}

void BoringCardsApp::startProcedure(GameId id, std::uint32_t seed) {
    engine_.startGame(id, seed);
    prefs_.lastGame = id;
    shiftSeconds_ = 0.0;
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
    if (auto* w = writableLedger(opts_, ledger_.get())) w->savePreferences(prefs_);

    refreshManualPanel();
    refreshStatusBar();
    if (!bossKeyActive_) syncWindowTitle(session_, false, id);
    requestSessionWake(session_);
}

void BoringCardsApp::applyVisualStyles(BackStyle back, FaceStyle face, FeltStyle felt) {
    prefs_.backStyle = back;
    prefs_.faceStyle = face;
    prefs_.feltStyle = felt;
    if (table_) table_->setStyles(back, face, felt);
    if (auto* w = writableLedger(opts_, ledger_.get())) w->savePreferences(prefs_);
    if (sound_) sound_->playUiClick();
    if (session_) session_->requestFrame();
}

void BoringCardsApp::toggleBossKey() {
    bossKeyActive_ = !bossKeyActive_;
    if (bossKeyActive_) dismissAllOverlays(overlayRoot_, session_);
    if (normalView_) normalView_->visible = !bossKeyActive_;
    if (bossView_) bossView_->visible = bossKeyActive_;
    actions_.setChecked("view.boss_key", bossKeyActive_);
    if (sound_) sound_->playBossKeyToggle(bossKeyActive_);
    syncWindowTitle(session_, bossKeyActive_, engine_.state().id);
    if (session_) session_->requestFrame();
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

void BoringCardsApp::openProcedurePicker() {
    if (!overlayRoot_ || !session_) return;
    if (bossKeyActive_) toggleBossKey();

    auto dlg = std::make_unique<ModalDialog>("Select Game (40 Classic Card Games)");
    dlg->semanticId = "modal/games";
    dlg->preferred = {760.0f, 560.0f};
    WeakRef<ModalDialog> dlgRef(*dlg);

    auto& seedRow = dlg->body.emplace<FlexBox>(Direction::Row, 8.0f, 0.0f);
    seedRow.align = Align::Center;
    seedRow.flexShrink = 0.0f;
    seedRow.emplace<Label>("Deal Seed #:", 13.0f, false);

    auto& seedEdit = seedRow.emplace<LineEdit>(std::to_string(engine_.state().seed));
    seedEdit.semanticId = "picker/seed_input";
    seedEdit.placeholder = "Enter seed (e.g. 1)";
    seedEdit.compact = true;
    seedEdit.preferred = {150.0f, 28.0f};
    WeakRef<LineEdit> seedRef(seedEdit);

    auto& randBtn = seedRow.emplace<Button>("Random Seed", ButtonVariant::Tonal);
    randBtn.semanticId = "picker/random_seed";
    randBtn.buttonSize = ButtonSize::Compact;
    randBtn.minSize = {104.0f, 28.0f};
    randBtn.keep(randBtn.clicked.connect([seedRef]() {
        const auto now = std::chrono::steady_clock::now().time_since_epoch().count();
        const auto rnd = static_cast<std::uint32_t>((now & 0x7FFF) + 1);
        seedRef.invoke([rnd](LineEdit& e) { e.setText(std::to_string(rnd)); });
    }));

    auto& scroll = dlg->body.emplace<ScrollArea>();
    scroll.semanticId = "picker/scroll";
    scroll.flexGrow = 1.0f;
    scroll.preferred = {720.0f, 400.0f};

    auto& content = scroll.emplace<FlexBox>(Direction::Column, 10.0f, 6.0f);
    static constexpr std::array<GameCategory, 6> kCats{
        GameCategory::Patience,      GameCategory::Spatial,
        GameCategory::Casino,        GameCategory::TrickTaking,
        GameCategory::MeldAndParlor, GameCategory::WorldClassics,
    };
    auto onChoose = [this](GameId gid, std::uint32_t seed) { startProcedure(gid, seed); };
    for (GameCategory cat : kCats) {
        addCategoryGamesToPicker(content, cat, engine_.state().id, seedRef, dlgRef, onChoose);
    }

    auto& cancelBtn = dlg->buttonBar.emplace<Button>("Close", ButtonVariant::Tonal);
    cancelBtn.semanticId = "picker/close";
    cancelBtn.keep(cancelBtn.clicked.connect([dlgRef]() {
        dlgRef.invoke([](ModalDialog& d) { d.reject(); });
    }));

    overlayRoot_->push(std::move(dlg), session_->context());
    session_->requestFrame();
}

void BoringCardsApp::openCatalogDialog() {
    if (!overlayRoot_ || !session_) return;
    if (bossKeyActive_) toggleBossKey();

    auto dlg = std::make_unique<ModalDialog>("Deck & Table Catalog");
    dlg->semanticId = "modal/catalog";
    dlg->preferred = {860.0f, 560.0f};
    WeakRef<ModalDialog> dlgRef(*dlg);

    auto& columns = dlg->body.emplace<FlexBox>(Direction::Row, 12.0f, 0.0f);
    columns.flexGrow = 1.0f;

    populateStyleColumn(
        columns, "Card Backs (16)", "back", allBackStyles(),
        static_cast<std::uint8_t>(prefs_.backStyle), [this](std::uint8_t idx) {
            applyVisualStyles(static_cast<BackStyle>(idx), prefs_.faceStyle, prefs_.feltStyle);
        });
    populateStyleColumn(
        columns, "Card Faces (10)", "face", allFaceStyles(),
        static_cast<std::uint8_t>(prefs_.faceStyle), [this](std::uint8_t idx) {
            applyVisualStyles(prefs_.backStyle, static_cast<FaceStyle>(idx), prefs_.feltStyle);
        });
    populateStyleColumn(
        columns, "Table Felts (14)", "felt", allFeltStyles(),
        static_cast<std::uint8_t>(prefs_.feltStyle), [this](std::uint8_t idx) {
            applyVisualStyles(prefs_.backStyle, prefs_.faceStyle, static_cast<FeltStyle>(idx));
        });

    auto& doneBtn = dlg->buttonBar.emplace<Button>("OK", ButtonVariant::Primary);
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

    auto dlg = std::make_unique<ModalDialog>("Game Statistics");
    dlg->semanticId = "modal/stats";
    dlg->preferred = {760.0f, 520.0f};
    WeakRef<ModalDialog> dlgRef(*dlg);

    std::uint32_t totalPlayed = 0u;
    std::uint32_t totalWon = 0u;
    auto rows = buildStatsRows(ledger_.get(), totalPlayed, totalWon);

    auto& summary = dlg->body.emplace<Label>(
        "Totals - Games Played: " + std::to_string(totalPlayed) +
            "   |   Wins: " + std::to_string(totalWon),
        13.0f, false);
    summary.flexShrink = 0.0f;

    auto& tbl = dlg->body.emplace<TableView>();
    tbl.semanticId = "stats/table";
    tbl.flexGrow = 1.0f;
    tbl.preferred = {720.0f, 360.0f};
    tbl.setHeaderHeight(28.0f);
    tbl.setRowHeight(24.0f);
    tbl.setColumns(buildStatsColumns());
    tbl.setRows(std::move(rows));

    auto& pdfBtn = dlg->buttonBar.emplace<Button>("Save Report (PDF)", ButtonVariant::Primary);
    pdfBtn.semanticId = "stats/export_pdf";
    pdfBtn.keep(pdfBtn.clicked.connect([this, dlgRef]() {
        dlgRef.invoke([](ModalDialog& d) { d.accept(); });
        exportCertificatePdf();
    }));

    auto& closeBtn = dlg->buttonBar.emplace<Button>("Close", ButtonVariant::Tonal);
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

    auto dlg = std::make_unique<ModalDialog>("About BoringCards 98");
    dlg->semanticId = "modal/about";
    dlg->preferred = {540.0f, 330.0f};
    WeakRef<ModalDialog> dlgRef(*dlg);

    addWrappedLabel(dlg->body, "BoringCards 98 (Version 1.0)", 15.0f, false);
    addWrappedLabel(
        dlg->body,
        "A thoroughly ordinary desktop card utility featuring 40 classic card games.",
        13.0f, false);
    dlg->body.emplace<Divider>();
    addWrappedLabel(dlg->body, "Maker: Kuzki.com (https://kuzki.com)", 13.0f, false);
    addWrappedLabel(
        dlg->body,
        "Framework: Runs on Nuski (zero-dependency pure C++20 native GPU/CPU UI framework)",
        13.0f, false);
    dlg->body.emplace<Divider>();
    addWrappedLabel(
        dlg->body,
        "Includes Unicode data tables under the Unicode License v3 (see THIRD_PARTY_NOTICES.md).",
        12.0f, true);

    auto& okBtn = dlg->buttonBar.emplace<Button>("OK", ButtonVariant::Primary);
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

    statusBar_->setSegment("game", std::string(info.name), false);
    statusBar_->setSegment("seed", "Deal #" + std::to_string(st.seed), false);
    statusBar_->setSegment("moves", "Moves: " + std::to_string(st.moves), false);
    statusBar_->setSegment("score", "Score: " + std::to_string(st.score), false);
    statusBar_->setSegment("time", "Time: " + formatMmSs(shiftSeconds_), true);

    const bool isGpu = session_ && session_->context().presenter &&
                       session_->context().presenter->isGpu();
    statusBar_->setSegment("renderer", isGpu ? "Vulkan" : "CPU", true);

    actions_.setEnabled("edit.undo", engine_.canUndo());
    actions_.setEnabled("edit.redo", engine_.canRedo());
    actions_.setEnabled("edit.autocomplete", engine_.canAutoComplete());
}

void BoringCardsApp::refreshManualPanel() {
    if (!manualTitle_ || !manualBody_) return;
    const GameInfo& info = gameInfo(engine_.state().id);
    manualTitle_->accessibleName = "Rules: " + std::string(info.name);
    manualBody_->accessibleName = buildManualText(engine_.state().id);
}

void BoringCardsApp::handleGameEvents(const std::vector<GameEvent>& events) {
    if (sound_ && !events.empty()) sound_->onEvents(events);
    const GameState& st = engine_.state();
    if (!recordedThisDeal_ && st.outcome != GameOutcome::InProgress) {
        recordedThisDeal_ = true;
        if (auto* w = writableLedger(opts_, ledger_.get())) {
            w->recordCompletion(
                st.id, st.outcome == GameOutcome::Won, st.moves, st.score,
                static_cast<std::uint64_t>(std::max(0.0, shiftSeconds_)));
        }
    }
    refreshStatusBar();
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
        if (!shot.bossKey) {
            applyVisualStyles(shot.back, shot.face, shot.felt);
            startProcedure(shot.game, shot.seed);
            preLayoutFrame(session, w, h);
            settleTableDemo(table_, shot.triggerHint, shot.victoryDemo);
        }
        if (shot.openAbout) openAboutDialog();
        if (shot.openCatalog) openCatalogDialog();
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
    actions_.bindShortcuts(session_->context(), *overlayRoot_);
    session_->context().shortcut(Key::F2, ModNone, [this]() {
        startProcedure(engine_.state().id, nextDealSeed(engine_.state().seed));
    });
    session_->context().shortcut(Key::Pause, ModNone, [this]() { toggleBossKey(); });

    applyVisualStyles(prefs_.backStyle, prefs_.faceStyle, prefs_.feltStyle);
    startProcedure(prefs_.lastGame, opts_.initialSeed);
    applyStartupOptions(
        opts_, table_,
        [this]() { toggleManualDrawer(); },
        [this]() { toggleBossKey(); },
        [this]() { openCatalogDialog(); },
        [this]() { openAboutDialog(); });

    installSessionHooks(*session_, {&bossKeyActive_, &engine_, table_, &shiftSeconds_,
                                    &lastRenderMs_, devTools_, writableLedger(opts_, ledger_.get()),
                                    &prefs_, [this]() { refreshStatusBar(); }});

    return dispatchSessionExecution(
        opts_, *host.app, *session_,
        [this]() { return runHeadlessAudit(*session_); },
        [this]() { return runScreenshot(*session_, opts_.screenshotPath); },
        [this]() { return runShowcaseGallery(*session_, opts_.showcaseDir); },
        [this]() { return runAgentStdio(*session_); });
}

} // namespace bc98
