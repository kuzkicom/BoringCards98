// SPDX-License-Identifier: GPL-3.0-only
#include "audio/sound_director.h"
#include "bc98/audio_cues.h"
#include "bc98/catalog.h"
#include "bc98/game.h"
#include "bc98/guidance.h"
#include "persist/form52b_pdf.h"
#include "persist/ledger.h"
#include "shell/app_shell.h"

#include <chrono>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

namespace {

int gFailures = 0;

void check(bool cond, const char* expr, int line) {
    if (!cond) {
        std::cerr << "[FAIL] line " << line << ": " << expr << '\n';
        ++gFailures;
    }
}

#define BC98_CHECK(expr) check((expr), #expr, __LINE__)

std::filesystem::path makeTempDir(const char* tag) {
    const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
    const auto dir = std::filesystem::temp_directory_path() /
                     (std::string("bc98_") + tag + "_" + std::to_string(stamp));
    std::filesystem::create_directories(dir);
    return dir;
}

float maxAbsPcm(const std::vector<float>& buf) noexcept {
    float peak = 0.0f;
    for (float s : buf) {
        peak = std::max(peak, std::fabs(s));
    }
    return peak;
}

bool allFinitePcm(const std::vector<float>& buf) noexcept {
    for (float s : buf) {
        if (!std::isfinite(s)) return false;
    }
    return true;
}

void testAmbienceTracksMix(bc98::SoundDirector& director) {
    constexpr std::size_t kTracks = static_cast<std::size_t>(bc98::AmbienceTrack::Count);
    BC98_CHECK(kTracks == 6u);

    director.setAmbienceMask(0u);
    BC98_CHECK(!director.ambienceEnabled());
    BC98_CHECK(director.ambienceMask() == 0u);

    for (std::size_t i = 0; i < kTracks; ++i) {
        const auto track = static_cast<bc98::AmbienceTrack>(i);
        director.setAmbienceTrackEnabled(track, true);
        BC98_CHECK(director.isAmbienceTrackEnabled(track));
    }
    BC98_CHECK(director.ambienceMask() == 0x3Fu);
    BC98_CHECK(director.ambienceEnabled());

    std::vector<float> mixBuf(2048u * 2u, 0.0f);
    director.engine().mixer().renderFrames(mixBuf, 2048u);
    BC98_CHECK(allFinitePcm(mixBuf));
    BC98_CHECK(maxAbsPcm(mixBuf) > 0.001f);
    BC98_CHECK(maxAbsPcm(mixBuf) <= 1.0f);

    director.setAmbienceTrackEnabled(bc98::AmbienceTrack::OfficeFly, false);
    BC98_CHECK(!director.isAmbienceTrackEnabled(bc98::AmbienceTrack::OfficeFly));
    BC98_CHECK(director.isAmbienceTrackEnabled(bc98::AmbienceTrack::QuietHvac));

    director.setAmbienceMask(0u);
    BC98_CHECK(!director.ambienceEnabled());
}

void testSoundDirector() {
    const std::filesystem::path audioDir = std::filesystem::path(BC98_ASSETS_DIR) / "audio";
    bc98::SoundDirector director(audioDir);
    BC98_CHECK(director.loadedClipCount() == static_cast<std::size_t>(bc98::SoundCue::Count));

    std::vector<bc98::GameEvent> events{
        {bc98::GameEventKind::Shuffled, 255, -1, -1, 0.5f, 0, {}},
        {bc98::GameEventKind::Dealt, 1, -1, 0, 0.25f, 0, {}},
        {bc98::GameEventKind::Dealt, 2, -1, 1, 0.75f, 0, {}},
        {bc98::GameEventKind::CardMoved, 3, 0, 2, 0.40f, 0, {}},
        {bc98::GameEventKind::CardFlipped, 4, 2, 2, 0.60f, 0, {}},
        {bc98::GameEventKind::FoundationDeposit, 5, 2, 3, 0.85f, 10, {}},
        {bc98::GameEventKind::FoundationDeposit, 6, 2, 3, 0.85f, 10, {}},
        {bc98::GameEventKind::InvalidAction, 7, 1, 1, 0.5f, 0, {}},
        {bc98::GameEventKind::HintShown, 8, 1, 2, 0.35f, 0, {}},
        {bc98::GameEventKind::PhaseChanged, 255, -1, -1, 0.5f, 0, {}},
        {bc98::GameEventKind::PegMoved, 255, -1, -1, 0.5f, 2, {}},
        {bc98::GameEventKind::Victory, 255, -1, -1, 0.5f, 0, {}},
    };
    director.onEvents(events);
    director.playUiClick();
    director.playCascadeBounce(0.3f);
    director.playCascadeBounce(0.5f);
    director.playCascadeBounce(0.7f);
    director.setAmbienceEnabled(true);

    std::vector<float> pcm(4096u * 2u, 0.0f);
    director.engine().mixer().renderFrames(pcm, 4096u);
    BC98_CHECK(maxAbsPcm(pcm) > 0.001f);

    director.playBossKeyToggle(true);
    std::vector<float> rampBuf(256u * 2u, 0.0f);
    director.engine().mixer().renderFrames(rampBuf, 256u);
    std::vector<float> silentBuf(512u * 2u, 0.0f);
    director.engine().mixer().renderFrames(silentBuf, 512u);
    BC98_CHECK(maxAbsPcm(silentBuf) < 1e-4f);

    director.playBossKeyToggle(false);
    std::vector<float> restoredBuf(1024u * 2u, 0.0f);
    director.engine().mixer().renderFrames(restoredBuf, 1024u);
    BC98_CHECK(maxAbsPcm(restoredBuf) > 0.001f);

    testAmbienceTracksMix(director);
}

void testComplianceLedger() {
    const auto tempDir = makeTempDir("ledger");
    const auto walPath = tempDir / "compliance.wal";
    constexpr std::uint8_t kTestAmbienceMask =
        static_cast<std::uint8_t>((1u << 0) | (1u << 1) | (1u << 4));

    {
        bc98::ComplianceLedger ledger(walPath);
        bc98::Preferences prefs{};
        prefs.lastGame = bc98::GameId::DouDizhu;
        prefs.backStyle = bc98::BackStyle::CheapBluePlaid;
        prefs.faceStyle = bc98::FaceStyle::IsoBlueprint;
        prefs.feltStyle = bc98::FeltStyle::AuditGreenBlotter;
        prefs.guidedMode = false;
        prefs.reducedMotion = true;
        prefs.ambienceMask = kTestAmbienceMask;
        prefs.ambienceEnabled = true;
        prefs.masterVolume = 0.72f;
        prefs.sfxVolume = 0.81f;
        prefs.ambienceVolume = 0.33f;
        ledger.savePreferences(prefs);

        ledger.recordCompletion(bc98::GameId::FreeCell, true, 92, 520, 185);
        ledger.recordCompletion(bc98::GameId::FreeCell, true, 84, 560, 140);
        ledger.recordCompletion(bc98::GameId::FreeCell, false, 40, 120, 60);
        ledger.checkpoint();
    }

    {
        bc98::ComplianceLedger reopened(walPath);
        const auto prefs = reopened.loadPreferences();
        BC98_CHECK(prefs.lastGame == bc98::GameId::DouDizhu);
        BC98_CHECK(prefs.backStyle == bc98::BackStyle::CheapBluePlaid);
        BC98_CHECK(prefs.faceStyle == bc98::FaceStyle::IsoBlueprint);
        BC98_CHECK(prefs.feltStyle == bc98::FeltStyle::AuditGreenBlotter);
        BC98_CHECK(prefs.guidedMode == false);
        BC98_CHECK(prefs.reducedMotion == true);
        BC98_CHECK(prefs.ambienceMask == kTestAmbienceMask);
        BC98_CHECK(prefs.ambienceEnabled == true);
        BC98_CHECK(std::fabs(prefs.masterVolume - 0.72f) < 0.01f);
        BC98_CHECK(std::fabs(prefs.sfxVolume - 0.81f) < 0.01f);
        BC98_CHECK(std::fabs(prefs.ambienceVolume - 0.33f) < 0.01f);

        const auto st = reopened.loadStats(bc98::GameId::FreeCell);
        BC98_CHECK(st.played == 3u);
        BC98_CHECK(st.won == 2u);
        BC98_CHECK(st.bestMoves == 84u);
        BC98_CHECK(st.bestScore == 560);
        BC98_CHECK(st.totalSeconds == 385u);
        BC98_CHECK(st.currentStreak == 0u);
        BC98_CHECK(st.bestStreak == 2u);
    }

    std::error_code ec;
    std::filesystem::remove_all(tempDir, ec);
}

void testSessionSummaryPdf() {
    const auto tempDir = makeTempDir("pdf");
    const auto pdfPath = tempDir / "session_summary_test.pdf";

    bc98::CardEngine engine;
    engine.startGame(bc98::GameId::KlondikeDraw1, 1998u);

    bc98::GameStats stats{};
    stats.played = 12u;
    stats.won = 9u;
    stats.bestMoves = 98u;
    stats.bestScore = 710;
    stats.totalSeconds = 1845u;
    stats.currentStreak = 3u;
    stats.bestStreak = 5u;

    std::string err;
    const bool ok = bc98::exportForm52BPdf(
        pdfPath, engine.state(), stats, 142.5, BC98_FALLBACK_FONT, &err);
    BC98_CHECK(ok);
    BC98_CHECK(std::filesystem::exists(pdfPath));

    std::ifstream ifs(pdfPath, std::ios::binary);
    const std::string bytes((std::istreambuf_iterator<char>(ifs)),
                            std::istreambuf_iterator<char>());
    BC98_CHECK(bytes.size() > 1024u);
    BC98_CHECK(bytes.rfind("%PDF-1.4", 0) == 0);
    BC98_CHECK(bytes.find("Kuzki.com") != std::string::npos);
    BC98_CHECK(bytes.find("Nuski") != std::string::npos);
    BC98_CHECK(bytes.find("Form 52-B") == std::string::npos);
    BC98_CHECK(bytes.find("Department of Standardized Recreation") == std::string::npos);
    BC98_CHECK(bytes.find("%%EOF") != std::string::npos);

    std::error_code ec;
    std::filesystem::remove_all(tempDir, ec);
}

void testAllFortyGames() {
    bc98::CardEngine engine;
    const auto count = static_cast<std::size_t>(bc98::GameId::Count);
    BC98_CHECK(count == 40u);

    for (std::size_t i = 0; i < count; ++i) {
        const auto id = static_cast<bc98::GameId>(i);
        engine.startGame(id, static_cast<std::uint32_t>(42u + i));
        const auto& st = engine.state();
        BC98_CHECK(!st.piles.empty());

        const auto legal = engine.legalMoves();
        const auto guidance = bc98::computeGuidance(st, legal, -1, -1);
        BC98_CHECK(!guidance.activeDirective.empty());

        const auto manual = bc98::gameManual(id);
        BC98_CHECK(!manual.objective.empty());
        BC98_CHECK(!manual.cardRanking.empty());
        BC98_CHECK(!manual.turnFlow.empty());
        BC98_CHECK(!manual.specialRules.empty());
        BC98_CHECK(!manual.controls.empty());

        const auto hintMove = engine.hint();
        const auto explained = bc98::explainHint(st, hintMove);
        if (hintMove.has_value()) {
            BC98_CHECK(explained.has_value());
            if (explained) {
                BC98_CHECK(!explained->headline.empty());
                BC98_CHECK(!explained->explanation.empty());
            }
        }
    }
}

struct ScopedXdgDataHome {
    std::string prev;
    bool hadPrev{false};

    explicit ScopedXdgDataHome(const std::filesystem::path& dir) {
        if (const char* cur = std::getenv("XDG_DATA_HOME")) {
            hadPrev = true;
            prev = cur;
        }
        ::setenv("XDG_DATA_HOME", dir.c_str(), 1);
    }

    ~ScopedXdgDataHome() {
        if (hadPrev) {
            ::setenv("XDG_DATA_HOME", prev.c_str(), 1);
        } else {
            ::unsetenv("XDG_DATA_HOME");
        }
    }
};

void verifyAboutAuditPasses() {
    bc98::LaunchOptions aboutOpts{};
    aboutOpts.headlessAudit = true;
    aboutOpts.openAboutDialog = true;
    aboutOpts.explicitGame = true;
    aboutOpts.initialGame = bc98::GameId::KlondikeDraw1;
    bc98::BoringCardsApp app(aboutOpts);
    BC98_CHECK(app.run() == 0);
}

void verifyWalNonClobber(const std::filesystem::path& tempXdg,
                         const std::filesystem::path& walPath) {
    {
        bc98::ComplianceLedger seedLedger(walPath);
        bc98::Preferences saved{};
        saved.lastGame = bc98::GameId::Pinochle;
        saved.backStyle = bc98::BackStyle::CheapRedDiamond;
        saved.faceStyle = bc98::FaceStyle::DmvMicrofiche;
        saved.feltStyle = bc98::FeltStyle::DrywallPrimer;
        seedLedger.savePreferences(saved);
        seedLedger.recordCompletion(bc98::GameId::Pinochle, true, 55, 320, 95);
        seedLedger.checkpoint();
    }
    {
        bc98::LaunchOptions auditOpts{};
        auditOpts.headlessAudit = true;
        auditOpts.explicitGame = true;
        auditOpts.initialGame = bc98::GameId::FreeCell;
        auditOpts.explicitBack = true;
        auditOpts.initialBack = bc98::BackStyle::ManilaFolder;
        bc98::BoringCardsApp app(auditOpts);
        BC98_CHECK(app.run() == 0);
    }
    const auto pdfOut = tempXdg / "cli_readonly.pdf";
    {
        bc98::LaunchOptions pdfOpts{};
        pdfOpts.exportPdfPath = pdfOut.string();
        pdfOpts.explicitGame = true;
        pdfOpts.initialGame = bc98::GameId::KlondikeDraw1;
        bc98::BoringCardsApp app(pdfOpts);
        BC98_CHECK(app.run() == 0);
    }
    BC98_CHECK(std::filesystem::exists(pdfOut));

    bc98::ComplianceLedger verifyLedger(walPath);
    const auto afterPrefs = verifyLedger.loadPreferences();
    BC98_CHECK(afterPrefs.lastGame == bc98::GameId::Pinochle);
    BC98_CHECK(afterPrefs.backStyle == bc98::BackStyle::CheapRedDiamond);
    BC98_CHECK(afterPrefs.faceStyle == bc98::FaceStyle::DmvMicrofiche);
    BC98_CHECK(afterPrefs.feltStyle == bc98::FeltStyle::DrywallPrimer);
    const auto afterStats = verifyLedger.loadStats(bc98::GameId::Pinochle);
    BC98_CHECK(afterStats.played == 1u && afterStats.won == 1u);
}

void testHeadlessShellAudit() {
    const auto tempXdg = makeTempDir("xdg_wal_guard");
    {
        ScopedXdgDataHome guard(tempXdg);
        const auto walPath = bc98::ComplianceLedger::defaultWalPath();

        // 1. Fresh directory: headless audit (including --about) must NOT create compliance.wal.
        {
            bc98::LaunchOptions opts{};
            opts.headlessAudit = true;
            opts.explicitGame = true;
            opts.initialGame = bc98::GameId::KlondikeDraw1;
            opts.initialSeed = 1u;
            bc98::BoringCardsApp app(opts);
            BC98_CHECK(app.run() == 0);
        }
        verifyAboutAuditPasses();
        BC98_CHECK(!std::filesystem::exists(walPath));

        // 2. Existing WAL: headless audit & --export-pdf must NOT overwrite saved prefs.
        verifyWalNonClobber(tempXdg, walPath);
    }
    std::error_code ec;
    std::filesystem::remove_all(tempXdg, ec);
}

} // namespace

int main() {
    testSoundDirector();
    testComplianceLedger();
    testSessionSummaryPdf();
    testAllFortyGames();
    testHeadlessShellAudit();

    if (gFailures == 0) {
        std::cout << "test_app_integration: ALL CHECKS PASSED\n";
        return 0;
    }
    std::cerr << "test_app_integration: " << gFailures << " failure(s)\n";
    return 1;
}
