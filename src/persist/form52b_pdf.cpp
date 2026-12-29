// SPDX-License-Identifier: GPL-3.0-only
#include "persist/form52b_pdf.h"

#include "bc98/catalog.h"

#include <nuski/pdf/pdf_writer.h>

#include <algorithm>
#include <cmath>
#include <iomanip>
#include <sstream>
#include <system_error>

namespace bc98 {
namespace {

using nuski::gfx::PaintKind;
using nuski::gfx::RectF;
using nuski::gfx::Rgba8;
using nuski::gfx::Transform2D;
using nuski::gfx::VectorCmdKind;
using nuski::gfx::VectorCommand;
using nuski::gfx::VectorPathData;
using nuski::gfx::VectorRecording;

constexpr float kPageW = 612.0f;
constexpr float kPageH = 792.0f;
constexpr float kMarginX = 48.0f;
constexpr float kContentW = kPageW - kMarginX * 2.0f;

constexpr Rgba8 kPaper{252, 250, 244, 255};
constexpr Rgba8 kHeaderNavy{26, 40, 62, 255};
constexpr Rgba8 kSubBand{234, 231, 222, 255};
constexpr Rgba8 kRowAlt{244, 242, 236, 255};
constexpr Rgba8 kInk{22, 26, 32, 255};
constexpr Rgba8 kMutedInk{72, 78, 86, 255};
constexpr Rgba8 kBorder{96, 102, 110, 255};
constexpr Rgba8 kStampRed{176, 26, 26, 255};
constexpr Rgba8 kWhite{255, 255, 255, 255};

void addFillRect(VectorRecording& rec, RectF rect, Rgba8 color,
                 Transform2D xf = Transform2D{}) {
    VectorCommand cmd{};
    cmd.kind = VectorCmdKind::FillRect;
    cmd.transform = xf;
    cmd.rect = rect;
    cmd.paint.kind = PaintKind::Solid;
    cmd.paint.color = color;
    rec.onCommand(cmd);
}

void addStrokeRect(VectorRecording& rec, RectF rect, Rgba8 color, float width,
                   Transform2D xf = Transform2D{}) {
    VectorCommand cmd{};
    cmd.kind = VectorCmdKind::StrokePath;
    cmd.transform = xf;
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
             float size, const std::string& fontName, Rgba8 color,
             Transform2D xf = Transform2D{}) {
    VectorCommand cmd{};
    cmd.kind = VectorCmdKind::DrawTextRun;
    cmd.transform = xf;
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
    case GameOutcome::Won: return "APPROVED - COMPLIANT COMPLETION";
    case GameOutcome::Lost: return "FILED - NON-CONFORMING TERMINATION";
    case GameOutcome::Draw: return "FILED - PARITY RECONCILIATION";
    case GameOutcome::InProgress: return "INTERIM AUDIT - IN PROGRESS";
    }
    return "FILED";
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
    addFillRect(rec, {kMarginX, y, kContentW, 22.0f}, kSubBand);
    addStrokeRect(rec, {kMarginX, y, kContentW, 22.0f}, kBorder, 0.8f);
    addText(rec, kMarginX + 8.0f, y + 15.0f, title, 10.5f, fontName, kHeaderNavy);
}

void drawTableRow(VectorRecording& rec, float y, const std::string& label,
                  const std::string& val, bool shaded, const std::string& fontName) {
    constexpr float kRowH = 24.0f;
    constexpr float kSplitX = kMarginX + 190.0f;
    if (shaded) {
        addFillRect(rec, {kMarginX, y, kContentW, kRowH}, kRowAlt);
    }
    addStrokeRect(rec, {kMarginX, y, kContentW, kRowH}, kBorder, 0.6f);
    addLine(rec, kSplitX, y, kSplitX, y + kRowH, kBorder, 0.6f);
    addText(rec, kMarginX + 8.0f, y + 16.0f, label, 9.5f, fontName, kMutedInk);
    addText(rec, kSplitX + 10.0f, y + 16.0f, val, 10.0f, fontName, kInk);
}

void drawRubberStamp(VectorRecording& rec, const std::string& fontName) {
    constexpr float kRad = -13.0f * 3.14159265f / 180.0f;
    const float c = std::cos(kRad);
    const float s = std::sin(kRad);
    const Transform2D rot{c, s, -s, c, 0.0f, 0.0f};
    const Transform2D xf = Transform2D::translate(448.0f, 652.0f).concat(rot);

    addStrokeRect(rec, {-92.0f, -38.0f, 184.0f, 76.0f}, kStampRed, 3.0f, xf);
    addStrokeRect(rec, {-86.0f, -32.0f, 172.0f, 64.0f}, kStampRed, 1.0f, xf);
    addText(rec, -68.0f, -8.0f, "COMPLIANT / FILED", 13.5f, fontName, kStampRed, xf);
    addText(rec, -58.0f, 11.0f, "FORM 52-B  REV. 98.4", 9.0f, fontName, kStampRed, xf);
    addText(rec, -72.0f, 24.0f, "DEPT. OF STD. RECREATION", 8.0f, fontName, kStampRed, xf);
}

void drawHeaderBlock(VectorRecording& rec, const std::string& fontName) {
    addStrokeRect(rec, {34.0f, 34.0f, kPageW - 68.0f, kPageH - 68.0f}, kHeaderNavy, 1.8f);
    addStrokeRect(rec, {39.0f, 39.0f, kPageW - 78.0f, kPageH - 78.0f}, kBorder, 0.6f);

    addFillRect(rec, {kMarginX, 50.0f, kContentW, 64.0f}, kHeaderNavy);
    addText(rec, kMarginX + 14.0f, 73.0f,
            "DEPARTMENT OF STANDARDIZED RECREATION - FORM 52-B (REV. 98.4)",
            11.5f, fontName, kWhite);
    addText(rec, kMarginX + 14.0f, 99.0f,
            "CERTIFICATE OF SATISFACTORY CARD ARRANGEMENT",
            14.5f, fontName, kWhite);

    addFillRect(rec, {kMarginX, 118.0f, kContentW, 20.0f}, kSubBand);
    addStrokeRect(rec, {kMarginX, 118.0f, kContentW, 20.0f}, kBorder, 0.6f);
    addText(rec, kMarginX + 8.0f, 132.0f,
            "FILING CLASS: ROUTINE CLERICAL RECREATION   |   RETENTION: 7 FISCAL YEARS   |   COPY 1 OF 3 (MANILA)",
            8.2f, fontName, kMutedInk);
}

void drawSessionTable(VectorRecording& rec, const GameState& state,
                      double elapsedSeconds, const std::string& fontName) {
    const GameInfo& info = gameInfo(state.id);
    float y = 152.0f;
    drawSectionHeader(rec, y, "SECTION I - PROCEDURE IDENTIFICATION & SHIFT RECORD", fontName);
    y += 22.0f;

    const std::string procTitle =
        std::string(info.code) + " - " + std::string(info.name);
    const std::string catLine =
        std::string(categoryName(info.category)) + " (" +
        std::to_string(info.decks) + " deck, " + std::to_string(info.seats) + " seat)";

    drawTableRow(rec, y, "Procedure Code & Title", procTitle, false, fontName);
    y += 24.0f;
    drawTableRow(rec, y, "Bureaucratic Designation", std::string(info.bureaucraticTitle), true, fontName);
    y += 24.0f;
    drawTableRow(rec, y, "Classification", catLine, false, fontName);
    y += 24.0f;
    drawTableRow(rec, y, "Deal Seed Number", "#" + std::to_string(state.seed), true, fontName);
    y += 24.0f;
    drawTableRow(rec, y, "Audit Determination", outcomeLabel(state.outcome), false, fontName);
    y += 24.0f;
    drawTableRow(rec, y, "Compliance Score", std::to_string(state.score) + " pts", true, fontName);
    y += 24.0f;
    drawTableRow(rec, y, "Moves Executed", std::to_string(state.moves), false, fontName);
    y += 24.0f;
    drawTableRow(rec, y, "Shift Duration", formatDuration(elapsedSeconds), true, fontName);
}

void drawLedgerTable(VectorRecording& rec, const GameStats& stats,
                     const std::string& fontName) {
    float y = 382.0f;
    drawSectionHeader(rec, y, "SECTION II - CUMULATIVE COMPLIANCE LEDGER (WAL ARCHIVE)", fontName);
    y += 22.0f;

    const std::string streaks =
        "Best: " + std::to_string(stats.bestStreak) +
        "   |   Active: " + std::to_string(stats.currentStreak);
    const std::string bestMoves =
        stats.bestMoves > 0u ? std::to_string(stats.bestMoves) + " moves" : "Not yet recorded";

    drawTableRow(rec, y, "Cumulative Wins / Win Rate", winRateString(stats), false, fontName);
    y += 24.0f;
    drawTableRow(rec, y, "Compliance Streaks", streaks, true, fontName);
    y += 24.0f;
    drawTableRow(rec, y, "Best Recorded Moves", bestMoves, false, fontName);
    y += 24.0f;
    drawTableRow(rec, y, "Peak Compliance Score", std::to_string(stats.bestScore) + " pts", true, fontName);
    y += 24.0f;
    drawTableRow(rec, y, "Cumulative Shift Time",
                 formatDuration(static_cast<double>(stats.totalSeconds)), false, fontName);
}

void drawAttestationBlock(VectorRecording& rec, const std::string& fontName) {
    float y = 544.0f;
    drawSectionHeader(rec, y, "SECTION III - OPERATOR ATTESTATION & ARCHIVAL ENDORSEMENT", fontName);
    y += 22.0f;

    addStrokeRect(rec, {kMarginX, y, kContentW, 134.0f}, kBorder, 0.7f);
    addText(rec, kMarginX + 10.0f, y + 20.0f,
            "The undersigned Operator certifies that all card transfers recorded above were executed",
            9.2f, fontName, kInk);
    addText(rec, kMarginX + 10.0f, y + 34.0f,
            "in strict accordance with Departmental Standard Operating Procedures, without undue",
            9.2f, fontName, kInk);
    addText(rec, kMarginX + 10.0f, y + 48.0f,
            "levity, unauthorized peeking, or excessive visual stimulation.",
            9.2f, fontName, kInk);

    addLine(rec, kMarginX + 12.0f, y + 98.0f, kMarginX + 245.0f, y + 98.0f, kInk, 0.8f);
    addText(rec, kMarginX + 12.0f, y + 112.0f,
            "Operator Signature (Desk Station #4)", 8.5f, fontName, kMutedInk);
    addText(rec, kMarginX + 12.0f, y + 125.0f,
            "Filing Authority: BoringCards98 Utility Suite", 8.2f, fontName, kMutedInk);

    drawRubberStamp(rec, fontName);

    addText(rec, kMarginX, 738.0f,
            "FORM 52-B (REV. 98.4) - PRINT ON 20 LB. BOND OR GREEN-BAR TRACTOR PAPER - DO NOT STAPLE",
            8.0f, fontName, kMutedInk);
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
    opts.metadata.title = "Form 52-B: Certificate of Satisfactory Card Arrangement";
    opts.metadata.author = "Department of Standardized Recreation";
    opts.metadata.subject = std::string(info.code) + " - " + std::string(info.name);
    opts.metadata.creator = "BoringCards98 (Rev. 98.4)";
    opts.metadata.producer = "Nuski Vector PDF 1.4";

    nuski::pdf::PdfDocument doc(opts);
    const std::string fontName = tryRegisterSansFont(doc, fontPath);

    VectorRecording rec;
    rec.width = kPageW;
    rec.height = kPageH;
    rec.background = kPaper;

    drawHeaderBlock(rec, fontName);
    drawSessionTable(rec, state, elapsedSeconds, fontName);
    drawLedgerTable(rec, stats, fontName);
    drawAttestationBlock(rec, fontName);

    doc.addPage(rec);
    return doc.writeToFile(outPath, error);
}

} // namespace bc98
