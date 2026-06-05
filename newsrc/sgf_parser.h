// SGF (Smart Game Format) file parser.
#ifndef SGF_PARSER_H
#define SGF_PARSER_H

#include <string>
#include <cstdio>

enum StoneColor {
    None = 0,
    Black = 1,
    White = 2
};

struct Cross {
    int x, y;
};

struct Move : public Cross {
    bool addition;   // true = setup stone (AB/AW), false = played move (B/W)
    StoneColor color;
    std::string comment;  // move comment (C property)

    Move() : addition(false), color(None) { x = 0; y = 0; }
};

const int MAX_BOARD_SIZE = 27;
const int MAX_MOVES = MAX_BOARD_SIZE * MAX_BOARD_SIZE * 4;

struct Game {
    enum GameType {
        GameUnknown = 0,
        GameGo      = 1,
        GameRenju   = 4
    };

    GameType    gameType;
    int         boardSize;
    StoneColor  winner;
    bool        winByResign;
    std::string komi;
    std::string result;
    std::string whiteName, whiteRank;
    std::string blackName, blackRank;
    int         moveCount;
    Move        moves[MAX_MOVES];

    Game();

    std::string getTitle() const;
    int         getRealMoveCount() const; // moves excluding setup stones
};

// Parse an SGF file into a Game struct. Returns false on failure.
bool parseSGF(const std::string& path, Game& game);

#endif
