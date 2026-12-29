// SPDX-License-Identifier: GPL-3.0-only
#include "desktop.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace bc98::desktop {
using namespace nuski::ui;
using nuski::Color;
using D = DesktopStyle;

namespace {

constexpr Color rgb(unsigned n) {
    return {static_cast<std::uint8_t>(n>>16),static_cast<std::uint8_t>(n>>8),
            static_cast<std::uint8_t>(n),255};
}

constexpr auto white = rgb(0xffffff);
constexpr auto black = rgb(0x0a0a0a);
constexpr auto amber = rgb(0xffcb00);

struct Palette {
    Color panel, raised, hover, pressed, accent, shade, edge;
};

constexpr std::array<Palette, desktops.size()> palettes{{
    {rgb(0xd4d0c8),rgb(0xe4e1da),rgb(0xc8c4bc),rgb(0xb8b4ac),rgb(0x000080),rgb(0x808080),rgb(0x404040)},
    {rgb(0xd8d8d8),rgb(0xececec),rgb(0xc7d9eb),rgb(0xb9c8da),rgb(0x07569a),rgb(0x888888),rgb(0x505050)},
    {rgb(0xdddddd),rgb(0xf6f6f6),rgb(0xccccdd),rgb(0xbfbfce),rgb(0x383675),rgb(0x888888),rgb(0x242424)},
    {rgb(0xc0c0c0),rgb(0xe0e0e0),rgb(0xd1deee),rgb(0xa4b3cc),rgb(0x073c96),rgb(0x707070),rgb(0x272727)},
    {rgb(0xbcb7c8),rgb(0xd2cedf),rgb(0xced0d9),rgb(0xa39eb4),rgb(0x103f47),rgb(0x70687d),rgb(0x443c57)},
    {rgb(0xbabab9),rgb(0xdededd),rgb(0xd4d4d4),rgb(0xa8a8a8),rgb(0x1b1b1b),rgb(0x626262),rgb(0x101010)},
    {rgb(0xc6cace),rgb(0xe8e9ed),rgb(0xc3d9e7),rgb(0xa3bdc9),rgb(0x003f70),rgb(0x666e77),rgb(0x14283c)},
    {rgb(0xc0c0c0),white,rgb(0xd7d7d7),rgb(0xaaaaaa),rgb(0x000080),rgb(0x808080),rgb(0x000000)},
    {rgb(0xd6d6d2),rgb(0xe7e7e2),rgb(0xc8d9ba),rgb(0xb7b7b1),rgb(0x34485f),rgb(0x7f7f7c),rgb(0x333333)},
    {rgb(0xd7cbbe),rgb(0xf5ede4),rgb(0xe6d7bf),rgb(0xbba794),rgb(0x493875),rgb(0x857666),rgb(0x241c17)},
}};

// Neutral, accent and selected-row colours for each desktop in low light.
struct Night { Color panel, accent, selection; };
constexpr Night nights[]{
    {rgb(0x272d38),rgb(0x9ecaff),rgb(0x255591)}, // Windows 98
    {rgb(0x292e35),rgb(0xffce5b),rgb(0x73510c)}, // BeOS
    {rgb(0x313139),rgb(0xc4bcff),rgb(0x514883)}, // Platinum
    {rgb(0x242d3d),rgb(0x9fc6ff),rgb(0x234e92)}, // KDE
    {rgb(0x322d40),rgb(0x84e2dc),rgb(0x20605f)}, // CDE
    {rgb(0x292929),rgb(0xdedede),rgb(0x515151)}, // NeXTSTEP
    {rgb(0x212e39),rgb(0x8bdcf2),rgb(0x135a70)}, // Warp
    {rgb(0x292b36),rgb(0xb6c5ff),rgb(0x343c99)}, // Windows 3.1
    {rgb(0x282f2e),rgb(0xb9d897),rgb(0x3d5f44)}, // GNOME
    {rgb(0x342c31),rgb(0xffc589),rgb(0x62497c)}, // OpenWindows
};
static_assert(std::size(nights)==desktops.size());

const Palette& colors(D style) {
    return palettes[static_cast<std::size_t>(style)];
}

Color blend(Color a, Color b, float f) {
    const auto lerp = [f](float x, float y) { return static_cast<std::uint8_t>(x+(y-x)*f); };
    return {lerp(a.r,b.r),lerp(a.g,b.g),lerp(a.b,b.b),255};
}

Palette nightPalette(D style) {
    const auto& n=nights[static_cast<unsigned>(style)];
    return {n.panel,blend(n.panel,white,.067f),blend(n.panel,n.accent,.17f),
            blend(n.panel,black,.34f),n.accent,blend(n.panel,white,.26f),blend(n.panel,black,.75f)};
}

nuski::ThemeTokens nightTokens(D style) {
    const auto s=nightPalette(style);
    nuski::SystemPalette pal{};
    pal.dark=true;
    pal.window=pal.surface=s.panel;
    pal.button=s.panel;
    pal.text=rgb(0xf1f3f7);
    pal.muted=rgb(0xc4cbd6);
    pal.accent=s.accent;
    auto t=nuski::themeTokensFromPalette(pal);
    t.surfaceRaised=s.raised;
    t.surfaceSunken=blend(s.panel,s.edge,.65f);
    t.alternateBase=blend(t.surfaceSunken,s.raised,.43f);
    t.surfaceHover=s.hover;
    t.surfacePressed=s.pressed;
    t.text=t.buttonText=t.windowText=pal.text;
    t.textSecondary=rgb(0xd5dbe3);
    t.textMuted=pal.muted;
    const std::array surfaces{s.panel,s.raised,s.hover,s.pressed,t.surfaceSunken};
    t.textDisabled=nuski::ensureContrastOnAll(rgb(0x98a0ac),surfaces,4.6);
    t.accent=t.focusRing=t.link=s.accent;
    t.accentHover=blend(s.accent,white,.24f);
    t.accentPressed=blend(s.accent,s.panel,.15f);
    t.onAccent=rgb(0x111723);
    t.selection=nights[static_cast<unsigned>(style)].selection;
    t.onSelection=white;
    t.border=s.shade;
    t.borderStrong=blend(s.shade,white,.22f);
    t.divider=blend(s.panel,s.shade,.72f);
    t.tooltip=blend(s.edge,s.panel,.32f);
    t.onTooltip=rgb(0xffedc5);
    t.scrollbar=blend(s.shade,white,.16f);
    t.scrim={3,7,12,124};
    return t;
}

nuski::ThemeTokens tokens(D style) {
    const auto& s = colors(style);
    nuski::SystemPalette pal{};
    pal.window = pal.surface = s.panel;
    pal.button = s.panel;
    pal.text = rgb(0);
    pal.windowText = pal.buttonText = pal.text;
    pal.muted = rgb(0x393939);
    pal.accent = s.accent;
    pal.alternateBase = style == D::Win98 ? rgb(0xf2f0ea) : blend(s.panel,white,.75f);
    auto t = nuski::themeTokensFromPalette(pal);
    t.window = t.surface = t.button = s.panel;
    t.surfaceRaised = s.raised;
    t.surfaceSunken = white;
    t.surfaceHover = s.hover;
    t.surfacePressed = s.pressed;
    t.text = t.windowText = t.buttonText = pal.text;
    t.textSecondary = rgb(0x202020);
    t.textMuted = style == D::Win98 ? rgb(0x484848) : rgb(0x323232);
    t.accent = t.focusRing = t.selection = s.accent;
    t.accentHover = style == D::Win98 ? rgb(0x000098) : blend(s.accent,white,.10f);
    t.accentPressed = style == D::Win98 ? rgb(0x000068) : blend(s.accent,black,.2f);
    t.onAccent = t.onSelection = white;
    t.divider = t.border = s.shade;
    t.borderStrong = s.edge;
    t.tooltip = rgb(0xffffe1);
    t.onTooltip = pal.text;
    const std::array<Color, 5> light{t.window,t.surface,t.surfaceRaised,t.surfaceSunken,t.surfaceHover};
    t.textDisabled = nuski::ensureContrastOnAll(t.textMuted,light,4.6);
    return t;
}

void relief(Painter& p, UiContext& c, RectF r, Color light, Color shade, float width = 1) {
    c.fill(p,{r.x,r.y,r.width,width},light);
    c.fill(p,{r.x,r.y,width,r.height},light);
    c.fill(p,{r.right()-width,r.y,width,r.height},shade);
    c.fill(p,{r.x,r.bottom()-width,r.width,width},shade);
}

// Share small gradient strips across windows and draw them at device resolution.
void wash(Painter& p, UiContext& c, RectF r, Color first, Color last, bool vertical = false) {
    const auto key = "bc98:wash:" + std::to_string(first.rgba8()) + ":" +
                     std::to_string(last.rgba8()) + (vertical ? ":y" : ":x");
    auto band = c.sprites.find(key);
    if (!band) {
        nuski::gfx::Image img{vertical ? 1u : 256u, vertical ? 256u : 1u, std::vector<std::uint8_t>(1024,255)};
        for (int i=0; i<256; ++i) {
            const auto col = blend(first,last,i/255.f);
            img.pixels[4*i] = col.r;
            img.pixels[4*i+1] = col.g;
            img.pixels[4*i+2] = col.b;
        }
        band = c.sprites.get(key,img);
    }
    p.setSpriteAtlas(&c.sprites.atlas);
    if (band) p.drawSprite(c.physical(r),*band,{255,255,255,255},0);
    else c.fill(p,r,first);
}

void platinumLines(Painter& p, UiContext& c, RectF r) {
    if (r.width < 6) return;
    const float y = std::round(r.y+r.height/2)-8;
    for (int n=0;n<6;++n) {
        c.fill(p,{r.x,y+n*3,r.width,1},isDark(c) ? rgb(0x1a1a23) : rgb(0x888888));
        c.fill(p,{r.x,y+n*3+1,r.width,1},isDark(c) ? rgb(0x787884) : white);
    }
}

void closeControl(Painter& p, UiContext& c, CloseBox box, D style) {
    if (box.bounds.empty()) return;
    const auto s = isDark(c) ? nightPalette(style) : colors(style);
    const auto b = box.bounds;
    const float m = style == D::Mac ? 15 : style == D::BeOS ? 16 : 19;
    const RectF r{std::round(b.x+(b.width-m)/2),std::round(b.y+(b.height-m)/2),m,m};
    const bool down = box.pressed;
    if (style == D::Mac || style == D::BeOS) {
        const bool mac = style == D::Mac;
        const auto light = mac ? (isDark(c) ? rgb(0x9999a8) : white) : rgb(0xfff4a0);
        const auto dark = mac ? (isDark(c) ? s.panel : rgb(0x9b9b9b)) : rgb(0xe09000);
        relief(p,c,inset(r,-1,-1),mac ? rgb(0x777777) : rgb(0xc18900),light);
        wash(p,c,r,down ? dark : light,down ? light : dark,true);
        c.outline(p,r,mac ? black : rgb(0x7f5700),0,1);
        if (box.hovered || down) c.outline(p,inset(r,4,4),s.edge,0,1);
    } else {
        c.fill(p,r,box.hovered ? s.raised : s.panel);
        const auto top=isDark(c) ? s.shade : white;
        const auto glyph=isDark(c) ? c.theme.text : black;
        relief(p,c,r,down ? s.edge : top,down ? top : s.edge);
        if (style == D::CDE) {
            c.fill(p,{r.x+4,r.y+8,11,4},s.edge);
            c.fill(p,{r.x+5,r.y+9,9,1},white);
        } else {
            for (int i=0;i<9;++i) {
                const float x = r.x + 4 + (down ? 1 : 0);
                const float y = r.y + 5 + (down ? 1 : 0);
                c.fill(p,{x+i,y+i,2,1},glyph);
                c.fill(p,{x+8-i,y+i,2,1},glyph);
            }
        }
    }
    if (box.focused) c.outline(p,inset(r,-2,-2),s.accent,0,1);
}
} // namespace

D styleOf(Widget& widget) {
    auto* root = dynamic_cast<Root*>(OverlayStack::ancestor(widget));
    return root ? root->style : D::Win98;
}

bool closeOnLeft(D style) {
    return style == D::Mac || style == D::BeOS;
}

void applyStyle(Root& root, UiContext& c, D style, bool dark) {
    root.style = style;
    c.setTheme(dark ? nightTokens(style) : tokens(style));
    c.setButtonStyle(closeOnLeft(style) ? ButtonStylePreset::Soft : ButtonStylePreset::Square);
    root.requestFrame();
}

void caption(Painter& p, UiContext& c, RectF r, D style) {
    if (isDark(c)) {
        const auto s=nightPalette(style);
        switch (style) {
        case D::Win98: wash(p,c,r,rgb(0x0a2564),rgb(0x235c92)); return;
        case D::BeOS: case D::Mac:
            c.fill(p,r,s.raised);
            relief(p,c,r,s.shade,s.edge);
            return;
        case D::KDE:
            wash(p,c,r,rgb(0x13246b),rgb(0x1d5288));
            relief(p,c,r,s.shade,s.edge);
            return;
        case D::Win31: c.fill(p,r,rgb(0x171c65)); c.outline(p,r,s.edge,0,1); return;
        case D::CDE: c.fill(p,r,rgb(0x205055)); relief(p,c,r,rgb(0x497a7f),s.edge,2); return;
        case D::Gnome:
            wash(p,c,r,rgb(0x455c71),rgb(0x223447),true);
            relief(p,c,r,s.shade,s.edge);
            return;
        default: break;
        }
    }
    switch (style) {
    case D::Win98:
        wash(p,c,r,rgb(0x00007c),rgb(0x1f64a8));
        break;
    case D::BeOS:
        c.fill(p,r,rgb(0xc8c8c8));
        relief(p,c,r,white,rgb(0x606060));
        break;
    case D::Mac:
        c.fill(p,r,rgb(0xdddddd));
        relief(p,c,r,white,rgb(0x434343));
        break;
    case D::KDE:
        wash(p,c,r,rgb(0x000078),rgb(0x1b68aa));
        relief(p,c,r,rgb(0x709bd2),rgb(0x000034));
        break;
    case D::CDE:
        c.fill(p,r,rgb(0x2b626a));
        relief(p,c,r,rgb(0x77a1a4),rgb(0x103237),2);
        break;
    case D::NeXT:
        c.fill(p,r,rgb(0x151515));
        relief(p,c,r,rgb(0x555555),black);
        break;
    case D::Warp:
        wash(p,c,r,rgb(0x003d66),rgb(0x006367));
        relief(p,c,r,rgb(0x5aa3b3),rgb(0x002538));
        break;
    case D::Win31:
        c.fill(p,r,rgb(0x000080));
        c.outline(p,r,black,0,1);
        break;
    case D::Gnome:
        wash(p,c,r,rgb(0x4b6280),rgb(0x263648),true);
        relief(p,c,r,rgb(0x8da3b9),rgb(0x111825));
        break;
    case D::Solaris:
        c.fill(p,r,rgb(0x53427a));
        relief(p,c,r,rgb(0x8879b8),rgb(0x28203b),2);
        break;
    case D::Count: break;
    }
}

// Shared title furniture for game tables, sheets, dialogs and miniature previews.
void titleBand(Painter& p, UiContext& c, RectF r, D style, Icon mark, std::string_view title,
               std::string_view detail, std::string_view message, bool hint, CloseBox close) {
    caption(p,c,r,style);
    const bool mac = style == D::Mac;
    const bool be = style == D::BeOS;
    const bool left = closeOnLeft(style);
    const bool hasClose = !close.bounds.empty();
    const float end = hasClose && !left ? close.bounds.x-4 : r.right()-8;
    const float iconWidth = hasClose && left ? 28.f : 23.f;
    const float start = r.x+8;
    const float size = r.height < 24 ? 12.f : 14.f;
    const float name = std::ceil(c.width(title,size,700))+4;
    const float id = detail.empty() ? 0.f : std::ceil(c.width(detail,13))+28;
    const float group = std::min(end-start, iconWidth+name+id);
    const float available = std::max(0.f,end-start-group-20);
    const float msgW = message.empty() ? 0.f : std::min(available,std::ceil(c.width(message,hint ? 13 : 12.5f))+(hint ? 34.f : 3.f));
    const float gap = msgW > 0 ? 12.f : 0.f;
    float x = start;
    if (mac || style == D::NeXT || style == D::CDE || style == D::Solaris || style == D::Win31) {
        // Keep the title still while the short rule changes under the pointer.
        const float blank = std::max(0.f,end-start-group);
        const float desired = detail.empty() ? blank/2 : blank*.27f;
        x += std::round(std::min(desired,std::max(0.f,blank-msgW-gap)));
        if (mac && hasClose) x -= std::min(iconWidth/2,x-start);
    }
    if (mac) {
        const float leftEdge = hasClose ? close.bounds.right()+4 : start;
        platinumLines(p,c,{leftEdge,r.y,x-leftEdge+(hasClose ? iconWidth : 0)-8,r.height});
        const float right = x+group+7;
        platinumLines(p,c,{right,r.y,end-right-msgW-gap,r.height});
    } else if (be) {
        RectF tab{r.x+2,r.y,std::min(r.width-4,group+20),r.height-2};
        wash(p,c,tab,rgb(0xffdf46),amber,true);
        relief(p,c,tab,rgb(0xfff493),rgb(0x926800));
        c.fill(p,{tab.x+1,tab.bottom()-2,tab.width-2,1},rgb(0xe8a405));
    } else if (style == D::CDE) {
        const float right = msgW ? end-msgW-10 : end;
        relief(p,c,{r.x+4,r.y+3,right-r.x-2,r.height-6},rgb(0x1e414a),rgb(0x67949a));
    } else if (style == D::Warp || style == D::Gnome) {
        const float until=end-msgW-gap-10;
        for (float u=x+group+11;u<until;u+=6) {
            if (style==D::Warp) {
                for (int i=0;i<4;++i) c.fill(p,{u+i,r.y+r.height/2+4-i*3,1,3},{180,228,226,90});
            } else {
                c.fill(p,{u,r.y+r.height/2-2,2,2},{200,222,244,95});
                c.fill(p,{u+3,r.y+r.height/2+1,2,2},{0,0,0,80});
            }
        }
    } else if (style == D::KDE) {
        const float right = end-msgW-gap-4;
        for (float u=x+group+15; u<right-4; u+=5)
            c.fill(p,{u,r.y+5,2,r.height-10},{159,204,249,48});
    }
    const auto ink = be || (mac && !isDark(c)) ? black : white;
    if (!hasClose || !left) {
        const auto glyph = mac && mark == Icon::Cards ? Icon::Spade : mark;
        icon(p,c,glyph,x,r.y+(r.height-16)/2,false,16,style);
    }
    x += iconWidth;
    c.text(p,{x,r.y,std::max(0.f,group-iconWidth-id),r.height},title,ink,size,false,true,700);
    if (id && group >= id+iconWidth+15) {
        const float divider = x+group-iconWidth-id+10;
        c.fill(p,{divider,r.y+6,1,r.height-12},be || (mac && !isDark(c)) ? Color{0,0,0,100} : Color{202,218,252,160});
        c.text(p,{divider+13,r.y,id-20,r.height},detail,ink,13);
    }
    if (hint) {
        const float x0 = c.width(message,13)+34 <= available ? x-iconWidth+group+14 : r.x+3;
        const RectF tip{x0,r.y+3,r.right()-x0-4,r.height-6};
        c.fill(p,tip,isDark(c) ? c.theme.tooltip : rgb(0xffffe0));
        icon(p,c,Icon::Bulb,tip.x+5,r.y+(r.height-16)/2);
        c.text(p,{x0+26,r.y,tip.width-31,r.height},message,isDark(c) ? c.theme.onTooltip : black,13);
    } else if (msgW > 40) {
        c.text(p,{end-msgW,r.y,msgW,r.height},message,be && isDark(c) ? white : ink,12.5f);
    }
    closeControl(p,c,close,style);
}

void raisedPanel(Painter& p, UiContext& c, RectF box, D style, bool down, bool hover, bool primary) {
    const auto& s = colors(style);
    if (isDark(c)) {
        const auto night=nightPalette(style);
        const auto low=down ? night.shade : night.edge;
        const auto high=down ? night.edge : night.shade;
        const auto face=down ? night.pressed : hover ? night.hover : night.raised;
        const float rim=primary ? 2 : 1;
        if (style==D::Solaris || style==D::Mac || style==D::BeOS || style==D::Win31) {
            const float radius=style==D::Solaris ? box.height/2 : style==D::Mac ? 8 : 3;
            c.surface(p,box,face,radius,primary ? night.accent : low,rim);
            c.outline(p,inset(box,rim,rim),high,radius-rim,1);
            if (style==D::Solaris && primary) c.outline(p,inset(box,4,4),night.edge,radius-4,1);
            if (style==D::BeOS && !down) wash(p,c,inset(box,3,3),blend(face,night.shade,.33f),face,true);
        } else {
            c.fill(p,box,face);
            relief(p,c,box,high,low,style==D::Warp || style==D::NeXT ? 2 : 1);
            if (style==D::CDE && primary) relief(p,c,inset(box,3,3),low,high);
            if (primary) c.outline(p,inset(box,1,1),night.accent,0,1);
        }
        return;
    }
    const Color face = down ? s.pressed : hover ? s.raised : s.panel;
    switch (style) {
    case D::Solaris: {
        const float radius=box.height/2;
        c.surface(p,box,face,radius,s.edge,1);
        c.outline(p,inset(box,1,1),down ? s.shade : white,radius-1,1);
        if (primary) c.outline(p,inset(box,3,3),s.edge,radius-3,1);
        break;
    }
    case D::Win31: {
        c.surface(p,box,down ? black : face,3,black,primary ? 2 : 1);
        if (!down) relief(p,c,inset(box,2,2),white,s.shade,2);
        break;
    }
    case D::Warp:
        c.fill(p,box,face);
        relief(p,c,box,down ? s.edge : white,down ? white : s.edge,2);
        if (primary) c.outline(p,inset(box,3,3),s.accent,0,1);
        break;
    case D::Mac: {
        // Platinum push buttons have a one-pixel keyline and a heavy default ring.
        if (primary) c.outline(p,box,black,9,2);
        const auto r = inset(box,primary ? 3.f : 1.f,primary ? 3.f : 1.f);
        c.surface(p,r,down ? black : rgb(0x888888),6,black,1);
        if (!down) {
            c.fill(p,inset(r,1,1),white,5);
            c.fill(p,{r.x+2,r.y+2,r.width-3,r.height-3},rgb(0x949494),4);
            c.fill(p,{r.x+2,r.y+2,r.width-5,r.height-5},face,4);
        }
        break;
    }
    case D::BeOS: {
        if (primary) c.outline(p,box,s.accent,4,2);
        const auto r = inset(box,primary ? 2.f : 1.f,primary ? 2.f : 1.f);
        c.surface(p,r,face,3,s.edge,1);
        wash(p,c,inset(r,2,2),down ? s.pressed : white,face,true);
        relief(p,c,inset(r,2,2),down ? s.shade : white,down ? white : s.shade);
        break;
    }
    case D::CDE: {
        c.fill(p,box,face);
        if (primary) relief(p,c,box,s.edge,white,2);
        auto inside = inset(box,primary ? 4.f : 0.f,primary ? 4.f : 0.f);
        relief(p,c,inside,down ? s.edge : rgb(0xf1ebff),down ? rgb(0xf1ebff) : s.shade,2);
        break;
    }
    case D::NeXT: {
        const auto inside = inset(box,1,1);
        c.fill(p,box,black);
        c.fill(p,inside,down ? white : face);
        relief(p,c,inside,down ? s.shade : white,down ? white : s.shade,2);
        if (primary) c.outline(p,inset(box,4,4),s.edge,0,1);
        break;
    }
    default: {
        if (primary) c.outline(p,box,black,0,1);
        const auto r = primary ? inset(box,1,1) : box;
        c.fill(p,r,face);
        relief(p,c,r,down ? s.edge : white,down ? white : s.edge);
        relief(p,c,inset(r,1,1),down ? s.shade : s.raised,down ? s.raised : s.shade);
        break;
    }
    }
}

void paintButton(Painter& p, UiContext& c, RectF r, D style, std::string_view text,
                 bool enabled, bool primary, bool hovered, bool pressed, float size) {
    const bool down = enabled && pressed;
    raisedPanel(p,c,r,style,down,enabled && hovered,primary && enabled);
    const auto ink = !enabled ? c.theme.textDisabled : isDark(c) ? c.theme.buttonText : (style == D::Mac || style == D::Win31) && down ? white : black;
    const float offset = down && style != D::Mac ? 1.f : 0.f;
    const auto label = RectF{r.x+4+offset,r.y+offset,r.width-8,r.height};
    if (style == D::Win98 && primary && enabled) {
        const auto focus = c.physical(inset(r,4,4));
        p.strokeDashedRect(focus,isDark(c) ? nuski::gfx::Rgba8{186,213,255,190} : nuski::gfx::Rgba8{0,0,0,255},c.scale,c.scale,c.scale);
    }
    c.text(p,label,text,ink,size,true,true,style == D::NeXT && primary ? 700 : 400);
}

void PushButton::paint(Painter& p, UiContext& c) {
    const auto style = styleOf(*this);
    if (style == D::Win98 && !isDark(c)) {
        Button::paint(p,c);
        return;
    }
    if (states.selected) {
        c.fill(p,bounds,c.theme.selection);
        bevel(p,c,bounds,true);
        c.text(p,inset(bounds,3,0),accessibleName,c.theme.onSelection,12.5f,true,true,700);
        return;
    }
    paintButton(p,c,bounds,style,accessibleName,states.enabled,isDefault || variant == ButtonVariant::Primary,
                hovered,states.pressed,12.5f);
}

void MenuStrip::paint(Painter& p, UiContext& c) {
    const auto style = styleOf(*this);
    if (isDark(c)) {
        c.fill(p,bounds,c.theme.surface);
        if (style==D::BeOS) wash(p,c,bounds,c.theme.surfaceRaised,c.theme.surface,true);
        if (style==D::Mac) icon(p,c,Icon::Spade,bounds.x+9,bounds.y+4);
        if (style==D::Mac || style==D::Win31) c.fill(p,{bounds.x,bounds.bottom()-1,bounds.width,1},black);
        else bevel(p,c,bounds,false);
        return;
    }
    switch (style) {
    case D::Win31:
        c.fill(p,bounds,white);
        c.outline(p,bounds,black,0,1);
        break;
    case D::Mac:
        c.fill(p,bounds,white);
        c.fill(p,{bounds.x,bounds.bottom()-1,bounds.width,1},black);
        icon(p,c,Icon::Spade,bounds.x+9,bounds.y+4);
        break;
    case D::NeXT:
        c.fill(p,bounds,c.theme.surface);
        relief(p,c,bounds,white,black);
        break;
    case D::BeOS:
        wash(p,c,bounds,c.theme.surfaceRaised,c.theme.surface,true);
        relief(p,c,bounds,white,c.theme.border);
        break;
    case D::KDE:
    case D::CDE:
        c.fill(p,bounds,c.theme.surface);
        relief(p,c,bounds,white,c.theme.border,style == D::CDE ? 2.f : 1.f);
        break;
    default:
        MenuBar::paint(p,c);
        break;
    }
}

void MenuStrip::paintForeground(Painter& p, UiContext& c) {
    const auto style = styleOf(*this);
    if (style != D::Mac && style != D::NeXT) return;
    // Leave menu traversal, mouse capture and the accessible names to Nuski.
    for (const auto& child : children()) {
        if (!child->visible || !child->semanticId.starts_with("app/menubar/")) continue;
        const auto r = child->bounds;
        const bool hot = child->hovered || child->states.focused || child->states.pressed;
        if (style == D::Mac) {
            c.fill(p,r,isDark(c) ? (hot ? c.theme.selection : c.theme.surface) : (hot ? black : white));
            c.fill(p,{r.x,r.bottom()-1,r.width,1},black);
        } else {
            raisedPanel(p,c,r,style,hot);
        }
        c.text(p,r,child->accessibleName,isDark(c) ? c.theme.text : style == D::Mac && hot ? white : black,13,true,true,700);
    }
}

} // namespace bc98::desktop
