// SPDX-License-Identifier: GPL-3.0-only
#include "bc98/bakery.h"

#include <array>
#include <cmath>
#include <cstdint>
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

RgbaImage makeImage(unsigned w, unsigned h, Color fill);
Color lerpColor(Color a, Color b, float t) noexcept;
Color shadeColor(Color c, int delta) noexcept;
void blendPixel(RgbaImage& img, int x, int y, Color c) noexcept;
std::uint32_t hash2D(int x, int y, std::uint32_t seed) noexcept;
float hashFloat2D(int x, int y, std::uint32_t seed) noexcept;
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
void drawText5x7(RgbaImage& img, int x, int y, std::string_view text, int scale, Color c, TextAlign align, bool rot180) noexcept;
void drawText8x12(RgbaImage& img, int x, int y, std::string_view text, int scale, Color c, TextAlign align, bool rot180) noexcept;

namespace {

constexpr unsigned kW = CardMetrics::kCardWidth;
constexpr unsigned kH = CardMetrics::kCardHeight;

void applyPaperSpeckle(RgbaImage& img, Color base, int amp, std::uint32_t seed) {
    for (int y = 0; y < static_cast<int>(kH); ++y) {
        for (int x = 0; x < static_cast<int>(kW); ++x) {
            const int n = static_cast<int>(hash2D(x, y, seed) % static_cast<std::uint32_t>(amp * 2 + 1)) - amp;
            blendPixel(img, x, y, shadeColor(base, n));
        }
    }
}

RgbaImage backManilaFolder() {
    RgbaImage img = makeImage(kW, kH, rgb(230, 213, 169));
    applyPaperSpeckle(img, rgb(230, 213, 169), 5, 101);
    fillRect(img, 0, 0, static_cast<int>(kW), 26, rgb(198, 179, 128));
    fillRoundedRect(img, 14.0f, 10.0f, 64.0f, 20.0f, 4.0f, rgb(232, 216, 174));
    fillRect(img, 14, 24, 64, 6, rgb(232, 216, 174));
    fillRect(img, 0, 26, static_cast<int>(kW), 2, rgb(174, 155, 108));
    fillRect(img, 0, 28, static_cast<int>(kW), 1, rgb(245, 234, 198));
    // Subtle fold crease and ruled archive tab box.
    fillRect(img, 14, 48, 132, 1, rgb(186, 169, 124));
    strokeRect(img, 24, 86, 112, 52, 2, rgb(142, 112, 74));
    drawText8x12(img, 80, 96, "FILE NO.", 1, rgb(118, 86, 56), TextAlign::Center, false);
    drawText8x12(img, 80, 114, "00", 2, rgb(118, 86, 56), TextAlign::Center, false);
    drawText5x7(img, 46, 16, "ARCHIVE", 1, rgb(104, 88, 56), TextAlign::Center, false);
    for (int i = 0; i < 3; ++i) {
        fillRect(img, 28, 162 + i * 14, 104, 1, rgb(176, 158, 114));
    }
    finalizeCardFrame(img, rgb(138, 120, 82), 1.5f, 2.0f, 9.0f);
    return img;
}

RgbaImage backGraphPaper5mm() {
    RgbaImage img = makeImage(kW, kH, rgb(249, 251, 250));
    const Color minor = rgb(198, 219, 232);
    const Color major = rgb(140, 180, 206);
    for (int x = 5; x < static_cast<int>(kW); x += 5) {
        fillRect(img, x, 0, 1, static_cast<int>(kH), ((x - 5) % 25 == 0) ? major : minor);
    }
    for (int y = 7; y < static_cast<int>(kH); y += 5) {
        fillRect(img, 0, y, static_cast<int>(kW), 1, ((y - 7) % 25 == 0) ? major : minor);
    }
    fillRect(img, 24, 188, 112, 20, rgb(249, 251, 250, 230));
    strokeRect(img, 24, 188, 112, 20, 1, major);
    drawText5x7(img, 80, 195, "5MM QUAD GRID", 1, rgb(76, 114, 140), TextAlign::Center, false);
    finalizeCardFrame(img, rgb(116, 146, 166), 1.5f, 2.0f, 9.0f);
    return img;
}

RgbaImage backIsoPlainGray() {
    RgbaImage img = makeImage(kW, kH, rgb(154, 158, 159));
    applyPaperSpeckle(img, rgb(154, 158, 159), 3, 303);
    const Color mark = rgb(62, 66, 68);
    strokeRect(img, 14, 14, 132, 196, 1, rgb(114, 118, 120));
    // Technical corner crop marks.
    const std::array<int, 2> cx{22, 138};
    const std::array<int, 2> cy{22, 202};
    for (int x : cx) {
        for (int y : cy) {
            fillRect(img, x - 6, y, 13, 1, mark);
            fillRect(img, x, y - 6, 1, 13, mark);
            strokeCircle(img, x + 0.5f, y + 0.5f, 3.5f, 1.0f, mark);
        }
    }
    drawText5x7(img, 80, 102, "COOL GRAY 7", 1, rgb(70, 74, 76), TextAlign::Center, false);
    drawText5x7(img, 80, 114, "ISO-216", 1, rgb(86, 90, 92), TextAlign::Center, false);
    finalizeCardFrame(img, rgb(88, 92, 94), 1.5f, 2.0f, 9.0f);
    return img;
}

RgbaImage backTaxForm1040() {
    RgbaImage img = makeImage(kW, kH, rgb(246, 245, 239));
    const Color ink = rgb(44, 48, 52);
    const Color rule = rgb(120, 126, 130);
    fillRect(img, 10, 12, 140, 26, rgb(42, 46, 50));
    drawText8x12(img, 80, 19, "1040-EZ", 1, rgb(246, 245, 239), TextAlign::Center, false);
    drawText5x7(img, 80, 44, "INCOME RETURN", 1, ink, TextAlign::Center, false);
    fillRect(img, 10, 56, 140, 2, ink);
    const std::array<std::string_view, 5> rows{"LINE 1:    0", "LINE 2:    0", "LINE 3:    0", "TAX:       0", "REFUND: NONE"};
    for (int i = 0; i < 5; ++i) {
        const int ry = 66 + i * 22;
        strokeRect(img, 10, ry, 140, 20, 1, rule);
        fillRect(img, 110, ry, 1, 20, rule);
        drawText5x7(img, 16, ry + 7, rows[i], 1, ink, TextAlign::Left, false);
    }
    strokeRect(img, 14, 184, 9, 9, 1, ink);
    drawText5x7(img, 28, 185, "SINGLE", 1, ink, TextAlign::Left, false);
    strokeRect(img, 82, 184, 9, 9, 1, ink);
    drawText5x7(img, 96, 185, "JOINT", 1, ink, TextAlign::Left, false);
    drawText5x7(img, 80, 202, "DO NOT STAPLE", 1, rgb(126, 58, 52), TextAlign::Center, false);
    finalizeCardFrame(img, rgb(92, 96, 100), 1.5f, 2.0f, 9.0f);
    return img;
}

RgbaImage backDrywallEggshell() {
    RgbaImage img = makeImage(kW, kH, rgb(237, 235, 228));
    for (int y = 0; y < static_cast<int>(kH); ++y) {
        for (int x = 0; x < static_cast<int>(kW); ++x) {
            const float coarse = hashFloat2D(x / 3, y / 3, 505) - 0.5f;
            const float fine = hashFloat2D(x, y, 509) - 0.5f;
            const int d = static_cast<int>(std::lround(coarse * 9.0f + fine * 5.0f));
            blendPixel(img, x, y, shadeColor(rgb(237, 235, 228), d));
        }
    }
    // Very faint gypsum seam tape shadow down middle.
    fillRect(img, 76, 0, 8, static_cast<int>(kH), rgb(228, 225, 217, 70));
    drawText5x7(img, 80, 198, "EGGSHELL 1 COAT", 1, rgb(192, 189, 180), TextAlign::Center, false);
    finalizeCardFrame(img, rgb(186, 183, 174), 1.5f, 2.0f, 9.0f);
    return img;
}

RgbaImage backDropCeilingTile() {
    RgbaImage img = makeImage(kW, kH, rgb(231, 229, 221));
    applyPaperSpeckle(img, rgb(231, 229, 221), 5, 606);
    // Mineral fiber fissures.
    for (int i = 0; i < 42; ++i) {
        const int fx = 12 + static_cast<int>(hash2D(i, 1, 610) % 130u);
        const int fy = 12 + static_cast<int>(hash2D(i, 2, 610) % 198u);
        const int len = 4 + static_cast<int>(hash2D(i, 3, 610) % 9u);
        fillRect(img, fx, fy, len, 2, rgb(156, 152, 144, 155));
        fillRect(img, fx + 1, fy + 2, std::max(2, len - 2), 1, rgb(180, 176, 168, 120));
    }
    // Acoustic perforated pinholes.
    for (int y = 14; y < static_cast<int>(kH) - 10; y += 11) {
        const int off = ((y / 11) & 1) * 5;
        for (int x = 12 + off; x < static_cast<int>(kW) - 10; x += 11) {
            fillCircle(img, x + 0.5f, y + 0.5f, 1.35f, rgb(120, 117, 110));
        }
    }
    strokeRect(img, 8, 8, 144, 208, 3, rgb(198, 196, 188));
    strokeRect(img, 11, 11, 138, 202, 1, rgb(244, 242, 236));
    finalizeCardFrame(img, rgb(146, 144, 136), 1.5f, 2.0f, 9.0f);
    return img;
}

RgbaImage backBeigePcCase98() {
    RgbaImage img = makeImage(kW, kH, rgb(212, 208, 200));
    // Classic Win98 3D bezel highlight/shadow.
    fillRect(img, 8, 8, 144, 3, rgb(242, 240, 234));
    fillRect(img, 8, 8, 3, 208, rgb(242, 240, 234));
    fillRect(img, 8, 213, 144, 3, rgb(138, 134, 126));
    fillRect(img, 149, 8, 3, 208, rgb(138, 134, 126));
    // 5.25" drive bay + eject button.
    strokeRect(img, 20, 22, 120, 28, 2, rgb(156, 152, 144));
    fillRect(img, 26, 30, 108, 5, rgb(92, 88, 82));
    fillRect(img, 112, 39, 18, 6, rgb(186, 182, 174));
    // 3.5" floppy drive slot.
    strokeRect(img, 20, 62, 120, 22, 2, rgb(156, 152, 144));
    fillRect(img, 36, 70, 88, 4, rgb(64, 62, 58));
    // Power/Reset buttons + LEDs.
    strokeRoundedRect(img, 28.0f, 98.0f, 26.0f, 18.0f, 3.0f, 1.5f, rgb(132, 128, 120));
    fillRect(img, 66, 102, 8, 5, rgb(96, 158, 92));
    fillRect(img, 66, 112, 8, 5, rgb(146, 142, 132));
    drawText5x7(img, 80, 101, "PWR", 1, rgb(88, 84, 76), TextAlign::Left, false);
    drawText5x7(img, 80, 111, "TURBO", 1, rgb(118, 114, 106), TextAlign::Left, false);
    // Horizontal ventilation louver slots.
    for (int i = 0; i < 11; ++i) {
        const int ly = 134 + i * 6;
        fillRect(img, 24, ly, 112, 3, rgb(94, 90, 84));
        fillRect(img, 24, ly + 3, 112, 1, rgb(232, 228, 220));
    }
    finalizeCardFrame(img, rgb(120, 116, 108), 1.5f, 2.0f, 9.0f);
    return img;
}

RgbaImage backChainLinkMesh() {
    RgbaImage img = makeImage(kW, kH, rgb(104, 112, 118));
    for (int y = 0; y < static_cast<int>(kH); ++y) {
        for (int x = 0; x < static_cast<int>(kW); ++x) {
            const int u = (x + y) % 18;
            const int v = (x - y + 400) % 18;
            if (u <= 2 || v <= 2) {
                const bool hi = (u == 1 || v == 1);
                blendPixel(img, x, y, hi ? rgb(192, 198, 204) : rgb(72, 78, 84));
            }
        }
    }
    strokeRect(img, 10, 10, 140, 204, 4, rgb(146, 152, 158));
    strokeRect(img, 14, 14, 132, 196, 1, rgb(76, 82, 88));
    finalizeCardFrame(img, rgb(66, 72, 78), 1.5f, 2.0f, 9.0f);
    return img;
}

RgbaImage backInventoryBarcode() {
    RgbaImage img = makeImage(kW, kH, rgb(222, 224, 226));
    fillRoundedRect(img, 14.0f, 44.0f, 132.0f, 136.0f, 4.0f, rgb(252, 252, 252));
    strokeRoundedRect(img, 14.0f, 44.0f, 132.0f, 136.0f, 4.0f, 1.5f, rgb(88, 92, 96));
    fillRect(img, 14, 44, 132, 24, rgb(42, 46, 52));
    drawText5x7(img, 80, 53, "ASSET TAG", 1, rgb(250, 250, 250), TextAlign::Center, false);
    // Deterministic Code-128 style bars.
    int x = 24;
    int idx = 0;
    while (x < 134) {
        const int bw = 1 + static_cast<int>(hash2D(idx, 1, 901) % 3u);
        const int gw = 1 + static_cast<int>(hash2D(idx, 2, 901) % 3u);
        if (x + bw <= 136) fillRect(img, x, 78, bw, 66, rgb(22, 24, 26));
        x += bw + gw;
        ++idx;
    }
    drawText5x7(img, 80, 152, "ITEM: CARD", 1, rgb(28, 30, 34), TextAlign::Center, false);
    drawText5x7(img, 80, 164, "0001-0098-B", 1, rgb(92, 96, 102), TextAlign::Center, false);
    finalizeCardFrame(img, rgb(104, 108, 112), 1.5f, 2.0f, 9.0f);
    return img;
}

RgbaImage backYellowLegalPad() {
    RgbaImage img = makeImage(kW, kH, rgb(247, 237, 170));
    // Brown gummed header binding.
    fillRect(img, 0, 0, static_cast<int>(kW), 26, rgb(116, 74, 52));
    fillRect(img, 0, 26, static_cast<int>(kW), 3, rgb(86, 54, 38));
    drawDashedHLine(img, 6, 154, 31, 3, 4, rgb(170, 154, 104));
    for (int y = 44; y < static_cast<int>(kH) - 6; y += 12) {
        fillRect(img, 0, y, static_cast<int>(kW), 1, rgb(156, 190, 214));
    }
    // Double vertical red left margin lines.
    fillRect(img, 28, 29, 1, static_cast<int>(kH) - 29, rgb(206, 98, 92));
    fillRect(img, 32, 29, 1, static_cast<int>(kH) - 29, rgb(206, 98, 92));
    drawText5x7(img, 80, 11, "LEGAL PAD", 1, rgb(240, 224, 188), TextAlign::Center, false);
    finalizeCardFrame(img, rgb(138, 118, 72), 1.5f, 2.0f, 9.0f);
    return img;
}

RgbaImage backGreenBarTractor() {
    RgbaImage img = makeImage(kW, kH, rgb(248, 250, 246));
    for (int y = 0; y < static_cast<int>(kH); y += 24) {
        if (((y / 24) & 1) == 0) fillRect(img, 20, y, 120, 12, rgb(204, 232, 204));
    }
    // Left and right continuous-form tear perforations + sprocket holes.
    drawDashedVLine(img, 20, 0, static_cast<int>(kH) - 1, 3, 3, rgb(164, 172, 164));
    drawDashedVLine(img, 140, 0, static_cast<int>(kH) - 1, 3, 3, rgb(164, 172, 164));
    for (int y = 12; y < static_cast<int>(kH); y += 16) {
        fillCircle(img, 11.0f, y + 0.5f, 3.2f, rgb(120, 128, 122));
        fillCircle(img, 149.0f, y + 0.5f, 3.2f, rgb(120, 128, 122));
    }
    for (int y = 32; y < 190; y += 24) {
        drawText5x7(img, 28, y, "0000 OK  BATCH", 1, rgb(104, 124, 108), TextAlign::Left, false);
    }
    finalizeCardFrame(img, rgb(116, 134, 116), 1.5f, 2.0f, 9.0f);
    return img;
}

RgbaImage backCorrugatedBox() {
    RgbaImage img = makeImage(kW, kH, rgb(185, 147, 108));
    for (int y = 0; y < static_cast<int>(kH); ++y) {
        const float wave = std::sin(static_cast<float>(y) * 0.785398f);
        const int rib = static_cast<int>(std::lround(wave * 10.0f));
        for (int x = 0; x < static_cast<int>(kW); ++x) {
            const int sp = static_cast<int>(hash2D(x, y, 1212) % 9u) - 4;
            blendPixel(img, x, y, shadeColor(rgb(185, 147, 108), rib + sp));
        }
    }
    // Packing tape band across top seam.
    fillRect(img, 58, 0, 44, 48, rgb(206, 174, 132, 220));
    fillRect(img, 58, 48, 44, 1, rgb(142, 110, 78));
    // Stenciled "THIS SIDE UP" arrows.
    const Color stencil = rgb(62, 48, 36);
    strokeRect(img, 36, 120, 88, 60, 2, stencil);
    drawLine(img, 60.0f, 160.0f, 60.0f, 132.0f, 3.0f, stencil);
    drawLine(img, 52.0f, 141.0f, 60.0f, 132.0f, 3.0f, stencil);
    drawLine(img, 68.0f, 141.0f, 60.0f, 132.0f, 3.0f, stencil);
    drawLine(img, 100.0f, 160.0f, 100.0f, 132.0f, 3.0f, stencil);
    drawLine(img, 92.0f, 141.0f, 100.0f, 132.0f, 3.0f, stencil);
    drawLine(img, 108.0f, 141.0f, 100.0f, 132.0f, 3.0f, stencil);
    drawText5x7(img, 80, 166, "UP", 1, stencil, TextAlign::Center, false);
    finalizeCardFrame(img, rgb(118, 86, 58), 1.5f, 2.0f, 9.0f);
    return img;
}

RgbaImage backDmvTicketStub() {
    RgbaImage img = makeImage(kW, kH, rgb(239, 235, 225));
    for (int y = 0; y < static_cast<int>(kH); ++y) {
        const int band = static_cast<int>(hash2D(0, y / 2, 1313) % 7u) - 3;
        fillRect(img, 0, y, static_cast<int>(kW), 1, shadeColor(rgb(239, 235, 225), band));
    }
    // Tear perforations top and bottom.
    for (int x = 14; x < static_cast<int>(kW) - 10; x += 12) {
        fillCircle(img, x + 0.5f, 16.0f, 2.4f, rgb(162, 156, 146));
        fillCircle(img, x + 0.5f, 208.0f, 2.4f, rgb(162, 156, 146));
    }
    const Color ink = rgb(52, 50, 48);
    drawText5x7(img, 80, 42, "PLEASE WAIT", 1, ink, TextAlign::Center, false);
    fillRect(img, 24, 58, 112, 2, ink);
    drawText5x7(img, 80, 72, "NOW SERVING", 1, ink, TextAlign::Center, false);
    drawText8x12(img, 80, 96, "B-042", 3, rgb(32, 30, 30), TextAlign::Center, false);
    fillRect(img, 24, 148, 112, 2, ink);
    drawText5x7(img, 80, 162, "EST: 47 MIN", 1, rgb(92, 86, 80), TextAlign::Center, false);
    drawText5x7(img, 80, 180, "WINDOW 03", 1, rgb(118, 112, 104), TextAlign::Center, false);
    finalizeCardFrame(img, rgb(140, 134, 124), 1.5f, 2.0f, 9.0f);
    return img;
}

RgbaImage backCubicleHerringbone() {
    RgbaImage img = makeImage(kW, kH, rgb(149, 146, 139));
    for (int y = 0; y < static_cast<int>(kH); ++y) {
        for (int x = 0; x < static_cast<int>(kW); ++x) {
            const int band = (x / 10) & 1;
            const int diag = band ? ((x + y) % 6) : ((x - y + 400) % 6);
            const Color base = (diag < 2) ? rgb(124, 120, 112) : (diag == 2 ? rgb(166, 162, 154) : rgb(146, 142, 135));
            const int jitter = static_cast<int>(hash2D(x, y, 1414) % 7u) - 3;
            blendPixel(img, x, y, shadeColor(base, jitter));
        }
    }
    strokeRect(img, 12, 12, 136, 200, 2, rgb(104, 100, 94));
    finalizeCardFrame(img, rgb(92, 88, 82), 1.5f, 2.0f, 9.0f);
    return img;
}

RgbaImage backPlainArial() {
    RgbaImage img = makeImage(kW, kH, rgb(255, 255, 255));
    strokeRect(img, 12, 12, 136, 200, 1, rgb(210, 212, 216));
    drawText8x12(img, 80, 94, "CARD", 2, rgb(118, 122, 126), TextAlign::Center, false);
    drawText8x12(img, 80, 120, "BACK", 2, rgb(118, 122, 126), TextAlign::Center, false);
    drawText5x7(img, 80, 154, "REV. 98.4", 1, rgb(172, 176, 180), TextAlign::Center, false);
    finalizeCardFrame(img, rgb(156, 160, 164), 1.5f, 2.0f, 9.0f);
    return img;
}

RgbaImage backSpreadsheetGrid() {
    RgbaImage img = makeImage(kW, kH, rgb(255, 255, 255));
    const Color hdr = rgb(212, 208, 200);
    const Color grid = rgb(192, 196, 200);
    const int xStart = 28;
    const int yStart = 26;
    const int colW = 31;
    const int rowH = 18;
    fillRect(img, 0, 0, static_cast<int>(kW), yStart, hdr);
    fillRect(img, 0, 0, xStart, static_cast<int>(kH), hdr);
    const std::array<std::string_view, 4> cols{"A", "B", "C", "D"};
    for (int c = 0; c < 4; ++c) {
        const int cx = xStart + c * colW;
        fillRect(img, cx, 0, 1, static_cast<int>(kH), grid);
        drawText5x7(img, cx + colW / 2, 10, cols[c], 1, rgb(38, 38, 42), TextAlign::Center, false);
    }
    for (int r = 0; r < 11; ++r) {
        const int ry = yStart + r * rowH;
        fillRect(img, 0, ry, static_cast<int>(kW), 1, grid);
        if (r < 10) {
            const std::array<std::string_view, 10> nums{"1", "2", "3", "4", "5", "6", "7", "8", "9", "10"};
            drawText5x7(img, 14, ry + 6, nums[r], 1, rgb(38, 38, 42), TextAlign::Center, false);
        }
    }
    // Cell C4 selected with deadpan "#N/A".
    const int sx = xStart + 2 * colW;
    const int sy = yStart + 3 * rowH;
    strokeRect(img, sx, sy, colW + 1, rowH + 1, 2, rgb(24, 28, 32));
    drawText5x7(img, sx + colW / 2, sy + 6, "#N/A", 1, rgb(42, 46, 52), TextAlign::Center, false);
    finalizeCardFrame(img, rgb(120, 120, 124), 1.5f, 2.0f, 9.0f);
    return img;
}

using BackFn = RgbaImage (*)();

constexpr std::array<BackFn, static_cast<std::size_t>(BackStyle::Count)> kBackBuilders{{
    backManilaFolder,
    backGraphPaper5mm,
    backIsoPlainGray,
    backTaxForm1040,
    backDrywallEggshell,
    backDropCeilingTile,
    backBeigePcCase98,
    backChainLinkMesh,
    backInventoryBarcode,
    backYellowLegalPad,
    backGreenBarTractor,
    backCorrugatedBox,
    backDmvTicketStub,
    backCubicleHerringbone,
    backPlainArial,
    backSpreadsheetGrid,
}};

} // namespace
} // namespace bc98::detail

namespace bc98 {

RgbaImage bakeCardBack(BackStyle style) {
    const auto idx = static_cast<std::size_t>(style);
    const auto fn = detail::kBackBuilders[idx < detail::kBackBuilders.size() ? idx : 0u];
    return fn();
}

} // namespace bc98
