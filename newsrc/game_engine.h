// Go / Renju game logic: stone placement, liberty check, capture, Ko rule.
#ifndef GAME_ENGINE_H
#define GAME_ENGINE_H

#include "sgf_parser.h"

// Tracks the Ko-forbidden point after a capture.
// After a move that captures exactly one stone and leaves the capturer
// with exactly one liberty (the captured position), that position is
// forbidden for the very next move.
struct KoState {
    int  x, y;
    bool active;

    KoState() : x(-1), y(-1), active(false) {}
    void clear() { active = false; x = -1; y = -1; }
};

// Place a stone on the board according to game type rules.
// board:  BS x BS array of StoneColor.
// ko:     optional Ko-state tracker (Go only). Updated on successful placement.
//         If non-null and the move violates Ko, returns false without placing.
// Returns false if the move is illegal (Ko violation), a pass, or out of bounds.
bool putStone(Game::GameType gt, int BS, StoneColor board[MAX_BOARD_SIZE][MAX_BOARD_SIZE],
              const Move& m, KoState* ko = nullptr);

#endif
