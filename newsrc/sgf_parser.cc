// SGF (Smart Game Format) file parser.
#include "sgf_parser.h"
#include "text_renderer.h"
#include <cstdlib>
#include <cstring>

// ---- Game ----

Game::Game()
    : gameType(GameGo), boardSize(19), winner(None), winByResign(false), moveCount(0)
{}

std::string Game::getTitle() const {
    std::string ret;
    if (!whiteName.empty() || !blackName.empty()) {
        ret += whiteName.empty() ? "White: ?" : "White: " + whiteName;
        if (!whiteRank.empty()) ret += " " + whiteRank;
        ret += " - ";
        ret += blackName.empty() ? "Black: ?" : "Black: " + blackName;
        if (!blackRank.empty()) ret += " " + blackRank;
        ret += "  ";
    }

    if (winByResign) {
        if (winner == White)      ret += "White wins by resign";
        else if (winner == Black) ret += "Black wins by resign";
    } else {
        if (winner == White)      ret += "White wins";
        else if (winner == Black) ret += "Black wins";
        if (!result.empty())      ret += " " + result;
    }
    return ret;
}

int Game::getRealMoveCount() const {
    int n;
    for (n = 0; n < moveCount && moves[n].addition; n++) {}
    return moveCount - n;
}

// ---- Utility helpers ----

static std::string removeExtension(const std::string& src) {
    size_t pos = src.rfind('.');
    if (pos != std::string::npos) return src.substr(0, pos);
    return src;
}

static std::string readFile(const std::string& path) {
    std::string ret;
    FILE* f = fopen(path.c_str(), "rb");
    if (!f) return ret;
    fseek(f, 0, SEEK_END);
    long sz = ftell(f);
    fseek(f, 0, SEEK_SET);
    ret.resize(sz);
    fread(&ret[0], 1, sz, f);
    fclose(f);
    return ret;
}

static void skipWhitespace(const std::string& src, int& i) {
    while (i < (int)src.size() && (unsigned char)src[i] <= 32) i++;
}

static bool readMove(const std::string& src, int& i, Move& m) {
    skipWhitespace(src, i);
    if (i >= (int)src.size() || src[i] != '[') return false;
    i++;
    if (i < (int)src.size() && src[i] >= 'a' && src[i] <= 'z') {
        m.x = src[i] - 'a';
        i++;
        if (i < (int)src.size() && src[i] >= 'a' && src[i] <= 'z') {
            m.y = src[i] - 'a';
            while (i < (int)src.size() && src[i] != ']') i++;
            i++;
            return true;
        }
    }
    // skip malformed value
    while (i < (int)src.size() && src[i] != ']') i++;
    if (i < (int)src.size()) i++;
    return false;
}

static std::string readStringValue(const std::string& src, int& i) {
    std::string ret;
    skipWhitespace(src, i);
    if (i >= (int)src.size() || src[i] != '[') return ret;
    i++;
    while (i < (int)src.size() && src[i] != ']') {
        if (src[i] == '\\') {
            i++;
            if (i < (int)src.size()) ret.push_back(src[i]);
        } else {
            ret.push_back(src[i]);
            // Handle multi-byte characters (simple heuristic for CJK)
            if ((unsigned char)src[i] >= 0x80 && i + 1 < (int)src.size()) {
                i++;
                ret.push_back(src[i]);
            }
        }
        i++;
    }
    if (i < (int)src.size()) i++;
    return ret;
}

// ---- Main parser ----

bool parseSGF(const std::string& path, Game& game) {
    std::string src = readFile(path);
    if (src.empty()) return false;

    bool bReadSize = false;
    int i = 0;

    // skip opening (;
    while (i < (int)src.size() && ((unsigned char)src[i] <= 32 || src[i] == '(' || src[i] == ';'))
        i++;

    while (i < (int)src.size() && src[i] != ')') {
        while (i < (int)src.size() && ((unsigned char)src[i] <= 32 || src[i] == ';' || src[i] == '('))
            i++;

        std::string propName;
        while (i < (int)src.size() && src[i] >= 'A' && src[i] <= 'Z')
            propName.push_back(src[i++]);

        if (propName == "GM") {
            std::string s = readStringValue(src, i);
            int t = s.empty() ? 1 : atoi(s.c_str());
            if (t == 4) {
                game.gameType = Game::GameRenju;
                if (!bReadSize) game.boardSize = 15;
            } else {
                if (t != 1)
                    fprintf(stderr, "Unsupported game type: %d, treating as Go.\n", t);
                game.gameType = Game::GameGo;
                if (!bReadSize) game.boardSize = 19;
            }
        }
        else if (propName == "SZ") {
            bReadSize = true;
            std::string s = readStringValue(src, i);
            if (!s.empty()) game.boardSize = atoi(s.c_str());
            if (game.boardSize < 3 || game.boardSize > MAX_BOARD_SIZE)
                game.boardSize = (game.gameType == Game::GameRenju) ? 15 : 19;
        }
        else if (propName == "AB" || propName == "AW" ||
                 propName == "B"  || propName == "W") {
            Move m;
            m.color = (propName == "AB" || propName == "B") ? Black : White;
            m.addition = (propName == "AB" || propName == "AW");
            while (readMove(src, i, m) && game.moveCount < MAX_MOVES) {
                game.moves[game.moveCount++] = m;
            }
        }
        else if (propName == "PB") game.blackName = readStringValue(src, i);
        else if (propName == "PW") game.whiteName = readStringValue(src, i);
        else if (propName == "BR") game.blackRank = readStringValue(src, i);
        else if (propName == "WR") game.whiteRank = readStringValue(src, i);
        else if (propName == "KM") game.komi = readStringValue(src, i);
        else if (propName == "RE") {
            std::string re = readStringValue(src, i);
            if (re.size() >= 2 && re[1] == '+') {
                if (re[0] == 'B' || re[0] == 'b')      game.winner = Black;
                else if (re[0] == 'W' || re[0] == 'w') game.winner = White;
                if (re.size() >= 3) {
                    if (re[2] == 'R' || re[2] == 'r') game.winByResign = true;
                    game.result = re.substr(2);
                } else {
                    game.result = re;
                }
            } else {
                game.result = re;
            }
        }
        else if (propName == "C") {
            std::string raw = readStringValue(src, i);
            std::string comment = legacyToUTF8(raw);
            if (game.moveCount > 0 && game.moveCount <= MAX_MOVES) {
                game.moves[game.moveCount - 1].comment = comment;
            }
            fprintf(stderr, "Comment at move %d: %s\n", game.moveCount, comment.c_str());
        }
        else {
            // skip unknown property
            while (i < (int)src.size() && src[i] != ']') i++;
            i++;
        }
    }
    return true;
}
