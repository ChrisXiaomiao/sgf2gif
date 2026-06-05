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
void drawBoardBackground(ImageBuffer& img);

// Draw one cell (intersection): empty lines, star point, or stone.
// (x0, y0) is the top-left pixel of the cell within img.
// (i, j) are the board coordinates (used for grid-line edge logic and star points).
// If num > 0, draws the move number on the stone.
void drawCell(ImageBuffer& img, int BS, StoneColor color,
              int i, int j, int x0, int y0, int cellW, int num = 0);

// Draw column labels (A, B, C...), row labels (19, 18, 17...), and title bar.
void drawLabels(ImageBuffer& img, int BS, int cellW, const std::string& title);

// Draw all cells on the board according to board state.
void drawAllCells(ImageBuffer& img, int BS, int cellW,
                  StoneColor board[MAX_BOARD_SIZE][MAX_BOARD_SIZE]);

#endif
