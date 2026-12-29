// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include "bc98/desktops.h"
#include "render/appearance.h"
#include <nuski/ui/app_chrome.h>
#include <nuski/ui/scroll_area.h>

namespace bc98 { struct Preferences; }

namespace bc98::desktop {

enum class Icon {
    Cards, Folder, Undo, Redo, Bulb, Finish, Manual, Swatches, Chart, Save,
    Sound, Mute, Sheet, Clock, Info, Trophy, Monitor, Spade
};

void icon(nuski::gfx::Painter&, nuski::ui::UiContext&, Icon, float x, float y,
          bool disabled = false, float size = 16, DesktopStyle style = DesktopStyle::Win98);
void setWindowIcon(nuski::ui::UiContext&, Icon);
// The current look lives on the window, including during a reversible preview.
class Root : public nuski::ui::OverlayStack {
public:
    DesktopStyle style{DesktopStyle::Win98};
};

DesktopStyle styleOf(nuski::ui::Widget& widget);
void applyStyle(Root&, nuski::ui::UiContext&, DesktopStyle, bool dark);
void caption(nuski::gfx::Painter&, nuski::ui::UiContext&, nuski::gfx::RectF, DesktopStyle);
struct CloseBox {
    nuski::gfx::RectF bounds{};
    bool hovered{}, pressed{}, focused{};
};
bool closeOnLeft(DesktopStyle);
void titleBand(nuski::gfx::Painter&, nuski::ui::UiContext&, nuski::gfx::RectF, DesktopStyle, Icon,
               std::string_view title, std::string_view detail = {}, std::string_view message = {},
               bool hint = false, CloseBox close = {});
void raisedPanel(nuski::gfx::Painter&, nuski::ui::UiContext&, nuski::gfx::RectF, DesktopStyle,
                 bool pressed = false, bool hovered = false, bool primary = false);
void paintButton(nuski::gfx::Painter&, nuski::ui::UiContext&, nuski::gfx::RectF, DesktopStyle,
                 std::string_view text, bool enabled, bool primary, bool hovered, bool pressed, float size = 13);
class PushButton final : public nuski::ui::Button {
public:
    using Button::Button;
    void paint(nuski::gfx::Painter&, nuski::ui::UiContext&) override;
};
class MenuStrip final : public nuski::ui::MenuBar {
public:
    using MenuBar::MenuBar;
    void paint(nuski::gfx::Painter&, nuski::ui::UiContext&) override;
    void paintForeground(nuski::gfx::Painter&, nuski::ui::UiContext&) override;
};

void bevel(nuski::gfx::Painter&, nuski::ui::UiContext&, nuski::gfx::RectF, bool pressed);

class Dialog final : public nuski::ui::ModalDialog {
public:
    explicit Dialog(std::string title, Icon mark = Icon::Cards);
    void arrange(nuski::gfx::RectF) override;
    void paint(nuski::gfx::Painter&, nuski::ui::UiContext&) override;
    void paintForeground(nuski::gfx::Painter&, nuski::ui::UiContext&) override;
private:
    Icon mark_;
};

void finishMenu(nuski::ui::MenuBar& bar, nuski::ui::ActionRegistry& registry);
void addToolbar(nuski::ui::FlexBox& parent, nuski::ui::ActionRegistry& registry);

class Paper final : public nuski::ui::ScrollArea {
public:
    void arrange(nuski::gfx::RectF) override;
    nuski::WeakRef<nuski::ui::Widget> initialSelection;
    void paint(nuski::gfx::Painter&, nuski::ui::UiContext&) override;
    void paintForeground(nuski::gfx::Painter&, nuski::ui::UiContext&) override;
};

class Heading final : public nuski::ui::Label {
public:
    explicit Heading(std::string text, bool rule = false);
    void paint(nuski::gfx::Painter&, nuski::ui::UiContext&) override;
private:
    bool rule_;
};

class Choice final : public nuski::ui::Button {
public:
    Choice(std::string label, bool selected, char kind = 'G', std::uint8_t index = 0);
    nuski::gfx::SizeF measure(float, float) override;
    void paint(nuski::gfx::Painter&, nuski::ui::UiContext&) override;
private:
    char kind_;
    std::uint8_t index_;
};

std::unique_ptr<Dialog> styleChooser(DesktopStyle selected, bool match, bool dark,
    std::function<void(DesktopStyle, bool, bool)> onPreview,
    std::function<void(bool, DesktopStyle, bool, bool)> onFinish);

void addSample(nuski::ui::FlexBox& parent, const Preferences& prefs, bool about = false);

class Status final : public nuski::ui::Widget {
public:
    Status();
    void set(std::string prompt, int moves, int score, std::string time, bool casino);
    void paint(nuski::gfx::Painter&, nuski::ui::UiContext&) override;
private:
    std::string prompt_, moves_, score_, time_;
};

} // namespace bc98::desktop
