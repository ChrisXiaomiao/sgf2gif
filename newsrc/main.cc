// sgf2gif — Convert SGF (Smart Game Format) files to animated GIF.
// Linux CLI version. Ported from the Windows GDI+ original.
//
// Usage: sgf2gif [options] input.sgf
//   -d, --delay MS       Delay between moves in ms (default: 50)
//   -n, --numbers N      Show last N move numbers on stones (default: 1, 0=off)
//   -s, --start N        Start move number (default: 1)
//   -e, --end N          End move number (default: all)
//   -c, --cell-size N    Cell width in pixels, 15-50 (default: 23)
//   -o, --output FILE    Output GIF path (default: input.gif)

#include "sgf_parser.h"
#include "game_engine.h"
#include "image_buffer.h"
#include "board_renderer.h"
#include "color_quantizer.h"
#include "gif_writer.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <string>
#include <vector>
#include <algorithm>

// ---- Frame descriptor ----
struct Frame {
    ImageBuffer* image;  // owned
    int offsetX, offsetY;
    int delayCs;         // in centiseconds (1/100 s)

    Frame() : image(nullptr), offsetX(0), offsetY(0), delayCs(0) {}
    Frame(ImageBuffer* img, int ox, int oy, int dly)
        : image(img), offsetX(ox), offsetY(oy), delayCs(dly) {}
};

// ---- Options ----
struct Options {
    // existing
    int  delay;      // between-move delay, ms
    int  numbers;    // how many move numbers to show
    int  startMove;  // first move to render
    int  endMove;    // last move to render (0 = all)
    int  cellW;      // cell width in pixels
    std::string inputPath;
    std::string outputPath;

    // --- Phase 1 ---
    bool        splitPeriodically;
    int         splitCount;
    int         splitPoints[20];

    std::string theme;
    std::string stoneStyle;
    bool        hideTitle;
    bool        hideCoords;
    int         labelFontSize;

    Options()
        : delay(50), numbers(1), startMove(1), endMove(0), cellW(23),
          splitPeriodically(false), splitCount(0),
          theme("wood"), stoneStyle("flat"),
          hideTitle(false), hideCoords(false), labelFontSize(8)
    {
        memset(splitPoints, 0, sizeof(splitPoints));
    }

    bool realSplit() const {
        return splitPeriodically || splitCount > 0;
    }

    void setSplitString(const std::string& s) {
        if (s.empty()) {
            splitPeriodically = false;
            splitCount = 0;
            return;
        }
        if (s[0] == '*') {
            splitPeriodically = true;
            splitCount = 1;
            splitPoints[0] = 50;
            if (s.length() > 1)
                splitPoints[0] = atoi(&s[1]);
            if (splitPoints[0] < 5)
                splitPoints[0] = 5;
        } else {
            splitPeriodically = false;
            splitCount = 0;
            std::string tmp;
            int n = 0;
            for (size_t pos = 0; pos < s.length() && splitCount < 20; ) {
                while (pos < s.length() && ((unsigned char)s[pos] <= 32 ||
                       s[pos] == ',' || s[pos] == '|')) pos++;
                tmp.clear();
                while (pos < s.length() && (unsigned char)s[pos] > 32 &&
                       s[pos] != ',' && s[pos] != '|')
                    tmp.push_back(s[pos++]);
                int n1 = atoi(tmp.c_str());
                if (n1 > n + 5) {
                    n = n1;
                    splitPoints[splitCount++] = n;
                }
            }
        }
    }

    void getThemeRGB(uint8_t& r, uint8_t& g, uint8_t& b) const {
        if (theme == "wood")      { r = 230; g = 207; b = 120; }
        else if (theme == "bamboo")    { r = 210; g = 200; b = 140; }
        else if (theme == "slate")     { r = 180; g = 190; b = 200; }
        else if (theme == "parchment") { r = 220; g = 215; b = 200; }
        else if (theme.compare(0, 7, "custom:") == 0) {
            std::string rgb = theme.substr(7);
            int cr = 230, cg = 207, cb = 120;
            if (sscanf(rgb.c_str(), "%d,%d,%d", &cr, &cg, &cb) == 3) {
                r = (uint8_t)cr; g = (uint8_t)cg; b = (uint8_t)cb;
            } else {
                fprintf(stderr, "Warning: bad custom theme '%s', using wood.\n",
                        theme.c_str());
                r = 230; g = 207; b = 120;
            }
        } else {
            fprintf(stderr, "Warning: unknown theme '%s', using wood.\n",
                    theme.c_str());
            r = 230; g = 207; b = 120;
        }
    }
};

// ---- Prototypes ----
static bool convert(const Game& game, const Options& opt);
static Options parseArgs(int argc, char* argv[]);
static void printUsage(const char* prog);

// ---- Splitting helpers ----
static std::string makeSplitPath(const std::string& srcPath,
                                  int firstNum, int lastNum) {
    char buf1[16], buf2[16];
    snprintf(buf1, sizeof(buf1), "%03d", firstNum);
    snprintf(buf2, sizeof(buf2), "%03d", lastNum);
    size_t dot = srcPath.rfind('.');
    std::string base = (dot != std::string::npos)
                       ? srcPath.substr(0, dot) : srcPath;
    return base + "(" + buf1 + "-" + buf2 + ").gif";
}

static bool ConvertSplit(const Game& game, const Options& opt) {
    if (!opt.realSplit()) {
        return convert(game, opt);
    }

    int finalNum = game.getRealMoveCount();
    bool ret = true;

    if (opt.splitPeriodically) {
        int firstNum = opt.startMove;
        while (firstNum <= finalNum) {
            int lastNum = firstNum + opt.splitPoints[0] - 1;
            int overlapEnd = (lastNum + 2 < finalNum) ? lastNum + 2 : finalNum;
            std::string dst = makeSplitPath(opt.inputPath, firstNum, overlapEnd);
            Options subOpt = opt;
            subOpt.startMove = firstNum;
            subOpt.endMove  = lastNum + 2;
            subOpt.outputPath = dst;
            fprintf(stderr, "Writing: %s\n", dst.c_str());
            if (!convert(game, subOpt))
                ret = false;
            firstNum = lastNum + 1;
        }
    } else {
        int firstNum = opt.startMove;
        for (int i = 0; i <= opt.splitCount && firstNum <= finalNum; i++) {
            int lastNum = (i < opt.splitCount)
                          ? opt.splitPoints[i] - 1 : 1999;
            int overlapEnd = (lastNum + 2 < finalNum) ? lastNum + 2 : finalNum;
            std::string dst = makeSplitPath(opt.inputPath, firstNum, overlapEnd);
            Options subOpt = opt;
            subOpt.startMove = firstNum;
            subOpt.endMove  = lastNum + 2;
            subOpt.outputPath = dst;
            fprintf(stderr, "Writing: %s\n", dst.c_str());
            if (!convert(game, subOpt))
                ret = false;
            firstNum = lastNum + 1;
        }
    }
    return ret;
}

// ---- Entry ----
int main(int argc, char* argv[]) {
    srand((unsigned)time(nullptr));

    Options opt = parseArgs(argc, argv);
    if (opt.inputPath.empty()) {
        printUsage(argv[0]);
        return 1;
    }

    Game game;
    if (!parseSGF(opt.inputPath, game)) {
        fprintf(stderr, "Error: failed to parse SGF file: %s\n", opt.inputPath.c_str());
        return 2;
    }

    int realMoves = game.getRealMoveCount();
    if (opt.endMove <= 0 || opt.endMove > realMoves)
        opt.endMove = realMoves;
    if (opt.startMove < 1)
        opt.startMove = 1;
    if (opt.startMove > opt.endMove) {
        fprintf(stderr, "Error: start move (%d) > end move (%d)\n", opt.startMove, opt.endMove);
        return 3;
    }

    fprintf(stderr, "Game: %s, board %dx%d, %d moves (rendering %d-%d)\n",
            game.gameType == Game::GameGo ? "Go" : "Renju",
            game.boardSize, game.boardSize,
            realMoves, opt.startMove, opt.endMove);
    fprintf(stderr, "Delay: %dms, cell: %dpx, numbers: %d\n",
            opt.delay, opt.cellW, opt.numbers);
    fprintf(stderr, "Output: %s\n", opt.outputPath.c_str());

    if (!ConvertSplit(game, opt)) {
        fprintf(stderr, "Error: conversion failed.\n");
        return 4;
    }

    fprintf(stderr, "Done.\n");
    return 0;
}

// ---- Main conversion ----
static bool convert(const Game& game, const Options& opt) {
    const int BS = game.boardSize;
    const int CW = opt.cellW;
    const int BW = boardWidth(BS, CW);
    const int BH = boardHeight(BS, CW);

    // Resolve theme and stone style.
    uint8_t themeR, themeG, themeB;
    opt.getThemeRGB(themeR, themeG, themeB);
    bool shaded = (opt.stoneStyle == "shaded");

    // ---- Board state arrays ----
    StoneColor board[MAX_BOARD_SIZE][MAX_BOARD_SIZE];
    StoneColor preBoard[MAX_BOARD_SIZE][MAX_BOARD_SIZE];
    memset(board, 0, sizeof(board));

    // Ko-rule tracker (Go only).
    KoState ko;

    // ---- Place setup stones ----
    int n;
    for (n = 0; n < game.moveCount && game.moves[n].addition; n++) {
        const Move& m = game.moves[n];
        board[m.x][m.y] = m.color;
    }
    int firstMoveIndex = n;

    // ---- num_to_index mapping (accounts for passes) ----
    int num = 0;
    std::vector<int> numToIndex;
    numToIndex.push_back(-1); // dummy entry 0

    // Fast-forward to startMove
    for (n = firstMoveIndex; n < game.moveCount && num + 1 < opt.startMove; n++) {
        Move m = game.moves[n];
        m.addition = false;
        if (putStone(game.gameType, BS, board, m, &ko)) {
            num++;
            numToIndex.push_back(n);
        }
    }
    firstMoveIndex = n;

    // ---- Build full-board background image ----
    ImageBuffer fullBoard(BW, BH);
    drawBoardBackground(fullBoard, themeR, themeG, themeB);
    drawLabels(fullBoard, BS, CW, game.getTitle(),
               opt.hideTitle, opt.hideCoords, opt.labelFontSize);
    drawAllCells(fullBoard, BS, CW, board, shaded);

    // ---- Allocate cell image (reused for all cell frames) ----
    ImageBuffer cellImg(CW, CW);

    // ---- Collect frames ----
    std::vector<Frame> frames;

    // Frame 0: full board
    {
        ImageBuffer* img = new ImageBuffer(fullBoard);
        frames.push_back(Frame(img, 0, 0, 100)); // 100 cs = 1s initial delay
    }

    // ---- Render each move ----
    for (int mi = firstMoveIndex; mi < game.moveCount && num < opt.endMove; mi++) {
        // Save pre-move state
        memcpy(preBoard, board, sizeof(board));

        // Apply move
        Move m = game.moves[mi];
        m.addition = false;
        bool placed = putStone(game.gameType, BS, board, m, &ko);
        if (placed) {
            num++;
            numToIndex.push_back(mi);
        }

        // Compute diff
        std::vector<Cross> changes;
        for (int i = 0; i < BS; i++) {
            for (int j = 0; j < BS; j++) {
                if (preBoard[i][j] != board[i][j]) {
                    Cross pt = {i, j};
                    if (preBoard[i][j] == None)
                        changes.insert(changes.begin(), pt); // new stones first
                    else
                        changes.push_back(pt);               // captures last
                }
            }
        }

        // Capture the index of the frame that precedes this move's change-set.
        // Must use an index, NOT a reference — push_back() can reallocate the
        // vector, which invalidates references.
        size_t prevFrameIdx = frames.size() - 1;
        bool isFirstChange = true;

        for (size_t ci = 0; ci < changes.size(); ci++) {
            int ci2 = changes[ci].x;
            int cj2 = changes[ci].y;

            // Remove old move number if needed
            if (isFirstChange && opt.numbers > 0 && num - opt.numbers > 0) {
                int removeNum = num - opt.numbers;
                if (removeNum > 0 && removeNum < (int)numToIndex.size()) {
                    int removeIdx = numToIndex[removeNum];
                    if (removeIdx >= 0 && removeIdx < game.moveCount) {
                        const Move& rm = game.moves[removeIdx];

                        cellImg = ImageBuffer(CW, CW);
                        drawBoardBackground(cellImg, themeR, themeG, themeB);
                        drawCell(cellImg, BS, board[rm.x][rm.y], rm.x, rm.y,
                                 0, 0, CW, 0, shaded);

                        ImageBuffer* cellCopy = new ImageBuffer(cellImg);
                        int ox = BOARD_LEFT + rm.x * CW;
                        int oy = BOARD_TOP  + rm.y * CW;
                        frames.push_back(Frame(cellCopy, ox, oy, 0));
                    }
                }
            }

            // Draw changed cell
            {
                cellImg = ImageBuffer(CW, CW);
                drawBoardBackground(cellImg, themeR, themeG, themeB);
                int stoneNum = (opt.numbers > 0 && !m.addition) ? num : 0;
                drawCell(cellImg, BS, board[ci2][cj2], ci2, cj2,
                         0, 0, CW, stoneNum, shaded);

                ImageBuffer* cellCopy = new ImageBuffer(cellImg);
                int ox = BOARD_LEFT + ci2 * CW;
                int oy = BOARD_TOP  + cj2 * CW;
                frames.push_back(Frame(cellCopy, ox, oy, 0));
            }

            // Set delay on the frame that precedes this move's entire change-set.
            if (isFirstChange) {
                frames[prevFrameIdx].delayCs = (num == opt.startMove) ? 150 : opt.delay;
                isFirstChange = false;
            }
        }
    }

    // Final frame delay
    if (!frames.empty())
        frames.back().delayCs = 400;

    fprintf(stderr, "Frames generated: %zu, quantizing...\n", frames.size());

    // ---- Color quantization ----
    ColorQuantizer cq(256, 8);
    {
        std::vector<uint8_t*> rgbBufs;
        for (size_t i = 0; i < frames.size(); i++) {
            uint8_t* rgb = frames[i].image->toRGB();
            rgbBufs.push_back(rgb);
            cq.processImage(rgb, frames[i].image->width(), frames[i].image->height());
        }
        for (size_t i = 0; i < rgbBufs.size(); i++)
            delete[] rgbBufs[i];
    }

    RGBColor palette[256];
    unsigned palCount = cq.getPalette(palette);
    fprintf(stderr, "Palette: %u colors\n", palCount);

    uint8_t pltLookup[32][32][32];
    buildPaletteLookup(palette, palCount, pltLookup);

    // ---- Write GIF ----
    GifWriter writer;
    if (!writer.open(opt.outputPath.c_str(), BW, BH)) {
        fprintf(stderr, "Error: cannot open output file: %s\n", opt.outputPath.c_str());
        return false;
    }
    writer.setGlobalPalette(palette, (int)palCount);

    for (size_t i = 0; i < frames.size(); i++) {
        ImageBuffer* img = frames[i].image;
        uint8_t* idx = img->toIndexed(pltLookup);
        writer.addFrame(idx, img->width(), img->height(),
                        frames[i].offsetX, frames[i].offsetY,
                        frames[i].delayCs);
        delete[] idx;
    }

    writer.close();

    // ---- Cleanup ----
    for (size_t i = 0; i < frames.size(); i++)
        delete frames[i].image;

    return true;
}

// ---- CLI argument parsing ----
static Options parseArgs(int argc, char* argv[]) {
    Options opt;

    for (int i = 1; i < argc; i++) {
        std::string arg = argv[i];

        if (arg == "-h" || arg == "--help") {
            printUsage(argv[0]);
            exit(0);
        }
        else if (arg == "-d" || arg == "--delay") {
            if (i + 1 < argc) opt.delay = atoi(argv[++i]);
            if (opt.delay < 0) opt.delay = 0;
        }
        else if (arg == "-n" || arg == "--numbers") {
            if (i + 1 < argc) opt.numbers = atoi(argv[++i]);
            if (opt.numbers < 0) opt.numbers = 0;
        }
        else if (arg == "-s" || arg == "--start") {
            if (i + 1 < argc) opt.startMove = atoi(argv[++i]);
            if (opt.startMove < 1) opt.startMove = 1;
        }
        else if (arg == "-e" || arg == "--end") {
            if (i + 1 < argc) opt.endMove = atoi(argv[++i]);
        }
        else if (arg == "-c" || arg == "--cell-size") {
            if (i + 1 < argc) opt.cellW = atoi(argv[++i]);
            if (opt.cellW < 15) opt.cellW = 15;
            if (opt.cellW > 50) opt.cellW = 50;
        }
        else if (arg == "-o" || arg == "--output") {
            if (i + 1 < argc) opt.outputPath = argv[++i];
        }
        else if (arg == "--split") {
            if (i + 1 < argc) opt.setSplitString(argv[++i]);
        }
        else if (arg == "--theme") {
            if (i + 1 < argc) opt.theme = argv[++i];
        }
        else if (arg == "--stone-style") {
            if (i + 1 < argc) {
                opt.stoneStyle = argv[++i];
                if (opt.stoneStyle != "flat" && opt.stoneStyle != "shaded") {
                    fprintf(stderr, "Warning: unknown stone style '%s', using flat.\n",
                            opt.stoneStyle.c_str());
                    opt.stoneStyle = "flat";
                }
            }
        }
        else if (arg == "--hide-title") {
            opt.hideTitle = true;
        }
        else if (arg == "--hide-coords") {
            opt.hideCoords = true;
        }
        else if (arg == "--label-font-size") {
            if (i + 1 < argc) {
                opt.labelFontSize = atoi(argv[++i]);
                if (opt.labelFontSize < 1) opt.labelFontSize = 1;
            }
        }
        else if (arg[0] != '-') {
            opt.inputPath = arg;
        }
    }

    // Auto-derive output path
    if (opt.outputPath.empty() && !opt.inputPath.empty()) {
        size_t dot = opt.inputPath.rfind('.');
        opt.outputPath = (dot != std::string::npos)
                         ? opt.inputPath.substr(0, dot) + ".gif"
                         : opt.inputPath + ".gif";
    }

    return opt;
}

static void printUsage(const char* prog) {
    fprintf(stderr,
        "sgf2gif — Convert SGF (Go/Renju) game records to animated GIF.\n"
        "\n"
        "Usage: %s [options] <input.sgf>\n"
        "\n"
        "Options:\n"
        "  -d, --delay MS         Delay between moves in ms (default: 50)\n"
        "  -n, --numbers N        Show last N move numbers (default: 1, 0=off)\n"
        "  -s, --start N          Start rendering from move N (default: 1)\n"
        "  -e, --end N            End rendering at move N (default: all)\n"
        "  -c, --cell-size N      Cell width in pixels, 15-50 (default: 23)\n"
        "  -o, --output FILE      Output GIF path (default: input.gif)\n"
        "  --split PATTERN        Split into multiple GIFs.\n"
        "                         Explicit: \"120 170 260\"\n"
        "                         Periodic: \"*50\" (every 50 moves)\n"
        "  --theme NAME           Board colour theme:\n"
        "                         wood (default), bamboo, slate, parchment,\n"
        "                         or custom:RR,GG,BB\n"
        "  --stone-style STYLE    Stone rendering: flat (default) or shaded\n"
        "  --hide-title           Suppress the title bar\n"
        "  --hide-coords          Suppress row/column labels\n"
        "  --label-font-size N    Font pixel height for labels (default: 8)\n"
        "  -h, --help             Show this help message\n"
        "\n"
        "Examples:\n"
        "  %s game.sgf                    # Convert entire game\n"
        "  %s --split \"*50\" game.sgf     # Split every 50 moves\n"
        "  %s --theme bamboo --stone-style shaded game.sgf\n",
        prog, prog, prog, prog);
}
