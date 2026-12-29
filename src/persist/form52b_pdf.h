// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include "bc98/game.h"
#include "persist/ledger.h"

#include <filesystem>
#include <string>

namespace bc98 {

// Exports an official Vector PDF 1.4 "Form 52-B: Certificate of Standardized Card Arrangement"
// using Nuski::pdf::PdfDocument and atomic file replacement.
bool exportForm52BPdf(const std::filesystem::path& outPath,
                      const GameState& state,
                      const GameStats& stats,
                      double elapsedSeconds,
                      const std::filesystem::path& fontPath,
                      std::string* error = nullptr);

} // namespace bc98
