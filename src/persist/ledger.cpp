// SPDX-License-Identifier: GPL-3.0-only
#include "persist/ledger.h"

#include "bc98/audio_cues.h"

#include <nuski/core/fs.h>
#include <nuski/core/json.h>

#include <algorithm>
#include <cstdlib>
#include <iomanip>
#include <sstream>
#include <system_error>

namespace bc98 {
namespace {

using nuski::core::JsonValue;

constexpr const char* kPrefsKey = "prefs/main";
constexpr std::uint8_t kValidAmbienceMask =
    static_cast<std::uint8_t>((1u << static_cast<std::uint8_t>(AmbienceTrack::Count)) - 1u);

std::string statsKey(GameId id) {
    std::ostringstream oss;
    oss << "stats/proc_" << std::setw(2) << std::setfill('0')
        << static_cast<unsigned>(id);
    return oss.str();
}

std::int64_t readInt(const JsonValue::Object& obj, const char* key, std::int64_t fallback) noexcept {
    const auto it = obj.find(key);
    if (it == obj.end()) return fallback;
    if (const auto* v = it->second.getIf<std::int64_t>()) return *v;
    if (const auto* d = it->second.getIf<double>()) return static_cast<std::int64_t>(*d);
    return fallback;
}

bool readBool(const JsonValue::Object& obj, const char* key, bool fallback) noexcept {
    const auto it = obj.find(key);
    if (it == obj.end()) return fallback;
    if (const auto* v = it->second.getIf<bool>()) return *v;
    return fallback;
}

float readFloat(const JsonValue::Object& obj, const char* key, float fallback) noexcept {
    const auto it = obj.find(key);
    if (it == obj.end()) return fallback;
    if (const auto* d = it->second.getIf<double>()) return static_cast<float>(*d);
    if (const auto* i = it->second.getIf<std::int64_t>()) return static_cast<float>(*i);
    return fallback;
}

template <class EnumT>
EnumT clampEnum(std::int64_t raw, EnumT count, EnumT fallback) noexcept {
    const auto limit = static_cast<std::int64_t>(count);
    if (raw < 0 || raw >= limit) return fallback;
    return static_cast<EnumT>(raw);
}

std::uint8_t normalizedAmbienceMask(const Preferences& p) noexcept {
    const auto masked = static_cast<std::uint8_t>(p.ambienceMask & kValidAmbienceMask);
    if (masked != 0u) return masked;
    return p.ambienceEnabled ? static_cast<std::uint8_t>(1u) : static_cast<std::uint8_t>(0u);
}

std::uint8_t readAmbienceMask(const JsonValue::Object& obj) noexcept {
    if (obj.find("ambienceMask") != obj.end()) {
        const auto raw = std::clamp<std::int64_t>(readInt(obj, "ambienceMask", 0), 0, kValidAmbienceMask);
        return static_cast<std::uint8_t>(raw);
    }
    return readBool(obj, "ambienceEnabled", false) ? static_cast<std::uint8_t>(1u)
                                                   : static_cast<std::uint8_t>(0u);
}

JsonValue prefsToJson(const Preferences& p) {
    JsonValue::Object obj;
    const std::uint8_t mask = normalizedAmbienceMask(p);
    obj["lastGame"] = static_cast<std::int64_t>(p.lastGame);
    obj["backStyle"] = static_cast<std::int64_t>(p.backStyle);
    obj["faceStyle"] = static_cast<std::int64_t>(p.faceStyle);
    obj["feltStyle"] = static_cast<std::int64_t>(p.feltStyle);
    obj["guidedMode"] = p.guidedMode;
    obj["reducedMotion"] = p.reducedMotion;
    obj["ambienceMask"] = static_cast<std::int64_t>(mask);
    obj["ambienceEnabled"] = (mask != 0u);
    obj["masterVolume"] = static_cast<double>(p.masterVolume);
    obj["sfxVolume"] = static_cast<double>(p.sfxVolume);
    obj["ambienceVolume"] = static_cast<double>(p.ambienceVolume);
    return JsonValue(std::move(obj));
}

Preferences jsonToPrefs(const JsonValue::Object& obj) {
    Preferences p{};
    p.lastGame = clampEnum(readInt(obj, "lastGame", 0), GameId::Count, p.lastGame);
    p.backStyle = clampEnum(readInt(obj, "backStyle", 0), BackStyle::Count, p.backStyle);
    p.faceStyle = clampEnum(readInt(obj, "faceStyle", 0), FaceStyle::Count, p.faceStyle);
    p.feltStyle = clampEnum(readInt(obj, "feltStyle", 0), FeltStyle::Count, p.feltStyle);
    p.guidedMode = readBool(obj, "guidedMode", p.guidedMode);
    p.reducedMotion = readBool(obj, "reducedMotion", p.reducedMotion);
    p.ambienceMask = readAmbienceMask(obj);
    p.ambienceEnabled = (p.ambienceMask != 0u);
    p.masterVolume = std::clamp(readFloat(obj, "masterVolume", p.masterVolume), 0.0f, 1.5f);
    p.sfxVolume = std::clamp(readFloat(obj, "sfxVolume", p.sfxVolume), 0.0f, 1.5f);
    p.ambienceVolume = std::clamp(readFloat(obj, "ambienceVolume", p.ambienceVolume), 0.0f, 1.5f);
    return p;
}

JsonValue statsToJson(const GameStats& s) {
    JsonValue::Object obj;
    obj["played"] = static_cast<std::int64_t>(s.played);
    obj["won"] = static_cast<std::int64_t>(s.won);
    obj["bestMoves"] = static_cast<std::int64_t>(s.bestMoves);
    obj["bestScore"] = static_cast<std::int64_t>(s.bestScore);
    obj["totalSeconds"] = static_cast<std::int64_t>(s.totalSeconds);
    obj["currentStreak"] = static_cast<std::int64_t>(s.currentStreak);
    obj["bestStreak"] = static_cast<std::int64_t>(s.bestStreak);
    return JsonValue(std::move(obj));
}

GameStats jsonToStats(const JsonValue::Object& obj) {
    GameStats s{};
    s.played = static_cast<std::uint32_t>(std::max<std::int64_t>(0, readInt(obj, "played", 0)));
    s.won = static_cast<std::uint32_t>(std::max<std::int64_t>(0, readInt(obj, "won", 0)));
    s.bestMoves = static_cast<std::uint32_t>(std::max<std::int64_t>(0, readInt(obj, "bestMoves", 0)));
    s.bestScore = static_cast<std::int32_t>(readInt(obj, "bestScore", 0));
    s.totalSeconds = static_cast<std::uint64_t>(std::max<std::int64_t>(0, readInt(obj, "totalSeconds", 0)));
    s.currentStreak = static_cast<std::uint32_t>(std::max<std::int64_t>(0, readInt(obj, "currentStreak", 0)));
    s.bestStreak = static_cast<std::uint32_t>(std::max<std::int64_t>(0, readInt(obj, "bestStreak", 0)));
    return s;
}

void updateBestMoves(GameStats& s, int moves) noexcept {
    if (moves <= 0) return;
    const auto uMoves = static_cast<std::uint32_t>(moves);
    if (s.bestMoves == 0u || uMoves < s.bestMoves) {
        s.bestMoves = uMoves;
    }
}

void applyCompletionToStats(GameStats& s, bool won, int moves, int score,
                            std::uint64_t elapsedSec) noexcept {
    ++s.played;
    s.totalSeconds += elapsedSec;
    if (won) {
        ++s.won;
        ++s.currentStreak;
        s.bestStreak = std::max(s.bestStreak, s.currentStreak);
        updateBestMoves(s, moves);
        if (s.won == 1u || score > s.bestScore) s.bestScore = score;
        return;
    }
    s.currentStreak = 0u;
    if (s.played == 1u || score > s.bestScore) s.bestScore = score;
}

} // namespace

ComplianceLedger::ComplianceLedger(std::filesystem::path walPath) {
    if (walPath.empty()) return;
    std::error_code ec;
    const auto parent = walPath.parent_path();
    if (!parent.empty()) {
        std::filesystem::create_directories(parent, ec);
    }
    if (ec) return;
    try {
        store_ = std::make_unique<nuski::store::Store>(std::move(walPath));
    } catch (...) {
        store_.reset();
    }
}

Preferences ComplianceLedger::loadPreferences() const {
    if (!store_) return {};
    try {
        const auto doc = store_->snapshot().getJson(kPrefsKey);
        if (doc) {
            if (const auto* obj = doc->getIf<JsonValue::Object>()) {
                return jsonToPrefs(*obj);
            }
        }
    } catch (...) {
    }
    return {};
}

void ComplianceLedger::savePreferences(const Preferences& prefs) {
    if (!store_) return;
    try {
        nuski::store::Transaction tx;
        tx.putJson(kPrefsKey, prefsToJson(prefs));
        store_->commit(tx);
    } catch (...) {
    }
}

GameStats ComplianceLedger::loadStats(GameId id) const {
    if (!store_) return {};
    try {
        const auto doc = store_->snapshot().getJson(statsKey(id));
        if (doc) {
            if (const auto* obj = doc->getIf<JsonValue::Object>()) {
                return jsonToStats(*obj);
            }
        }
    } catch (...) {
    }
    return {};
}

void ComplianceLedger::recordCompletion(GameId id, bool won, int moves, int score,
                                        std::uint64_t elapsedSec) {
    if (!store_) return;
    GameStats s = loadStats(id);
    applyCompletionToStats(s, won, moves, score, elapsedSec);
    try {
        nuski::store::Transaction tx;
        tx.putJson(statsKey(id), statsToJson(s));
        store_->commit(tx);
    } catch (...) {
    }
}

void ComplianceLedger::checkpoint() {
    if (!store_) return;
    try {
        store_->checkpoint();
    } catch (...) {
    }
}

std::filesystem::path ComplianceLedger::defaultWalPath() {
    if (const char* xdg = std::getenv("XDG_DATA_HOME"); xdg && xdg[0] != '\0') {
        return std::filesystem::path(xdg) / "boringcards98" / "compliance.wal";
    }
    const auto home = nuski::core::StandardPaths::homeDir();
    if (!home.empty()) {
        return home / ".local" / "share" / "boringcards98" / "compliance.wal";
    }
    std::error_code ec;
    return std::filesystem::temp_directory_path(ec) / "boringcards98" / "compliance.wal";
}

} // namespace bc98
