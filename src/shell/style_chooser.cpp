// SPDX-License-Identifier: GPL-3.0-only
#include "desktop.h"

#include "render/print_cache.h"

#include <array>
#include <cmath>
#include <memory>

namespace bc98::desktop {
namespace {
using namespace nuski::ui;
using nuski::WeakRef;

void sampleTable(Painter& p, UiContext& c, RectF rect, FeltStyle felt) {
    // Keep the previews small enough to share atlas pages with a live deal.
    const auto key = "bc98:sample:" + std::to_string(static_cast<int>(felt));
    auto region = c.sprites.find(key);
    if (!region) {
        const auto tile = bakeFeltTile(felt);
        constexpr unsigned w=240, h=120;
        if (tile.width < w || tile.height < h) return;
        nuski::gfx::Image img{w,h,std::vector<std::uint8_t>(4*w*h)};
        for (unsigned y=0; y<h; ++y)
            std::copy_n(tile.pixels.data()+4*tile.width*y,4*w,img.pixels.data()+4*w*y);
        region = c.sprites.get(key,img);
    }
    if (!region) return;
    nuski::gfx::SpriteOptions opts{};
    opts.flags = nuski::gfx::Bilinear | nuski::gfx::TileRepeat;
    opts.tileWidth = 240;
    opts.tileHeight = 120;
    opts.tint = feltTint(c,felt);
    p.setSpriteAtlas(&c.sprites.atlas);
    p.drawSpriteEx(c.physical(rect),*region,opts);
}

void sampleCards(Painter& p, UiContext& c, RectF table, BackStyle back) {
    const auto area = c.physical(table);
    const auto w = std::floor(std::min(area.width/4.6f,(area.height-12*c.scale)/1.4f));
    if (w < 12) return;
    const float h = std::round(w*1.4f);
    const auto gap = std::round(w*.1f);
    const float x = std::round(area.x + (area.width-4*w-3*gap)/2);
    const float y = std::round(area.y + (area.height-h)/2);
    constexpr Card cards[]{{},Card::make(Suit::Hearts,Rank::Queen),Card::make(Suit::Spades,Rank::Ace),{}};
    for (int i=0; i<4; ++i) {
        const auto region = cardSprite(c,cards[i],FaceStyle::StandardClassic,back,w,h);
        if (!region) continue;
        const RectF r{x+i*(w+gap),y,w,h};
        const auto curve = nuski::gfx::CornerRadii::uniform(w*.056f);
        p.drawShadow(r,curve,{c.scale,2*c.scale},3*c.scale,{0,0,0,146});
        nuski::gfx::SpriteOptions opts{};
        opts.flags = nuski::gfx::Bilinear;
        opts.cornerRadius = w*.056f;
        p.drawSpriteEx(r,*region,opts);
        p.strokeRoundedRect(r,curve,c.scale,{0,0,0,136});
    }
}

class Preview final : public Button {
public:
    explicit Preview(const DesktopInfo& look) : Button(std::string(look.name)), look_(look) {
        semanticId = "desktop/" + std::string(look.code);
        tooltip = std::string(backStyleInfo(look.back).name) + " on " + std::string(feltStyleInfo(look.felt).name);
        minSize = {126,108};
        preferred = {175,154};
        flexGrow = 1;
        focusCornerRadius = 0;
    }
    nuski::gfx::SizeF measure(float, float) override { return preferred; }
    void paint(Painter& p, UiContext& c) override {
        const bool selected = states.selected;
        const auto fill = selected ? c.theme.selection : hovered ? c.theme.surfaceHover : c.theme.surface;
        c.fill(p,bounds,fill);
        c.outline(p,bounds,selected || hovered ? c.theme.accent : c.theme.border,0,selected ? 2 : 1);
        const auto r = inset(bounds,4,4);
        const RectF band{r.x,r.y,r.width,22};
        const RectF table{r.x,band.bottom(),r.width,r.height-46};
        titleBand(p,c,band,look_.style,Icon::Cards,"Klondike");
        sampleTable(p,c,table,look_.felt);
        sampleCards(p,c,table,look_.back);
        c.outline(p,{r.x,r.y,r.width,r.height-24},{0,0,0,160},0,1);
        const float size=c.width(accessibleName,13,700)+22>r.width ? 11.f : 13.f;
        const float nameWidth = std::ceil(c.width(accessibleName,size,700))+3;
        const float x = std::floor(r.x+(r.width-nameWidth-17)/2);
        const auto ink = selected ? c.theme.onSelection : c.theme.text;
        const RectF radio{x,table.bottom()+7,12,12};
        c.surface(p,radio,c.theme.surfaceSunken,6,selected ? ink : c.theme.borderStrong,1);
        if (selected) c.fill(p,inset(radio,3,3),c.theme.selection,3);
        c.text(p,{x+17,table.bottom()+1,nameWidth,24},accessibleName,ink,size,false,true,700);
    }
    bool onKey(const KeyEvent& e, UiContext& c) override {
        if (e.key == Key::Return && states.selected) return false;
        int step = 0;
        if (e.key == Key::Left) step = -1;
        if (e.key == Key::Right) step = 1;
        if (e.key == Key::Down) step = 5;
        if (e.key == Key::Up) step = -5;
        if (!step) return Button::onKey(e,c);
        const int count = static_cast<int>(desktops.size());
        const auto& dest = desktops[(static_cast<int>(look_.style)+step+count)%count];
        if (auto* item = dynamic_cast<Button*>(parent()->parent()->find("desktop/"+std::string(dest.code)))) {
            c.focus(item,FocusReason::Keyboard);
            item->activate(c);
        }
        return true;
    }
private:
    const DesktopInfo& look_;
};

struct Selection {
    DesktopStyle style;
    bool match;
    bool dark;
    bool changed{};
    std::array<WeakRef<Button>,desktops.size()> choices{};
};

} // namespace

std::unique_ptr<Dialog> styleChooser(DesktopStyle selected, bool match, bool dark,
        std::function<void(DesktopStyle,bool,bool)> onPreview,
        std::function<void(bool,DesktopStyle,bool,bool)> onFinish) {
    auto dlg = std::make_unique<Dialog>("Desktop Styles",Icon::Monitor);
    dlg->semanticId = "modal/desktops";
    dlg->preferred = {1088,430};
    auto state = std::make_shared<Selection>(Selection{selected,match,dark});
    auto& grid = dlg->body.emplace<FlexBox>(Direction::Column,10);
    grid.flexGrow = 1;
    for (unsigned j=0; j<desktops.size(); j+=5) {
        auto& row = grid.emplace<FlexBox>(Direction::Row,10);
        row.flexGrow = 1;
        for (unsigned i=j; i<j+5 && i<desktops.size(); ++i) {
            const auto& look = desktops[i];
            auto& b = row.emplace<Preview>(look);
            b.states.selected = selected == look.style;
            if (b.states.selected) dlg->initialFocus = WeakRef<Widget>(b);
            state->choices[i] = WeakRef<Button>(b);
            b.keep(b.clicked.connect([state,onPreview,style=look.style]() {
                state->changed = true;
                state->style = style;
                for (std::size_t k=0; k<state->choices.size(); ++k)
                    state->choices[k].invoke([&](Button& item) {
                        item.states.selected = desktops[k].style == style;
                        item.requestFrame();
                    });
                onPreview(style,state->match,state->dark);
            }));
        }
    }
    auto& pair = dlg->buttonBar.emplace<CheckBox>("Use matching card back and table",match);
    pair.semanticId = "desktop/match";
    pair.keep(pair.toggled.connect([state,onPreview](bool enabled) {
        state->match = enabled;
        state->changed = true;
        onPreview(state->style,state->match,state->dark);
    }));
    auto& night = dlg->buttonBar.emplace<CheckBox>("Dark mode",dark);
    night.semanticId = "desktop/dark";
    night.keep(night.toggled.connect([state,onPreview](bool enabled) {
        state->dark=enabled;
        state->changed=true;
        onPreview(state->style,state->match,state->dark);
    }));
    dlg->buttonBar.emplace<Widget>().flexGrow = 1;
    auto& cancel = dlg->buttonBar.emplace<PushButton>("Cancel");
    cancel.semanticId = "desktop/cancel";
    cancel.minSize = {86,28};
    cancel.keep(cancel.clicked.connect(WeakRef<ModalDialog>(*dlg),&ModalDialog::reject));
    auto& confirm = dlg->buttonBar.emplace<PushButton>("OK",ButtonVariant::Primary);
    confirm.semanticId = "desktop/ok";
    confirm.minSize = {86,28};
    confirm.isDefault = true;
    confirm.keep(confirm.clicked.connect(WeakRef<ModalDialog>(*dlg),&ModalDialog::accept));
    dlg->keep(dlg->finished.connect([onFinish,state](bool ok) {
        if (state->changed) onFinish(ok,state->style,state->match,state->dark);
    }));
    return dlg;
}

} // namespace bc98::desktop
