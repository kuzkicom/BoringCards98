// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include "bc98/catalog.h"
#include "bc98/game.h"
#include "audio/sound_director.h"
#include "persist/ledger.h"
#include "render/table_widget.h"
#include "shell/boss_key.h"
#include "shell/desktop.h"

#include <nuski/app/application.h>
#include <nuski/devtools/inspector.h>
#include <nuski/ui/app_chrome.h>
#include <nuski/ui/overlays.h>

#include <array>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>

namespace bc98 {

struct LaunchOptions {
    bool headlessAudit{false};
    bool agentStdio{false};
    bool bossKeyInitial{false};
    bool victoryStampDemo{false};
    bool openCatalogModal{false};
    bool openManualDrawer{false};
    bool openAboutDialog{false};
    bool openDesktops{false};
    std::string screenshotPath;
    std::string showcaseDir;
    std::string exportPdfPath;
    int width{1280};
    int height{800};
    GameId initialGame{GameId::KlondikeDraw1};
    std::uint32_t initialSeed{1};
    BackStyle initialBack{BackStyle::EngravedBlue};
    FaceStyle initialFace{FaceStyle::StandardClassic};
    FeltStyle initialFelt{FeltStyle::ClassicGreenBaize};
    CursorStyle initialCursor{CursorStyle::SystemDefault};
    DesktopStyle initialDesktop{DesktopStyle::Win98};
    bool explicitDesktop{false};
    std::optional<bool> darkMode;
    std::string initialPanel;
    bool explicitSeed{};
    bool explicitGame{false};
    bool explicitBack{false};
    bool explicitFace{false};
    bool explicitFelt{false};
    bool explicitCursor{false};
};

class BoringCardsApp {
public:
    explicit BoringCardsApp(const LaunchOptions& opts);
    ~BoringCardsApp();

    int run();

private:
    std::unique_ptr<nuski::ui::OverlayStack> buildRootUi();
    void registerActions();
    void startProcedure(GameId id, std::uint32_t seed);
    void applyVisualStyles(BackStyle back, FaceStyle face, FeltStyle felt);
    void applyCursorStyle(CursorStyle cursor);
    void syncCursorOverride();
    void toggleBossKey();
    void toggleManualDrawer();
    void toggleDevTools();
    void openProcedurePicker(bool unfinished = false);
    void requestDeal(GameId id, std::uint32_t seed, bool resume);
    void activateTable(bool restored);
    void saveCurrent(bool force = false);
    void populateUnfinished(desktop::Paper&, desktop::Dialog&);
    void toggleFavorite();
    void openResults();
    void openReplay(DealRecord record);
    void openPreferences();
    void openPrintPreview(int kind = 0);
    void dailyDeal();
    void notice(std::string message);
    void openCatalogDialog();
    void openDesktopDialog();
    void previewDesktop(DesktopStyle style, BackStyle back, FeltStyle felt, bool dark);
    void selectDesktop(DesktopStyle style, bool match);
    void openStatisticsDialog();
    void openAboutDialog();
    void exportCertificatePdf();
    void refreshStatusBar();
    void refreshManualPanel();
    void handleGameEvents(const std::vector<GameEvent>& events);
    int runHeadlessAudit(nuski::app::WindowSession& session);
    int runScreenshot(nuski::app::WindowSession& session, const std::filesystem::path& path);
    int runShowcaseGallery(nuski::app::WindowSession& session, const std::filesystem::path& outDir);
    int runAgentStdio(nuski::app::WindowSession& session);

    LaunchOptions opts_;
    CardEngine engine_;
    Preferences prefs_;
    std::unique_ptr<ComplianceLedger> ledger_;
    std::unique_ptr<SoundDirector> sound_;

    nuski::ui::ActionRegistry actions_;
    nuski::ui::OverlayStack* overlayRoot_{nullptr};
    nuski::ui::MenuBar* menuBar_{nullptr};
    desktop::Status* statusBar_{nullptr};
    nuski::ui::Widget* normalView_{nullptr};
    BossKeyView* bossView_{nullptr};
    CardTableWidget* table_{nullptr};
    nuski::ui::FlexBox* manualDrawer_{nullptr};
    nuski::ui::Label* manualTitle_{nullptr};
    std::array<nuski::ui::Label*,5> manualBody_{};
    nuski::devtools::DevToolsInspector* devTools_{nullptr};
    nuski::app::WindowSession* session_{nullptr};

    bool bossKeyActive_{false};
    bool manualVisible_{false};
    std::array<std::optional<DealRecord>,static_cast<std::size_t>(GameId::Count)> slots_;
    std::vector<DealRecord> sessionResults_;
    std::size_t savedTurns_{};
    bool tableReady_{};
    bool writeWarning_{};
    bool recordedThisDeal_{false};
    double shiftSeconds_{0.0};
    std::chrono::steady_clock::time_point lastSample_{};
    bool clockRunning_{false};
    bool settlePending_{false};
    std::filesystem::path fontPath_;
};

} // namespace bc98
