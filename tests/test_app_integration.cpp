// SPDX-License-Identifier: GPL-3.0-only
#include "audio/sound_director.h"
#include "bc98/audio_cues.h"
#include "bc98/catalog.h"
#include "bc98/game.h"
#include "bc98/guidance.h"
#include "persist/form52b_pdf.h"
#include "persist/ledger.h"
#include "shell/app_shell.h"
#include "shell/boss_key.h"

#include <nuski/core/json.h>
#include <nuski/gfx/font.h>
#include <nuski/store/store.h>
#include <nuski/ui/data_views.h>
#include <nuski/ui/ui_context.h>

#include <array>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <set>
#include <string>
#include <string_view>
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

bool containsAnyForbidden(std::string_view text) noexcept {
    constexpr std::array<std::string_view, 12> kForbidden{{
        "Gary", "Brenda", "Carl", "Compliance", "ISO-9001", "Form 52-B",
        "PROC-", "Manila Folder", "Drywall", "DMV", "Stationery", "VisiLedger",
    }};
    for (std::string_view bad : kForbidden) {
        if (text.find(bad) != std::string_view::npos) return true;
    }
    return false;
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

void writeLegacyPrefsWal(const std::filesystem::path& walPath, std::optional<std::int64_t> version) {
    nuski::store::Store store(walPath);
    nuski::core::JsonValue::Object obj;
    if (version.has_value()) obj["prefsVersion"] = *version;
    obj["lastGame"] = static_cast<std::int64_t>(bc98::GameId::Durak);
    obj["backStyle"] = static_cast<std::int64_t>(4);
    obj["faceStyle"] = static_cast<std::int64_t>(7);
    obj["feltStyle"] = static_cast<std::int64_t>(11);
    obj["guidedMode"] = false;
    obj["reducedMotion"] = true;
    obj["ambienceMask"] = static_cast<std::int64_t>(0x13);
    obj["ambienceEnabled"] = true;
    obj["masterVolume"] = 0.65;
    obj["sfxVolume"] = 0.77;
    obj["ambienceVolume"] = 0.42;

    nuski::store::Transaction tx;
    tx.putJson("prefs/main", nuski::core::JsonValue(std::move(obj)));
    store.commit(tx);
    store.checkpoint();
}

void verifyLegacyMigration(const std::filesystem::path& walPath, std::optional<std::int64_t> version) {
    writeLegacyPrefsWal(walPath, version);
    bc98::ComplianceLedger migrated(walPath);
    const auto prefs = migrated.loadPreferences();
    BC98_CHECK(prefs.prefsVersion == 3u);
    BC98_CHECK(prefs.backStyle == bc98::BackStyle::PlainWhite);
    BC98_CHECK(prefs.faceStyle == bc98::FaceStyle::StandardClassic);
    BC98_CHECK(prefs.feltStyle == bc98::FeltStyle::ClassicGreenBaize);
    BC98_CHECK(prefs.cursorStyle == bc98::CursorStyle::SystemDefault);
    BC98_CHECK(prefs.desktopStyle == bc98::DesktopStyle::Win98);
    BC98_CHECK(!prefs.darkMode);
    BC98_CHECK(prefs.matchDesktop);
    BC98_CHECK(prefs.lastGame == bc98::GameId::Durak);
    BC98_CHECK(prefs.guidedMode == false);
    BC98_CHECK(prefs.reducedMotion == true);
    BC98_CHECK(prefs.ambienceMask == 0x13u);
    BC98_CHECK(prefs.ambienceEnabled == true);
    BC98_CHECK(std::fabs(prefs.masterVolume - 0.65f) < 0.01f);
    BC98_CHECK(std::fabs(prefs.sfxVolume - 0.77f) < 0.01f);
    BC98_CHECK(std::fabs(prefs.ambienceVolume - 0.42f) < 0.01f);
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
        prefs.faceStyle = bc98::FaceStyle::FourColorDeck;
        prefs.feltStyle = bc98::FeltStyle::DarkWalnutWood;
        prefs.cursorStyle = bc98::CursorStyle::BallpointPen;
        prefs.desktopStyle = bc98::DesktopStyle::KDE;
        prefs.matchDesktop = false;
        prefs.guidedMode = false;
        prefs.reducedMotion = true;
        prefs.muted = true;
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
        BC98_CHECK(prefs.prefsVersion == 3u);
        BC98_CHECK(prefs.lastGame == bc98::GameId::DouDizhu);
        BC98_CHECK(prefs.backStyle == bc98::BackStyle::CheapBluePlaid);
        BC98_CHECK(prefs.faceStyle == bc98::FaceStyle::FourColorDeck);
        BC98_CHECK(prefs.feltStyle == bc98::FeltStyle::DarkWalnutWood);
        BC98_CHECK(prefs.cursorStyle == bc98::CursorStyle::BallpointPen);
        BC98_CHECK(prefs.desktopStyle == bc98::DesktopStyle::KDE);
        BC98_CHECK(!prefs.matchDesktop);
        BC98_CHECK(prefs.guidedMode == false);
        BC98_CHECK(prefs.reducedMotion == true);
        BC98_CHECK(prefs.muted);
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

    // Legacy WAL migration (missing prefsVersion AND explicit prefsVersion=2) -> reset styles to 0.
    verifyLegacyMigration(tempDir / "legacy_unversioned.wal", std::nullopt);
    verifyLegacyMigration(tempDir / "legacy_v2.wal", std::int64_t{2});

    std::error_code ec;
    std::filesystem::remove_all(tempDir, ec);
}

void verifyBossKeyKeyboardShortcuts(bc98::BossKeyView& boss) {
    auto face = nuski::gfx::FontFace::loadFile(BC98_FALLBACK_FONT);
    BC98_CHECK(face.has_value());
    if (!face) return;
    nuski::ui::UiContext ctx(std::move(*face));

    nuski::window::KeyEvent tab2{};
    tab2.key = nuski::window::Key::Digit2;
    tab2.pressed = true;
    BC98_CHECK(boss.onKey(tab2, ctx));
    BC98_CHECK(boss.activeIndustry() == bc98::BossIndustry::Tech);

    nuski::window::KeyEvent nextTab{};
    nextTab.key = nuski::window::Key::PageDown;
    nextTab.mods = nuski::window::ModCtrl;
    nextTab.pressed = true;
    BC98_CHECK(boss.onKey(nextTab, ctx));
    BC98_CHECK(boss.activeIndustry() == bc98::BossIndustry::Sales);

    nuski::window::KeyEvent prevTab{};
    prevTab.key = nuski::window::Key::PageUp;
    prevTab.mods = nuski::window::ModCtrl;
    prevTab.pressed = true;
    BC98_CHECK(boss.onKey(prevTab, ctx));
    BC98_CHECK(boss.activeIndustry() == bc98::BossIndustry::Tech);

    const std::int64_t before = boss.activeGrandTotalCents();
    nuski::window::KeyEvent incKey{};
    incKey.key = nuski::window::Key::Equal;
    incKey.pressed = true;
    BC98_CHECK(boss.onKey(incKey, ctx));
    BC98_CHECK(boss.activeGrandTotalCents() > before);

    nuski::window::KeyEvent decKey{};
    decKey.key = nuski::window::Key::Minus;
    decKey.pressed = true;
    BC98_CHECK(boss.onKey(decKey, ctx));
    BC98_CHECK(boss.activeGrandTotalCents() == before);

    nuski::window::KeyEvent spaceKey{};
    spaceKey.key = nuski::window::Key::Space;
    spaceKey.pressed = true;
    BC98_CHECK(boss.onKey(spaceKey, ctx));
    boss.resetActiveSheet();
    BC98_CHECK(boss.activeGrandTotalCents() == before);
}

void testBossKeyMultiIndustry() {
    bc98::BossKeyView boss;
    BC98_CHECK(boss.activeIndustry() == bc98::BossIndustry::Finance);
    auto* table = dynamic_cast<nuski::ui::TableView*>(boss.find("boss/sheet"));
    BC98_CHECK(table != nullptr);

    std::set<std::int64_t> distinctTotals;
    constexpr std::size_t kIndustries = static_cast<std::size_t>(bc98::BossIndustry::Count);
    BC98_CHECK(kIndustries == 6u);

    for (std::size_t i = 0; i < kIndustries; ++i) {
        const auto ind = static_cast<bc98::BossIndustry>(i);
        boss.selectIndustry(ind);
        BC98_CHECK(boss.activeIndustry() == ind);
        BC98_CHECK(boss.activeRowCount() >= 10u);

        const std::int64_t initial = boss.activeGrandTotalCents();
        BC98_CHECK(initial > 0);
        distinctTotals.insert(initial);

        boss.adjustSelectedValue(1);
        const std::int64_t afterOne = boss.activeGrandTotalCents();
        const std::int64_t unitRate = afterOne - initial;
        BC98_CHECK(unitRate > 0);

        boss.adjustSelectedValue(5);
        BC98_CHECK(boss.activeGrandTotalCents() == initial + 6 * unitRate);
        boss.adjustSelectedValue(-6);
        BC98_CHECK(boss.activeGrandTotalCents() == initial);

        const std::string statusBefore = table ? table->semanticCellText(0, 9, true) : std::string{};
        boss.cycleSelectedStatus();
        const std::string statusAfter = table ? table->semanticCellText(0, 9, true) : std::string{};
        BC98_CHECK(!statusBefore.empty());
        BC98_CHECK(statusAfter != statusBefore);

        boss.adjustSelectedValue(3);
        BC98_CHECK(boss.activeGrandTotalCents() == initial + 3 * unitRate);
        boss.resetActiveSheet();
        BC98_CHECK(boss.activeGrandTotalCents() == initial);
        if (table) {
            BC98_CHECK(table->semanticCellText(0, 9, true) == statusBefore);
        }
    }

    BC98_CHECK(distinctTotals.size() == kIndustries);
    verifyBossKeyKeyboardShortcuts(boss);
}

void verifyStyleSpanClean(std::span<const bc98::StyleInfo> styles) {
    for (const auto& s : styles) {
        BC98_CHECK(!s.name.empty());
        BC98_CHECK(!containsAnyForbidden(s.code));
        BC98_CHECK(!containsAnyForbidden(s.name));
        BC98_CHECK(!containsAnyForbidden(s.subtitle));
    }
}

void testZeroMemeCatalog() {
    BC98_CHECK(bc98::allGames().size() == 40u);
    BC98_CHECK(bc98::allBackStyles().size() == 27u);
    BC98_CHECK(bc98::allFaceStyles().size() == 10u);
    BC98_CHECK(bc98::allFeltStyles().size() == 19u);
    BC98_CHECK(bc98::allCursorStyles().size() == 10u);

    for (const auto& g : bc98::allGames()) {
        BC98_CHECK(!containsAnyForbidden(g.code));
        BC98_CHECK(!containsAnyForbidden(g.name));
        BC98_CHECK(!containsAnyForbidden(g.subtitle));
        BC98_CHECK(!containsAnyForbidden(g.summary));
    }
    verifyStyleSpanClean(bc98::allBackStyles());
    verifyStyleSpanClean(bc98::allFaceStyles());
    verifyStyleSpanClean(bc98::allFeltStyles());
    verifyStyleSpanClean(bc98::allCursorStyles());

    constexpr std::array<bc98::GameCategory, 6> kCats{
        bc98::GameCategory::Patience,      bc98::GameCategory::Spatial,
        bc98::GameCategory::Casino,        bc98::GameCategory::TrickTaking,
        bc98::GameCategory::MeldAndParlor, bc98::GameCategory::WorldClassics,
    };
    for (auto cat : kCats) {
        BC98_CHECK(!containsAnyForbidden(bc98::categoryName(cat)));
    }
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

void testDealAndVictoryMotion() {
    using namespace bc98;
    CardAnimController animation;
    GameState state;
    const auto king = Card::make(Suit::Spades,Rank::King,true);
    state.piles.resize(2);
    state.piles[0].role = PileRole::Stock;
    state.piles[0].cards.push_back(Card::make(Suit::Hearts,Rank::Five,false));
    state.piles[1].cards.push_back(king);
    animation.syncFromState(state, {{{25,30}},{{134,390}}}, false);
    const auto& moving = animation.visuals()[king.uid()];
    BC98_CHECK(!moving.displayFaceUp);
    for (int i = 0; i < 90; ++i) animation.tick(.016,960,600,90,126);
    BC98_CHECK(moving.displayFaceUp && moving.curX == 134 && moving.curY == 390);
    animation.startVictoryCascade(state,960,600,90,126);
    BC98_CHECK(animation.cascadeCards().size() == 52);
    if (!animation.cascadeCards().empty()) {
        const auto& demo = animation.cascadeCards().front();
        BC98_CHECK(demo.card == king && demo.x != moving.curX);
    }
    animation.tick(.06,960,600,90,126);
    BC98_CHECK(!animation.trailStamps().empty());
    animation.setReducedMotion(true);
    BC98_CHECK(animation.cascadeCards().empty() && animation.trailStamps().empty());
    BC98_CHECK(animation.cascadeActive() && animation.stampProgress() == 1);
    animation.stopVictoryCascade();
}

void testCardTableInput() {
    using namespace bc98;
    auto face = nuski::gfx::FontFace::loadFile(BC98_FALLBACK_FONT);
    BC98_CHECK(face.has_value());
    if (!face) return;
    nuski::ui::UiContext ctx(std::move(*face));
    CardEngine engine;
    engine.startGame(GameId::KlondikeDraw1, 1);
    CardTableWidget table;
    table.setEngine(&engine);
    table.setReducedMotion(true);
    table.arrange({0,0,1280,710});
    table.syncState({},true);
    auto click = [&](float x, float y, bool press) {
        table.onPointer({x,y,nuski::window::MouseButton::Left,press},ctx);
    };
    auto key = [&](nuski::window::Key k) {
        nuski::window::KeyEvent event{};
        event.key = k;
        event.pressed = true;
        BC98_CHECK(table.onKey(event,ctx));
    };

    click(110,140,false);
    BC98_CHECK(engine.state().moves == 0);
    click(110,140,true);
    click(110,140,false);
    BC98_CHECK(engine.state().piles[0].cards.size() == 23);
    table.triggerHint();
    BC98_CHECK(table.guidance().activeHint.has_value());
    std::vector<GameEvent> events;
    BC98_CHECK(engine.undo(events));
    table.syncState(events);
    BC98_CHECK(!table.guidance().activeHint.has_value());
    table.triggerVictoryStampDemo();
    click(110,140,true);
    click(110,140,false);
    BC98_CHECK(engine.state().piles[0].cards.size() == 24);
    key(nuski::window::Key::Escape);

    // First move in Klondike deal 1. Lift the ace, cancel, then complete the same drag.
    for (bool cancel : {true,false}) {
        click(815,485,true);
        table.onMove({640,170}, ctx);
        if (cancel) table.onCancel();
        click(640,170,false);
        BC98_CHECK(engine.state().piles[2].cards.size() == (cancel ? 0u : 1u));
    }
    engine.startGame(GameId::VideoPoker,1);
    table.syncState({},true);
    const float drawX = 575, drawY = 681;
    click(drawX,drawY,true);
    BC98_CHECK(engine.state().moves == 0);
    click(640,420,false);
    BC98_CHECK(engine.state().moves == 0);
    click(drawX,drawY,true);
    click(drawX,drawY,false);
    BC98_CHECK(engine.state().moves == 1);

    // Arrange four final kings in the real engine without exposing a production state setter.
    engine.startGame(GameId::FreeCell,2);
    auto& fc = const_cast<GameState&>(engine.state());
    for (auto& pile : fc.piles) pile.cards.clear();
    for (int i = 0; i < 4; ++i) {
        const auto suit = static_cast<Suit>(i);
        for (int r = 1; r <= 12; ++r)
            fc.piles[4+i].cards.push_back(Card::make(suit,static_cast<Rank>(r),true));
        fc.piles[8+i].cards.push_back(Card::make(suit,Rank::King,true));
    }
    table.syncState({},true);
    BC98_CHECK(engine.canAutoComplete());
    key(nuski::window::Key::Space);
    table.tick(.1);
    BC98_CHECK(engine.undoDepth() == 1);
    key(nuski::window::Key::Escape);
    table.tick(.1);
    BC98_CHECK(engine.undoDepth() == 1);
    table.beginAutoComplete();
    table.tick(.1);
    click(640,681,true);
    table.tick(.1);
    click(640,681,false);
    table.tick(.1);
    BC98_CHECK(engine.undoDepth() == 2);
    table.beginAutoComplete();
    for (int i = 0; i < 5; ++i) table.tick(.1);
    BC98_CHECK(engine.state().outcome == GameOutcome::Won);
    BC98_CHECK(engine.undoDepth() == 4);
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

void testDesktopStyles() {
    using namespace bc98;
    using nuski::ui::Button;
    auto face = nuski::gfx::FontFace::loadFile(BC98_FALLBACK_FONT);
    BC98_CHECK(face.has_value());
    if (!face) return;
    nuski::ui::UiContext ctx(std::move(*face));
    std::set<std::string_view> codes;
    std::set<BackStyle> backs;
    std::set<FeltStyle> tables;
    for (unsigned i=0; i<desktops.size(); ++i) {
        const auto& info = desktops[i];
        BC98_CHECK(desktopInfo(static_cast<DesktopStyle>(i)).style == info.style);
        BC98_CHECK(static_cast<unsigned>(info.style) == i);
        BC98_CHECK(!info.name.empty() && codes.insert(info.code).second);
        BC98_CHECK(info.back < BackStyle::Count && backs.insert(info.back).second);
        BC98_CHECK(info.felt < FeltStyle::Count && tables.insert(info.felt).second);
    }

    desktop::Root root;
    for (const auto& look : desktops) {
        desktop::applyStyle(root,ctx,look.style,false);
        const auto normal=ctx.theme.surface;
        desktop::applyStyle(root,ctx,look.style,true);
        BC98_CHECK(desktop::isDark(ctx) && root.style==look.style);
        BC98_CHECK(nuski::contrast(ctx.theme.text,ctx.theme.surface)>=7.0);
        BC98_CHECK(nuski::contrast(ctx.theme.onSelection,ctx.theme.selection)>=4.5);
        BC98_CHECK(nuski::contrast(ctx.theme.accent,ctx.theme.surface)>=4.5);
        desktop::applyStyle(root,ctx,look.style,false);
        BC98_CHECK(!desktop::isDark(ctx) && ctx.theme.surface==normal);
    }

    for (bool confirm : {false,true}) {
        DesktopStyle preview = DesktopStyle::Win98;
        bool match = true;
        bool finished = false;
        bool dark=false;
        auto chooser = desktop::styleChooser(preview,match,dark,
            [&](DesktopStyle next, bool paired, bool night) {
                dark=night;
                preview = next;
                match = paired;
            },
            [&](bool ok, DesktopStyle next, bool paired, bool night) {
                BC98_CHECK(night);
                BC98_CHECK(!finished && ok == confirm);
                BC98_CHECK(next == desktops.back().style && !paired);
                finished = true;
            });
        for (const auto& info : desktops) {
            auto* item = dynamic_cast<Button*>(chooser->find("desktop/"+std::string(info.code)));
            BC98_CHECK(item);
            if (item) item->clicked.emit();
            BC98_CHECK(preview == info.style);
            BC98_CHECK(item && item->states.selected && match);
            BC98_CHECK(!finished);
        }
        auto* pair = dynamic_cast<nuski::ui::CheckBox*>(chooser->find("desktop/match"));
        BC98_CHECK(pair);
        if (pair) pair->activate(ctx);
        BC98_CHECK(!match && !finished);
        auto* night=dynamic_cast<nuski::ui::CheckBox*>(chooser->find("desktop/dark"));
        BC98_CHECK(night && !dark);
        if (night) night->activate(ctx);
        BC98_CHECK(dark && !match && !finished);
        if (confirm) chooser->accept();
        else chooser->reject();
        BC98_CHECK(finished);
    }
}

void verifyHeadlessAuditModes() {
    bc98::LaunchOptions desktopOpts{};
    desktopOpts.headlessAudit = true;
    desktopOpts.openDesktops = true;
    desktopOpts.width = 800;
    desktopOpts.height = 560;
    desktopOpts.explicitDesktop = true;
    desktopOpts.initialDesktop = bc98::DesktopStyle::Mac;
    BC98_CHECK(bc98::BoringCardsApp(desktopOpts).run() == 0);

    desktopOpts.darkMode=true;
    BC98_CHECK(bc98::BoringCardsApp(desktopOpts).run() == 0);
    desktopOpts.openDesktops=false;
    desktopOpts.initialPanel="preferences";
    BC98_CHECK(bc98::BoringCardsApp(desktopOpts).run() == 0);
    bc98::LaunchOptions aboutOpts{};
    aboutOpts.headlessAudit = true;
    aboutOpts.openAboutDialog = true;
    aboutOpts.explicitGame = true;
    aboutOpts.initialGame = bc98::GameId::KlondikeDraw1;
    BC98_CHECK(bc98::BoringCardsApp(aboutOpts).run() == 0);

    bc98::LaunchOptions catalogOpts{};
    catalogOpts.headlessAudit = true;
    catalogOpts.openCatalogModal = true;
    catalogOpts.explicitCursor = true;
    catalogOpts.initialCursor = bc98::CursorStyle::BallpointPen;
    BC98_CHECK(bc98::BoringCardsApp(catalogOpts).run() == 0);

    bc98::LaunchOptions bossOpts{};
    bossOpts.headlessAudit = true;
    bossOpts.bossKeyInitial = true;
    BC98_CHECK(bc98::BoringCardsApp(bossOpts).run() == 0);
}

void verifyWalNonClobber(const std::filesystem::path& tempXdg,
                         const std::filesystem::path& walPath) {
    {
        bc98::ComplianceLedger seedLedger(walPath);
        bc98::Preferences saved{};
        saved.lastGame = bc98::GameId::Pinochle;
        saved.backStyle = bc98::BackStyle::CheapRedDiamond;
        saved.faceStyle = bc98::FaceStyle::DarkSlateDeck;
        saved.feltStyle = bc98::FeltStyle::NaturalOakWood;
        saved.cursorStyle = bc98::CursorStyle::ClassicHand;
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
        auditOpts.initialBack = bc98::BackStyle::PlainWhite;
        auditOpts.explicitCursor = true;
        auditOpts.initialCursor = bc98::CursorStyle::PencilNo2;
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
    BC98_CHECK(afterPrefs.faceStyle == bc98::FaceStyle::DarkSlateDeck);
    BC98_CHECK(afterPrefs.feltStyle == bc98::FeltStyle::NaturalOakWood);
    BC98_CHECK(afterPrefs.cursorStyle == bc98::CursorStyle::ClassicHand);
    const auto afterStats = verifyLedger.loadStats(bc98::GameId::Pinochle);
    BC98_CHECK(afterStats.played == 1u && afterStats.won == 1u);
}

void testHeadlessShellAudit() {
    const auto tempXdg = makeTempDir("xdg_wal_guard");
    {
        ScopedXdgDataHome guard(tempXdg);
        const auto walPath = bc98::ComplianceLedger::defaultWalPath();

        // 1. Fresh directory: headless audits must NOT create compliance.wal.
        {
            bc98::LaunchOptions opts{};
            opts.headlessAudit = true;
            opts.explicitGame = true;
            opts.initialGame = bc98::GameId::KlondikeDraw1;
            opts.initialSeed = 1u;
            bc98::BoringCardsApp app(opts);
            BC98_CHECK(app.run() == 0);
        }
        verifyHeadlessAuditModes();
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
    testBossKeyMultiIndustry();
    testZeroMemeCatalog();
    testSessionSummaryPdf();
    testAllFortyGames();
    testDealAndVictoryMotion();
    testCardTableInput();
    testDesktopStyles();
    testHeadlessShellAudit();

    if (gFailures == 0) {
        std::cout << "test_app_integration: ALL CHECKS PASSED\n";
        return 0;
    }
    std::cerr << "test_app_integration: " << gFailures << " failure(s)\n";
    return 1;
}
