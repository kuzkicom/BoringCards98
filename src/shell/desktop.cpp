// SPDX-License-Identifier: GPL-3.0-only
#include "desktop.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace bc98::desktop {
using namespace nuski::ui;
using nuski::Color;
using D = DesktopStyle;
using nuski::gfx::Image;

namespace {

constexpr Color white{255, 255, 255, 255};
constexpr Color ink{12, 14, 22, 255};
constexpr Color shade{118, 118, 118, 255};

// Original 16-colour bitmaps. All geometry is on the 16 x 16 icon grid.
constexpr std::array<Color, 16> palette{{
    {0,0,0,0}, ink, white, {145,148,155,255}, {207,212,218,255},
    {21,40,120,255}, {37,99,199,255}, {136,203,255,255}, {0,97,56,255},
    {0,164,81,255}, {113,232,140,255}, {151,83,15,255}, {247,182,43,255},
    {255,242,117,255}, {194,9,30,255}, {250,98,80,255}
}};

struct Tile {
    unsigned char dots[16][16]{};

    void box(int x, int y, int w, int h, int color) {
        for (int j = std::max(0,y); j < std::min(16,y+h); ++j)
            for (int i = std::max(0,x); i < std::min(16,x+w); ++i) dots[j][i] = static_cast<unsigned char>(color);
    }
    void stamp(int x, int y, std::initializer_list<std::string_view> lines) {
        for (const auto& row : lines) {
            int i = x;
            for (char ch : row) {
                if (ch != '.') box(i, y, 1, 1, ch >= 'A' ? ch - 'A' + 10 : ch - '0');
                ++i;
            }
            ++y;
        }
    }
    void card(int x, int y, int color) {
        box(x, y, 9, 12, 1);
        box(x + 1, y + 1, 7, 10, 2);
        box(x + 2, y + 2, 1, 1, color);
        box(x + 6, y + 9, 1, 1, color);
        for (int j = -2; j <= 2; ++j) {
            const int k = 2 - std::abs(j);
            box(x + 4 - k, y + 6 + j, 1 + k * 2, 1, color);
        }
    }
    void file() {
        box(2, 0, 10, 15, 1);
        box(3, 1, 8, 13, 2);
        box(10, 3, 4, 12, 1);
        box(10, 4, 3, 10, 2);
        stamp(10, 0, {"1","41","441","1111"});
    }
};

Tile bitmap(Icon mark) {
    Tile t;
    switch (mark) {
    case Icon::Monitor:
        t.stamp(0,0,{".11111111111111","1244444444444431","1211111111111131",
            "1217777777666131","1217777776666131","1217777766666131","1217777666666131",
            "1217776666666131","1211111111111131","12444444444A4431","1333333333333331",
            ".11111111111111",".....144431","...1111111111","..124444444431","..111111111111"});
        break;
    case Icon::Spade:
        t.stamp(0,0,{".......11","......1111",".....111111","....11111111","...1111111111",
            "..111111111111",".11111111111111","1111111111111111","1111111111111111",
            "1111111111111111",".11111111111111","..1111.11.1111",".......11",
            "......1111",".....111111","....11111111"});
        break;
    case Icon::Cards:
        t.card(0, 0, 5);
        t.card(6, 4, 14);
        break;
    case Icon::Folder:
        t.stamp(0, 1, {".111111", "1DDDDDC1111111", "1DCCCCCCCCCCCB1", "1D1111111111111",
            "1D1227227227221", "1D1227227227221", "1D1227227227221", "1D11111111111111",
            "1BDDDDDDDDDDDDC1", "1BDCCCCCCCCCCCB1", "1BDCCCCCCCCCCCB1", "1BCCCCCCCCCCCCB1",
            ".1BBBBBBBBBBBBB1","..11111111111111"});
        break;
    case Icon::Undo:
    case Icon::Redo:
        t.stamp(0, 2, {".....5", "....55", "...575", "..5775555555", ".5777777777655",
            "577666666666665", ".566655555556665", "..5665......5665", "...565.......565",
            "....55.......565", ".....5......565", "...........55"});
        if (mark == Icon::Redo) {
            for (auto& row : t.dots) {
                std::reverse(std::begin(row), std::end(row));
                for (auto& pixel : row) if (pixel >= 5 && pixel <= 7) pixel += 3;
            }
        }
        break;
    case Icon::Bulb:
        t.stamp(0, 0, {".......B", "..B....B....B", "...B.11111.B", "....1DDDDC1",
            "...1D22DDDC1", "BB.1D2DDDDC1.BB", "...1DDDDDDC1", "...1CDBDBDC1",
            "....1CBBBC1", "..B..1CDC1..B", ".B...1CCC1...B", ".....11111",
            ".....14431", ".....13331", "......111"});
        break;
    case Icon::Finish:
        t.card(0, 2, 5);
        t.stamp(3, 4, {"..........88",".........8A8","........8A98",".......8A98",
            "88....8A98","8A8..8A98","8AA88A98",".89AA98","..8998","...88"});
        break;
    case Icon::Manual:
        t.stamp(1, 0, {"...1111111111","..12222222221",".123333333331","11111111111111",
            "17676666666511","17676666666511","17672222226511","17676666666511","17672222226511",
            "17676666666511","17676666666511","17676666666511","17676666666511","1555555555551","1111111111111"});
        break;
    case Icon::Swatches:
        t.card(0, 0, 5);
        t.box(2, 2, 5, 8, 6);
        t.card(4, 2, 14);
        t.box(6, 4, 5, 8, 14);
        t.card(7, 4, 8);
        t.box(9, 6, 5, 8, 8);
        for (int y = 6; y < 14; ++y)
            for (int x = 9; x < 14; ++x) if ((x + y) % 3 == 0) t.box(x, y, 1, 1, 10);
        break;
    case Icon::Chart:
        t.box(0, 1, 1, 14, 1);
        t.box(0, 14, 16, 1, 1);
        for (int col = 0; col < 3; ++col) {
            const int y = 8 - col * 3;
            t.box(2 + 5 * col, y, 4, 14 - y, 1);
            t.box(3 + 5 * col, y + 1, 2, 13 - y, col == 0 ? 8 : col == 1 ? 14 : 6);
            t.box(3 + 5 * col, y + 1, 1, 12 - y, col == 0 ? 10 : col == 1 ? 15 : 7);
        }
        break;
    case Icon::Save:
        t.stamp(1, 0, {"1111111111111","16614444441661","16614441141661","16614441141661",
            "16614444441661","16611111111661","16666666666661","16111111111161","16122222222161",
            "16123333332161","16122222222161","16123333332161","16122222222161","15555555555551","11111111111111"});
        break;
    case Icon::Sound:
    case Icon::Mute:
        t.stamp(0, 1, {".......1","......D1",".....DD1","....DDD1","1111DCD1","1DDDDCD1",
            "1CCCBCD1","1CCCBCD1","1111BCD1","....1BD1",".....1B1","......11",".......1"});
        if (mark == Icon::Sound)
            t.stamp(9, 2, {"....5",".....5","..5..5","5..5..5",".5.5..5",".5.5..5",
                ".5.5..5","5..5..5","..5..5",".....5","....5"});
        else t.stamp(9, 4, {"EE...EE",".EE.EE.","..EEE..","..EEE..",".EE.EE.","EE...EE"});
        break;
    case Icon::Sheet:
        t.file();
        t.box(4, 5, 12, 11, 8);
        t.box(5, 6, 10, 9, 2);
        t.box(5, 6, 10, 2, 10);
        for (int i : {8, 11, 14}) t.box(5, i, 10, 1, 8);
        for (int i : {8, 11}) t.box(i, 6, 1, 9, 8);
        break;
    case Icon::Clock:
        t.stamp(0, 0, {".....11111","...117777711","..17222122271",".1722222222271",
            ".1222221222221","172222212222271","172222212222271","171222211112171",
            "172222222222271","172222222222271",".1222222222221",".1722222222271",
            "..17222122271","...117777711",".....11111"});
        break;
    case Icon::Info:
        t.stamp(0, 1, {"...555555555","..52222222225",".5222225522225","522222255222225",
            "522222222222225","522222555222225","522222255222225","522222255222225",
            "522222555522225",".5222222222225","..55222222255","...52555555","...55","...5"});
        break;
    case Icon::Trophy:
        t.stamp(0, 0, {"...111111111", "1111DDDDDDC1111","1CC1D2DCCCB1CC1","1B.1D2DCCCB1.B1",
            "1B.1D2DCCCB1.B1",".1B1DDCCCC1BB1","..11DDCCCB111","....1DCCB1",".....1111",
            "......1C1","......1C1","....11DCC11","...111111111","...1BBDDDDB1","..11111111111"});
        break;
    }
    return t;
}

Image iconImage(Icon mark, bool disabled, D style = D::Win98, bool dark = false) {
    auto tile = bitmap(mark);
    if (mark == Icon::Cards && style != D::Win98) {
        Tile emblem;
        if (style == D::BeOS) {
            emblem.stamp(0,0,{"....11","..117711","1177777711","1722227711","1726766711","1726666711",
                "172666671111","17666611DDCB1","156611DDDDCCB1",".151DDDDCCCCCB1","..1D22CCCCCCCB1",
                "..1DCCCCCCCCB1","...1CCCCCCBB1","....1CCCBB11",".....1BB11","......11"});
        } else if (style == D::Mac) {
            emblem = bitmap(Icon::Spade);
            mark = Icon::Spade;
        } else if (style == D::KDE) {
            emblem.stamp(0,0,{"......5555","..55..5225..55",".52255222255225",".52222222222225",
                "..522277772225","..527755557725","5522755225572255","5222752222572225",
                "5222752222572225","5522755225572255","..527755557725","..522277772225",
                ".52222222222225",".52255222255225","..55..5225..55","......5555"});
        } else if (style == D::CDE) {
            emblem.stamp(0,0,{".......DD","......D77D","...DD.D77D.DD","..D66DD77DD66D",
                "..D666DDDD666D",".DD66DDBBDD66DD","D77DDDBCCBDDD77D","D777DBCCCCBD777D",
                "D777DBCCCCBD777D","D77DDDBCCBDDD77D",".DD66DDBBDD66DD","..D666DDDD666D",
                "..D66DD77DD66D","...DD.D77D.DD","......D77D",".......DD"});
        } else if (style == D::NeXT) {
            emblem.stamp(0,0,{".......11",".....112211","...1122222211",".11222222222211",
                "1242222222222111","1444422222211111","1444444221111111","1444444111111111",
                "1444444111111111","1444444111111111","1444444111111111",".11444411111111",
                "...1144111111",".....111111",".......11"});
        }
        if (style == D::Warp) {
            emblem.stamp(0,0,{".....55555","...557777755","..57722277775",".5722666627775",".5726555562775",
                "572651111562775","572651221562775","572651221562775","572665555662775",
                ".5722666662275",".5772222227775","..57777777775","...557777755",".....55555"});
        } else if (style==D::Gnome) {
            emblem.stamp(0,0,{"........111","...11..12221.11","..1221.12221.121","..1221..111..11",
                "11.11","121...111111","11..112222221","...1222111221","..12221..111","..12221",
                "..122221","...12222111","....11222221","......12221",".......111"});
        } else if (style==D::Solaris) {
            emblem.stamp(0,1,{".......C","...C...C...C","....C11111C","....1DCCCD1",
                "...1DCCCCCD1",".CC1DCCCCCD1CC","...1DCCCCCD1","5555555555555555","..7777777777777",
                "55555555555555","..7777777777777","55555555555555"});
        } else if (style==D::Win31) emblem=bitmap(Icon::Cards);
        tile = emblem;
    }
    Image image{16, 16, std::vector<std::uint8_t>(16 * 16 * 4)};
    for (int i = 0; i < 256; ++i) {
        const auto idx = tile.dots[i/16][i%16];
        auto col = palette[idx];
        if (mark == Icon::Spade && idx) {
            constexpr Color spectrum[]{{84,166,53,255},{255,194,17,255},{248,126,25,255},
                {218,40,67,255},{146,62,163,255},{41,147,215,255}};
            col = spectrum[(i/16)*6/16];
        } else if (style == D::Mac || style == D::KDE || style == D::BeOS) {
            if (mark == Icon::Folder && (idx == 11 || idx == 12 || idx == 13)) {
                col = idx == 11 ? palette[5] : idx == 13 ? palette[7] :
                    style == D::Mac ? Color{139,165,205,255} : Color{60,134,210,255};
            }
            if (mark == Icon::Monitor && style == D::BeOS && (idx == 6 || idx == 7))
                col = idx == 6 ? palette[12] : palette[13];
        } else if (style == D::CDE && (idx == 6 || idx == 7)) {
            col = idx == 6 ? Color{13,100,106,255} : Color{105,206,199,255};
        } else if (style == D::NeXT && idx && idx != 14) {
            const auto v = static_cast<std::uint8_t>((col.r*3 + col.g*6 + col.b)/10);
            col = {v,v,v,255};
        }
        if (dark && idx && mark!=Icon::Spade) {
            // Preserve the outlines inside the 16-colour drawings, but give
            // their silhouette enough light to separate from dark chrome.
            const int x=i%16, y=i/16;
            const bool edge=x==0 || x==15 || y==0 || y==15 ||
                !tile.dots[y][x-1] || !tile.dots[y][x+1] || !tile.dots[y-1][x] || !tile.dots[y+1][x];
            if (edge && idx==1) col={161,181,202,255};
            else if (idx==5) col={52,96,170,255};
        }
        if (disabled && col.a) {
            const auto v = static_cast<std::uint8_t>(112 + (col.r + col.g + col.b) / 8);
            col = dark ? Color{std::uint8_t(v*2/3),std::uint8_t(v*2/3),std::uint8_t(v*2/3),255} : Color{v,v,v,255};
        }
        auto* dest = image.pixels.data() + 4 * i;
        dest[0] = col.r; dest[1] = col.g; dest[2] = col.b; dest[3] = col.a;
    }
    return image;
}

} // namespace

void icon(Painter& p, UiContext& c, Icon mark, float x, float y, bool disabled, float size, D style) {
    const auto key = "bc98:desk:" + std::to_string(static_cast<int>(mark)) + ":" +
                     std::to_string(static_cast<int>(style)) + (disabled ? ":off" : "") + (isDark(c) ? ":dark" : "");
    auto region = c.sprites.find(key);
    if (!region) region = c.sprites.get(key, iconImage(mark, disabled, style, isDark(c)));
    if (!region) return;
    const float px = std::round(size * c.scale);
    p.setSpriteAtlas(&c.sprites.atlas);
    p.drawSprite({std::round(x * c.scale), std::round(y * c.scale), px, px}, *region, {255,255,255,255}, 0);
}

void setWindowIcon(UiContext& c, Icon mark) {
    if (!c.window) return;
    // Integer multiples keep the small pixel art intact in the desktop switcher.
    std::array<Image,3> images{};
    images[0] = iconImage(mark, false);
    for (unsigned n : {2u,3u}) {
        const auto w = 16*n;
        auto& out = images[n-1];
        out = Image{w, w, std::vector<std::uint8_t>(w*w*4)};
        for (unsigned y = 0; y < w; ++y) {
            for (unsigned x = 0; x < w; ++x) {
                const auto* src = images[0].pixels.data() + 4 * (16 * (y/n) + x/n);
                std::copy_n(src, 4, out.pixels.data() + 4 * (w*y+x));
            }
        }
    }
    c.window->setIcon(images);
}

void bevel(Painter& p, UiContext& c, RectF r, bool pressed) {
    const auto light=isDark(c) ? c.theme.border : white;
    const auto shadow=isDark(c) ? Color{9,13,20,255} : shade;
    const auto hi = pressed ? shadow : light;
    const auto lo = pressed ? light : shadow;
    c.fill(p, {r.x, r.y, r.width, 1}, hi);
    c.fill(p, {r.x, r.y, 1, r.height}, hi);
    c.fill(p, {r.x, r.bottom()-1, r.width, 1}, lo);
    c.fill(p, {r.right()-1, r.y, 1, r.height}, lo);
}

namespace {
struct Tool {
    Icon mark;
    const char* command;
    const char* label;
    unsigned priority;
    bool separator{};
};
constexpr std::array<Tool, 13> tools{{
    {Icon::Cards, "game.new", "New Deal", 1},
    {Icon::Folder, "game.picker", "Games", 1},
    {Icon::Undo, "edit.undo", "Undo", 3, true},
    {Icon::Redo, "edit.redo", "Redo", 3},
    {Icon::Bulb, "edit.hint", "Hint", 1, true},
    {Icon::Finish, "edit.autocomplete", "Auto-Complete", 4},
    {Icon::Manual, "view.manual", "Rules", 2, true},
    {Icon::Swatches, "deck.catalog", "Deck & Table", 1},
    {Icon::Monitor, "view.desktop", "Desktop", 2},
    {Icon::Chart, "reports.stats", "Statistics", 4, true},
    {Icon::Save, "reports.pdf", "Save Report", 4},
    {Icon::Sound, "audio.mute", "", 0},
    {Icon::Sheet, "view.boss_key", "Boss Key", 2, true}
}};

class Command final : public Button {
public:
    explicit Command(Tool spec) : spec_(spec) {
        buttonSize = ButtonSize::Compact;
        focusCornerRadius = 0;
        minSize = {28.f, 28.f};
    }
    void paint(Painter& p, UiContext& c) override {
        const bool down = states.checked || (states.pressed && hovered);
        const auto style = styleOf(*this);
        const bool raised = style == D::NeXT || style == D::Mac || style == D::KDE ||
                            style == D::Win31 || style == D::Solaris || style == D::Warp;
        if (raised || (style != D::Win98 && states.enabled && (hovered || down))) {
            raisedPanel(p,c,bounds,style,down,states.enabled && hovered);
        } else {
            if (down) c.fill(p, bounds, states.checked ? c.theme.surfaceRaised : c.theme.surfacePressed);
            if (states.enabled && (hovered || down)) bevel(p, c, bounds, down);
        }
        const float offset = down ? 1.f : 0.f;
        const bool label = showLabel && spec_.label[0];
        const float x = bounds.x + offset + (label ? 7.f : (bounds.width - 16) / 2);
        const float y = bounds.y + offset + (bounds.height - 16) / 2;
        const auto mark = spec_.mark == Icon::Sound && states.checked ? Icon::Mute : spec_.mark;
        icon(p,c,mark,x,y,!states.enabled,16,mark == Icon::Cards ? D::Win98 : style);
        if (!label) return;
        const RectF r{x + 21, bounds.y + offset, bounds.width - 29, bounds.height};
        const auto enabledInk = isDark(c) ? c.theme.buttonText : down && (style == D::Mac || style == D::Win31) ? white : ink;
        c.text(p,r,spec_.label,states.enabled ? enabledInk : c.theme.textDisabled,13);
    }
    bool showLabel{};
private:
    Tool spec_;
};

class CommandBar final : public Widget {
public:
    explicit CommandBar(ActionRegistry& registry) : Widget(SemanticRole::ToolBar, "Commands") {
        semanticId = "app/toolbar";
        preferred.height = 36;
        flexShrink = 0;
        for (std::size_t i = 0; i < tools.size(); ++i) {
            const auto& spec = tools[i];
            auto& button = emplace<Command>(spec);
            buttons_[i] = &button;
            button.semanticId = "app/toolbar/" + std::string(spec.command);
            registry.bind(button, spec.command);
            if (const auto* action = registry.find(spec.command)) {
                button.tooltip = action->label;
                if (!action->shortcutHint.empty() && action->label.find('(') == std::string::npos)
                    button.tooltip += " (" + action->shortcutHint + ")";
            }
        }
    }

    void arrange(RectF box) override {
        setBounds(box);
        std::array<float, tools.size()> widths{};
        for (unsigned level = 4; ; --level) {
            float total = 24;
            for (std::size_t i = 0; i < tools.size(); ++i) {
                const auto& t = tools[i];
                buttons_[i]->showLabel = contextPtr() && t.priority != 0 && t.priority <= level;
                widths[i] = buttons_[i]->showLabel ? 36.f + std::ceil(contextPtr()->width(t.label,13)) : 30.f;
                total += widths[i] + (t.separator ? 12 : 2);
            }
            if (total <= box.width || level == 0) break;
        }
        float x = box.x + 12;
        for (std::size_t i = 0; i < tools.size(); ++i) {
            if (tools[i].separator) x += 10;
            if (tools[i].mark == Icon::Sound)
                x = std::max(x, box.right() - widths[i] - widths[i + 1] - 18);
            buttons_[i]->arrange({x, box.y + 3.f, widths[i], box.height - 6.f});
            x += widths[i] + 2;
        }
    }

    void paint(Painter& p, UiContext& c) override {
        const auto style = styleOf(*this);
        const auto highlight=isDark(c) ? c.theme.border : white;
        c.fill(p,bounds,c.theme.surface);
        bevel(p,c,bounds,false);
        if (style == D::CDE) {
            bevel(p,c,inset(bounds,2,2),true);
        } else if (style == D::KDE || style == D::BeOS) {
            for (int j=0; j<6; ++j) {
                c.fill(p,{bounds.x+5,bounds.y+6+j*4,3,2},highlight);
                c.fill(p,{bounds.x+5,bounds.y+6+j*4,2,1},c.theme.borderStrong);
            }
        } else if (style == D::Win98) {
            bevel(p,c,{bounds.x+4,bounds.y+5,3,bounds.height-10},false);
        }
        for (std::size_t i = 0; i < tools.size(); ++i) {
            if (!tools[i].separator) continue;
            const float x = buttons_[i]->bounds.x - 7;
            c.fill(p, {x, bounds.y + 6, 1, bounds.height - 12}, isDark(c) ? c.theme.surfaceSunken : shade);
            c.fill(p, {x + 1, bounds.y + 6, 1, bounds.height - 12}, highlight);
        }
    }
private:
    std::array<Command*, tools.size()> buttons_{};
};

class AboutButton final : public Button {
public:
    AboutButton() {
        semanticId = "app/brand";
        tooltip = "About BoringCards 98";
        preferred = {139, 25};
        focusCornerRadius = 0;
    }
    void paint(Painter& p, UiContext& c) override {
        if (hovered || states.pressed) bevel(p, c, bounds, states.pressed);
        const float x = bounds.x + 7 + (states.pressed ? 1 : 0);
        icon(p, c, Icon::Cards, x, bounds.y + 4, false, 16, styleOf(*this));
        c.text(p, {x + 21, bounds.y, 109, bounds.height}, "BoringCards 98", c.theme.accent, 14, false, false, 700);
    }
};

} // namespace

void finishMenu(MenuBar& bar, ActionRegistry& registry) {
    bar.gap = 0;
    bar.padding = 1;
    bar.insets = {4,0,5,0};
    for (auto& item : bar.children()) {
        item->minSize.height = 25.f;
        item->preferred.height = 25.f;
    }
    auto& space = bar.emplace<Widget>();
    space.flexGrow = 1;
    registry.bind(bar.emplace<AboutButton>(), "help.about");
}

void addToolbar(FlexBox& parent, ActionRegistry& registry) {
    parent.emplace<CommandBar>(registry);
}

Dialog::Dialog(std::string title, Icon mark) : ModalDialog(std::move(title)), mark_(mark) {
    auto& header = static_cast<FlexBox&>(*heading.parent());
    header.insets = {9,4,6,2};
    header.minSize.height = 30;
    heading.fontSize = 14;
    auto& close = *header.children().back();
    close.preferred = close.minSize = {24,24};
    buttonBar.insets = {14,9,14,11};
    body.insets = {14,12,14,12};
}

void Dialog::arrange(RectF box) {
    ModalDialog::arrange(box);
    auto* header = heading.parent();
    if (!header || !header->visible || !closable || !closeOnLeft(styleOf(*this))) return;
    auto& close = *header->children().back();
    auto label = heading.bounds;
    auto button = close.bounds;
    button.x = bounds.x+6;
    label.x = button.right()+6;
    label.width = std::max(1.f,bounds.right()-label.x-10);
    heading.arrange(label);
    close.arrange(button);
}

void Dialog::paint(Painter& p, UiContext& c) {
    c.fill(p,bounds,c.theme.surface);
}

void Dialog::paintForeground(Painter& p, UiContext& c) {
    const auto style = styleOf(*this);
    if (style == D::Mac || style == D::NeXT) c.outline(p,bounds,ink,0,1);
    else bevel(p,c,bounds,false);
    bevel(p,c,inset(bounds,1,1),false);
    const auto* header = heading.parent();
    if (!header || !header->visible) return;
    const RectF band{bounds.x+3,bounds.y+3,bounds.width-6,header->bounds.height-3};
    CloseBox close{};
    if (closable) {
        const auto& button = *header->children().back();
        close = {button.bounds,button.hovered,button.states.pressed,button.states.focused};
    }
    titleBand(p,c,band,style,mark_,accessibleName,{},{},false,close);
}

Status::Status() : Widget(SemanticRole::StatusBar, "Game status") {
    semanticId = "app/statusbar";
    preferred.height = 28;
    flexShrink = 0;
}

void Status::set(std::string prompt, int moves, int score, std::string time, bool casino) {
    prompt_ = std::move(prompt);
    moves_ = "Moves   " + std::to_string(moves);
    score_ = (casino ? "Bankroll   $" : "Score   ") + std::to_string(score);
    time_ = std::move(time);
    value = prompt_ + "    " + moves_ + "    " + score_ + "    " + time_;
    requestFrame();
}

void Status::paint(Painter& p, UiContext& c) {
    const auto highlight=isDark(c) ? c.theme.border : white;
    const auto textInk=isDark(c) ? c.theme.text : ink;
    const auto style = styleOf(*this);
    c.fill(p,bounds,c.theme.surface);
    if (style != D::Win98) bevel(p,c,bounds,false);
    const auto frame = [&](RectF r) {
        if (style == D::Mac) {
            c.fill(p,{r.right()-1,r.y+1,1,r.height-2},c.theme.border);
            c.fill(p,{r.right(),r.y+1,1,r.height-2},highlight);
        } else if (style == D::NeXT || style == D::CDE) {
            bevel(p,c,r,true);
            c.fill(p,inset(r,1,1),c.theme.surfaceRaised);
        } else if (style == D::BeOS) {
            c.surface(p,r,c.theme.surfaceRaised,2,c.theme.border,1);
        } else bevel(p,c,r,true);
    };
    const float y = bounds.y + 3;
    const float h = bounds.height - 6;
    float x = bounds.right() - 18;
    const auto part = [&](std::string_view text, float width, bool clock) {
        width = std::max(width, std::ceil(c.width(text, 13)) + (clock ? 34.f : 20.f));
        x -= width;
        const RectF r{x, y, width, h};
        frame(r);
        if (clock) icon(p,c,Icon::Clock,x+7,y+3,false,16,style);
        c.text(p, {x + (clock ? 20.f : 0.f), y, width - (clock ? 20.f : 0.f), h}, text, textInk, 13, true);
        x -= 3;
    };
    part(time_, 82, true);
    part(score_, 103, false);
    part(moves_, 93, false);
    if (x > 60) {
        frame({bounds.x + 3, y, x - bounds.x - 3, h});
        icon(p,c,Icon::Info,bounds.x+9,y+3,false,16,style);
        c.text(p, {bounds.x + 31, y, x - bounds.x - 39, h}, prompt_, textInk, 13);
    }
    if (style == D::BeOS || style == D::Mac || style == D::KDE) {
        for (int i=0; i<3; ++i) {
            for (int j=0; j<12-i*4; ++j) {
                const float dx = bounds.right()-15+j+i*4;
                const float dy = bounds.bottom()-4-j;
                c.fill(p,{dx+1,dy,1,1},highlight);
                c.fill(p,{dx,dy,1,1},c.theme.borderStrong);
            }
        }
        return;
    }
    for (int row = 0; row < 3; ++row) {
        for (int i = 0; i <= row; ++i) {
            const float dx = bounds.right() - 4 - i * 4;
            const float dy = bounds.bottom() - 12 + row * 4;
            c.fill(p, {dx, dy, 3, 3}, highlight);
            c.fill(p, {dx, dy, 2, 2}, isDark(c) ? c.theme.surfaceSunken : shade);
        }
    }
}
} // namespace bc98::desktop
