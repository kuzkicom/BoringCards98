// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <array>
#include <cstdint>
#include <string_view>

namespace bc98 {

enum class SoundCue : std::uint8_t {
    CardSlide1 = 0,
    CardSlide2 = 1,
    CardPlace1 = 2,
    CardPlace2 = 3,
    CardFlip = 4,
    CardDeal = 5,
    CardShuffle = 6,
    FoundationStamp = 7,
    InvalidThud = 8,
    UndoPaper = 9,
    HintChime = 10,
    UiClick = 11,
    VictoryElevator = 12,
    CascadeBounce = 13,
    BossKeyClack = 14,
    OfficeAmbience = 15,
    AmbienceFluorescent = 16,
    AmbienceFly = 17,
    AmbienceMosquito = 18,
    AmbienceWaterCooler = 19,
    AmbienceCallCenter = 20,
    Count = 21,
};

enum class AmbienceTrack : std::uint8_t {
    QuietHvac = 0,
    FluorescentBuzz = 1,
    OfficeFly = 2,
    Mosquito = 3,
    WaterCooler = 4,
    CallCenter = 5,
    Count = 6,
};

inline constexpr std::array<std::string_view, static_cast<std::size_t>(SoundCue::Count)> kSoundCueFiles{
    "card_slide_1.wav",
    "card_slide_2.wav",
    "card_place_1.wav",
    "card_place_2.wav",
    "card_flip.wav",
    "card_deal.wav",
    "card_shuffle.wav",
    "foundation_stamp.wav",
    "invalid_thud.wav",
    "undo_paper.wav",
    "hint_chime.wav",
    "ui_click.wav",
    "victory_elevator.wav",
    "cascade_bounce.wav",
    "boss_key_clack.wav",
    "office_ambience.wav",
    "ambience_fluorescent.wav",
    "ambience_fly.wav",
    "ambience_mosquito.wav",
    "ambience_watercooler.wav",
    "ambience_callcenter.wav",
};

inline constexpr std::array<std::string_view, static_cast<std::size_t>(AmbienceTrack::Count)> kAmbienceNames{
    "Quiet HVAC Room Tone",
    "Fluorescent Tube Buzz",
    "Office Fly",
    "Mosquito",
    "Water Cooler Chiller",
    "Distant Call Center",
};

inline constexpr SoundCue ambienceTrackToCue(AmbienceTrack track) noexcept {
    switch (track) {
    case AmbienceTrack::QuietHvac: return SoundCue::OfficeAmbience;
    case AmbienceTrack::FluorescentBuzz: return SoundCue::AmbienceFluorescent;
    case AmbienceTrack::OfficeFly: return SoundCue::AmbienceFly;
    case AmbienceTrack::Mosquito: return SoundCue::AmbienceMosquito;
    case AmbienceTrack::WaterCooler: return SoundCue::AmbienceWaterCooler;
    case AmbienceTrack::CallCenter: return SoundCue::AmbienceCallCenter;
    case AmbienceTrack::Count: break;
    }
    return SoundCue::OfficeAmbience;
}

} // namespace bc98
