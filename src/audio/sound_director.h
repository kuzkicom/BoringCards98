// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include "bc98/audio_cues.h"
#include "bc98/desktops.h"
#include "bc98/game.h"

#include <nuski/audio/audio.h>

#include <array>
#include <cstdint>
#include <filesystem>
#include <span>

namespace bc98 {

class SoundDirector {
public:
    explicit SoundDirector(const std::filesystem::path& audioDir = {});
    ~SoundDirector();

    SoundDirector(const SoundDirector&) = delete;
    SoundDirector& operator=(const SoundDirector&) = delete;

    bool loadAssets(const std::filesystem::path& audioDir);
    std::size_t loadedClipCount() const noexcept { return loadedCount_; }

    void onEvents(std::span<const GameEvent> events);
    void setDesktop(DesktopStyle style) noexcept { desktop_=style; }
    void playUiClick();
    void playNotice();
    void playBossKeyToggle(bool enteringBossMode);
    void playCascadeBounce(float normX);

    void setMasterVolume(float gain);
    void setSfxVolume(float gain);
    void setAmbienceVolume(float gain);
    void setAmbienceEnabled(bool enabled);
    void setAmbienceTrackEnabled(AmbienceTrack track, bool enabled);
    void setAmbienceMask(std::uint8_t mask);
    void setMuted(bool muted);

    float masterVolume() const noexcept { return masterVol_; }
    float sfxVolume() const noexcept { return sfxVol_; }
    float ambienceVolume() const noexcept { return ambienceVol_; }
    bool ambienceEnabled() const noexcept { return ambienceMask_ != 0u; }
    bool isAmbienceTrackEnabled(AmbienceTrack track) const noexcept {
        return (ambienceMask_ & (1u << static_cast<std::uint8_t>(track))) != 0u;
    }
    std::uint8_t ambienceMask() const noexcept { return ambienceMask_; }
    bool muted() const noexcept { return muted_; }

    nuski::audio::AudioEngine& engine() noexcept { return engine_; }

private:
    void syncAmbienceLoops();
    float nextJitterPitch(float basePitch, float spread);

    DesktopStyle desktop_{};
    std::array<nuski::audio::ClipId,desktops.size()> clicks_{}, notices_{};
    nuski::audio::AudioEngine engine_;
    std::array<nuski::audio::ClipId, static_cast<std::size_t>(SoundCue::Count)> clips_{};
    std::size_t loadedCount_{0};
    std::array<nuski::audio::VoiceId, static_cast<std::size_t>(AmbienceTrack::Count)> ambienceVoices_{};
    float masterVol_{0.85f};
    float sfxVol_{0.90f};
    float ambienceVol_{0.28f};
    std::uint8_t ambienceMask_{0u};
    bool muted_{false};
    bool bossMuted_{false};
    std::uint32_t roundRobin_{0};
    std::uint32_t foundationStreak_{0};
    std::uint64_t bounceCounter_{0};
    Rng rng_{0xB04198u};
};

} // namespace bc98
