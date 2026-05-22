// Go / Renju game logic.
#include "game_engine.h"
#include <cstring>

// ---- Liberty flood-fill ----

// DFS to check if the group at (x, y) has any liberty.
// Marks visited stones in flags[][]. Returns true if the group is alive.
static bool hasLiberty(int BS, StoneColor board[MAX_BOARD_SIZE][MAX_BOARD_SIZE],
                       bool flags[MAX_BOARD_SIZE][MAX_BOARD_SIZE], int x, int y) {
    flags[x][y] = true;
    if (x < BS - 1) {
        if (board[x][y] == board[x+1][y] && !flags[x+1][y]) {
            if (hasLiberty(BS, board, flags, x + 1, y)) return true;
        } else if (board[x+1][y] == None) {
            return true;
        }
    }
    if (x > 0) {
        if (board[x][y] == board[x-1][y] && !flags[x-1][y]) {
            if (hasLiberty(BS, board, flags, x - 1, y)) return true;
        } else if (board[x-1][y] == None) {
            return true;
        }
    }
    if (y < BS - 1) {
        if (board[x][y] == board[x][y+1] && !flags[x][y+1]) {
            if (hasLiberty(BS, board, flags, x, y + 1)) return true;
        } else if (board[x][y+1] == None) {
            return true;
        }
    }
    if (y > 0) {
        if (board[x][y] == board[x][y-1] && !flags[x][y-1]) {
            if (hasLiberty(BS, board, flags, x, y - 1)) return true;
        } else if (board[x][y-1] == None) {
            return true;
        }
    }
    return false;
}

// ---- Capture ----

// Remove the opponent group at (nx, ny) if it has no liberties.
// Returns the number of stones captured.
// If exactly 1 stone was captured, stores its original position in (*capX, *capY).
static int tryCapture(int BS, StoneColor board[MAX_BOARD_SIZE][MAX_BOARD_SIZE],
                      int nx, int ny, int* capX, int* capY) {
    bool flags[MAX_BOARD_SIZE][MAX_BOARD_SIZE];
    memset(flags, 0, sizeof(flags));
    if (hasLiberty(BS, board, flags, nx, ny))
        return 0;

    int count = 0;
    for (int i = 0; i < BS; i++) {
        for (int j = 0; j < BS; j++) {
            if (flags[i][j]) {
                count++;
                if (capX) *capX = i;
                if (capY) *capY = j;
                board[i][j] = None;
            }
        }
    }
    return count;
}

// ---- Group-liberty counter (for Ko detection) ----

// DFS that counts distinct liberties of the group containing (x, y).
// Stores the last liberty coordinates found in (*libX, *libY) — useful
// for single-liberty (atari) detection.
static int countGroupLiberties(int BS, StoneColor board[MAX_BOARD_SIZE][MAX_BOARD_SIZE],
                                bool visited[MAX_BOARD_SIZE][MAX_BOARD_SIZE],
                                int x, int y, int* libX, int* libY) {
    visited[x][y] = true;
    int count = 0;

    const int dx[4] = {1, -1, 0, 0};
    const int dy[4] = {0, 0, 1, -1};
    for (int d = 0; d < 4; d++) {
        int nx = x + dx[d];
        int ny = y + dy[d];
        if (nx < 0 || nx >= BS || ny < 0 || ny >= BS) continue;

        if (board[nx][ny] == None) {
            count++;
            if (libX) *libX = nx;
            if (libY) *libY = ny;
        } else if (board[nx][ny] == board[x][y] && !visited[nx][ny]) {
            count += countGroupLiberties(BS, board, visited, nx, ny, libX, libY);
        }
    }
    return count;
}

// ---- Weiqi (Go) stone placement ----

static bool putStoneWeiqi(int BS, StoneColor board[MAX_BOARD_SIZE][MAX_BOARD_SIZE],
                           const Move& m, KoState* ko) {
    if (m.color == None) return false;
    if (m.x < 0 || m.y < 0 || m.x >= BS || m.y >= BS) {
        fprintf(stderr, "Coord out of board, treating as pass.\n");
        return false;
    }

    // ---- Ko pre-check: reject move at the forbidden point ----
    if (ko && ko->active && m.x == ko->x && m.y == ko->y) {
        fprintf(stderr, "Ko violation: cannot play at (%c, %d).\n",
                (char)('a' + m.x), BS - m.y);
        return false;
    }

    // Place the stone.
    board[m.x][m.y] = m.color;

    // ---- Capture opponent stones, tracking total captures ----
    int totalCaptured = 0;
    int singleCapX = -1, singleCapY = -1;

    if (m.x < BS - 1 && board[m.x+1][m.y] != None && board[m.x+1][m.y] != m.color) {
        int cx, cy;
        int c = tryCapture(BS, board, m.x + 1, m.y, &cx, &cy);
        if (c == 1) { singleCapX = cx; singleCapY = cy; }
        totalCaptured += c;
    }
    if (m.x > 0 && board[m.x-1][m.y] != None && board[m.x-1][m.y] != m.color) {
        int cx, cy;
        int c = tryCapture(BS, board, m.x - 1, m.y, &cx, &cy);
        if (c == 1) { singleCapX = cx; singleCapY = cy; }
        totalCaptured += c;
    }
    if (m.y < BS - 1 && board[m.x][m.y+1] != None && board[m.x][m.y+1] != m.color) {
        int cx, cy;
        int c = tryCapture(BS, board, m.x, m.y + 1, &cx, &cy);
        if (c == 1) { singleCapX = cx; singleCapY = cy; }
        totalCaptured += c;
    }
    if (m.y > 0 && board[m.x][m.y-1] != None && board[m.x][m.y-1] != m.color) {
        int cx, cy;
        int c = tryCapture(BS, board, m.x, m.y - 1, &cx, &cy);
        if (c == 1) { singleCapX = cx; singleCapY = cy; }
        totalCaptured += c;
    }

    // ---- Ko detection ----
    // Ko exists when: exactly 1 stone was captured AND the placed stone's
    // group now has exactly 1 liberty, which is the captured stone's position.
    // The next move is forbidden from playing at that position.
    if (ko) {
        if (totalCaptured == 1) {
            bool visited[MAX_BOARD_SIZE][MAX_BOARD_SIZE];
            memset(visited, 0, sizeof(visited));
            int libX = -1, libY = -1;
            int libs = countGroupLiberties(BS, board, visited, m.x, m.y, &libX, &libY);

            if (libs == 1 && libX == singleCapX && libY == singleCapY) {
                ko->active = true;
                ko->x = singleCapX;
                ko->y = singleCapY;
            } else {
                ko->clear();
            }
        } else {
            // Multiple captures or no captures → no Ko.
            ko->clear();
        }
    }

    return true;
}

// ---- Renju stone placement (no capture, no Ko) ----

static bool putStoneRenju(int BS, StoneColor board[MAX_BOARD_SIZE][MAX_BOARD_SIZE],
                           const Move& m) {
    if (m.color == None) return false;
    if (m.x < 0 || m.y < 0 || m.x >= BS || m.y >= BS) {
        fprintf(stderr, "Coord out of board, treating as pass.\n");
        return false;
    }
    board[m.x][m.y] = m.color;
    return true;
}

// ---- Public dispatch ----

bool putStone(Game::GameType gt, int BS, StoneColor board[MAX_BOARD_SIZE][MAX_BOARD_SIZE],
              const Move& m, KoState* ko) {
    if (gt == Game::GameGo)
        return putStoneWeiqi(BS, board, m, ko);
    else
        return putStoneRenju(BS, board, m);
}
