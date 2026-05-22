// Board rendering: background texture, grid, stones, labels.
#ifndef BOARD_RENDERER_H
#define BOARD_RENDERER_H

#include "image_buffer.h"
#include "sgf_parser.h"

// Board layout constants.
//     ┌─ Title (scale 2) ────────────────────────────┐
//     │                                               │
//     │                 board grid               nums │ ← row labels
//     │                                               │
//     └───────────────────────────────────────────────┘
//                     A  B  C  D  ...                 ← column labels
const int MARGIN     = 4;
const int TITLE_H    = 28;   // title area height (fits 16px FreeType glyphs)
const int BOARD_LEFT = MARGIN;
const int BOARD_TOP  = TITLE_H + MARGIN;

// Board width/height in pixels for the given board size and cell width.
inline int boardWidth(int BS, int CW)  { return BOARD_LEFT + CW * BS + MARGIN + 16; }
inline int boardHeight(int BS, int CW) { return BOARD_TOP  + CW * BS + MARGIN + 16; }

// Draw simplex-noise wood-grain background onto the entire image.
// baseR/G/B are the mean colour around which the noise varies.
void drawBoardBackground(ImageBuffer& img,
                         uint8_t baseR, uint8_t baseG, uint8_t baseB);

// Draw one cell (intersection): empty lines, star point, or stone.
// (x0, y0) is the top-left pixel of the cell within img.
// (i, j) are the board coordinates (used for grid-line edge logic and star points).
// If num > 0, draws the move number on the stone.
// If shaded, renders a 3D-lenticular radial-gradient stone.
void drawCell(ImageBuffer& img, int BS, StoneColor color,
              int i, int j, int x0, int y0, int cellW,
              int num = 0, bool shaded = false);

// Draw column labels (A, B, C...), row labels (19, 18, 17...), and title bar.
// hideTitle / hideCoords suppress those elements.
// labelFontSize sets the pixel height of coordinate labels.
void drawLabels(ImageBuffer& img, int BS, int cellW,
                const std::string& title,
                bool hideTitle, bool hideCoords, int labelFontSize);

// Draw all cells on the board according to board state.
// shaded: passed through to drawCell for stone rendering style.
void drawAllCells(ImageBuffer& img, int BS, int cellW,
                  StoneColor board[MAX_BOARD_SIZE][MAX_BOARD_SIZE],
                  bool shaded = false);

#endif
