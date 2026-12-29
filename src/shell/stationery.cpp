// SPDX-License-Identifier: GPL-3.0-only
#include "desktop.h"

#include "persist/ledger.h"
#include "render/print_cache.h"

namespace bc98::desktop {
using namespace nuski::ui;
using nuski::Color;

namespace {
constexpr Color white{255,255,255,255};
constexpr Color black{12,12,16,255};

void drawCursor(Painter& p, UiContext& c, RectF box, CursorStyle style) {
    if (style == CursorStyle::SystemDefault) return;
    const auto key = "bc98:cursor:" + std::to_string(static_cast<int>(style));
    auto region = c.sprites.find(key);
    if (!region) {
        int x, y;
        auto img = bakeCursorSprite(style, x, y);
        if (img.pixels.empty()) return;
        region = c.sprites.get(key, {img.width, img.height, std::move(img.pixels)});
    }
    if (region) p.drawSprite(c.physical(box), *region, {255,255,255,255}, nuski::gfx::Bilinear);
}

// Use the same texture cache, grain scale and card plates as the live deal.
class Sample final : public Widget {
public:
    Sample(const Preferences& prefs, bool about) : prefs_(prefs), about_(about) {
        preferred = {480.f, about ? 104.f : 172.f};
        minSize = {200.f, 94.f};
        flexShrink = .25f;
        semanticId = about ? "about/banner" : "catalog/preview";
    }
    void paint(Painter& p, UiContext& c) override {
        const auto key = "bc98:table:" + std::to_string(static_cast<int>(prefs_.feltStyle));
        auto felt = c.sprites.find(key);
        if (!felt) {
            auto tile = bakeFeltTile(prefs_.feltStyle);
            felt = c.sprites.get(key, {tile.width, tile.height, std::move(tile.pixels)});
        }
        p.setSpriteAtlas(&c.sprites.atlas);
        if (felt) {
            nuski::gfx::SpriteOptions opts{};
            opts.tint = feltTint(c,prefs_.feltStyle);
            opts.flags = nuski::gfx::Bilinear | nuski::gfx::TileRepeat;
            opts.tileWidth = CardMetrics::kTableWidth;
            opts.tileHeight = CardMetrics::kTableHeight;
            p.drawSpriteEx(c.physical(bounds), *felt, opts);
        }
        bevel(p, c, bounds, true);
        c.outline(p, inset(bounds, 1, 1), {0,0,0,128}, 0, 1);
        c.outline(p, inset(bounds, 7, 7), {255,255,212,68}, 2, 1);

        constexpr Card cards[] = {{}, Card::make(Suit::Spades, Rank::Ace),
            Card::make(Suit::Hearts, Rank::Queen), Card::make(Suit::Clubs, Rank::Ten),
            Card::make(Suit::Diamonds, Rank::King), Card::make(Suit::Spades, Rank::Seven), {}};
        const auto area = c.physical(bounds);
        const int n = about_ ? 3 : 7;
        const float w = std::floor(std::min((area.height - 34*c.scale) / 1.4f, area.width / 8.5f));
        if (w < 8) return;
        const float h = std::round(w * 1.4f);
        const float stride = about_ ? w * .57f : w + std::round(w * .17f);
        const float x = area.x + (about_ ? 26*c.scale : (area.width - w - stride*(n - 1)) / 2);
        const float y = std::round(area.y + (area.height - h) / 2);
        for (int i = 0; i < n; ++i) {
            const auto region = cardSprite(c, cards[i], prefs_.faceStyle, prefs_.backStyle, w, h);
            if (!region) continue;
            RectF r{std::round(x + i*stride), y, w, h};
            nuski::gfx::SpriteOptions opts{};
            opts.cornerRadius = w * .058f;
            opts.flags = nuski::gfx::Bilinear;
            if (about_) opts.rotationRadians = (i-1) * .105f;
            const auto curve = nuski::gfx::CornerRadii::uniform(opts.cornerRadius);
            p.drawShadowRotated(r, curve, {c.scale, 3*c.scale}, 4*c.scale, {0,0,0,155}, opts.rotationRadians);
            p.drawSpriteEx(r, *region, opts);
            p.drawRoundedRectRotated(r, curve, {0,0,0,0}, c.scale, {0,0,0,160}, opts.rotationRadians);
        }
        if (about_) {
            const float left = (x + 2*stride + w) / c.scale + 24;
            RectF title{left, bounds.y + bounds.height/2 - 30, bounds.right()-left-14, 36};
            c.text(p, title, "BoringCards 98", white, 29, false, true, 700);
            c.text(p, {left,title.y+36,title.width,21}, "Version 1.1     /     Kuzki.com", white, 14);
        } else {
            drawCursor(p, c, {(x + stride * 6 + .79f * w)/c.scale,
                       (y + .68f*h)/c.scale, 38,38}, prefs_.cursorStyle);
        }
    }
private:
    const Preferences& prefs_;
    bool about_;
};

} // namespace

void addSample(FlexBox& parent, const Preferences& prefs, bool about) {
    parent.emplace<Sample>(prefs, about);
}

void Paper::arrange(RectF box) {
    ScrollArea::arrange(box);
    if (box.height < 60 || !contextPtr()) return;
    initialSelection.invoke([&](Widget& item) {
        if (item.bounds.bottom() > box.bottom() - 3)
            scrollTo(offset() + item.bounds.bottom() - box.bottom() + 3);
    });
    initialSelection = {};
}

void Paper::paint(Painter& p, UiContext& c) {
    c.fill(p,bounds,c.theme.surfaceSunken);
}

void Paper::paintForeground(Painter& p, UiContext& c) {
    ScrollArea::paintForeground(p, c);
    bevel(p, c, bounds, true);
    c.outline(p, inset(bounds,1,1), {0,0,0,80}, 0, 1);
}

Heading::Heading(std::string text, bool rule) : Label(std::move(text), 13, false), rule_(rule) {
    minSize.height = 21;
    flexShrink = 0;
    allowElide = true;
}

void Heading::paint(Painter& p, UiContext& c) {
    c.text(p, bounds, accessibleName, c.theme.accent, fontSize, false, true, 700);
    const float x = bounds.x + c.width(accessibleName, fontSize, 700) + 8;
    if (rule_ && x < bounds.right())
        c.fill(p, {x, std::round(bounds.y + bounds.height/2), bounds.right() - x, 1}, c.theme.divider);
}

Choice::Choice(std::string text, bool selected, char kind, std::uint8_t index)
    : Button(std::move(text), selected ? ButtonVariant::Primary : ButtonVariant::Tonal),
      kind_(kind), index_(index) {
    buttonSize = ButtonSize::Compact;
    states.selected = selected;
    centered = false;
    allowElide = true;
    minSize = {kind == 'G' ? 219.f : 75.f, 24.f};
    flexShrink = 0;
    focusCornerRadius = 0;
}
nuski::gfx::SizeF Choice::measure(float, float) { return minSize; }

void Choice::paint(Painter& p, UiContext& c) {
    const bool active = variant == ButtonVariant::Primary || (states.pressed && hovered);
    if (active || hovered) c.fill(p, bounds, active ? c.theme.selection : c.theme.surfaceHover);
    const float x = bounds.x + 5;
    const float mid = bounds.y + bounds.height/2;
    const RectF swatch{x, std::floor(mid)-9, 14, 19};
    p.setSpriteAtlas(&c.sprites.atlas);
    if (kind_ == 'G') {
        auto mark=value=="Unfinished" ? Icon::Clock : value=="Favorite" ? Icon::Trophy : Icon::Cards;
        icon(p,c,mark,x,mid-8);
    }
    else if (kind_ == 'C') {
        drawCursor(p,c,{x-1,mid-10,20,20},index_ ? static_cast<CursorStyle>(index_)
                                                : CursorStyle::ClassicWhite98);
    } else if (kind_ == 'T') {
        const auto [r,g,b] = feltSwatch(static_cast<FeltStyle>(index_));
        c.fill(p, swatch, {r,g,b,255});
        c.outline(p, swatch, active ? c.theme.onSelection : isDark(c) ? c.theme.text : black, 0, 1);
    } else {
        const bool face = kind_ == 'F';
        const auto region = cardSprite(c, face ? Card::make(Suit::Hearts,Rank::Ace) : Card{},
            face ? static_cast<FaceStyle>(index_) : FaceStyle{},
            face ? BackStyle{} : static_cast<BackStyle>(index_),
            std::round(14*c.scale), std::round(19*c.scale));
        if (region) p.drawSprite(c.physical(swatch), *region, {255,255,255,255}, nuski::gfx::Bilinear);
        c.outline(p, swatch, {0,0,0,140}, 1, 1);
    }
    c.text(p, {x + 22, bounds.y, bounds.width - 29, bounds.height},
           accessibleName, active ? c.theme.onSelection : isDark(c) ? c.theme.text : black, 13, false, true);
}

} // namespace bc98::desktop
