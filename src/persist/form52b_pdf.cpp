// SPDX-License-Identifier: GPL-3.0-only
#include "persist/form52b_pdf.h"

#include "bc98/catalog.h"

#include <nuski/pdf/pdf_writer.h>

#include <algorithm>
#include <iomanip>
#include <sstream>
#include <system_error>

namespace bc98 {
namespace {

using nuski::gfx::PaintKind;
using nuski::gfx::RectF;
using nuski::gfx::Rgba8;
using nuski::gfx::VectorCmdKind;
using nuski::gfx::VectorCommand;
using nuski::gfx::VectorRecording;

constexpr float kPageW = 612.0f;
constexpr float kPageH = 792.0f;
constexpr float kMarginX = 50.0f;
constexpr float kContentW = kPageW - kMarginX * 2.0f;

constexpr Rgba8 kPaper{255, 255, 255, 255};
constexpr Rgba8 kBlack{0, 0, 0, 255};
constexpr Rgba8 kDarkGray{48, 48, 48, 255};
constexpr Rgba8 kRuleGray{112, 112, 112, 255};
constexpr Rgba8 kShadeLight{238, 238, 238, 255};
constexpr Rgba8 kHeaderShade{226, 226, 226, 255};

void addFillRect(VectorRecording& rec, RectF rect, Rgba8 color) {
    VectorCommand cmd{};
    cmd.kind = VectorCmdKind::FillRect;
    cmd.rect = rect;
    cmd.paint.kind = PaintKind::Solid;
    cmd.paint.color = color;
    rec.onCommand(cmd);
}

void addStrokeRect(VectorRecording& rec, RectF rect, Rgba8 color, float width) {
    VectorCommand cmd{};
    cmd.kind = VectorCmdKind::StrokePath;
    cmd.stroke.width = width;
    cmd.paint.kind = PaintKind::Solid;
    cmd.paint.color = color;
    cmd.path.moveTo(rect.x, rect.y);
    cmd.path.lineTo(rect.right(), rect.y);
    cmd.path.lineTo(rect.right(), rect.bottom());
    cmd.path.lineTo(rect.x, rect.bottom());
    cmd.path.close();
    rec.onCommand(cmd);
}

void addLine(VectorRecording& rec, float x0, float y0, float x1, float y1,
             Rgba8 color, float width) {
    VectorCommand cmd{};
    cmd.kind = VectorCmdKind::StrokePath;
    cmd.stroke.width = width;
    cmd.paint.kind = PaintKind::Solid;
    cmd.paint.color = color;
    cmd.path.moveTo(x0, y0);
    cmd.path.lineTo(x1, y1);
    rec.onCommand(cmd);
}

void addText(VectorRecording& rec, float x, float y, const std::string& text,
             float size, const std::string& fontName, Rgba8 color) {
    VectorCommand cmd{};
    cmd.kind = VectorCmdKind::DrawTextRun;
    cmd.rect = {x, y, kContentW, size * 1.4f};
    cmd.fontName = fontName;
    cmd.fontSize = size;
    cmd.utf8Text = text;
    cmd.paint.kind = PaintKind::Solid;
    cmd.paint.color = color;
    rec.onCommand(cmd);
}

std::string formatDuration(double seconds) {
    const auto total = static_cast<std::uint64_t>(std::max(0.0, seconds));
    const auto hrs = total / 3600u;
    const auto mins = (total % 3600u) / 60u;
    const auto secs = total % 60u;
    std::ostringstream oss;
    if (hrs > 0u) {
        oss << std::setw(2) << std::setfill('0') << hrs << ':';
    }
    oss << std::setw(2) << std::setfill('0') << mins << ':'
        << std::setw(2) << std::setfill('0') << secs;
    return oss.str();
}

std::string outcomeLabel(GameOutcome outcome) {
    switch (outcome) {
    case GameOutcome::Won: return "Completed (Won)";
    case GameOutcome::Lost: return "Completed (Lost)";
    case GameOutcome::Draw: return "Completed (Draw)";
    case GameOutcome::InProgress: return "In Progress";
    }
    return "In Progress";
}

std::string winRateString(const GameStats& stats) {
    if (stats.played == 0u) return "0.0% (0 / 0)";
    const double pct = 100.0 * static_cast<double>(stats.won) / static_cast<double>(stats.played);
    std::ostringstream oss;
    oss << std::fixed << std::setprecision(1) << pct << "% ("
        << stats.won << " / " << stats.played << ")";
    return oss.str();
}

void drawSectionHeader(VectorRecording& rec, float y, const std::string& title,
                       const std::string& fontName) {
    addFillRect(rec, {kMarginX, y, kContentW, 24.0f}, kHeaderShade);
    addStrokeRect(rec, {kMarginX, y, kContentW, 24.0f}, kBlack, 1.0f);
    addText(rec, kMarginX + 10.0f, y + 16.0f, title, 10.5f, fontName, kBlack);
}

void drawTableRow(VectorRecording& rec, float y, const std::string& label,
                  const std::string& val, bool shaded, const std::string& fontName) {
    constexpr float kRowH = 26.0f;
    constexpr float kSplitX = kMarginX + 200.0f;
    if (shaded) {
        addFillRect(rec, {kMarginX, y, kContentW, kRowH}, kShadeLight);
    }
    addStrokeRect(rec, {kMarginX, y, kContentW, kRowH}, kBlack, 0.7f);
    addLine(rec, kSplitX, y, kSplitX, y + kRowH, kRuleGray, 0.7f);
    addText(rec, kMarginX + 10.0f, y + 17.0f, label, 10.0f, fontName, kDarkGray);
    addText(rec, kSplitX + 12.0f, y + 17.0f, val, 10.5f, fontName, kBlack);
}

void drawHeaderBlock(VectorRecording& rec, const std::string& fontName) {
    addStrokeRect(rec, {34.0f, 34.0f, kPageW - 68.0f, kPageH - 68.0f}, kBlack, 1.2f);
    addStrokeRect(rec, {kMarginX, 54.0f, kContentW, 64.0f}, kBlack, 1.2f);
    addText(rec, kMarginX + 12.0f, 80.0f,
            "BoringCards 98 - Session Summary Report",
            15.5f, fontName, kBlack);
    addLine(rec, kMarginX + 10.0f, 92.0f, kMarginX + kContentW - 10.0f, 92.0f, kRuleGray, 0.7f);
    addText(rec, kMarginX + 12.0f, 109.0f,
            "Made by Kuzki.com | Powered by Nuski",
            10.0f, fontName, kDarkGray);
}

void drawSessionTable(VectorRecording& rec, const GameState& state,
                      double elapsedSeconds, const std::string& fontName) {
    const GameInfo& info = gameInfo(state.id);
    float y = 142.0f;
    drawSectionHeader(rec, y, "CURRENT GAME SESSION", fontName);
    y += 24.0f;

    const std::string catLine =
        std::string(categoryName(info.category)) + " (" +
        std::to_string(info.decks) + " deck, " + std::to_string(info.seats) + " player)";

    drawTableRow(rec, y, "Game Name", std::string(info.name), false, fontName);
    y += 26.0f;
    drawTableRow(rec, y, "Category", catLine, true, fontName);
    y += 26.0f;
    drawTableRow(rec, y, "Deal Seed", "#" + std::to_string(state.seed), false, fontName);
    y += 26.0f;
    drawTableRow(rec, y, "Status", outcomeLabel(state.outcome), true, fontName);
    y += 26.0f;
    drawTableRow(rec, y, "Moves", std::to_string(state.moves), false, fontName);
    y += 26.0f;
    drawTableRow(rec, y, "Score", std::to_string(state.score), true, fontName);
    y += 26.0f;
    drawTableRow(rec, y, "Elapsed Time", formatDuration(elapsedSeconds), false, fontName);
}

void drawStatsTable(VectorRecording& rec, const GameStats& stats,
                    const std::string& fontName) {
    float y = 376.0f;
    drawSectionHeader(rec, y, "CUMULATIVE STATISTICS", fontName);
    y += 24.0f;

    const std::string streaks =
        std::to_string(stats.bestStreak) +
        " (Current Streak: " + std::to_string(stats.currentStreak) + ")";
    const std::string bestMoves =
        stats.bestMoves > 0u ? std::to_string(stats.bestMoves) : "None recorded";

    drawTableRow(rec, y, "Cumulative Wins", std::to_string(stats.won), false, fontName);
    y += 26.0f;
    drawTableRow(rec, y, "Games Played", std::to_string(stats.played), true, fontName);
    y += 26.0f;
    drawTableRow(rec, y, "Win Rate", winRateString(stats), false, fontName);
    y += 26.0f;
    drawTableRow(rec, y, "Best Streak", streaks, true, fontName);
    y += 26.0f;
    drawTableRow(rec, y, "Best Moves", bestMoves, false, fontName);
    y += 26.0f;
    drawTableRow(rec, y, "Best Score", std::to_string(stats.bestScore), true, fontName);
    y += 26.0f;
    drawTableRow(rec, y, "Total Time Played",
                 formatDuration(static_cast<double>(stats.totalSeconds)), false, fontName);
}

void drawFooterBlock(VectorRecording& rec, const std::string& fontName) {
    addLine(rec, kMarginX, 696.0f, kMarginX + kContentW, 696.0f, kBlack, 0.9f);
    addText(rec, kMarginX, 716.0f,
            "Printed from BoringCards 98 (Kuzki.com)",
            9.5f, fontName, kBlack);
    addText(rec, kMarginX, 732.0f,
            "Powered by Nuski - Plain desktop session printout",
            8.5f, fontName, kDarkGray);
}

std::string tryRegisterSansFont(nuski::pdf::PdfDocument& doc,
                                const std::filesystem::path& fontPath) {
    if (fontPath.empty()) return {};
    std::error_code ec;
    if (!std::filesystem::exists(fontPath, ec) || ec) return {};
    std::string fontErr;
    return doc.registerTrueTypeFontFile("Sans", fontPath, &fontErr) ? "Sans" : "";
}

} // namespace

bool exportForm52BPdf(const std::filesystem::path& outPath,
                      const GameState& state,
                      const GameStats& stats,
                      double elapsedSeconds,
                      const std::filesystem::path& fontPath,
                      std::string* error) {
    if (outPath.empty()) {
        if (error) *error = "Output path is empty.";
        return false;
    }

    std::error_code ec;
    const auto parent = outPath.parent_path();
    if (!parent.empty()) {
        std::filesystem::create_directories(parent, ec);
    }

    const GameInfo& info = gameInfo(state.id);
    nuski::pdf::PdfOptions opts{};
    opts.compressStreams = true;
    opts.metadata.title = "BoringCards 98 - Session Summary Report";
    opts.metadata.author = "Kuzki.com";
    opts.metadata.subject = std::string(info.name);
    opts.metadata.creator = "BoringCards 98 (Kuzki.com)";
    opts.metadata.producer = "Nuski PDF 1.4";

    nuski::pdf::PdfDocument doc(opts);
    const std::string fontName = tryRegisterSansFont(doc, fontPath);

    VectorRecording rec;
    rec.width = kPageW;
    rec.height = kPageH;
    rec.background = kPaper;

    drawHeaderBlock(rec, fontName);
    drawSessionTable(rec, state, elapsedSeconds, fontName);
    drawStatsTable(rec, stats, fontName);
    drawFooterBlock(rec, fontName);

    doc.addPage(rec);
    return doc.writeToFile(outPath, error);
}

} // namespace bc98
