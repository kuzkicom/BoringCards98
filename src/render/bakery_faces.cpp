// SPDX-License-Identifier: GPL-3.0-only
#include "bakery_detail.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>

namespace bc98::detail {

namespace {

constexpr unsigned kW = CardMetrics::kCardWidth;
constexpr unsigned kH = CardMetrics::kCardHeight;
constexpr float kCardInset = 1.5f;
constexpr float kCardCornerR = 6.0f;

struct PipPos {
    float x;
    float y;
    bool flip;
};

constexpr std::array<PipPos, 1> kPips1{{{0.0f, 0.0f, false}}};
constexpr std::array<PipPos, 2> kPips2{{{0.0f, -0.82f, false}, {0.0f, 0.82f, true}}};
constexpr std::array<PipPos, 3> kPips3{{{0.0f, -0.84f, false}, {0.0f, 0.0f, false}, {0.0f, 0.84f, true}}};
constexpr std::array<PipPos, 4> kPips4{{{-0.64f, -0.82f, false}, {0.64f, -0.82f, false},
                                        {-0.64f, 0.82f, true}, {0.64f, 0.82f, true}}};
constexpr std::array<PipPos, 5> kPips5{{{-0.64f, -0.82f, false}, {0.64f, -0.82f, false}, {0.0f, 0.0f, false},
                                        {-0.64f, 0.82f, true}, {0.64f, 0.82f, true}}};
constexpr std::array<PipPos, 6> kPips6{{{-0.64f, -0.82f, false}, {0.64f, -0.82f, false},
                                        {-0.64f, 0.0f, false}, {0.64f, 0.0f, false},
                                        {-0.64f, 0.82f, true}, {0.64f, 0.82f, true}}};
constexpr std::array<PipPos, 7> kPips7{{{-0.64f, -0.82f, false}, {0.64f, -0.82f, false}, {0.0f, -0.41f, false},
                                        {-0.64f, 0.0f, false}, {0.64f, 0.0f, false},
                                        {-0.64f, 0.82f, true}, {0.64f, 0.82f, true}}};
constexpr std::array<PipPos, 8> kPips8{{{-0.64f, -0.82f, false}, {0.64f, -0.82f, false}, {0.0f, -0.42f, false},
                                        {-0.64f, 0.0f, false}, {0.64f, 0.0f, false}, {0.0f, 0.42f, true},
                                        {-0.64f, 0.82f, true}, {0.64f, 0.82f, true}}};
constexpr std::array<PipPos, 9> kPips9{{{-0.66f, -0.85f, false}, {0.66f, -0.85f, false},
                                        {-0.66f, -0.29f, false}, {0.66f, -0.29f, false}, {0.0f, 0.0f, false},
                                        {-0.66f, 0.29f, true}, {0.66f, 0.29f, true},
                                        {-0.66f, 0.85f, true}, {0.66f, 0.85f, true}}};
constexpr std::array<PipPos, 10> kPips10{{{-0.66f, -0.85f, false}, {0.66f, -0.85f, false}, {0.0f, -0.56f, false},
                                          {-0.66f, -0.29f, false}, {0.66f, -0.29f, false},
                                          {-0.66f, 0.29f, true}, {0.66f, 0.29f, true}, {0.0f, 0.56f, true},
                                          {-0.66f, 0.85f, true}, {0.66f, 0.85f, true}}};

struct PipSpan {
    const PipPos* data;
    std::size_t size;
};

PipSpan layoutForRank(std::uint8_t rank) noexcept {
    static constexpr std::array<PipSpan, 11> kTable{{
        {nullptr, 0},
        {kPips1.data(), kPips1.size()}, {kPips2.data(), kPips2.size()},
        {kPips3.data(), kPips3.size()}, {kPips4.data(), kPips4.size()},
        {kPips5.data(), kPips5.size()}, {kPips6.data(), kPips6.size()},
        {kPips7.data(), kPips7.size()}, {kPips8.data(), kPips8.size()},
        {kPips9.data(), kPips9.size()}, {kPips10.data(), kPips10.size()},
    }};
    return rank <= 10u ? kTable[rank] : kTable[0];
}

struct StyleTheme {
    Color ink;
    Color accent;
    Color mat;
    Color frameBorder;
    PipMode pipMode;
    BlitOptions artOpts;
};

Color standardSuitColor(Card card) noexcept {
    return card.isRed() ? rgb(187, 15, 32) : rgb(13, 21, 33);
}

Color fourColorSuitColor(Card card) noexcept {
    if (card.isJoker()) return card.isRed() ? rgb(186, 30, 38) : rgb(26, 86, 178);
    static constexpr std::array<Color, 4> kColors{{
        rgb(24, 28, 34),   // Classic Black Spades
        rgb(196, 28, 34),  // Classic Crimson Hearts
        rgb(24, 118, 52),  // Tournament Green Clubs
        rgb(26, 86, 178),  // Tournament Blue Diamonds
    }};
    return kColors[static_cast<std::size_t>(card.suit()) & 3u];
}

std::string_view courtAssetPath(Card card) noexcept {
    if (card.rank() == Rank::SmallJoker) return "cards/courts/joker_small.png";
    if (card.rank() == Rank::BigJoker) return "cards/courts/joker_big.png";
    if (card.rank() == Rank::Ace && card.suit() == Suit::Spades) return "cards/courts/ace_spades.png";
    if (card.rankValue() < 11u || card.rankValue() > 13u) return {};
    static constexpr std::array<std::array<std::string_view, 4>, 3> kCourts{{
        {"cards/courts/jack_spades.png", "cards/courts/jack_hearts.png",
         "cards/courts/jack_clubs.png", "cards/courts/jack_diamonds.png"},
        {"cards/courts/queen_spades.png", "cards/courts/queen_hearts.png",
         "cards/courts/queen_clubs.png", "cards/courts/queen_diamonds.png"},
        {"cards/courts/king_spades.png", "cards/courts/king_hearts.png",
         "cards/courts/king_clubs.png", "cards/courts/king_diamonds.png"},
    }};
    return kCourts[static_cast<std::size_t>(card.rankValue() - 11u)][static_cast<std::size_t>(card.suit()) & 3u];
}

bool hasPortraitArt(Card card) noexcept {
    return !courtAssetPath(card).empty();
}

void drawCornerRankInto(RgbaImage& corner, float cx, float cy, std::uint8_t rank,
                        float pxSize, int maxWidth, Color ink) {
    if (rank == 10u) {
        drawCondensedTen(corner, cx, cy, pxSize, 0.78f, maxWidth, ink);
        return;
    }
    drawTextCentered(corner, cx, cy, rankLabel(rank), pxSize, ink, maxWidth);
}

void printIndices(RgbaImage& img, Card card, const StyleTheme& theme, int scale,
                  bool large, bool textOnly) {
    RgbaImage corner = makeImage(56 * scale, 100 * scale, rgb(0, 0, 0, 0));
    const float cx = (large ? 29.f : 22.f) * scale;
    const float cy = (large ? 32.f : 25.f) * scale;
    const int width = (large ? 40 : 29) * scale;
    const float size = (large ? 56.f : 41.f) * scale;
    const float below = (large ? 75.f : 56.f) * scale;
    if (card.isJoker()) {
        drawTextCentered(corner, cx, cy, card.isRed() ? "B" : "S", size, theme.ink, width);
        drawTextCentered(corner, cx, below, "J", size * .8f, theme.ink, width);
    } else {
        drawCornerRankInto(corner, cx, cy, card.rankValue(), size, width, theme.ink);
        // Keep a solid index on the draft deck so the halftone never
        // erases a suit in the exposed strip of an overlapping hand.
        if (textOnly)
            drawTextCentered(corner, cx, below, suitLetter(card.suit()), 32.f * scale, theme.ink, width);
        else
            drawSuitPip(corner, card.suit(), cx, below, (large ? 17.f : 11.8f) * scale,
                        theme.ink, theme.pipMode == PipMode::Dithered ? PipMode::Solid : theme.pipMode, false);
    }
    compositeCornerMirrored(img, corner);
}

// ---------------------------------------------------------------------------
// Fallback illustrations when PNG rasters are absent (BC98_ENGINE_ONLY=ON)
// ---------------------------------------------------------------------------

void drawJokerSealFallback(RgbaImage& img, bool big, float cx, float cy, float r,
                           Color ink, Color accent, bool hollow) noexcept {
    strokeCircle(img, cx, cy, r, big ? 2.8f : 1.8f, ink);
    strokeCircle(img, cx, cy, r - 6.0f, 1.2f, accent);
    if (!big) {
        const int halfBar = static_cast<int>(std::lround(r * 0.64f));
        const int barH = std::max(5, static_cast<int>(std::lround(r * 0.36f)));
        if (hollow) strokeRect(img, static_cast<int>(cx) - halfBar, static_cast<int>(cy) - barH / 2, halfBar * 2, barH, 2, ink);
        else fillRect(img, static_cast<int>(cx) - halfBar, static_cast<int>(cy) - barH / 2, halfBar * 2, barH, ink);
        return;
    }
    for (int i = 0; i < 8; ++i) {
        const float ang = static_cast<float>(i) * 0.78539816f;
        drawLine(img, cx + std::cos(ang) * (r - 2.0f), cy + std::sin(ang) * (r - 2.0f),
                 cx + std::cos(ang) * (r + 6.0f), cy + std::sin(ang) * (r + 6.0f), 2.2f, accent);
    }
    const float s = r * 0.48f;
    strokeCircle(img, cx, cy, s, 1.8f, ink);
    drawLine(img, cx - s, cy, cx + s, cy, 2.0f, ink);
    drawLine(img, cx, cy - s, cx, cy + s, 2.0f, ink);
}

void drawCourtCrownFallback(RgbaImage& img, std::uint8_t rank, int cx, int baseY, Color ink, Color accent) noexcept {
    if (rank == 13u) {
        fillRect(img, cx - 26, baseY, 52, 6, accent);
        drawLine(img, static_cast<float>(cx - 26), static_cast<float>(baseY),
                 static_cast<float>(cx - 29), static_cast<float>(baseY - 15), 3.4f, accent);
        drawLine(img, static_cast<float>(cx), static_cast<float>(baseY),
                 static_cast<float>(cx), static_cast<float>(baseY - 18), 3.4f, accent);
        drawLine(img, static_cast<float>(cx + 26), static_cast<float>(baseY),
                 static_cast<float>(cx + 29), static_cast<float>(baseY - 15), 3.4f, accent);
        fillCircle(img, static_cast<float>(cx), static_cast<float>(baseY - 20), 2.8f, ink);
    } else if (rank == 12u) {
        drawLine(img, static_cast<float>(cx - 24), static_cast<float>(baseY + 2),
                 static_cast<float>(cx + 24), static_cast<float>(baseY + 2), 2.8f, accent);
        drawLine(img, static_cast<float>(cx - 22), static_cast<float>(baseY + 2),
                 static_cast<float>(cx - 14), static_cast<float>(baseY - 12), 2.4f, accent);
        drawLine(img, static_cast<float>(cx - 14), static_cast<float>(baseY - 12),
                 static_cast<float>(cx), static_cast<float>(baseY - 3), 2.4f, accent);
        drawLine(img, static_cast<float>(cx), static_cast<float>(baseY - 3),
                 static_cast<float>(cx + 14), static_cast<float>(baseY - 12), 2.4f, accent);
        drawLine(img, static_cast<float>(cx + 14), static_cast<float>(baseY - 12),
                 static_cast<float>(cx + 22), static_cast<float>(baseY + 2), 2.4f, accent);
        fillCircle(img, static_cast<float>(cx), static_cast<float>(baseY - 16), 3.0f, accent);
    } else {
        fillRoundedRect(img, static_cast<float>(cx - 24), static_cast<float>(baseY - 14), 48.0f, 13.0f, 3.5f, ink);
        fillRect(img, cx - 28, baseY - 2, 56, 4, accent);
    }
}

void drawPortraitFallback(RgbaImage& img, Card card, int fx, int fy, int fw, int fh, const StyleTheme& theme) {
    const int cx = fx + fw / 2;
    const int cy = fy + fh / 2;
    fillRect(img, fx, fy, fw, fh, theme.mat);
    strokeRect(img, fx, fy, fw, fh, 1, theme.frameBorder);
    strokeRect(img, fx + 4, fy + 4, fw - 8, fh - 8, 1, theme.accent);
    if (card.isJoker()) {
        const bool big = card.rank() == Rank::BigJoker;
        const bool hollow = (theme.pipMode == PipMode::Outline);
        drawJokerSealFallback(img, big, static_cast<float>(cx), static_cast<float>(cy - 26),
                              std::min(28.0f, static_cast<float>(fw) * 0.24f), theme.ink, theme.accent, hollow);
        drawTextCentered(img, static_cast<float>(cx), static_cast<float>(cy + 26), big ? "BIG" : "SMALL", 22.0f, theme.ink, fw - 18);
        drawTextCentered(img, static_cast<float>(cx), static_cast<float>(cy + 52), "JOKER", 18.0f, theme.accent, fw - 18);
        return;
    }
    if (card.rank() == Rank::Ace && card.suit() == Suit::Spades) {
        const float r = std::min(42.0f, static_cast<float>(fw) * 0.34f);
        strokeCircle(img, static_cast<float>(cx), static_cast<float>(cy), r + 9.0f, 1.8f, theme.accent);
        strokeCircle(img, static_cast<float>(cx), static_cast<float>(cy), r + 4.0f, 1.2f, theme.ink);
        drawSuitPip(img, Suit::Spades, static_cast<float>(cx), static_cast<float>(cy), r, theme.ink, theme.pipMode, false);
        return;
    }
    fillRect(img, fx + 6, cy, fw - 12, 1, theme.frameBorder);
    drawCourtCrownFallback(img, card.rankValue(), cx, cy - 44, theme.ink, theme.accent);
    drawTextCentered(img, static_cast<float>(cx), static_cast<float>(cy - 18), rankLabel(card.rankValue()), 36.0f, theme.ink, fw - 24);
    drawSuitPip(img, card.suit(), static_cast<float>(fx + 22), static_cast<float>(fy + fh - 26), 9.0f, theme.ink, theme.pipMode, true);
    drawSuitPip(img, card.suit(), static_cast<float>(fx + fw - 22), static_cast<float>(fy + fh - 26), 9.0f, theme.ink, theme.pipMode, true);
    drawTextCentered(img, static_cast<float>(cx), static_cast<float>(cy + 24), rankWord(card.rankValue()), 18.0f, theme.ink, fw - 18);
    drawTextCentered(img, static_cast<float>(cx), static_cast<float>(cy + 46), suitWord(card.suit()), 15.0f, theme.accent, fw - 18);
}

void drawPortrait(RgbaImage& img, Card card, const StyleTheme& theme, int scale, bool large) {
    const bool court = card.rankValue() >= 11 && card.rankValue() <= 13;
    const int frameW = large ? 100 : (court ? 122 : 120);
    const int frameH = large ? 176 : 214;
    const int x = (200 - frameW) / 2;
    const int y = (280 - frameH) / 2;
    if (const auto raster = loadBakeryRaster(courtAssetPath(card))) {
        const auto fit = computeFitRect(raster->width, raster->height, x * scale, y * scale,
                                        frameW * scale, frameH * scale);
        fillRect(img, fit.x, fit.y, fit.w, fit.h, theme.mat);
        blitImageResized(img, *raster, fit.x, fit.y, fit.w, fit.h, theme.artOpts);
        return;
    }
    auto portrait = makeImage(frameW, frameH, theme.mat);
    drawPortraitFallback(portrait, card, 0, 0, frameW, frameH, theme);
    blitImageResized(img, portrait, x * scale, y * scale, frameW * scale, frameH * scale, {});
}

void drawPlainText(RgbaImage& img, Card card, Color ink, int scale, bool dark) {
    const auto muted = dark ? rgb(181,193,208) : rgb(87,91,98);
    for (int y : {89, 191})
        fillRect(img, 32 * scale, y * scale, 136 * scale, scale, rgb(156, 154, 150));
    drawTextCentered(img, 100 * scale, 115 * scale, rankWord(card.rankValue()), 30 * scale, ink, 148 * scale);
    if (!card.isJoker())
        drawTextCentered(img, 100 * scale, 141 * scale, "OF", 16 * scale, muted, 60 * scale);
    const auto word = card.isJoker() ? "JOKER" : suitWord(card.suit());
    drawTextCentered(img, 100 * scale, 166 * scale, word, 24 * scale, ink, 148 * scale);
}

void drawPips(RgbaImage& img, Card card, const StyleTheme& theme, int scale, bool large) {
    const auto r = card.rankValue();
    if (large || r == 1) {
        drawSuitPip(img, card.suit(), 100 * scale, 140 * scale, (large ? 46 : 40) * scale,
                    theme.ink, theme.pipMode, false);
        return;
    }
    const PipSpan span = layoutForRank(r);
    const float pipR = (r >= 9 ? 16.5f : 18.5f) * scale;
    for (std::size_t i = 0; i < span.size; ++i) {
        const float px = (100.f + span.data[i].x * 55.f) * scale;
        const float py = (140.f + span.data[i].y * 104.f) * scale;
        drawSuitPip(img, card.suit(), px, py, pipR, theme.ink, theme.pipMode, span.data[i].flip);
    }
}

// Night stock uses the same rank and suit masks, including the compressed
// indices. Keep the coloured court illustrations on a small ivory inset.
StyleTheme nightTheme(Card card, FaceStyle style) {
    const Color pearl=rgb(241,241,231), coral=rgb(255,122,123);
    Color ink=card.isRed() ? coral : pearl;
    Color stock=rgb(39,49,65);
    auto mode=PipMode::Solid;
    BlitOptions art{BlitFilter::TintMultiply,rgb(231,222,202),stock};
    switch (style) {
    case FaceStyle::WarmIvory:
    case FaceStyle::ClassicCream:
        stock=style==FaceStyle::WarmIvory ? rgb(60,49,46) : rgb(58,44,33);
        ink=card.isRed() ? rgb(255,141,122) : rgb(255,232,184);
        art.tint=rgb(243,210,158);
        break;
    case FaceStyle::MonochromePrint:
        stock=rgb(43,45,49);
        ink=pearl;
        if (card.isRed()) mode=PipMode::Outline;
        art={BlitFilter::DarkInvert,ink,stock};
        break;
    case FaceStyle::DraftHalftone:
        stock=rgb(47,46,48);
        mode=PipMode::Dithered;
        art={BlitFilter::HalftoneDither,ink,stock};
        break;
    case FaceStyle::FourColorDeck:
        if (!card.isJoker()) {
            if (card.suit()==Suit::Clubs) ink=rgb(108,227,167);
            if (card.suit()==Suit::Diamonds) ink=rgb(116,190,255);
        }
        break;
    case FaceStyle::HighContrast:
        stock=rgb(4,7,12);
        ink=card.isRed() ? rgb(255,132,132) : rgb(255,255,255);
        break;
    default: break;
    }
    if (card.suit()==Suit::Spades && card.rank()==Rank::Ace)
        art={BlitFilter::DarkInvert,ink,stock};
    return {ink,shadeColor(ink,-40),stock,rgb(137,150,169),mode,art};
}

StyleTheme printTheme(Card card, FaceStyle style, bool dark) {
    if (dark && style!=FaceStyle::DarkSlateDeck) return nightTheme(card,style);
    const auto ink = standardSuitColor(card);
    const auto stock = rgb(255, 255, 253);
    const auto line = rgb(38, 42, 52);
    const auto accent = card.isRed() ? rgb(178, 82, 86) : rgb(79, 91, 114);
    switch (style) {
    case FaceStyle::PlainTextDeck:
        return {ink, accent, rgb(248, 247, 243), line, PipMode::Solid, {}};
    case FaceStyle::WarmIvory:
    case FaceStyle::ClassicCream: {
        const auto mat = style == FaceStyle::WarmIvory ? rgb(246, 240, 224) : rgb(245, 233, 198);
        return {card.isRed() ? rgb(168, 27, 34) : rgb(30, 28, 26), rgb(162, 134, 86), mat,
                rgb(112, 99, 81), PipMode::Solid, {BlitFilter::TintMultiply, mat, mat}};
    }
    case FaceStyle::MonochromePrint: {
        const auto paper = rgb(242, 242, 240);
        return {rgb(18, 20, 24), rgb(92, 94, 96), paper, line,
                card.isRed() ? PipMode::Outline : PipMode::Solid, {BlitFilter::Monochrome, stock, paper}};
    }
    case FaceStyle::DraftHalftone: {
        const auto paper = rgb(236, 232, 220);
        const auto dye = card.isRed() ? rgb(144, 30, 35) : rgb(38, 40, 44);
        return {dye, accent, paper, line, PipMode::Dithered, {BlitFilter::HalftoneDither, dye, paper}};
    }
    case FaceStyle::HighContrast:
        return {card.isRed() ? rgb(206, 0, 16) : rgb(0, 0, 0), line,
                rgb(255, 255, 255), rgb(0, 0, 0), PipMode::Solid, {}};
    case FaceStyle::DarkSlateDeck: {
        const auto slate = rgb(34, 38, 44);
        const auto dye = card.isRed() ? rgb(255, 126, 118) : rgb(245, 247, 250);
        return {dye, rgb(146, 154, 166), slate, rgb(134, 142, 154), PipMode::Solid,
                {BlitFilter::DarkInvert, dye, slate}};
    }
    case FaceStyle::FourColorDeck: {
        const auto dye = fourColorSuitColor(card);
        return {dye, shadeColor(dye, 60), rgb(253, 253, 251), dye, PipMode::Solid, {}};
    }
    default:
        return {ink, accent, stock, line, PipMode::Solid, {}};
    }
}

void tintStock(RgbaImage& img, Color base, FaceStyle style, int scale, bool dark) {
    if (dark && style!=FaceStyle::DarkSlateDeck) {
        // The burnish is registered to the top of the same 280-unit sheet
        // on short bands and full faces so their exposed edges match.
        if (style==FaceStyle::HighContrast) return;
        for (unsigned y=0; y<img.height; ++y) {
            const float dy=float(y)/(140*scale)-1;
            for (unsigned x=0; x<img.width; ++x) {
                const float dx=float(x)/(100*scale)-1;
                const int grain=int(hash2D(x,y,5150u)%3)-1;
                setPixel(img,x,y,shadeColor(base,grain+int(3-4*(dx*dx+dy*dy)-3*dy)));
            }
        }
        return;
    }
    if (style == FaceStyle::FourColorDeck) {
        return;
    }
    if (style == FaceStyle::WarmIvory) {
        strokeRect(img, 5 * scale, 5 * scale, 190 * scale, 270 * scale, scale, rgb(216, 206, 186));
        return;
    }
    if (style != FaceStyle::ClassicCream && style != FaceStyle::MonochromePrint &&
        style != FaceStyle::DraftHalftone && style != FaceStyle::DarkSlateDeck) return;
    const float amp = style == FaceStyle::ClassicCream || style == FaceStyle::DarkSlateDeck ? 7.5f : 3.5f;
    for (unsigned y = 0; y < img.height; ++y) {
        const float dy = (2.f * y + 1.f) / img.height - 1.f;
        for (unsigned x = 0; x < img.width; ++x) {
            const float dx = (2.f * x + 1.f) / img.width - 1.f;
            const int age = static_cast<int>(std::lround((dx * dx + dy * dy) * amp));
            const int grain = static_cast<int>(hash2D(x, y, 5150u) % 5) - 2;
            setPixel(img, x, y, shadeColor(base, grain - age));
        }
    }
}

// When another card covers the body, set the index horizontally. This
// keeps a suit visible even when a long stack has to close up.
RgbaImage composeBand(Card card, FaceStyle style, int scale, bool dark) {
    const auto t = printTheme(card, style, dark);
    auto img = makeImage(kW * scale, 90 * scale, t.mat);
    tintStock(img, t.mat, style, scale, dark);
    const bool large = style == FaceStyle::LargePrintDeck;
    const int y = (large ? 34 : 31) * scale;
    const int cx = (large ? 32 : 27) * scale;
    const int sx = (large ? 79 : 66) * scale;
    drawCornerRankInto(img, cx, y, card.rankValue(), (large ? 61 : 50) * scale,
                       (large ? 42 : 35) * scale, t.ink);
    if (style == FaceStyle::PlainTextDeck)
        drawTextCentered(img, sx, y, suitLetter(card.suit()), 42 * scale, t.ink, 36 * scale);
    else
        drawSuitPip(img, card.suit(), sx, y, (large ? 21 : 18) * scale, t.ink,
                    t.pipMode == PipMode::Dithered ? PipMode::Solid : t.pipMode, false);
    if (style == FaceStyle::FourColorDeck)
        strokeRect(img, 5 * scale, 5 * scale, 190 * scale, 270 * scale, scale, shadeColor(t.ink, dark ? -74 : 90));
    return img;
}

RgbaImage composeFace(Card card, FaceStyle style, int scale, bool cut, bool dark) {
    const StyleTheme theme = printTheme(card, style, dark);
    auto img = makeImage(kW * scale, kH * scale, theme.mat);
    const bool large = style == FaceStyle::LargePrintDeck;
    const bool text = style == FaceStyle::PlainTextDeck;
    tintStock(img, theme.mat, style, scale, dark);
    printIndices(img, card, theme, scale, large, text);
    if (text) drawPlainText(img, card, theme.ink, scale, dark);
    else if (hasPortraitArt(card)) drawPortrait(img, card, theme, scale, large);
    else drawPips(img, card, theme, scale, large);
    if (style == FaceStyle::FourColorDeck)
        strokeRect(img, 5 * scale, 5 * scale, 190 * scale, 270 * scale, scale, shadeColor(theme.ink, dark ? -74 : 90));
    if (cut)
        finalizeCardFrame(img, theme.frameBorder, style == FaceStyle::HighContrast ? 2.f : 1.2f,
                          kCardInset, kCardCornerR);
    return img;
}

} // namespace
} // namespace bc98::detail

namespace bc98 {

RgbaImage bakeCardFace(Card card, FaceStyle style) {
    return detail::composeFace(card, style, 1, true, false);
}

RgbaImage printCardBand(Card card, FaceStyle style, unsigned width, unsigned height, bool dark) {
    return detail::filterPlate(detail::composeBand(card, style, width > 156 ? 2 : 1, dark), width, height);
}

RgbaImage printCardFace(Card card, FaceStyle style, unsigned width, unsigned height, bool dark) {
    const auto master = detail::composeFace(card, style, width > 156 ? 2 : 1, false, dark);
    return detail::filterPlate(master, width, height);
}

} // namespace bc98
