// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include "bc98/catalog.h"

#include <nuski/store/store.h>

#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>

namespace bc98 {

struct Preferences {
    GameId lastGame{GameId::KlondikeDraw1};
    BackStyle backStyle{BackStyle::ManilaFolder};
    FaceStyle faceStyle{FaceStyle::Standard98};
    FeltStyle feltStyle{FeltStyle::RegulationGreen98};
    bool guidedMode{true};
    bool reducedMotion{false};
    bool ambienceEnabled{false};
    std::uint8_t ambienceMask{0u};
    float masterVolume{0.85f};
    float sfxVolume{0.90f};
    float ambienceVolume{0.25f};
};

struct GameStats {
    std::uint32_t played{0};
    std::uint32_t won{0};
    std::uint32_t bestMoves{0};
    std::int32_t bestScore{0};
    std::uint64_t totalSeconds{0};
    std::uint32_t currentStreak{0};
    std::uint32_t bestStreak{0};
};

class ComplianceLedger {
public:
    explicit ComplianceLedger(std::filesystem::path walPath);

    Preferences loadPreferences() const;
    void savePreferences(const Preferences& prefs);

    GameStats loadStats(GameId id) const;
    void recordCompletion(GameId id, bool won, int moves, int score, std::uint64_t elapsedSec);
    void checkpoint();

    static std::filesystem::path defaultWalPath();

private:
    std::unique_ptr<nuski::store::Store> store_;
};

} // namespace bc98
