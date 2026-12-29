// SPDX-License-Identifier: GPL-3.0-only
#include "persist/ledger.h"

#include "bc98/audio_cues.h"

#include <nuski/core/fs.h>
#include <nuski/core/json.h>

#include <algorithm>
#include <chrono>
#include <ctime>
#include <limits>
#include <bit>
#include <cstdlib>
#include <iomanip>
#include <sstream>
#include <system_error>

namespace bc98 {
namespace {

using nuski::core::JsonValue;

constexpr const char* kPrefsKey = "prefs/main";
constexpr std::uint32_t kCurrentPrefsVersion = 3u;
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
    obj["prefsVersion"] = static_cast<std::int64_t>(kCurrentPrefsVersion);
    obj["lastGame"] = static_cast<std::int64_t>(p.lastGame);
    obj["backStyle"] = static_cast<std::int64_t>(p.backStyle);
    obj["faceStyle"] = static_cast<std::int64_t>(p.faceStyle);
    obj["feltStyle"] = static_cast<std::int64_t>(p.feltStyle);
    obj["cursorStyle"] = static_cast<std::int64_t>(p.cursorStyle);
    obj["desktopStyle"] = static_cast<std::int64_t>(p.desktopStyle);
    obj["matchDesktop"] = p.matchDesktop;
    obj["darkMode"] = p.darkMode;
    const auto list = [](const std::vector<GameId>& games) {
        JsonValue::Array a;
        for (GameId id : games) a.emplace_back(static_cast<int>(id));
        return a;
    };
    obj["favorites"] = list(p.favorites);
    obj["recent"] = list(p.recent);
    obj["guidedMode"] = p.guidedMode;
    obj["reducedMotion"] = p.reducedMotion;
    obj["muted"] = p.muted;
    obj["ambienceMask"] = static_cast<std::int64_t>(mask);
    obj["ambienceEnabled"] = (mask != 0u);
    obj["masterVolume"] = static_cast<double>(p.masterVolume);
    obj["sfxVolume"] = static_cast<double>(p.sfxVolume);
    obj["ambienceVolume"] = static_cast<double>(p.ambienceVolume);
    return JsonValue(std::move(obj));
}

Preferences jsonToPrefs(const JsonValue::Object& obj) {
    Preferences p{};
    const auto storedVersion =
        static_cast<std::uint32_t>(std::max<std::int64_t>(0, readInt(obj, "prefsVersion", 0)));
    p.lastGame = clampEnum(readInt(obj, "lastGame", 0), GameId::Count, p.lastGame);
    p.cursorStyle = clampEnum(readInt(obj, "cursorStyle", 0), CursorStyle::Count, p.cursorStyle);
    p.desktopStyle = clampEnum(readInt(obj, "desktopStyle", 0), DesktopStyle::Count, p.desktopStyle);
    p.matchDesktop = readBool(obj, "matchDesktop", p.matchDesktop);
    p.darkMode = readBool(obj, "darkMode", p.darkMode);
    const auto list = [&](const char* key, std::vector<GameId>& games) {
        auto it = obj.find(key);
        if (it == obj.end()) return;
        if (const auto* ids = it->second.getIf<JsonValue::Array>()) {
            for (const auto& value : *ids) {
                const auto* n = value.getIf<std::int64_t>();
                if (!n || *n < 0 || *n >= static_cast<int>(GameId::Count)) continue;
                auto id = static_cast<GameId>(*n);
                if (std::find(games.begin(),games.end(),id) == games.end()) games.push_back(id);
            }
        }
    };
    list("favorites",p.favorites);
    list("recent",p.recent);
    p.guidedMode = readBool(obj, "guidedMode", p.guidedMode);
    p.reducedMotion = readBool(obj, "reducedMotion", p.reducedMotion);
    p.muted = readBool(obj, "muted", p.muted);
    p.ambienceMask = readAmbienceMask(obj);
    p.ambienceEnabled = (p.ambienceMask != 0u);
    p.masterVolume = std::clamp(readFloat(obj, "masterVolume", p.masterVolume), 0.0f, 1.5f);
    p.sfxVolume = std::clamp(readFloat(obj, "sfxVolume", p.sfxVolume), 0.0f, 1.5f);
    p.ambienceVolume = std::clamp(readFloat(obj, "ambienceVolume", p.ambienceVolume), 0.0f, 1.5f);

    if (storedVersion < kCurrentPrefsVersion) {
        p.backStyle = BackStyle::PlainWhite;
        p.faceStyle = FaceStyle::StandardClassic;
        p.feltStyle = FeltStyle::ClassicGreenBaize;
    } else {
        p.backStyle = clampEnum(readInt(obj, "backStyle", 0), BackStyle::Count, p.backStyle);
        p.faceStyle = clampEnum(readInt(obj, "faceStyle", 0), FaceStyle::Count, p.faceStyle);
        p.feltStyle = clampEnum(readInt(obj, "feltStyle", 0), FeltStyle::Count, p.feltStyle);
    }
    p.prefsVersion = kCurrentPrefsVersion;
    return p;
}

JsonValue statsToJson(const GameStats& s) {
    JsonValue::Object obj;
    obj["played"] = static_cast<std::int64_t>(s.played);
    obj["won"] = static_cast<std::int64_t>(s.won);
    obj["bestTimeMs"] = static_cast<std::int64_t>(s.bestTimeMs);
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
    s.bestTimeMs = std::max<std::int64_t>(0, readInt(obj,"bestTimeMs",0));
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
        const auto ms = std::max<std::uint64_t>(1,elapsedSec*1000);
        if (!s.bestTimeMs || ms < s.bestTimeMs) s.bestTimeMs = ms;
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

// Compact, versioned command stream. A 500-move deal is about 4 KB. No
// platform structs, animation clocks, view coordinates or pointers go on disk.
namespace bc98 {
namespace {
using I64 = std::int64_t;
using J = nuski::core::JsonValue;
using Batch = nuski::store::Transaction;
std::string slotKey(GameId game) {
    return "unfinished/" + std::to_string(static_cast<unsigned>(game));
}
void append32(std::string& data, std::uint32_t n) {
    for (unsigned i=0;i<4;++i) data.push_back(static_cast<char>(n>>(8*i)));
}
std::uint32_t unpack32(std::string_view data) {
    std::uint32_t n{};
    for (unsigned i=0;i<4;++i) n |= std::uint32_t(static_cast<unsigned char>(data[i]))<<(8*i);
    return n;
}

std::uint32_t signatureOf(const GameState& s) {
    // Detect a changed rules implementation even if all old moves remain legal.
    std::string buf;
    for (int n : {s.moves,s.score,s.bankroll,s.currentBet,s.roundNumber,s.activeSeat,
                  s.internalPhase,s.internalAux,int(s.aiTurnPending),int(s.outcome),int(s.trumpSuit),int(s.hasTrump),
                  s.cribbage.playerScore,s.cribbage.aiScore,s.cribbage.runningCount}) append32(buf,n);
    for (const auto& a : {s.seatScores,s.seatBids,s.seatTricks}) for (auto n : a) append32(buf,n);
    for (int n : s.extra) append32(buf,n);
    append32(buf,s.rng.state);
    append32(buf,s.rng.state>>32);
    for (auto v : s.selected) buf.push_back(static_cast<char>(v));
    for (const auto& pile : s.piles) {
        append32(buf,pile.cards.size());
        for (auto card : pile.cards) {
            buf.push_back(static_cast<char>(card.raw));
            buf.push_back(static_cast<char>(card.serial));
        }
    }
    return nuski::store::crc32c(buf);
}

std::string encode(const std::vector<Turn>& turns) {
    std::string bytes{"BC98\1",5};
    for (const auto& t : turns) {
        bytes.push_back(static_cast<char>(t.kind));
        if (t.kind != Turn::Kind::Play) continue;
        bytes.push_back(static_cast<char>(t.move.kind));
        for (int n : {t.move.srcPile,t.move.cardIndex,t.move.dstPile}) bytes.push_back(static_cast<char>(n+1));
        append32(bytes,t.move.actionCode);
    }
    append32(bytes,nuski::store::crc32c(bytes));
    return bytes;
}

bool decode(std::string_view bytes, DealRecord& record) {
    if (bytes.size()<9 || !bytes.starts_with("BC98\1") ||
        unpack32(bytes.substr(bytes.size()-4)) != nuski::store::crc32c(bytes.substr(0,bytes.size()-4))) return false;
    bytes.remove_prefix(5);
    bytes.remove_suffix(4);
    std::vector<Turn> commands;
    while (!bytes.empty()) {
        Turn turn{static_cast<Turn::Kind>(bytes.front())};
        bytes.remove_prefix(1);
        if (turn.kind>Turn::Kind::Redo) return false;
        if (turn.kind == Turn::Kind::Play) {
            if (bytes.size()<8) return false;
            auto index = [&](int i) { return static_cast<unsigned char>(bytes[i])-1; };
            turn.move = {static_cast<Move::Kind>(bytes[0]),index(1),index(2),index(3),
                         std::bit_cast<std::int32_t>(unpack32(bytes.substr(4)))};
            if (turn.move.kind>Move::Kind::SelectCard) return false;
            bytes.remove_prefix(8);
        }
        commands.push_back(turn);
    }
    record.turns = std::move(commands);
    return true;
}

J metadata(const DealRecord& d) {
    return J::Object{{"version",1},{"game",int(d.game)},{"seed",I64(d.seed)},{"moves",d.moves},
        {"score",d.score},{"outcome",int(d.outcome)},{"elapsedMs",d.elapsedMs},{"updated",d.updated},
        {"counted",d.counted},{"signature",I64(d.signature)}};
}
std::optional<DealRecord> parseRecord(const J& value, const std::string& key) {
    const auto* obj=value.getIf<J::Object>();
    if (!obj) return {};
    const auto number = [&](const char* name) {
        const auto it=obj->find(name);
        const auto* n=it==obj->end()?nullptr:it->second.getIf<I64>();
        return n ? *n : std::numeric_limits<I64>::min();
    };
    const auto game=number("game"),seed=number("seed"),outcome=number("outcome"),sig=number("signature");
    if (number("version")!=1 || game<0 || game>=int(GameId::Count) || seed<1 || seed>UINT32_MAX ||
        outcome<0 || outcome>int(GameOutcome::Draw) || sig<0 || sig>UINT32_MAX ||
        number("moves")<0 || number("moves")>INT32_MAX || number("elapsedMs")<0 ||
        number("score")<INT32_MIN || number("score")>INT32_MAX || number("updated")<0) return {};
    return DealRecord{GameId(game),std::uint32_t(seed),int(number("moves")),int(number("score")),
        GameOutcome(outcome),number("elapsedMs"),number("updated"),readBool(*obj,"counted",false),key,{},std::uint32_t(sig)};
}
} // namespace

DealRecord DealRecord::capture(const CardEngine& engine, double seconds, bool counted) {
    const auto& s = engine.state();
    return {s.id,s.seed,s.moves,s.score,s.outcome,static_cast<I64>(std::max(0.,seconds)*1000+.5),
        static_cast<I64>(std::time(nullptr)),counted,{},engine.journal(),signatureOf(s)};
}

bool DealRecord::restore(CardEngine& target) const {
    CardEngine trial;
    if (!trial.restore(game,seed,turns)) return false;
    const auto& s=trial.state();
    if (s.moves!=moves || s.score!=score || s.outcome!=outcome || signatureOf(s)!=signature) return false;
    target=std::move(trial);
    return true;
}

std::string localDate(std::int64_t timestamp) {
    const std::time_t now=timestamp ? static_cast<std::time_t>(timestamp) : std::time(nullptr);
    const auto* tm=std::localtime(&now);
    char buf[32]{};
    if (tm) std::strftime(buf,sizeof(buf),"%Y-%m-%d",tm);
    return buf;
}

std::uint32_t dailySeed(GameId game, int year, int month, int day) {
    Rng rng(std::uint64_t(year*10000 + month*100 + day)*64 + static_cast<unsigned>(game));
    return 1 + rng.uniform(32000);
}

std::string resultName(GameOutcome result) {
    switch (result) {
    case GameOutcome::Won: return "Won";
    case GameOutcome::Lost: return "Lost";
    case GameOutcome::Draw: return "Draw";
    default: return "In progress";
    }
}

bool ComplianceLedger::hasSlot(GameId id) const {
    return store_ && store_->snapshot().get(slotKey(id)).has_value();
}
std::optional<DealRecord> ComplianceLedger::unfinished(GameId id) const {
    if (!store_) return {};
    try {
        auto snap=store_->snapshot();
        const auto key=slotKey(id);
        auto meta=snap.getJson(key);
        auto tape=snap.get("tape/"+key);
        if (meta && tape) {
            auto record=parseRecord(*meta,key);
            if (record && record->game==id && record->outcome==GameOutcome::InProgress && decode(*tape,*record))
                return record;
        }
    } catch (...) {}
    return {};
}
bool ComplianceLedger::preserveUnreadable(GameId id) {
    if (!store_) return false;
    try {
        const auto snap=store_->snapshot();
        const auto key=slotKey(id);
        Batch tx;
        const auto dest="recovery/"+std::to_string(std::time(nullptr))+"/";
        for (const auto& k : {key,"tape/"+key}) {
            if (auto raw=snap.get(k)) tx.put(dest+k,*raw).erase(k);
        }
        store_->commit(tx);
        return true;
    } catch (...) { return false; }
}

bool ComplianceLedger::saveDeal(const DealRecord& d) {
    if (!store_ || d.game>=GameId::Count || d.seed==0) return false;
    try {
        Batch tx;
        auto slot=slotKey(d.game);
        if (d.outcome==GameOutcome::InProgress) {
            tx.putJson(slot,metadata(d)).put("tape/"+slot,encode(d.turns));
        } else {
            tx.erase(slot).erase("tape/"+slot);
            if (!d.counted) {
                auto stats=loadStats(d.game);
                const bool won=d.outcome==GameOutcome::Won;
                const auto previous=stats.bestTimeMs;
                applyCompletionToStats(stats,won,d.moves,d.score,d.elapsedMs/1000);
                if (won) {
                    const auto ms=static_cast<std::uint64_t>(std::max<I64>(1,d.elapsedMs));
                    stats.bestTimeMs=previous ? std::min(previous,ms) : ms;
                }
                const auto key="results/"+std::to_string(d.updated)+"-"+std::to_string(int(d.game))+"-"+std::to_string(stats.played);
                tx.putJson(key,metadata(d)).put("tape/"+key,encode(d.turns)).putJson(statsKey(d.game),statsToJson(stats));
            }
        }
        store_->commit(tx);
        return true;
    } catch (...) { return false; }
}

std::vector<DealRecord> ComplianceLedger::results() const {
    std::vector<DealRecord> rows;
    if (store_) try {
        for (const auto& [key,value] : store_->snapshot().jsonPrefix("results/")) {
            if (auto record=parseRecord(value,key)) rows.push_back(std::move(*record));
        }
        std::reverse(rows.begin(),rows.end());
    } catch (...) {}
    return rows;
}
bool ComplianceLedger::loadReplay(DealRecord& record) const {
    if (!store_ || !record.key.starts_with("results/")) return false;
    auto tape=store_->snapshot().get("tape/"+record.key);
    return tape && decode(*tape,record);
}
} // namespace bc98
