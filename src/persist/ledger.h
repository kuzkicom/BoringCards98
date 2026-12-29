// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include "bc98/desktops.h"
#include "bc98/game.h"

#include <nuski/store/store.h>

#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>

namespace bc98 {

struct Preferences {
    std::uint32_t prefsVersion{3u};
    GameId lastGame{GameId::KlondikeDraw1};
    BackStyle backStyle{BackStyle::EngravedBlue};
    FaceStyle faceStyle{FaceStyle::StandardClassic};
    FeltStyle feltStyle{FeltStyle::ClassicGreenBaize};
    CursorStyle cursorStyle{CursorStyle::SystemDefault};
    DesktopStyle desktopStyle{DesktopStyle::Win98};
    bool matchDesktop{true};
    bool darkMode{false};
    std::vector<GameId> favorites;
    std::vector<GameId> recent;
    bool guidedMode{true};
    bool reducedMotion{false};
    bool muted{false};
    bool ambienceEnabled{false};
    std::uint8_t ambienceMask{0u};
    float masterVolume{0.85f};
    float sfxVolume{0.90f};
    float ambienceVolume{0.25f};
};

struct GameStats {
    std::uint32_t played{0};
    std::uint32_t won{0};
    std::uint64_t bestTimeMs{};
    std::uint32_t bestMoves{0};
    std::int32_t bestScore{0};
    std::uint64_t totalSeconds{0};
    std::uint32_t currentStreak{0};
    std::uint32_t bestStreak{0};
};

struct DealRecord {
    GameId game{};
    std::uint32_t seed{};
    int moves{}, score{};
    GameOutcome outcome{};
    std::int64_t elapsedMs{}, updated{};
    bool counted{};
    std::string key;
    std::vector<Turn> turns;
    std::uint32_t signature{};

    static DealRecord capture(const CardEngine&, double seconds, bool counted);
    bool restore(CardEngine& target) const;
    bool progressed() const { return !turns.empty(); }
};

std::string localDate(std::int64_t timestamp = 0);
std::uint32_t dailySeed(GameId, int year, int month, int day);
std::string resultName(GameOutcome);

class ComplianceLedger {
public:
    explicit ComplianceLedger(std::filesystem::path walPath);

    Preferences loadPreferences() const;
    void savePreferences(const Preferences& prefs);

    GameStats loadStats(GameId id) const;
    void recordCompletion(GameId id, bool won, int moves, int score, std::uint64_t elapsedSec);
    // A finished deal retires its slot and updates the result and statistics atomically.
    bool saveDeal(const DealRecord&);
    std::optional<DealRecord> unfinished(GameId) const;
    bool hasSlot(GameId) const;
    bool preserveUnreadable(GameId);
    std::vector<DealRecord> results() const;
    bool loadReplay(DealRecord&) const;
    void checkpoint();

    static std::filesystem::path defaultWalPath();

private:
    std::unique_ptr<nuski::store::Store> store_;
};

} // namespace bc98
