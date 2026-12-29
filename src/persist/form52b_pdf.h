// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include "bc98/game.h"
#include "persist/ledger.h"

#include <filesystem>
#include <string>

namespace bc98 {

// Exports a plain black-and-white Vector PDF 1.4 "Session Summary Report"
// using Nuski::pdf::PdfDocument and atomic file replacement.
bool exportForm52BPdf(const std::filesystem::path& outPath,
                      const GameState& state,
                      const GameStats& stats,
                      double elapsedSeconds,
                      const std::filesystem::path& fontPath,
                      std::string* error = nullptr);

} // namespace bc98
namespace bc98 {
enum class PrintKind { Scorecard, Statistics, Rules, Calendar, Tournament };
inline constexpr std::array<std::string_view,5> printNames{
    "Scorecard","Statistics","Rules","Calendar","Tournament"
};

// Coordinates are in points on a US Letter sheet. Both renderers consume the
// same positioned fields, including the blank spaces meant for handwriting.
struct PrintField {
    float x, y, width, height;
    std::string text;
    float fontSize;
    bool border, shaded;
};
struct PrintSheet {
    std::string title;
    std::vector<PrintField> fields;
};
using Summary = std::array<GameStats,static_cast<unsigned>(GameId::Count)>;
PrintSheet makeSheet(PrintKind kind, const GameState&, const Summary&,
                     double elapsedSeconds, int year, unsigned month);
bool exportSheet(const PrintSheet&, const std::filesystem::path& outPath,
                 const std::filesystem::path& fontPath, std::string* error);
} // namespace bc98
