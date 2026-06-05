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
    int  delay;         // between-move delay, ms
    int  numbers;       // how many move numbers to show
    int  startMove;     // first move to render
    int  endMove;       // last move to render (0 = all)
    int  cellW;         // cell width in pixels
    int  initDelay;     // initial frame delay, ms (NEW)
    int  loopCount;     // GIF loop count, 0=infinite (NEW)
    bool highlightLast; // highlight last move (NEW)
    bool showComments;  // render move comments (NEW)
    std::string inputPath;
    std::string outputPath;

    Options()
        : delay(50), numbers(1), startMove(1), endMove(0), cellW(23),
          initDelay(1000), loopCount(0), highlightLast(true), showComments(false) {}
};

// ---- Prototypes ----
static bool convert(const Game& game, const Options& opt);
static Options parseArgs(int argc, char* argv[]);
static void printUsage(const char* prog);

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

    if (!convert(game, opt)) {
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
    drawBoardBackground(fullBoard);
    drawLabels(fullBoard, BS, CW, game.getTitle());
    drawAllCells(fullBoard, BS, CW, board);

    // ---- Allocate cell image (reused for all cell frames) ----
    ImageBuffer cellImg(CW, CW);

    // ---- Collect frames ----
    std::vector<Frame> frames;

    // Frame 0: full board
    {
        ImageBuffer* img = new ImageBuffer(fullBoard);
        frames.push_back(Frame(img, 0, 0, opt.initDelay / 10)); // convert ms to centiseconds
    }

    // Track last move position for highlight
    int lastX = -1, lastY = -1;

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
            lastX = m.x;
            lastY = m.y;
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
                        drawBoardBackground(cellImg);
                        drawCell(cellImg, BS, board[rm.x][rm.y], rm.x, rm.y, 0, 0, CW, 0);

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
                drawBoardBackground(cellImg);
                int stoneNum = (opt.numbers > 0 && !m.addition) ? num : 0;
                drawCell(cellImg, BS, board[ci2][cj2], ci2, cj2, 0, 0, CW, stoneNum);

                ImageBuffer* cellCopy = new ImageBuffer(cellImg);
                int ox = BOARD_LEFT + ci2 * CW;
                int oy = BOARD_TOP  + cj2 * CW;
                frames.push_back(Frame(cellCopy, ox, oy, 0));
            }

            // Set delay on the frame that precedes this move's entire change-set.
            if (isFirstChange) {
                frames[prevFrameIdx].delayCs = (num == opt.startMove) ? (opt.initDelay / 10) : opt.delay;
                isFirstChange = false;
            }
        }
    }

    // Add last-move highlight frame
    if (opt.highlightLast && lastX >= 0 && lastY >= 0) {
        StoneColor lastColor = board[lastX][lastY];
        if (lastColor != None) {
            cellImg = ImageBuffer(CW, CW);
            drawBoardBackground(cellImg);
            // Draw the stone without number
            drawCell(cellImg, BS, lastColor, lastX, lastY, 0, 0, CW, 0);
            // Draw highlight ring
            int hx = CW / 2;
            int hy = CW / 2;
            int radius = (CW - 2) / 2;
            if (radius < 3) radius = 3;
            // Use contrasting color
            uint8_t hr, hg, hb;
            if (lastColor == White) {
                hr = 0; hg = 0; hb = 255; // blue ring for white stone
            } else {
                hr = 255; hg = 255; hb = 0; // yellow ring for black stone
            }
            cellImg.drawCircle(hx, hy, radius + 2, hr, hg, hb, 2.0f);

            ImageBuffer* cellCopy = new ImageBuffer(cellImg);
            int ox = BOARD_LEFT + lastX * CW;
            int oy = BOARD_TOP  + lastY * CW;
            frames.push_back(Frame(cellCopy, ox, oy, 0));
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
    writer.setLoopCount(opt.loopCount);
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
        else if (arg == "-i" || arg == "--init-delay") {
            if (i + 1 < argc) opt.initDelay = atoi(argv[++i]);
            if (opt.initDelay < 0) opt.initDelay = 0;
        }
        else if (arg == "--loop") {
            if (i + 1 < argc) opt.loopCount = atoi(argv[++i]);
            if (opt.loopCount < 0) opt.loopCount = 0;
        }
        else if (arg == "--no-highlight") {
            opt.highlightLast = false;
        }
        else if (arg == "--comments") {
            opt.showComments = true;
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
        "  -d, --delay MS       Delay between moves in milliseconds (default: 50)\n"
        "  -n, --numbers N      Show last N move numbers on stones (default: 1, 0=off)\n"
        "  -s, --start N        Start rendering from move N (default: 1)\n"
        "  -e, --end N          End rendering at move N (default: all moves)\n"
        "  -c, --cell-size N    Cell width in pixels, 15-50 (default: 23)\n"
        "  -o, --output FILE    Output GIF path (default: input.gif)\n"
        "  -i, --init-delay MS  Initial frame delay in ms (default: 1000)\n"
        "  --loop N             GIF loop count: 0=infinite, 1=play once, etc. (default: 0)\n"
        "  --no-highlight       Disable last-move highlight ring\n"
        "  --comments           Render move comments on the board\n"
        "  -h, --help           Show this help message\n"
        "\n"
        "Examples:\n"
        "  %s game.sgf                  # Convert entire game\n"
        "  %s -d 100 game.sgf           # Slower animation (100ms/move)\n"
        "  %s -s 50 -e 150 game.sgf     # Moves 50-150 only\n"
        "  %s -n 3 game.sgf             # Show last 3 move numbers\n"
        "  %s --init-delay 2000 game.sgf # 2s initial pause\n"
        "  %s --loop 1 game.sgf         # Play once (no loop)\n"
        "  %s --no-highlight game.sgf   # No last-move ring\n"
        "  %s --comments game.sgf       # Show move comments\n"
        "\n",
        prog, prog, prog, prog, prog, prog, prog, prog, prog);
}
