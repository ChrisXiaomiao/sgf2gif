// Board rendering: background, grid, stones, labels.
#include "board_renderer.h"
#include "text_renderer.h"
#include "simplexnoise1234.h"
#include <cstdlib>
#include <cmath>
#include <cstdio>

static float frand() {
    return (float)rand() / (float)RAND_MAX;
}

// Star point positions for standard board sizes.
static bool isStarPoint(int BS, int x, int y) {
    switch (BS) {
    case 9:
        return (x == 2 || x == 6) && (y == 2 || y == 6);
    case 13:
        return ((x == 3 || x == 9) && (y == 3 || y == 9)) || (x == 6 && y == 6);
    case 19:
        return (x == 3 || x == 9 || x == 15) && (y == 3 || y == 9 || y == 15);
    default:
        return false;
    }
}

void drawBoardBackground(ImageBuffer& img,
                          uint8_t baseR, uint8_t baseG, uint8_t baseB) {
    float x0 = frand();
    float y0 = frand();
    float sx = frand() * 0.00001f + 0.00007f;
    float sy = frand() * 0.1f + 0.07f;

    for (int y = 0; y < img.height(); y++) {
        for (int x = 0; x < img.width(); x++) {
            float nx = (float)x * sx + 1.0f + x0;
            float ny = (float)y * sy + 1.0f + y0;
            float v = 0.0f;
            for (int k = 1; k < 5; k++) {
                float m = (float)(1 << k);
                v += SimplexNoise1234::noise(nx * m, ny * m) / m;
            }
            v = (v + 1.0f) * 0.5f;

            int r = (int)(v * 30.0f + (float)baseR);
            int g = (int)(v * 15.0f + (float)baseG);
            int b = (int)(v * 8.0f  + (float)baseB);
            img.setPixel(x, y, (uint8_t)r, (uint8_t)g, (uint8_t)b);
        }
    }
}

void drawCell(ImageBuffer& img, int BS, StoneColor color,
              int i, int j, int x0, int y0, int cellW, int num, bool shaded) {
    int cx = x0 + cellW / 2;
    int cy = y0 + cellW / 2;

    if (color == White || color == Black) {
        uint8_t fillR, fillG, fillB, textR, textG, textB;
        if (color == White) {
            fillR = 255; fillG = 255; fillB = 255;
            textR = 0;   textG = 0;   textB = 0;
        } else {
            fillR = 0;   fillG = 0;   fillB = 0;
            textR = 255; textG = 255; textB = 255;
        }

        int radius = (cellW - 2) / 2;
        if (radius < 3) radius = 3;

        if (shaded) {
            if (color == White) {
                img.fillCircleShaded(cx, cy, radius,
                                     255, 255, 255,    // inner (bright centre)
                                     210, 210, 210);   // outer (darker rim)
            } else {
                img.fillCircleShaded(cx, cy, radius,
                                     80, 80, 80,       // inner (highlight)
                                     0, 0, 0);         // outer (black rim)
            }
        } else {
            img.fillCircle(cx, cy, radius, fillR, fillG, fillB);
        }
        img.drawCircle(cx, cy, radius, 0, 0, 0, 1.2f);

        if (num > 0) {
            char buf[16];
            snprintf(buf, sizeof(buf), "%d", num);
            int scale = 1;
            int tw = textWidth(buf, scale);
            int th = fontCharHeight() * scale;
            img.drawText(cx - tw / 2, cy - th / 2, buf, textR, textG, textB, scale);
        }
    } else {
        int left   = (i > 0)     ? x0 : cx;
        int right  = (i < BS-1)  ? x0 + cellW : cx;
        int top    = (j > 0)     ? y0 : cy;
        int bottom = (j < BS-1)  ? y0 + cellW : cy;

        img.drawHLine(left, right, cy, 0, 0, 0);
        img.drawVLine(cx, top, bottom, 0, 0, 0);

        if (isStarPoint(BS, i, j)) {
            img.fillRect(cx - 1, cy - 1, 3, 3, 0, 0, 0);
        }
    }
}

void drawLabels(ImageBuffer& img, int BS, int cellW,
                const std::string& title,
                bool hideTitle, bool hideCoords, int labelFontSize) {
    const int titleScale = 2;
    if (labelFontSize < 1) labelFontSize = 1;

    // Coordinate label scale: map pixel height to nearest integer scale
    // for the embedded 8px font.  FreeType path uses the pixel height directly.
    int coordScale = (labelFontSize + fontCharHeight() / 2) / fontCharHeight();
    if (coordScale < 1) coordScale = 1;

    // ---- Title bar (centred, scale 2) ----
    if (!hideTitle && !title.empty()) {
        std::string utf8Title = legacyToUTF8(title);
        int tw = textWidth(utf8Title, titleScale);
        int tx = (img.width() - tw) / 2;
        if (tx < 2) tx = 2;
        int ty = (TITLE_H - fontCharHeight() * titleScale) / 2;
        img.drawText(tx, ty, utf8Title, 0, 0, 0, titleScale);
    }

    if (!hideCoords) {
        // Row labels on the RIGHT side (top = BS, bottom = 1)
        for (int j = 0; j < BS; j++) {
            char buf[16];
            snprintf(buf, sizeof(buf), "%d", BS - j);
            int tw = textWidth(buf, coordScale);
            int x = BOARD_LEFT + cellW * BS + 4;
            int y = BOARD_TOP + cellW * j + cellW / 2
                    - fontCharHeight() * coordScale / 2;
            img.drawText(x, y, buf, 0, 0, 0, coordScale);
        }

        // Column labels on the BOTTOM
        for (int i = 0; i < BS; i++) {
            char buf[2] = { (char)('A' + i), 0 };
            int tw = textWidth(buf, coordScale);
            int x = BOARD_LEFT + cellW * i + cellW / 2 - tw / 2;
            int y = BOARD_TOP + cellW * BS + 2;
            img.drawText(x, y, buf, 0, 0, 0, coordScale);
        }
    }
}

void drawAllCells(ImageBuffer& img, int BS, int cellW,
                  StoneColor board[MAX_BOARD_SIZE][MAX_BOARD_SIZE],
                  bool shaded) {
    for (int i = 0; i < BS; i++)
        for (int j = 0; j < BS; j++)
            drawCell(img, BS, board[i][j], i, j,
                     BOARD_LEFT + cellW * i, BOARD_TOP + cellW * j,
                     cellW, 0, shaded);
}
