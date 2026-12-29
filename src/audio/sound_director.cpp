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
constexpr std::size_t kAmbienceCount = static_cast<std::size_t>(AmbienceTrack::Count);
constexpr std::uint8_t kValidAmbienceMask =
    static_cast<std::uint8_t>((1u << kAmbienceCount) - 1u);

constexpr std::array<float, 6> kPentatonicRatios{
    1.0000f, 1.1225f, 1.2599f, 1.4983f, 1.6818f, 2.0000f,
};

// Balanced per-track gains so layering multiple tracks simultaneously never clips.
constexpr std::array<float, kAmbienceCount> kAmbienceTrackGains{
    0.55f, // QuietHvac
    0.38f, // FluorescentBuzz
    0.42f, // OfficeFly
    0.32f, // Mosquito
    0.48f, // WaterCooler
    0.45f, // CallCenter
};

constexpr std::array<float, kAmbienceCount> kAmbienceTrackPans{
    0.00f,  // QuietHvac
    0.00f,  // FluorescentBuzz
    0.18f,  // OfficeFly
    -0.22f, // Mosquito
    -0.25f, // WaterCooler
    0.15f,  // CallCenter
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

void syncSingleTrackVoice(AudioEngine& engine, const ClipArray& clips,
                          std::size_t trackIdx, bool enabled,
                          nuski::audio::VoiceId& voiceSlot) noexcept {
    if (!enabled) {
        if (voiceSlot != kInvalidVoiceId) {
            (void)engine.stopVoice(voiceSlot);
            voiceSlot = kInvalidVoiceId;
        }
        return;
    }
    if (voiceSlot != kInvalidVoiceId) return;
    const auto track = static_cast<AmbienceTrack>(trackIdx);
    const ClipId id = clips[cueIndex(ambienceTrackToCue(track))];
    if (id == kInvalidClipId) return;
    PlayOptions opts{};
    opts.bus = AudioBus::Ambience;
    opts.gain = kAmbienceTrackGains[trackIdx];
    opts.pan = kAmbienceTrackPans[trackIdx];
    opts.loop = true;
    opts.priority = 240u;
    voiceSlot = engine.play(id, opts);
}

// Short, non-musical key switch and case resonance transients. Synthesize once,
// with a different material and spring return time for each desktop.
nuski::audio::AudioClip switchSound(unsigned style, bool notice) {
    constexpr float modes[]{1160,1740,1260,890,730,525,1420,1030,615,970};
    nuski::audio::AudioClip clip;
    const float hz=modes[style]*(notice ? .78f : 1.f);
    const float decay=notice ? 26.f+style*1.7f : 113.f+style*5.f;
    const auto frames=static_cast<unsigned>(clip.sampleRate*(notice ? .29f : .085f));
    clip.samples.resize(2*frames);
    Rng noise(56+style);
    float last=0;
    for (unsigned i=0; i<frames; ++i) {
        const float t=static_cast<float>(i)/clip.sampleRate;
        const float u=std::max(0.f,t-(notice ? .071f : .012f+.0011f*style));
        const float grit=noise.uniform(2001)*.001f-1.f;
        const float transient=(grit-last)*(.17f*std::exp(-450*t)+(u>0 ? .09f*std::exp(-370*u) : 0.f));
        const float w=6.2831853f*hz;
        const auto shell=[&](float a) {
            return (.18f*std::sin(a*w)+.085f*std::sin(a*w*2.57f))*std::exp(-decay*a);
        };
        clip.samples[2*i]=clip.samples[2*i+1]=transient+shell(t)+.5f*shell(u);
        last=grit;
    }
    return clip;
}

} // namespace

SoundDirector::SoundDirector(const std::filesystem::path& audioDir)
    : engine_(makeEngineOptions()) {
    clips_.fill(kInvalidClipId);
    ambienceVoices_.fill(kInvalidVoiceId);
    for (unsigned i=0;i<desktops.size();++i) {
        clicks_[i]=engine_.registerClip(switchSound(i,false));
        notices_[i]=engine_.registerClip(switchSound(i,true));
    }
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
    for (auto& voice : ambienceVoices_) {
        if (voice != kInvalidVoiceId) {
            (void)engine_.stopVoice(voice);
            voice = kInvalidVoiceId;
        }
    }
    loadedCount_ = 0;
    clips_.fill(kInvalidClipId);
    for (std::size_t i = 0; i < kSoundCueFiles.size(); ++i) {
        const ClipId id = engine_.loadClip(audioDir / kSoundCueFiles[i]);
        clips_[i] = id;
        if (id != kInvalidClipId) {
            ++loadedCount_;
        }
    }
    syncAmbienceLoops();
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
        if (ev.kind == GameEventKind::Victory && desktop_ != DesktopStyle::Win98) {
            playNotice();
            continue;
        }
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

void SoundDirector::playNotice() {
    (void)engine_.play(notices_[static_cast<unsigned>(desktop_)],makePlayOpts(AudioBus::Ui,.85f,0,1));
}

void SoundDirector::playUiClick() {
    if (desktop_ != DesktopStyle::Win98) {
        (void)engine_.play(clicks_[static_cast<unsigned>(desktop_)],makePlayOpts(AudioBus::Ui,.85f,0,1));
        return;
    }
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
    if (!enabled) {
        setAmbienceMask(0u);
        return;
    }
    if (ambienceMask_ == 0u) {
        setAmbienceMask(1u);
        return;
    }
    syncAmbienceLoops();
}

void SoundDirector::setAmbienceTrackEnabled(AmbienceTrack track, bool enabled) {
    const auto idx = static_cast<std::size_t>(track);
    if (idx >= kAmbienceCount) return;
    const auto bit = static_cast<std::uint8_t>(1u << idx);
    if (enabled) {
        ambienceMask_ = static_cast<std::uint8_t>(ambienceMask_ | bit);
    } else {
        ambienceMask_ = static_cast<std::uint8_t>(ambienceMask_ & static_cast<std::uint8_t>(~bit));
    }
    syncAmbienceLoops();
}

void SoundDirector::setAmbienceMask(std::uint8_t mask) {
    ambienceMask_ = static_cast<std::uint8_t>(mask & kValidAmbienceMask);
    syncAmbienceLoops();
}

void SoundDirector::setMuted(bool muted) {
    muted_ = muted;
    engine_.setBusMuted(AudioBus::Master, muted_ || bossMuted_);
}

void SoundDirector::syncAmbienceLoops() {
    for (std::size_t i = 0; i < kAmbienceCount; ++i) {
        const bool want = (ambienceMask_ & (1u << i)) != 0u;
        syncSingleTrackVoice(engine_, clips_, i, want, ambienceVoices_[i]);
    }
}

} // namespace bc98
