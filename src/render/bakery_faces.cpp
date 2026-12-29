// SPDX-License-Identifier: GPL-3.0-only
#include "bc98/bakery.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>

namespace bc98::detail {

struct Color {
    std::uint8_t r;
    std::uint8_t g;
    std::uint8_t b;
    std::uint8_t a;
};

constexpr Color rgb(std::uint8_t r, std::uint8_t g, std::uint8_t b, std::uint8_t a = 255) noexcept {
    return {r, g, b, a};
}

enum class TextAlign : std::uint8_t { Left, Center, Right };
enum class PipMode : std::uint8_t { Solid, Outline, Dithered };

enum class BlitFilter : std::uint8_t {
    None = 0,
    TintMultiply = 1,
    RecolorMask = 2,
    PhotocopyMono = 3,
    DotMatrixDither = 4,
    MicroficheNeg = 5,
};

struct BlitOptions {
    BlitFilter filter{BlitFilter::None};
    Color tint{255, 255, 255, 255};
    Color bgColor{255, 255, 255, 255};
    bool rot180{false};
};

struct FitRect {
    int x;
    int y;
    int w;
    int h;
};

RgbaImage makeImage(unsigned w, unsigned h, Color fill);
Color shadeColor(Color c, int delta) noexcept;
void blendPixel(RgbaImage& img, int x, int y, Color c) noexcept;
std::uint32_t hash2D(int x, int y, std::uint32_t seed) noexcept;
void fillRect(RgbaImage& img, int x, int y, int w, int h, Color c) noexcept;
void strokeRect(RgbaImage& img, int x, int y, int w, int h, int t, Color c) noexcept;
void fillRoundedRect(RgbaImage& img, float x, float y, float w, float h, float r, Color c) noexcept;
void fillCircle(RgbaImage& img, float cx, float cy, float r, Color c) noexcept;
void strokeCircle(RgbaImage& img, float cx, float cy, float r, float t, Color c) noexcept;
void drawLine(RgbaImage& img, float ax, float ay, float bx, float by, float t, Color c) noexcept;
void finalizeCardFrame(RgbaImage& img, Color border, float borderThick, float inset, float cornerR) noexcept;
void drawSuitPip(RgbaImage& img, Suit suit, float cx, float cy, float radius, Color c, PipMode mode, bool flipY);
void drawText5x7(RgbaImage& img, int x, int y, std::string_view text, int scale, Color c, TextAlign align, bool rot180) noexcept;
void drawText8x12(RgbaImage& img, int x, int y, std::string_view text, int scale, Color c, TextAlign align, bool rot180) noexcept;
std::string_view rankLabel(std::uint8_t rank) noexcept;
std::string_view rankWord(std::uint8_t rank) noexcept;
std::string_view suitWord(Suit suit) noexcept;
std::string_view suitLetter(Suit suit) noexcept;
std::shared_ptr<const RgbaImage> loadBakeryRaster(std::string_view relativePath);
FitRect computeFitRect(unsigned srcW, unsigned srcH, int frameX, int frameY, int frameW, int frameH) noexcept;
void blitImageResized(RgbaImage& dst, const RgbaImage& src, int dstX, int dstY,
                      int dstW, int dstH, const BlitOptions& opts) noexcept;

namespace {

constexpr unsigned kW = CardMetrics::kCardWidth;
constexpr unsigned kH = CardMetrics::kCardHeight;
constexpr float kCardInset = 1.5f;
constexpr float kCardCornerR = 5.0f;

// Central portrait frame bounds (x=28..132, y=24..200).
constexpr int kFrameX = 28;
constexpr int kFrameY = 24;
constexpr int kFrameW = 104;
constexpr int kFrameH = 176;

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
    return card.isRed() ? rgb(184, 30, 36) : rgb(22, 26, 32);
}

Color motelSuitColor(Card card) noexcept {
    return card.isRed() ? rgb(172, 38, 38) : rgb(32, 34, 38);
}

Color fourColorSuitColor(Card card) noexcept {
    if (card.isJoker()) return card.isRed() ? rgb(158, 38, 48) : rgb(40, 68, 102);
    static constexpr std::array<Color, 4> kColors{{
        rgb(40, 68, 102),  // Muted Slate Spades
        rgb(168, 36, 46),  // Muted Crimson Hearts
        rgb(46, 102, 54),  // Muted Green Clubs
        rgb(174, 110, 26), // Muted Ochre Diamonds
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

// Condensed crisp playing-card "10" index (9*scale px wide, 10*scale px tall).
void drawCondensedTen(RgbaImage& img, int cx, int y, int scale, Color c, bool rot180) noexcept {
    static constexpr std::array<std::uint16_t, 10> kRows{{
        0x19E, 0x1BF, 0x0B3, 0x0B3, 0x0B3,
        0x0B3, 0x0B3, 0x0B3, 0x1BF, 0x19E,
    }};
    const int boxW = 9 * scale;
    const int boxH = 10 * scale;
    const int boxX = cx - boxW / 2;
    const int boxY = rot180 ? (y + 2 * scale) : y;
    for (int row = 0; row < 10; ++row) {
        for (int col = 0; col < 9; ++col) {
            if (((kRows[static_cast<std::size_t>(row)] >> (8 - col)) & 1u) == 0u) continue;
            for (int sy = 0; sy < scale; ++sy) {
                for (int sx = 0; sx < scale; ++sx) {
                    const int lx = col * scale + sx;
                    const int ly = row * scale + sy;
                    const int px = boxX + (rot180 ? (boxW - 1 - lx) : lx);
                    const int py = boxY + (rot180 ? (boxH - 1 - ly) : ly);
                    blendPixel(img, px, py, c);
                }
            }
        }
    }
}

void drawCornerRank(RgbaImage& img, int cx, int y, std::uint8_t rank, Color c, bool rot180) noexcept {
    if (rank == 10u) {
        drawCondensedTen(img, cx, y, 2, c, rot180);
        return;
    }
    drawText8x12(img, cx, y, rankLabel(rank), 2, c, TextAlign::Center, rot180);
}

void drawCornerIndices(RgbaImage& img, Card card, Color ink, PipMode mode) {
    drawCornerRank(img, 15, 10, card.rankValue(), ink, false);
    drawSuitPip(img, card.suit(), 15.5f, 40.5f, 7.2f, ink, mode, false);
    drawCornerRank(img, 145, 190, card.rankValue(), ink, true);
    drawSuitPip(img, card.suit(), 144.5f, 183.5f, 7.2f, ink, mode, true);
}

void drawJokerCorners(RgbaImage& img, bool big, Color ink) noexcept {
    const std::string_view prefix = big ? "B" : "S";
    drawText8x12(img, 15, 10, prefix, 2, ink, TextAlign::Center, false);
    drawText8x12(img, 15, 33, "J", 2, ink, TextAlign::Center, false);
    drawText8x12(img, 145, 167, "J", 2, ink, TextAlign::Center, true);
    drawText8x12(img, 145, 190, prefix, 2, ink, TextAlign::Center, true);
}

// ---------------------------------------------------------------------------
// Fallback illustrations when PNG rasters are absent (BC98_ENGINE_ONLY=ON)
// ---------------------------------------------------------------------------

void drawJokerSealFallback(RgbaImage& img, bool big, float cx, float cy, float r,
                           Color ink, Color accent, bool hollow) noexcept {
    strokeCircle(img, cx, cy, r, big ? 2.4f : 1.6f, ink);
    strokeCircle(img, cx, cy, r - 5.0f, 1.0f, accent);
    if (!big) {
        const int halfBar = static_cast<int>(std::lround(r * 0.64f));
        const int barH = std::max(4, static_cast<int>(std::lround(r * 0.36f)));
        if (hollow) strokeRect(img, static_cast<int>(cx) - halfBar, static_cast<int>(cy) - barH / 2, halfBar * 2, barH, 2, ink);
        else fillRect(img, static_cast<int>(cx) - halfBar, static_cast<int>(cy) - barH / 2, halfBar * 2, barH, ink);
        return;
    }
    for (int i = 0; i < 8; ++i) {
        const float ang = static_cast<float>(i) * 0.78539816f;
        drawLine(img, cx + std::cos(ang) * (r - 2.0f), cy + std::sin(ang) * (r - 2.0f),
                 cx + std::cos(ang) * (r + 5.0f), cy + std::sin(ang) * (r + 5.0f), 2.0f, accent);
    }
    const float s = r * 0.48f;
    strokeCircle(img, cx, cy, s, 1.6f, ink);
    drawLine(img, cx - s, cy, cx + s, cy, 1.8f, ink);
    drawLine(img, cx, cy - s, cx, cy + s, 1.8f, ink);
}

void drawCourtCrownFallback(RgbaImage& img, std::uint8_t rank, int cx, int baseY, Color ink, Color accent) noexcept {
    if (rank == 13u) {
        fillRect(img, cx - 22, baseY, 44, 5, accent);
        drawLine(img, static_cast<float>(cx - 22), static_cast<float>(baseY),
                 static_cast<float>(cx - 24), static_cast<float>(baseY - 12), 3.0f, accent);
        drawLine(img, static_cast<float>(cx), static_cast<float>(baseY),
                 static_cast<float>(cx), static_cast<float>(baseY - 15), 3.0f, accent);
        drawLine(img, static_cast<float>(cx + 22), static_cast<float>(baseY),
                 static_cast<float>(cx + 24), static_cast<float>(baseY - 12), 3.0f, accent);
        fillCircle(img, static_cast<float>(cx), static_cast<float>(baseY - 16), 2.2f, ink);
    } else if (rank == 12u) {
        drawLine(img, static_cast<float>(cx - 20), static_cast<float>(baseY + 2),
                 static_cast<float>(cx + 20), static_cast<float>(baseY + 2), 2.5f, accent);
        drawLine(img, static_cast<float>(cx - 18), static_cast<float>(baseY + 2),
                 static_cast<float>(cx - 12), static_cast<float>(baseY - 10), 2.2f, accent);
        drawLine(img, static_cast<float>(cx - 12), static_cast<float>(baseY - 10),
                 static_cast<float>(cx), static_cast<float>(baseY - 2), 2.2f, accent);
        drawLine(img, static_cast<float>(cx), static_cast<float>(baseY - 2),
                 static_cast<float>(cx + 12), static_cast<float>(baseY - 10), 2.2f, accent);
        drawLine(img, static_cast<float>(cx + 12), static_cast<float>(baseY - 10),
                 static_cast<float>(cx + 18), static_cast<float>(baseY + 2), 2.2f, accent);
        fillCircle(img, static_cast<float>(cx), static_cast<float>(baseY - 13), 2.6f, accent);
    } else {
        fillRoundedRect(img, static_cast<float>(cx - 20), static_cast<float>(baseY - 12), 40.0f, 11.0f, 3.0f, ink);
        fillRect(img, cx - 24, baseY - 2, 48, 3, accent);
    }
}

void drawPortraitFallback(RgbaImage& img, Card card, int fx, int fy, int fw, int fh, const StyleTheme& theme) {
    const int cx = fx + fw / 2;
    const int cy = fy + fh / 2;
    fillRect(img, fx, fy, fw, fh, theme.mat);
    strokeRect(img, fx, fy, fw, fh, 1, theme.frameBorder);
    strokeRect(img, fx + 3, fy + 3, fw - 6, fh - 6, 1, theme.accent);
    if (card.isJoker()) {
        const bool big = card.rank() == Rank::BigJoker;
        const bool hollow = (theme.pipMode == PipMode::Outline);
        drawJokerSealFallback(img, big, static_cast<float>(cx), static_cast<float>(cy - 22),
                              std::min(22.0f, static_cast<float>(fw) * 0.24f), theme.ink, theme.accent, hollow);
        drawText8x12(img, cx, cy + 16, big ? "BIG" : "SMALL", 1, theme.ink, TextAlign::Center, false);
        drawText5x7(img, cx, cy + 34, "JOKER", 1, theme.accent, TextAlign::Center, false);
        return;
    }
    if (card.rank() == Rank::Ace && card.suit() == Suit::Spades) {
        const float r = std::min(34.0f, static_cast<float>(fw) * 0.34f);
        strokeCircle(img, static_cast<float>(cx), static_cast<float>(cy), r + 7.0f, 1.5f, theme.accent);
        strokeCircle(img, static_cast<float>(cx), static_cast<float>(cy), r + 3.0f, 1.0f, theme.ink);
        drawSuitPip(img, Suit::Spades, static_cast<float>(cx), static_cast<float>(cy), r, theme.ink, theme.pipMode, false);
        return;
    }
    fillRect(img, fx + 4, cy, fw - 8, 1, theme.frameBorder);
    drawCourtCrownFallback(img, card.rankValue(), cx, cy - 36, theme.ink, theme.accent);
    drawText8x12(img, cx, cy - 26, rankLabel(card.rankValue()), 2, theme.ink, TextAlign::Center, false);
    drawSuitPip(img, card.suit(), static_cast<float>(fx + 18), static_cast<float>(fy + fh - 22), 7.0f, theme.ink, theme.pipMode, true);
    drawSuitPip(img, card.suit(), static_cast<float>(fx + fw - 18), static_cast<float>(fy + fh - 22), 7.0f, theme.ink, theme.pipMode, true);
    drawText5x7(img, cx, cy + 16, rankWord(card.rankValue()), 1, theme.ink, TextAlign::Center, false);
    drawText5x7(img, cx, cy + 30, suitWord(card.suit()), 1, theme.accent, TextAlign::Center, false);
}

void drawPortraitFrame(RgbaImage& img, Card card, int fx, int fy, int fw, int fh, const StyleTheme& theme) {
    const std::string_view assetPath = courtAssetPath(card);
    if (!assetPath.empty()) {
        if (const auto raster = loadBakeryRaster(assetPath)) {
            const FitRect fit = computeFitRect(raster->width, raster->height, fx + 1, fy + 1, fw - 2, fh - 2);
            fillRect(img, fit.x, fit.y, fit.w, fit.h, theme.mat);
            blitImageResized(img, *raster, fit.x, fit.y, fit.w, fit.h, theme.artOpts);
            strokeRect(img, fit.x - 1, fit.y - 1, fit.w + 2, fit.h + 2, 1, theme.frameBorder);
            return;
        }
    }
    drawPortraitFallback(img, card, fx, fy, fw, fh, theme);
}

void drawStandardFaceBody(RgbaImage& img, Card card, const StyleTheme& theme) {
    if (card.isJoker()) {
        drawJokerCorners(img, card.rank() == Rank::BigJoker, theme.ink);
        drawPortraitFrame(img, card, kFrameX, kFrameY, kFrameW, kFrameH, theme);
        return;
    }
    drawCornerIndices(img, card, theme.ink, theme.pipMode);
    if (hasPortraitArt(card)) {
        drawPortraitFrame(img, card, kFrameX, kFrameY, kFrameW, kFrameH, theme);
        return;
    }
    const std::uint8_t r = card.rankValue();
    if (r == 1u) {
        drawSuitPip(img, card.suit(), 80.0f, 112.0f, 29.0f, theme.ink, theme.pipMode, false);
        return;
    }
    const PipSpan span = layoutForRank(r);
    const float pipR = (r >= 9u) ? 13.0f : 15.0f;
    for (std::size_t i = 0; i < span.size; ++i) {
        const float px = 80.0f + span.data[i].x * 46.0f;
        const float py = 112.0f + span.data[i].y * 68.0f;
        drawSuitPip(img, card.suit(), px, py, pipR, theme.ink, theme.pipMode, span.data[i].flip);
    }
}

// ---------------------------------------------------------------------------
// 10 FaceStyle builders
// ---------------------------------------------------------------------------

RgbaImage faceStandard98(Card card) {
    RgbaImage img = makeImage(kW, kH, rgb(255, 255, 255));
    const Color ink = standardSuitColor(card);
    const Color accent = card.isRed() ? rgb(196, 118, 114) : rgb(104, 112, 122);
    const StyleTheme theme{ink, accent, rgb(255, 255, 255), rgb(52, 56, 62), PipMode::Solid, {}};
    drawStandardFaceBody(img, card, theme);
    finalizeCardFrame(img, rgb(64, 68, 74), 1.2f, kCardInset, kCardCornerR);
    return img;
}

RgbaImage facePlainTextMemo(Card card) {
    RgbaImage img = makeImage(kW, kH, rgb(246, 244, 238));
    const Color ink = card.isRed() ? rgb(148, 38, 36) : rgb(28, 32, 38);
    fillRect(img, 10, 12, 140, 20, rgb(222, 220, 212));
    drawText5x7(img, 80, 18, "MEMORANDUM", 1, rgb(42, 46, 52), TextAlign::Center, false);
    fillRect(img, 10, 34, 140, 2, rgb(64, 68, 72));
    const bool joker = card.isJoker();
    const std::string corner = joker
        ? std::string(rankLabel(card.rankValue()))
        : (std::string(rankLabel(card.rankValue())) + std::string(suitLetter(card.suit())));
    drawText8x12(img, 12, 40, corner, 1, ink, TextAlign::Left, false);
    drawText8x12(img, 148, 200, corner, 1, ink, TextAlign::Right, true);
    drawText8x12(img, 80, 78, rankWord(card.rankValue()), 2, ink, TextAlign::Center, false);
    if (!joker) {
        drawText5x7(img, 80, 110, "OF", 1, rgb(92, 96, 100), TextAlign::Center, false);
    }
    drawText8x12(img, 80, 126, joker ? "JOKER" : suitWord(card.suit()), 1, ink, TextAlign::Center, false);
    fillRect(img, 20, 152, 120, 1, rgb(148, 146, 138));
    strokeRect(img, 24, 164, 10, 10, 1, ink);
    drawLine(img, 26.0f, 166.0f, 32.0f, 172.0f, 1.4f, ink);
    drawLine(img, 32.0f, 166.0f, 26.0f, 172.0f, 1.4f, ink);
    drawText5x7(img, 40, 166, "REF: " + corner, 1, rgb(56, 58, 62), TextAlign::Left, false);
    drawText5x7(img, 80, 186, "NO GRAPHICS", 1, rgb(120, 118, 112), TextAlign::Center, false);
    finalizeCardFrame(img, rgb(96, 98, 102), 1.2f, kCardInset, kCardCornerR);
    return img;
}

RgbaImage faceAccountingLedger(Card card) {
    RgbaImage img = makeImage(kW, kH, rgb(236, 245, 235));
    for (int y = 44; y < static_cast<int>(kH) - 10; y += 14) {
        fillRect(img, 6, y, static_cast<int>(kW) - 12, 1, rgb(186, 210, 186));
    }
    fillRect(img, 112, 34, 1, static_cast<int>(kH) - 42, rgb(196, 120, 118));
    fillRect(img, 115, 34, 1, static_cast<int>(kH) - 42, rgb(196, 120, 118));
    fillRect(img, 8, 10, 144, 22, rgb(42, 82, 58));
    drawText5x7(img, 16, 18, "ITEM", 1, rgb(236, 245, 235), TextAlign::Left, false);
    drawText5x7(img, 134, 18, "DR/CR", 1, rgb(236, 245, 235), TextAlign::Center, false);
    const Color ink = card.isRed() ? rgb(172, 32, 36) : rgb(24, 30, 28);
    const std::string entry = card.isRed()
        ? ("(" + std::string(rankLabel(card.rankValue())) + ")")
        : std::string(rankLabel(card.rankValue()));
    drawText8x12(img, 12, 38, entry, 1, ink, TextAlign::Left, false);
    if (!card.isJoker()) {
        drawSuitPip(img, card.suit(), 24.0f, 60.0f, 7.2f, ink, PipMode::Solid, false);
        drawSuitPip(img, card.suit(), 134.0f, 108.0f, 12.0f, ink, PipMode::Solid, false);
    }
    if (hasPortraitArt(card)) {
        const BlitOptions opts{BlitFilter::TintMultiply, rgb(236, 245, 235), rgb(236, 245, 235), false};
        const StyleTheme theme{ink, rgb(84, 110, 92), rgb(236, 245, 235), rgb(64, 96, 74), PipMode::Solid, opts};
        drawPortraitFrame(img, card, 38, 52, 68, 104, theme);
    } else {
        drawText8x12(img, 68, 92, entry, 3, ink, TextAlign::Center, false);
    }
    const std::string_view foot = card.isJoker() ? (card.isRed() ? "BIG JOKER" : "SMALL JOKER") : suitWord(card.suit());
    drawText5x7(img, 68, 166, foot, 1, rgb(64, 78, 68), TextAlign::Center, false);
    drawText8x12(img, 146, 194, entry, 1, ink, TextAlign::Right, true);
    finalizeCardFrame(img, rgb(64, 96, 74), 1.2f, kCardInset, kCardCornerR);
    return img;
}

RgbaImage facePhotocopyMono(Card card) {
    RgbaImage img = makeImage(kW, kH, rgb(240, 240, 238));
    for (int y = 0; y < static_cast<int>(kH); ++y) {
        for (int x = 0; x < static_cast<int>(kW); ++x) {
            const int toner = static_cast<int>(hash2D(x, y, 4040) % 9u) - 4;
            const int roller = (x < 14) ? -(14 - x) : 0;
            blendPixel(img, x, y, shadeColor(rgb(240, 240, 238), toner + roller));
        }
    }
    const Color black = rgb(20, 20, 20);
    const PipMode mode = card.isRed() ? PipMode::Outline : PipMode::Solid;
    const BlitOptions opts{BlitFilter::PhotocopyMono, rgb(255, 255, 255), rgb(240, 240, 238), false};
    const StyleTheme theme{black, rgb(92, 92, 92), rgb(240, 240, 238), rgb(28, 28, 28), mode, opts};
    drawStandardFaceBody(img, card, theme);
    finalizeCardFrame(img, rgb(28, 28, 28), 1.5f, kCardInset, kCardCornerR);
    return img;
}

RgbaImage faceDotMatrixPrint(Card card) {
    RgbaImage img = makeImage(kW, kH, rgb(234, 230, 217));
    for (int y = 0; y < static_cast<int>(kH); ++y) {
        if ((y & 1) == 1) fillRect(img, 0, y, static_cast<int>(kW), 1, rgb(222, 217, 204, 90));
    }
    for (int y = 14; y < static_cast<int>(kH); y += 18) {
        fillCircle(img, 7.0f, y + 0.5f, 2.0f, rgb(186, 180, 166));
        fillCircle(img, 153.0f, y + 0.5f, 2.0f, rgb(186, 180, 166));
    }
    const Color ink = card.isRed() ? rgb(124, 40, 38) : rgb(42, 44, 46);
    const Color pulp = rgb(234, 230, 217);
    const BlitOptions opts{BlitFilter::DotMatrixDither, ink, pulp, false};
    const StyleTheme theme{ink, rgb(124, 120, 110), pulp, rgb(96, 92, 84), PipMode::Dithered, opts};
    drawStandardFaceBody(img, card, theme);
    finalizeCardFrame(img, rgb(110, 106, 96), 1.2f, kCardInset, kCardCornerR);
    return img;
}

// Enum slot 5 (FaceStyle::IsoBlueprint): "Budget Motel Cream" in catalog.cpp.
RgbaImage faceBudgetMotelCream(Card card) {
    const Color cream = rgb(248, 241, 218);
    RgbaImage img = makeImage(kW, kH, cream);
    for (int y = 0; y < static_cast<int>(kH); ++y) {
        for (int x = 0; x < static_cast<int>(kW); ++x) {
            const float dx = (static_cast<float>(x) - 80.0f) / 80.0f;
            const float dy = (static_cast<float>(y) - 112.0f) / 112.0f;
            const int age = -static_cast<int>(std::lround((dx * dx + dy * dy) * 7.0f));
            const int grain = static_cast<int>(hash2D(x, y, 5150) % 5u) - 2;
            blendPixel(img, x, y, shadeColor(cream, age + grain));
        }
    }
    const Color ink = motelSuitColor(card);
    const Color accent = card.isRed() ? rgb(186, 122, 112) : rgb(116, 112, 98);
    const BlitOptions opts{BlitFilter::TintMultiply, cream, cream, false};
    const StyleTheme theme{ink, accent, cream, rgb(118, 106, 84), PipMode::Solid, opts};
    drawStandardFaceBody(img, card, theme);
    finalizeCardFrame(img, rgb(134, 120, 94), 1.2f, kCardInset, kCardCornerR);
    return img;
}

RgbaImage faceArchivalIndexCard(Card card) {
    const Color ivory = rgb(248, 244, 230);
    RgbaImage img = makeImage(kW, kH, ivory);
    fillRect(img, 6, 36, static_cast<int>(kW) - 12, 2, rgb(196, 72, 72));
    for (int y = 52; y < static_cast<int>(kH) - 10; y += 15) {
        fillRect(img, 6, y, static_cast<int>(kW) - 12, 1, rgb(162, 188, 208));
    }
    drawText5x7(img, 80, 12, "3X5 INDEX CARD", 1, rgb(130, 124, 114), TextAlign::Center, false);
    const Color ink = card.isRed() ? rgb(168, 40, 40) : rgb(30, 38, 48);
    const BlitOptions opts{BlitFilter::TintMultiply, ivory, ivory, false};
    const StyleTheme theme{ink, rgb(156, 146, 132), ivory, rgb(124, 118, 104), PipMode::Solid, opts};
    drawStandardFaceBody(img, card, theme);
    finalizeCardFrame(img, rgb(138, 132, 118), 1.2f, kCardInset, kCardCornerR);
    return img;
}

RgbaImage faceDmvMicrofiche(Card card) {
    const Color filmBg = rgb(36, 39, 38);
    RgbaImage img = makeImage(kW, kH, filmBg);
    for (int y = 0; y < static_cast<int>(kH); ++y) {
        for (int x = 0; x < static_cast<int>(kW); ++x) {
            const float dx = (static_cast<float>(x) - 80.0f) / 80.0f;
            const float dy = (static_cast<float>(y) - 112.0f) / 112.0f;
            const int vig = -static_cast<int>(std::lround((dx * dx + dy * dy) * 14.0f));
            const int g = static_cast<int>(hash2D(x, y, 8080) % 5u) - 2;
            blendPixel(img, x, y, shadeColor(rgb(42, 44, 42), vig + g));
        }
    }
    const Color ink = card.isRed() ? rgb(228, 172, 92) : rgb(232, 224, 200);
    const Color accent = rgb(142, 136, 120);
    drawText5x7(img, 80, 10, "ROLL 98-04", 1, rgb(138, 134, 122), TextAlign::Center, false);
    const BlitOptions opts{BlitFilter::MicroficheNeg, ink, filmBg, false};
    const StyleTheme theme{ink, accent, filmBg, rgb(156, 150, 136), PipMode::Solid, opts};
    drawStandardFaceBody(img, card, theme);
    finalizeCardFrame(img, rgb(150, 144, 130), 1.2f, kCardInset, kCardCornerR);
    return img;
}

RgbaImage faceFourColorBinder(Card card) {
    const Color stock = rgb(252, 252, 250);
    RgbaImage img = makeImage(kW, kH, stock);
    const Color ink = fourColorSuitColor(card);
    fillRect(img, 2, 2, 4, static_cast<int>(kH) - 4, ink);
    const StyleTheme theme{ink, shadeColor(ink, 68), stock, ink, PipMode::Solid, {}};
    drawStandardFaceBody(img, card, theme);
    finalizeCardFrame(img, shadeColor(ink, -20), 1.2f, kCardInset, kCardCornerR);
    return img;
}

void drawLargeCornerIndex(RgbaImage& img, Card card, Color ink) {
    const std::string_view label = rankLabel(card.rankValue());
    if (card.isJoker()) {
        drawText8x12(img, 12, 10, label, 2, ink, TextAlign::Left, false);
        drawText8x12(img, 148, 190, label, 2, ink, TextAlign::Right, true);
        return;
    }
    if (card.rankValue() == 10u) {
        drawCondensedTen(img, 21, 10, 3, ink, false);
        drawCondensedTen(img, 139, 178, 3, ink, true);
    } else {
        drawText8x12(img, 22, 10, label, 3, ink, TextAlign::Center, false);
        drawText8x12(img, 138, 178, label, 3, ink, TextAlign::Center, true);
    }
    drawSuitPip(img, card.suit(), 22.0f, 56.0f, 10.0f, ink, PipMode::Solid, false);
    drawSuitPip(img, card.suit(), 138.0f, 168.0f, 10.0f, ink, PipMode::Solid, true);
}

RgbaImage faceLargePrintCompliance(Card card) {
    RgbaImage img = makeImage(kW, kH, rgb(255, 255, 255));
    const Color ink = standardSuitColor(card);
    drawLargeCornerIndex(img, card, ink);
    if (hasPortraitArt(card)) {
        const Color accent = card.isRed() ? rgb(196, 118, 114) : rgb(104, 112, 122);
        const StyleTheme theme{ink, accent, rgb(255, 255, 255), rgb(36, 40, 44), PipMode::Solid, {}};
        drawPortraitFrame(img, card, 38, 42, 84, 140, theme);
    } else {
        drawSuitPip(img, card.suit(), 80.0f, 112.0f, 38.0f, ink, PipMode::Solid, false);
    }
    finalizeCardFrame(img, rgb(24, 28, 32), 2.0f, kCardInset, kCardCornerR);
    return img;
}

using FaceFn = RgbaImage (*)(Card);

constexpr std::array<FaceFn, static_cast<std::size_t>(FaceStyle::Count)> kFaceBuilders{{
    faceStandard98,
    facePlainTextMemo,
    faceAccountingLedger,
    facePhotocopyMono,
    faceDotMatrixPrint,
    faceBudgetMotelCream,
    faceArchivalIndexCard,
    faceDmvMicrofiche,
    faceFourColorBinder,
    faceLargePrintCompliance,
}};

} // namespace
} // namespace bc98::detail

namespace bc98 {

RgbaImage bakeCardFace(Card card, FaceStyle style) {
    const auto idx = static_cast<std::size_t>(style);
    const auto fn = detail::kFaceBuilders[idx < detail::kFaceBuilders.size() ? idx : 0u];
    return fn(card);
}

} // namespace bc98
