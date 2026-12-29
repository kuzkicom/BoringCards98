// SPDX-License-Identifier: GPL-3.0-only
#include "shell/app_shell.h"

#include <nuski/core/cli.h>

#include <charconv>
#include <cstdint>
#include <iostream>
#include <string_view>

namespace {

bool parseUnsigned(std::string_view text, std::uint32_t minVal, std::uint32_t maxVal,
                   std::uint32_t& out) noexcept {
    std::uint32_t val = 0;
    const auto [ptr, ec] = std::from_chars(text.data(), text.data() + text.size(), val);
    if (ec != std::errc{} || ptr != text.data() + text.size()) return false;
    if (val < minVal || val > maxVal) return false;
    out = val;
    return true;
}

void printHelp() {
    std::cout
        << "BoringCards 98 (Version 1.1) - Made by Kuzki.com | Runs on Nuski\n"
        << "Usage: boringcards98 [options]\n\n"
        << "Options:\n"
        << "  --game <0..39>            Select initial card game (0=Klondike .. 39=Pinochle)\n"
        << "  --seed <n>                Deterministic deal seed (default: 1)\n"
        << "  --back <0..26>            Select card back style\n"
        << "  --face <0..9>             Select card face style\n"
        << "  --felt <0..18>            Select tabletop surface style\n"
        << "  --cursor <0..9>           Select mouse cursor style (0=System Default .. 9=Compact Arrow)\n"
        << "  --desktop <style>         win98, beos, mac, kde, cde, next, warp, win31, gnome, solaris\n"
        << "  --panel <name>            games, unfinished, results, preferences, print or stats\n"
        << "  --dark / --light          Override the saved desktop and deck lighting\n"
        << "  --desktops                Show the Desktop Styles chooser\n"
        << "  --width <px>              Viewport width (default: 1280)\n"
        << "  --height <px>             Viewport height (default: 800)\n"
        << "  --boss-key                Start in SheetLedger 98 Boss Key spreadsheet mode\n"
        << "  --manual                  Start with the Rules drawer open\n"
        << "  --catalog                 Start with the Deck & Table catalog dialog open\n"
        << "  --about                   Start with the About BoringCards 98 dialog open\n"
        << "  --victory-demo            Start with Victory waterfall & dialog preview\n"
        << "  --headless-audit          Run passive accessibility/layout audit and print JSON\n"
        << "  --screenshot <path>       Render settled RGBA8 PNG screenshot and exit\n"
        << "  --showcase-gallery <dir>  Render deterministic showcase PNGs into <dir> and exit\n"
        << "  --export-pdf <path>       Export Session Summary Report Vector PDF 1.4 and exit\n"
        << "  --agent-stdio             Run headless NDJSON-RPC 2.0 AgentBridge over stdio\n"
        << "  --version                 Display version information\n"
        << "  --help                    Display this help message\n";
}

nuski::CliParser buildParser() {
    nuski::CliParser parser;
    parser.addFlag("headless-audit");
    parser.addFlag("agent-stdio");
    parser.addFlag("boss-key");
    parser.addFlag("manual");
    parser.addFlag("victory-demo");
    parser.addFlag("catalog");
    parser.addFlag("about");
    parser.addFlag("desktops");
    parser.addFlag("dark");
    parser.addFlag("light");
    parser.addOption("desktop");
    parser.addOption("panel");
    parser.addOption("screenshot");
    parser.addOption("showcase-gallery");
    parser.addOption("export-pdf");
    parser.addOption("game");
    parser.addOption("seed");
    parser.addOption("back");
    parser.addOption("face");
    parser.addOption("felt");
    parser.addOption("cursor");
    parser.addOption("width");
    parser.addOption("height");
    return parser;
}

bool applyNumericOption(const nuski::CliResult& res, std::string_view name,
                        std::uint32_t lo, std::uint32_t hi, std::uint32_t& dst,
                        bool* explicitFlag = nullptr) {
    const auto val = res.value(name);
    if (!val) return true;
    if (!parseUnsigned(*val, lo, hi, dst)) {
        std::cerr << "Invalid value for --" << name << ": '" << *val
                  << "' (expected " << lo << ".." << hi << ")\n";
        return false;
    }
    if (explicitFlag) *explicitFlag = true;
    return true;
}

void populateFlagsAndPaths(const nuski::CliResult& res, bc98::LaunchOptions& opts) {
    opts.headlessAudit = res.has("headless-audit");
    opts.agentStdio = res.has("agent-stdio");
    opts.bossKeyInitial = res.has("boss-key");
    opts.openManualDrawer = res.has("manual");
    opts.victoryStampDemo = res.has("victory-demo");
    opts.openCatalogModal = res.has("catalog");
    opts.openAboutDialog = res.has("about");
    opts.openDesktops = res.has("desktops");
    if (auto v = res.value("screenshot")) opts.screenshotPath = std::string(*v);
    if (auto v = res.value("showcase-gallery")) opts.showcaseDir = std::string(*v);
    if (auto v = res.value("export-pdf")) opts.exportPdfPath = std::string(*v);
}

bool populateGameAndSeedOptions(const nuski::CliResult& res, bc98::LaunchOptions& opts) {
    std::uint32_t gameIdx = 0u;
    const bool ok =
        applyNumericOption(res, "game", 0u, static_cast<std::uint32_t>(bc98::GameId::Count) - 1u,
                           gameIdx, &opts.explicitGame) &&
        applyNumericOption(res, "seed", 1u, 0xFFFFFFFFu, opts.initialSeed, &opts.explicitSeed);
    if (!ok) return false;
    opts.initialGame = static_cast<bc98::GameId>(gameIdx);
    return true;
}

bool populateStyleOptions(const nuski::CliResult& res, bc98::LaunchOptions& opts) {
    if (res.has("dark") && res.has("light")) {
        std::cerr << "Choose either --dark or --light.\n";
        return false;
    }
    if (res.has("dark") || res.has("light")) opts.darkMode=res.has("dark");
    if (auto panel = res.value("panel")) {
        if (*panel!="games" && *panel!="unfinished" && *panel!="results" && *panel!="preferences" &&
            *panel!="print" && *panel!="stats") {
            std::cerr << "Unknown panel.\n";
            return false;
        }
        opts.initialPanel = *panel;
    }
    if (auto name = res.value("desktop")) {
        for (const auto& info : bc98::desktops) {
            if (info.code != *name) continue;
            opts.initialDesktop = info.style;
            opts.explicitDesktop = true;
            break;
        }
        if (!opts.explicitDesktop) {
            std::cerr << "Unknown desktop '" << *name << "'. Choose win98, beos, mac, kde, cde, next, warp, win31, gnome or solaris.\n";
            return false;
        }
    }
    std::uint32_t backIdx = 0u;
    std::uint32_t faceIdx = 0u;
    std::uint32_t feltIdx = 0u;
    std::uint32_t cursorIdx = 0u;
    const bool ok =
        applyNumericOption(res, "back", 0u, static_cast<std::uint32_t>(bc98::BackStyle::Count) - 1u,
                           backIdx, &opts.explicitBack) &&
        applyNumericOption(res, "face", 0u, static_cast<std::uint32_t>(bc98::FaceStyle::Count) - 1u,
                           faceIdx, &opts.explicitFace) &&
        applyNumericOption(res, "felt", 0u, static_cast<std::uint32_t>(bc98::FeltStyle::Count) - 1u,
                           feltIdx, &opts.explicitFelt) &&
        applyNumericOption(res, "cursor", 0u, static_cast<std::uint32_t>(bc98::CursorStyle::Count) - 1u,
                           cursorIdx, &opts.explicitCursor);
    if (!ok) return false;
    opts.initialBack = static_cast<bc98::BackStyle>(backIdx);
    opts.initialFace = static_cast<bc98::FaceStyle>(faceIdx);
    opts.initialFelt = static_cast<bc98::FeltStyle>(feltIdx);
    opts.initialCursor = static_cast<bc98::CursorStyle>(cursorIdx);
    return true;
}

bool populateViewportOptions(const nuski::CliResult& res, bc98::LaunchOptions& opts) {
    std::uint32_t width = static_cast<std::uint32_t>(opts.width);
    std::uint32_t height = static_cast<std::uint32_t>(opts.height);
    if (!applyNumericOption(res, "width", 320u, 3840u, width)) return false;
    if (!applyNumericOption(res, "height", 240u, 2160u, height)) return false;
    opts.width = static_cast<int>(width);
    opts.height = static_cast<int>(height);
    return true;
}

bool populateLaunchOptions(const nuski::CliResult& res, bc98::LaunchOptions& opts) {
    populateFlagsAndPaths(res, opts);
    return populateGameAndSeedOptions(res, opts) &&
           populateStyleOptions(res, opts) &&
           populateViewportOptions(res, opts);
}

} // namespace

int main(int argc, char** argv) {
    const auto parser = buildParser();
    const auto parsed = parser.parse(argc, argv);
    if (!parsed) {
        std::cerr << "CLI error: " << parsed.error << '\n';
        return 2;
    }
    if (parsed.helpRequested()) {
        printHelp();
        return 0;
    }
    if (parsed.versionRequested()) {
        std::cout << "BoringCards 98 1.1.0 (Kuzki.com / Runs on Nuski)\n";
        return 0;
    }

    bc98::LaunchOptions opts{};
    if (!populateLaunchOptions(parsed, opts)) return 2;

    bc98::BoringCardsApp app(opts);
    return app.run();
}
