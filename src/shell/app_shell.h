// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include "bc98/catalog.h"
#include "bc98/game.h"
#include "audio/sound_director.h"
#include "persist/ledger.h"
#include "render/table_widget.h"
#include "shell/boss_key.h"

#include <nuski/app/application.h>
#include <nuski/devtools/inspector.h>
#include <nuski/ui/app_chrome.h>
#include <nuski/ui/overlays.h>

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
    std::string screenshotPath;
    std::string showcaseDir;
    std::string exportPdfPath;
    int width{1280};
    int height{800};
    GameId initialGame{GameId::KlondikeDraw1};
    std::uint32_t initialSeed{1};
    BackStyle initialBack{BackStyle::ManilaFolder};
    FaceStyle initialFace{FaceStyle::Standard98};
    FeltStyle initialFelt{FeltStyle::RegulationGreen98};
    bool explicitGame{false};
    bool explicitBack{false};
    bool explicitFace{false};
    bool explicitFelt{false};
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
    void toggleBossKey();
    void toggleManualDrawer();
    void toggleDevTools();
    void openProcedurePicker();
    void openCatalogDialog();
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
    nuski::ui::ToolBar* toolBar_{nullptr};
    nuski::ui::StatusBar* statusBar_{nullptr};
    nuski::ui::Widget* normalView_{nullptr};
    BossKeyView* bossView_{nullptr};
    CardTableWidget* table_{nullptr};
    nuski::ui::FlexBox* manualDrawer_{nullptr};
    nuski::ui::Label* manualTitle_{nullptr};
    nuski::ui::Label* manualBody_{nullptr};
    nuski::devtools::DevToolsInspector* devTools_{nullptr};
    nuski::app::WindowSession* session_{nullptr};

    bool bossKeyActive_{false};
    bool manualVisible_{false};
    bool recordedThisDeal_{false};
    double shiftSeconds_{0.0};
    double lastRenderMs_{0.0};
    std::filesystem::path fontPath_;
};

} // namespace bc98
