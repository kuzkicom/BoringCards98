// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <nuski/ui/layout.h>

#include <cstdint>
#include <memory>

namespace bc98 {

enum class BossIndustry : std::uint8_t {
    Finance = 0,
    Tech = 1,
    Sales = 2,
    Education = 3,
    Automotive = 4,
    Logistics = 5,
    Count = 6,
};

// Multi-industry interactive 1998 spreadsheet Boss Key decoy.
// Supports clickable bottom sheet tabs, row selection with live formula bar,
// column sorting, numeric quantity adjustment, status cycling, and sheet reset.
class BossKeyView : public nuski::ui::FlexBox {
public:
    BossKeyView();
    ~BossKeyView() override;

    void selectIndustry(BossIndustry industry);
    BossIndustry activeIndustry() const noexcept;

    void adjustSelectedValue(int delta);
    void cycleSelectedStatus();
    void resetActiveSheet();

    std::size_t activeRowCount() const noexcept;
    std::int64_t activeGrandTotalCents() const noexcept;

    bool onKey(const nuski::window::KeyEvent& e, nuski::ui::UiContext& c) override;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace bc98
