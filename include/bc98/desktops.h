// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include "bc98/catalog.h"

#include <array>

namespace bc98 {

// Stored in preferences. Keep indices stable when adding desktops.
enum class DesktopStyle : std::uint8_t { Win98, BeOS, Mac, KDE, CDE, NeXT, Warp, Win31, Gnome, Solaris, Count };

struct DesktopInfo {
    DesktopStyle style;
    std::string_view code;
    std::string_view name;
    BackStyle back;
    FeltStyle felt;
};

inline constexpr std::array<DesktopInfo, static_cast<std::size_t>(DesktopStyle::Count)> desktops{{
    {DesktopStyle::Win98, "win98", "Windows 98", BackStyle::EngravedBlue, FeltStyle::ClassicGreenBaize},
    {DesktopStyle::BeOS, "beos", "BeOS R5", BackStyle::SunburstTiles, FeltStyle::PacificBlue},
    {DesktopStyle::Mac, "mac", "Mac OS 8 Platinum", BackStyle::RainbowFans, FeltStyle::PlatinumWeave},
    {DesktopStyle::KDE, "kde", "KDE 1", BackStyle::CobaltGears, FeltStyle::Evergreen},
    {DesktopStyle::CDE, "cde", "CDE", BackStyle::PersianStar, FeltStyle::Aubergine},
    {DesktopStyle::NeXT, "next", "NeXTSTEP", BackStyle::GraphiteCubes, FeltStyle::Claret},
    {DesktopStyle::Warp, "warp", "OS/2 Warp", BackStyle::OrbitalBlue, FeltStyle::DesktopBlueSlate},
    {DesktopStyle::Win31, "win31", "Windows 3.1", BackStyle::ScarletDiamonds, FeltStyle::DesktopTeal98},
    {DesktopStyle::Gnome, "gnome", "GNOME 1", BackStyle::OliveBranch, FeltStyle::MutedSageCloth},
    {DesktopStyle::Solaris, "solaris", "Solaris OpenWindows", BackStyle::Sundial, FeltStyle::WarmTaupeLinen},
}};

constexpr const DesktopInfo& desktopInfo(DesktopStyle style) noexcept {
    const auto idx = static_cast<std::size_t>(style);
    return desktops[idx < desktops.size() ? idx : 0];
}

} // namespace bc98
