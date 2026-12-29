// SPDX-License-Identifier: GPL-3.0-only
#include "audio/sound_director.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace bc98 {
namespace {

using nuski::audio::AudioBus;
using nuski::audio::AudioEngine;
using nuski::audio::AudioEngineOptions;
using nuski::audio::ClipId;
using nuski::audio::PlayOptions;
using nuski::audio::kInvalidClipId;
using nuski::audio::kInvalidVoiceId;

using ClipArray = std::array<ClipId, static_cast<std::size_t>(SoundCue::Count)>;

constexpr std::uint32_t kDealStaggerFrames = 1800u;
constexpr std::uint32_t kMaxDealStaggerCards = 16u;
constexpr std::uint32_t kSlideToPlaceDelayFrames = 2400u;
constexpr std::array<float, 6> kPentatonicRatios{
    1.0000f, 1.1225f, 1.2599f, 1.4983f, 1.6818f, 2.0000f,
};

struct SimpleCueSpec {
    GameEventKind kind;
    SoundCue cue;
    AudioBus bus;
    float gain;
    float basePitch;
    float jitter;
    std::uint8_t priority;
    bool usePan;
    bool resetStreak;
};

constexpr std::array<SimpleCueSpec, 9> kSimpleCueTable{{
    {GameEventKind::Shuffled, SoundCue::CardShuffle, AudioBus::Sfx, 0.84f, 1.0f, 0.025f, 150u, false, true},
    {GameEventKind::CardFlipped, SoundCue::CardFlip, AudioBus::Sfx, 0.78f, 1.0f, 0.035f, 128u, true, false},
    {GameEventKind::InvalidAction, SoundCue::InvalidThud, AudioBus::Sfx, 0.84f, 1.0f, 0.035f, 170u, true, true},
    {GameEventKind::Defeat, SoundCue::InvalidThud, AudioBus::Sfx, 0.84f, 0.90f, 0.035f, 170u, false, true},
    {GameEventKind::HintShown, SoundCue::HintChime, AudioBus::Ui, 0.80f, 1.0f, 0.025f, 160u, true, false},
    {GameEventKind::Victory, SoundCue::VictoryElevator, AudioBus::Sfx, 0.92f, 1.0f, 0.0f, 230u, false, false},
    {GameEventKind::StampApproved, SoundCue::VictoryElevator, AudioBus::Sfx, 0.92f, 1.0f, 0.0f, 230u, false, false},
    {GameEventKind::PhaseChanged, SoundCue::UndoPaper, AudioBus::Sfx, 0.78f, 1.0f, 0.035f, 128u, true, true},
    {GameEventKind::PegMoved, SoundCue::UiClick, AudioBus::Ui, 0.76f, 1.05f, 0.035f, 160u, true, false},
}};

AudioEngineOptions makeEngineOptions() {
    AudioEngineOptions opts{};
    opts.appName = "BoringCards98";
    opts.streamName = "CardTableAudio";
    opts.autoStart = true;
    return opts;
}

float panForNormX(float normX) noexcept {
    return std::clamp((normX - 0.5f) * 1.2f, -0.6f, 0.6f);
}

constexpr std::size_t cueIndex(SoundCue cue) noexcept {
    return static_cast<std::size_t>(cue);
}

void triggerCue(AudioEngine& engine, const ClipArray& clips,
                SoundCue cue, const PlayOptions& opts) noexcept {
    const ClipId id = clips[cueIndex(cue)];
    if (id != kInvalidClipId) {
        (void)engine.play(id, opts);
    }
}

PlayOptions makePlayOpts(AudioBus bus, float gain, float pan, float pitch,
                         std::uint32_t delay = 0u, std::uint8_t priority = 128u) noexcept {
    PlayOptions opts{};
    opts.bus = bus;
    opts.gain = gain;
    opts.pan = pan;
    opts.pitch = pitch;
    opts.startDelayFrames = delay;
    opts.priority = priority;
    return opts;
}

const SimpleCueSpec* findSimpleSpec(GameEventKind kind) noexcept {
    for (const auto& spec : kSimpleCueTable) {
        if (spec.kind == kind) return &spec;
    }
    return nullptr;
}

void playCardMovedPair(AudioEngine& engine, const ClipArray& clips,
                       std::uint32_t& roundRobin, float pan,
                       float slidePitch, float placePitch) noexcept {
    const bool alt = (roundRobin++ & 1u) != 0u;
    const SoundCue slideCue = alt ? SoundCue::CardSlide2 : SoundCue::CardSlide1;
    const SoundCue placeCue = alt ? SoundCue::CardPlace2 : SoundCue::CardPlace1;
    triggerCue(engine, clips, slideCue, makePlayOpts(AudioBus::Sfx, 0.70f, pan, slidePitch));
    triggerCue(engine, clips, placeCue,
               makePlayOpts(AudioBus::Sfx, 0.82f, pan, placePitch, kSlideToPlaceDelayFrames));
}

} // namespace

SoundDirector::SoundDirector(const std::filesystem::path& audioDir)
    : engine_(makeEngineOptions()) {
    clips_.fill(kInvalidClipId);
    engine_.setBusGain(AudioBus::Master, masterVol_);
    engine_.setBusGain(AudioBus::Sfx, sfxVol_);
    engine_.setBusGain(AudioBus::Ui, sfxVol_);
    engine_.setBusGain(AudioBus::Ambience, ambienceVol_);
    engine_.setBusMuted(AudioBus::Master, false);
    if (!audioDir.empty()) {
        loadAssets(audioDir);
    }
}

SoundDirector::~SoundDirector() {
    engine_.stopAll();
    engine_.stop();
}

bool SoundDirector::loadAssets(const std::filesystem::path& audioDir) {
    loadedCount_ = 0;
    clips_.fill(kInvalidClipId);
    for (std::size_t i = 0; i < kSoundCueFiles.size(); ++i) {
        const ClipId id = engine_.loadClip(audioDir / kSoundCueFiles[i]);
        clips_[i] = id;
        if (id != kInvalidClipId) {
            ++loadedCount_;
        }
    }
    syncAmbienceLoop();
    return loadedCount_ == kSoundCueFiles.size();
}

float SoundDirector::nextJitterPitch(float basePitch, float spread) {
    if (spread <= 0.0f) return std::clamp(basePitch, 0.5f, 2.0f);
    const float unit = static_cast<float>(rng_.nextU32() & 0xFFFFu) / 32767.5f - 1.0f;
    return std::clamp(basePitch * (1.0f + unit * spread), 0.5f, 2.0f);
}

void SoundDirector::onEvents(std::span<const GameEvent> events) {
    std::uint32_t dealBurstIdx = 0u;
    for (const GameEvent& ev : events) {
        const float pan = panForNormX(ev.normX);
        if (const auto* spec = findSimpleSpec(ev.kind)) {
            if (spec->resetStreak) foundationStreak_ = 0u;
            const float p = nextJitterPitch(spec->basePitch, spec->jitter);
            const float effectivePan = spec->usePan ? pan : 0.0f;
            triggerCue(engine_, clips_, spec->cue,
                       makePlayOpts(spec->bus, spec->gain, effectivePan, p, 0u, spec->priority));
        } else if (ev.kind == GameEventKind::Dealt) {
            foundationStreak_ = 0u;
            const std::uint32_t delay = std::min(dealBurstIdx++, kMaxDealStaggerCards) * kDealStaggerFrames;
            triggerCue(engine_, clips_, SoundCue::CardDeal,
                       makePlayOpts(AudioBus::Sfx, 0.76f, pan, nextJitterPitch(1.0f, 0.035f), delay, 96u));
        } else if (ev.kind == GameEventKind::CardMoved) {
            playCardMovedPair(engine_, clips_, roundRobin_, pan,
                              nextJitterPitch(1.0f, 0.035f), nextJitterPitch(1.0f, 0.035f));
        } else if (ev.kind == GameEventKind::FoundationDeposit) {
            const std::size_t step = std::min<std::size_t>(foundationStreak_++, kPentatonicRatios.size() - 1u);
            triggerCue(engine_, clips_, SoundCue::FoundationStamp,
                       makePlayOpts(AudioBus::Sfx, 0.88f, pan,
                                    nextJitterPitch(kPentatonicRatios[step], 0.015f), 0u, 180u));
        }
    }
}

void SoundDirector::playUiClick() {
    triggerCue(engine_, clips_, SoundCue::UiClick,
               makePlayOpts(AudioBus::Ui, 0.72f, 0.0f, nextJitterPitch(1.0f, 0.025f), 0u, 160u));
}

void SoundDirector::playBossKeyToggle(bool enteringBossMode) {
    if (enteringBossMode) {
        if (!muted_) {
            triggerCue(engine_, clips_, SoundCue::BossKeyClack,
                       makePlayOpts(AudioBus::Ui, 0.90f, 0.0f, 1.0f, 0u, 200u));
        }
        bossMuted_ = true;
        engine_.setBusMuted(AudioBus::Master, true);
        return;
    }
    bossMuted_ = false;
    engine_.setBusMuted(AudioBus::Master, muted_);
    if (!muted_) {
        triggerCue(engine_, clips_, SoundCue::BossKeyClack,
                   makePlayOpts(AudioBus::Ui, 0.78f, 0.0f, 1.06f, 0u, 200u));
    }
}

void SoundDirector::playCascadeBounce(float normX) {
    ++bounceCounter_;
    if ((bounceCounter_ % 3u) != 1u) return;
    triggerCue(engine_, clips_, SoundCue::CascadeBounce,
               makePlayOpts(AudioBus::Sfx, 0.56f, panForNormX(normX),
                            nextJitterPitch(1.0f, 0.035f), 0u, 64u));
}

void SoundDirector::setMasterVolume(float gain) {
    masterVol_ = std::clamp(gain, 0.0f, 1.5f);
    engine_.setBusGain(AudioBus::Master, masterVol_);
}

void SoundDirector::setSfxVolume(float gain) {
    sfxVol_ = std::clamp(gain, 0.0f, 1.5f);
    engine_.setBusGain(AudioBus::Sfx, sfxVol_);
    engine_.setBusGain(AudioBus::Ui, sfxVol_);
}

void SoundDirector::setAmbienceVolume(float gain) {
    ambienceVol_ = std::clamp(gain, 0.0f, 1.5f);
    engine_.setBusGain(AudioBus::Ambience, ambienceVol_);
}

void SoundDirector::setAmbienceEnabled(bool enabled) {
    ambienceEnabled_ = enabled;
    syncAmbienceLoop();
}

void SoundDirector::setMuted(bool muted) {
    muted_ = muted;
    engine_.setBusMuted(AudioBus::Master, muted_ || bossMuted_);
}

void SoundDirector::syncAmbienceLoop() {
    if (!ambienceEnabled_) {
        if (ambienceVoice_ != kInvalidVoiceId) {
            engine_.stopVoice(ambienceVoice_);
            ambienceVoice_ = kInvalidVoiceId;
        }
        return;
    }
    if (ambienceVoice_ != kInvalidVoiceId) return;
    const ClipId id = clips_[cueIndex(SoundCue::OfficeAmbience)];
    if (id == kInvalidClipId) return;
    PlayOptions opts{};
    opts.bus = AudioBus::Ambience;
    opts.gain = 1.0f;
    opts.loop = true;
    opts.priority = 240u;
    ambienceVoice_ = engine_.play(id, opts);
}

} // namespace bc98
