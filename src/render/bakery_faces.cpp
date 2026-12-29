// SPDX-License-Identifier: GPL-3.0-only
#include "bc98/bakery.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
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

RgbaImage makeImage(unsigned w, unsigned h, Color fill);
Color shadeColor(Color c, int delta) noexcept;
void blendPixel(RgbaImage& img, int x, int y, Color c) noexcept;
std::uint32_t hash2D(int x, int y, std::uint32_t seed) noexcept;
void fillRect(RgbaImage& img, int x, int y, int w, int h, Color c) noexcept;
void strokeRect(RgbaImage& img, int x, int y, int w, int h, int t, Color c) noexcept;
void fillRoundedRect(RgbaImage& img, float x, float y, float w, float h, float r, Color c) noexcept;
void strokeRoundedRect(RgbaImage& img, float x, float y, float w, float h, float r, float t, Color c) noexcept;
void fillCircle(RgbaImage& img, float cx, float cy, float r, Color c) noexcept;
void strokeCircle(RgbaImage& img, float cx, float cy, float r, float t, Color c) noexcept;
void drawLine(RgbaImage& img, float x0, float y0, float x1, float y1, float t, Color c) noexcept;
void drawDashedHLine(RgbaImage& img, int x0, int x1, int y, int dash, int gap, Color c) noexcept;
void drawDashedVLine(RgbaImage& img, int x, int y0, int y1, int dash, int gap, Color c) noexcept;
void finalizeCardFrame(RgbaImage& img, Color border, float borderThick, float inset, float cornerR) noexcept;
void drawSuitPip(RgbaImage& img, Suit suit, float cx, float cy, float radius, Color c, PipMode mode, bool flipY) noexcept;
void drawText5x7(RgbaImage& img, int x, int y, std::string_view text, int scale, Color c, TextAlign align, bool rot180) noexcept;
void drawText8x12(RgbaImage& img, int x, int y, std::string_view text, int scale, Color c, TextAlign align, bool rot180) noexcept;
std::string_view rankLabel(std::uint8_t rank) noexcept;
std::string_view rankWord(std::uint8_t rank) noexcept;
std::string_view suitWord(Suit suit) noexcept;
std::string_view suitLetter(Suit suit) noexcept;

namespace {

constexpr unsigned kW = CardMetrics::kCardWidth;
constexpr unsigned kH = CardMetrics::kCardHeight;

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

Color standardSuitColor(Card card) noexcept {
    return card.isRed() ? rgb(184, 32, 38) : rgb(24, 28, 34);
}

Color fourColorSuitColor(Card card) noexcept {
    if (card.isJoker()) return card.isRed() ? rgb(142, 42, 54) : rgb(44, 78, 112);
    static constexpr std::array<Color, 4> kColors{{
        rgb(44, 78, 112),  // Slate Blue Spades
        rgb(142, 42, 54),  // Muted Burgundy Hearts
        rgb(58, 102, 56),  // Olive Green Clubs
        rgb(168, 108, 30), // Ochre Diamonds
    }};
    return kColors[static_cast<std::size_t>(card.suit()) & 3u];
}

void drawJokerCorner(RgbaImage& img, bool big, Color ink, bool rot180) noexcept {
    const std::string_view top = big ? "B" : "S";
    if (!rot180) {
        drawText8x12(img, 23, 12, top, 2, ink, TextAlign::Center, false);
        drawText8x12(img, 23, 36, "J", 2, ink, TextAlign::Center, false);
        return;
    }
    drawText8x12(img, 137, 164, "J", 2, ink, TextAlign::Center, true);
    drawText8x12(img, 137, 188, top, 2, ink, TextAlign::Center, true);
}

void drawJokerSeal(RgbaImage& img, bool big, float cx, float cy, float r, Color ink, Color accent, bool hollow) noexcept {
    strokeCircle(img, cx, cy, r, big ? 2.8f : 1.8f, ink);
    strokeCircle(img, cx, cy, r - 6.0f, 1.2f, accent);
    if (!big) {
        // Plain understated bureaucratic stamp bar for Small ("STD") Joker.
        const int halfBar = static_cast<int>(std::lround(r * 0.68f));
        const int barH = std::max(4, static_cast<int>(std::lround(r * 0.42f)));
        const int tickW = static_cast<int>(std::lround(r * 0.45f));
        const int tickOff = static_cast<int>(std::lround(r * 0.56f));
        if (hollow) strokeRect(img, static_cast<int>(cx) - halfBar, static_cast<int>(cy) - barH / 2, halfBar * 2, barH, 2, ink);
        else fillRect(img, static_cast<int>(cx) - halfBar, static_cast<int>(cy) - barH / 2, halfBar * 2, barH, ink);
        fillRect(img, static_cast<int>(cx) - tickW, static_cast<int>(cy) - tickOff, tickW * 2, 2, accent);
        fillRect(img, static_cast<int>(cx) - tickW, static_cast<int>(cy) + tickOff - 2, tickW * 2, 2, accent);
        return;
    }
    // Official notary star-burst seal for Big ("SNR") Joker.
    for (int i = 0; i < 8; ++i) {
        const float ang = static_cast<float>(i) * 0.78539816f;
        const float ca = std::cos(ang);
        const float sa = std::sin(ang);
        drawLine(img, cx + ca * (r - 2.0f), cy + sa * (r - 2.0f),
                 cx + ca * (r + 5.0f), cy + sa * (r + 5.0f), 2.2f, accent);
    }
    const float s = r * 0.48f;
    strokeCircle(img, cx, cy, s, hollow ? 2.0f : 1.6f, ink);
    drawLine(img, cx - s, cy, cx + s, cy, 2.0f, ink);
    drawLine(img, cx, cy - s, cx, cy + s, 2.0f, ink);
    const float d = s * 0.72f;
    drawLine(img, cx - d, cy - d, cx + d, cy + d, 1.6f, accent);
    drawLine(img, cx - d, cy + d, cx + d, cy - d, 1.6f, accent);
}

void drawJokerPanel(RgbaImage& img, Card card, Color ink, Color accent, Color mat, bool hollow) noexcept {
    const bool big = card.rank() == Rank::BigJoker;
    drawJokerCorner(img, big, ink, false);
    drawJokerCorner(img, big, ink, true);
    fillRoundedRect(img, 40.0f, 38.0f, 80.0f, 148.0f, 4.0f, mat);
    strokeRoundedRect(img, 40.0f, 38.0f, 80.0f, 148.0f, 4.0f, 2.0f, ink);
    strokeRect(img, 44, 42, 72, 140, 1, accent);
    drawJokerSeal(img, big, 80.0f, 84.0f, 22.0f, ink, accent, hollow);
    fillRect(img, 44, 120, 72, 2, ink);
    drawText8x12(img, 80, 130, big ? "SNR" : "STD", 2, ink, TextAlign::Center, false);
    drawText5x7(img, 80, 158, "JOKER", 1, ink, TextAlign::Center, false);
    drawText5x7(img, 80, 170, big ? "CLASS A" : "CLASS B", 1, accent, TextAlign::Center, false);
}

void drawCompactRank(RgbaImage& img, int cx, int y, std::uint8_t rank, Color c, bool rot180) noexcept {
    if (rank == 10u) {
        const int x = cx - 13;
        if (!rot180) {
            drawText8x12(img, x, y, "1", 2, c, TextAlign::Left, false);
            drawText8x12(img, x + 11, y, "0", 2, c, TextAlign::Left, false);
        } else {
            drawText8x12(img, x + 11, y, "1", 2, c, TextAlign::Left, true);
            drawText8x12(img, x, y, "0", 2, c, TextAlign::Left, true);
        }
        return;
    }
    drawText8x12(img, cx, y, rankLabel(rank), 2, c, TextAlign::Center, rot180);
}

void drawCornerIndices(RgbaImage& img, Card card, Color ink, PipMode mode) noexcept {
    drawCompactRank(img, 24, 12, card.rankValue(), ink, false);
    drawSuitPip(img, card.suit(), 24.0f, 46.0f, 8.0f, ink, mode, false);
    drawCompactRank(img, 136, 188, card.rankValue(), ink, true);
    drawSuitPip(img, card.suit(), 136.0f, 178.0f, 8.0f, ink, mode, true);
}

void drawCourtCrown(RgbaImage& img, std::uint8_t rank, Color ink, Color accent) noexcept {
    if (rank == 13u) {
        // King geometric crown cleanly above rank letter.
        fillRect(img, 58, 66, 44, 6, accent);
        drawLine(img, 58.0f, 66.0f, 56.0f, 54.0f, 3.5f, accent);
        drawLine(img, 80.0f, 66.0f, 80.0f, 51.0f, 3.5f, accent);
        drawLine(img, 102.0f, 66.0f, 104.0f, 54.0f, 3.5f, accent);
        fillCircle(img, 80.0f, 50.0f, 2.5f, ink);
    } else if (rank == 12u) {
        // Queen geometric tiara arc above rank letter.
        drawLine(img, 60.0f, 68.0f, 100.0f, 68.0f, 3.0f, accent);
        drawLine(img, 62.0f, 68.0f, 68.0f, 54.0f, 2.5f, accent);
        drawLine(img, 68.0f, 54.0f, 80.0f, 64.0f, 2.5f, accent);
        drawLine(img, 80.0f, 64.0f, 92.0f, 54.0f, 2.5f, accent);
        drawLine(img, 92.0f, 54.0f, 98.0f, 68.0f, 2.5f, accent);
        fillCircle(img, 80.0f, 51.0f, 3.0f, accent);
        fillCircle(img, 68.0f, 52.0f, 2.2f, ink);
        fillCircle(img, 92.0f, 52.0f, 2.2f, ink);
    } else {
        // Jack flat bureaucratic cap/visor above rank letter.
        fillRoundedRect(img, 58.0f, 52.0f, 44.0f, 12.0f, 3.5f, ink);
        fillRect(img, 54, 62, 52, 4, accent);
    }
}

void drawCourtPanel(RgbaImage& img, Card card, Color ink, Color accent, Color mat, PipMode mode) noexcept {
    fillRoundedRect(img, 40.0f, 38.0f, 80.0f, 148.0f, 4.0f, mat);
    strokeRoundedRect(img, 40.0f, 38.0f, 80.0f, 148.0f, 4.0f, 2.0f, ink);
    strokeRect(img, 44, 42, 72, 140, 1, accent);
    // Horizontal central divider echoing mirrored court cards.
    fillRect(img, 44, 111, 72, 2, ink);
    drawCourtCrown(img, card.rankValue(), ink, accent);
    drawText8x12(img, 80, 79, rankLabel(card.rankValue()), 2, ink, TextAlign::Center, false);
    drawSuitPip(img, card.suit(), 55.0f, 166.0f, 7.0f, ink, mode, true);
    drawSuitPip(img, card.suit(), 105.0f, 166.0f, 7.0f, ink, mode, true);
    drawText5x7(img, 80, 128, rankWord(card.rankValue()), 1, ink, TextAlign::Center, false);
    drawText5x7(img, 80, 142, suitWord(card.suit()), 1, accent, TextAlign::Center, false);
}

void drawStandardPips(RgbaImage& img, Card card, Color ink, Color accent, Color mat, PipMode mode) noexcept {
    const std::uint8_t r = card.rankValue();
    if (r >= 11u) {
        drawCourtPanel(img, card, ink, accent, mat, mode);
        return;
    }
    if (r == 1u) {
        strokeCircle(img, 80.0f, 112.0f, 40.0f, 2.0f, accent);
        drawSuitPip(img, card.suit(), 80.0f, 112.0f, 28.0f, ink, mode, false);
        return;
    }
    const PipSpan span = layoutForRank(r);
    const float pipR = (r >= 9u) ? 13.0f : 15.0f;
    for (std::size_t i = 0; i < span.size; ++i) {
        const float px = 80.0f + span.data[i].x * 46.0f;
        const float py = 112.0f + span.data[i].y * 68.0f;
        drawSuitPip(img, card.suit(), px, py, pipR, ink, mode, span.data[i].flip);
    }
}

RgbaImage faceStandard98(Card card) {
    RgbaImage img = makeImage(kW, kH, rgb(255, 255, 255));
    const Color ink = standardSuitColor(card);
    const Color accent = card.isRed() ? rgb(198, 122, 118) : rgb(108, 116, 126);
    if (card.isJoker()) {
        drawJokerPanel(img, card, ink, accent, rgb(247, 245, 240), false);
    } else {
        drawCornerIndices(img, card, ink, PipMode::Solid);
        drawStandardPips(img, card, ink, accent, rgb(247, 245, 240), PipMode::Solid);
    }
    finalizeCardFrame(img, rgb(70, 74, 80), 1.5f, 2.0f, 9.0f);
    return img;
}

RgbaImage facePlainTextMemo(Card card) {
    RgbaImage img = makeImage(kW, kH, rgb(246, 244, 238));
    const Color ink = card.isRed() ? rgb(146, 40, 38) : rgb(30, 34, 40);
    fillRect(img, 10, 12, 140, 20, rgb(222, 220, 212));
    drawText5x7(img, 80, 18, "MEMORANDUM", 1, rgb(42, 46, 52), TextAlign::Center, false);
    fillRect(img, 10, 34, 140, 2, rgb(64, 68, 72));
    const bool joker = card.isJoker();
    const std::string corner = joker
        ? std::string(rankLabel(card.rankValue()))
        : (std::string(rankLabel(card.rankValue())) + std::string(suitLetter(card.suit())));
    drawText8x12(img, 12, 40, corner, 1, ink, TextAlign::Left, false);
    drawText8x12(img, 148, 200, corner, 1, ink, TextAlign::Right, true);
    drawText8x12(img, 80, 76, joker ? (card.isRed() ? "SNR" : "STD") : rankWord(card.rankValue()), 2, ink, TextAlign::Center, false);
    drawText5x7(img, 80, 108, joker ? "CLASS" : "OF", 1, rgb(92, 96, 100), TextAlign::Center, false);
    drawText8x12(img, 80, 124, joker ? "JOKER" : suitWord(card.suit()), 1, ink, TextAlign::Center, false);
    fillRect(img, 20, 152, 120, 1, rgb(148, 146, 138));
    strokeRect(img, 24, 164, 10, 10, 1, ink);
    drawLine(img, 26.0f, 166.0f, 32.0f, 172.0f, 1.4f, ink);
    drawLine(img, 32.0f, 166.0f, 26.0f, 172.0f, 1.4f, ink);
    drawText5x7(img, 40, 166, "REF: " + corner, 1, rgb(56, 58, 62), TextAlign::Left, false);
    drawText5x7(img, 80, 186, "NO GRAPHICS", 1, rgb(120, 118, 112), TextAlign::Center, false);
    finalizeCardFrame(img, rgb(104, 106, 108), 1.5f, 2.0f, 9.0f);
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
    if (card.isJoker()) {
        drawJokerSeal(img, card.isRed(), 134.0f, 108.0f, 12.0f, ink, rgb(84, 110, 92), false);
        drawText8x12(img, 64, 92, entry, 2, ink, TextAlign::Center, false);
        drawText5x7(img, 64, 152, card.isRed() ? "SNR JOKER" : "STD JOKER", 1, rgb(64, 78, 68), TextAlign::Center, false);
    } else {
        drawSuitPip(img, card.suit(), 24.0f, 60.0f, 7.5f, ink, PipMode::Solid, false);
        drawText8x12(img, 68, 92, entry, 3, ink, TextAlign::Center, false);
        drawSuitPip(img, card.suit(), 134.0f, 108.0f, 12.0f, ink, PipMode::Solid, false);
        drawText5x7(img, 68, 152, suitWord(card.suit()), 1, rgb(64, 78, 68), TextAlign::Center, false);
    }
    drawText8x12(img, 146, 194, entry, 1, ink, TextAlign::Right, true);
    finalizeCardFrame(img, rgb(64, 96, 74), 1.5f, 2.0f, 9.0f);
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
    if (card.isJoker()) {
        drawJokerPanel(img, card, black, rgb(96, 96, 96), rgb(228, 228, 226), card.isRed());
    } else {
        const PipMode mode = card.isRed() ? PipMode::Outline : PipMode::Solid;
        drawCornerIndices(img, card, black, mode);
        drawStandardPips(img, card, black, rgb(96, 96, 96), rgb(228, 228, 226), mode);
    }
    finalizeCardFrame(img, rgb(28, 28, 28), 2.0f, 2.0f, 9.0f);
    return img;
}

RgbaImage faceDotMatrixPrint(Card card) {
    RgbaImage img = makeImage(kW, kH, rgb(234, 230, 217));
    for (int y = 0; y < static_cast<int>(kH); ++y) {
        if ((y & 1) == 1) fillRect(img, 0, y, static_cast<int>(kW), 1, rgb(222, 217, 204, 90));
    }
    for (int y = 14; y < static_cast<int>(kH); y += 18) {
        fillCircle(img, 9.0f, y + 0.5f, 2.5f, rgb(180, 174, 160));
        fillCircle(img, 151.0f, y + 0.5f, 2.5f, rgb(180, 174, 160));
    }
    const Color ink = card.isRed() ? rgb(120, 38, 36) : rgb(44, 46, 48);
    if (card.isJoker()) {
        drawJokerPanel(img, card, ink, rgb(128, 124, 114), rgb(228, 224, 212), false);
    } else {
        drawCornerIndices(img, card, ink, PipMode::Dithered);
        drawStandardPips(img, card, ink, rgb(128, 124, 114), rgb(228, 224, 212), PipMode::Dithered);
    }
    finalizeCardFrame(img, rgb(118, 114, 102), 1.5f, 2.0f, 9.0f);
    return img;
}

RgbaImage faceIsoBlueprint(Card card) {
    RgbaImage img = makeImage(kW, kH, rgb(243, 246, 250));
    const Color blue = rgb(36, 74, 118);
    const Color dim = rgb(120, 152, 186);
    const Color ink = card.isRed() ? rgb(168, 42, 42) : blue;
    strokeRect(img, 6, 6, 148, 212, 1, dim);
    drawDashedHLine(img, 18, 142, 112, 4, 3, dim);
    drawDashedVLine(img, 80, 22, 202, 4, 3, dim);
    // Dimension arrows around center pip.
    drawLine(img, 42.0f, 164.0f, 118.0f, 164.0f, 1.2f, blue);
    fillRect(img, 42, 158, 1, 12, blue);
    fillRect(img, 118, 158, 1, 12, blue);
    drawText5x7(img, 80, 169, "W:63.5MM", 1, blue, TextAlign::Center, false);
    if (card.isJoker()) {
        drawJokerCorner(img, card.isRed(), ink, false);
        drawJokerCorner(img, card.isRed(), ink, true);
        drawJokerSeal(img, card.isRed(), 80.0f, 108.0f, 24.0f, ink, blue, true);
        drawText5x7(img, 80, 52, card.isRed() ? "SPEC SNR-JKR" : "SPEC STD-JKR", 1, blue, TextAlign::Center, false);
    } else {
        drawCornerIndices(img, card, ink, PipMode::Outline);
        drawSuitPip(img, card.suit(), 80.0f, 108.0f, 29.0f, ink, PipMode::Outline, false);
        drawText5x7(img, 80, 52, "SPEC " + std::string(rankLabel(card.rankValue())) + std::string(suitLetter(card.suit())),
                    1, blue, TextAlign::Center, false);
    }
    finalizeCardFrame(img, blue, 1.5f, 2.0f, 9.0f);
    return img;
}

RgbaImage faceArchivalIndexCard(Card card) {
    RgbaImage img = makeImage(kW, kH, rgb(248, 244, 230));
    fillRect(img, 6, 36, static_cast<int>(kW) - 12, 2, rgb(196, 72, 72));
    for (int y = 52; y < static_cast<int>(kH) - 10; y += 15) {
        fillRect(img, 6, y, static_cast<int>(kW) - 12, 1, rgb(156, 184, 206));
    }
    const Color ink = card.isRed() ? rgb(168, 40, 40) : rgb(30, 38, 48);
    drawText5x7(img, 80, 18, "3X5 INDEX CARD", 1, rgb(126, 122, 112), TextAlign::Center, false);
    if (card.isJoker()) {
        drawJokerPanel(img, card, ink, rgb(158, 148, 134), rgb(242, 238, 224), false);
    } else {
        drawCornerIndices(img, card, ink, PipMode::Solid);
        drawStandardPips(img, card, ink, rgb(158, 148, 134), rgb(242, 238, 224), PipMode::Solid);
    }
    finalizeCardFrame(img, rgb(144, 138, 124), 1.5f, 2.0f, 9.0f);
    return img;
}

RgbaImage faceDmvMicrofiche(Card card) {
    RgbaImage img = makeImage(kW, kH, rgb(37, 39, 38));
    for (int y = 0; y < static_cast<int>(kH); ++y) {
        for (int x = 0; x < static_cast<int>(kW); ++x) {
            const float dx = (x - 80.0f) / 80.0f;
            const float dy = (y - 112.0f) / 112.0f;
            const int vig = -static_cast<int>(std::lround((dx * dx + dy * dy) * 14.0f));
            const int g = static_cast<int>(hash2D(x, y, 8080) % 5u) - 2;
            blendPixel(img, x, y, shadeColor(rgb(42, 44, 42), vig + g));
        }
    }
    const Color ink = card.isRed() ? rgb(228, 168, 86) : rgb(234, 227, 206);
    const Color accent = rgb(142, 136, 120);
    drawText5x7(img, 80, 10, "ROLL 98-04", 1, rgb(138, 134, 122), TextAlign::Center, false);
    if (card.isJoker()) {
        drawJokerPanel(img, card, ink, accent, rgb(48, 50, 48), false);
    } else {
        drawCornerIndices(img, card, ink, PipMode::Solid);
        drawStandardPips(img, card, ink, accent, rgb(48, 50, 48), PipMode::Solid);
    }
    finalizeCardFrame(img, rgb(156, 150, 136), 1.5f, 2.0f, 9.0f);
    return img;
}

RgbaImage faceFourColorBinder(Card card) {
    RgbaImage img = makeImage(kW, kH, rgb(252, 252, 250));
    const Color ink = fourColorSuitColor(card);
    // Distinct muted corporate binder spine stripe on left edge.
    fillRect(img, 2, 2, 6, static_cast<int>(kH) - 4, ink);
    if (card.isJoker()) {
        drawJokerPanel(img, card, ink, shadeColor(ink, 72), rgb(244, 245, 242), false);
    } else {
        drawCornerIndices(img, card, ink, PipMode::Solid);
        drawStandardPips(img, card, ink, shadeColor(ink, 72), rgb(244, 245, 242), PipMode::Solid);
    }
    finalizeCardFrame(img, shadeColor(ink, -24), 1.5f, 2.0f, 9.0f);
    return img;
}

RgbaImage faceLargePrintCompliance(Card card) {
    RgbaImage img = makeImage(kW, kH, rgb(255, 255, 255));
    const Color ink = standardSuitColor(card);
    // Clean high-contrast oversized badge for instant regulatory auditing.
    const std::string_view label = rankLabel(card.rankValue());
    if (card.isJoker()) {
        drawText8x12(img, 80, 34, label, 4, ink, TextAlign::Center, false);
        drawJokerSeal(img, card.isRed(), 80.0f, 138.0f, 34.0f, ink, shadeColor(ink, 60), false);
        drawText5x7(img, 80, 194, card.isRed() ? "SNR JOKER" : "STD JOKER", 1, ink, TextAlign::Center, false);
        drawText5x7(img, 14, 12, label, 1, rgb(48, 52, 56), TextAlign::Left, false);
    } else {
        const int scale = (card.rankValue() == 10u) ? 5 : 6;
        drawText8x12(img, 80, 26, label, scale, ink, TextAlign::Center, false);
        drawSuitPip(img, card.suit(), 80.0f, 152.0f, 38.0f, ink, PipMode::Solid, false);
        drawText5x7(img, 14, 12, std::string(label) + std::string(suitLetter(card.suit())),
                    1, rgb(48, 52, 56), TextAlign::Left, false);
    }
    finalizeCardFrame(img, rgb(24, 28, 32), 2.5f, 2.0f, 9.0f);
    return img;
}

using FaceFn = RgbaImage (*)(Card);

constexpr std::array<FaceFn, static_cast<std::size_t>(FaceStyle::Count)> kFaceBuilders{{
    faceStandard98,
    facePlainTextMemo,
    faceAccountingLedger,
    facePhotocopyMono,
    faceDotMatrixPrint,
    faceIsoBlueprint,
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
