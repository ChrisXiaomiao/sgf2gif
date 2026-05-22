# Phase 1 Enhancements — Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Add file splitting, board colour themes, shaded stones, and display toggles to the Linux CLI sgf2gif tool.

**Architecture:** All new features flow through an extended `Options` struct in `main.cc`. New CLI flags are parsed in `parseArgs()`. Splitting is orchestrated by a new `ConvertSplit()` function that calls the existing `convert()` in a loop. Theme, stone-style, and display-toggle parameters are threaded through existing rendering functions (`drawBoardBackground`, `drawCell`, `drawLabels`) with new parameters — no new files created. A new `fillCircleShaded` primitive is added to `image_buffer.cc` for the 3D stone effect.

**Tech Stack:** C++11, giflib, FreeType, iconv. No new dependencies.

---

## File structure

| File | Action | Responsibility |
|------|--------|---------------|
| `newsrc/main.cc` | Modify | Extended Options, CLI parsing, splitting orchestrator, pipeline wiring |
| `newsrc/image_buffer.h` | Modify | Declare `fillCircleShaded` |
| `newsrc/image_buffer.cc` | Modify | Implement `fillCircleShaded` with `lerp`/`smoothstep` helpers |
| `newsrc/board_renderer.h` | Modify | Update `drawBoardBackground`, `drawCell`, `drawLabels` signatures |
| `newsrc/board_renderer.cc` | Modify | Theme-aware background, shaded stone branches, display toggle gating, label font size |
| `newsrc/Makefile` | No change | — |
| `newsrc/sgf_parser.*` | No change | — |
| `newsrc/game_engine.*` | No change | — |
| `newsrc/gif_writer.*` | No change | — |
| `newsrc/color_quantizer.*` | No change | — |

---

### Task 1: Extend Options struct in `main.cc`

**Files:**
- Modify: `newsrc/main.cc:38-49`

- [ ] **Step 1: Add new fields and helper methods to `Options`**

Replace the current `Options` struct (lines 38–49) with:

```cpp
// ---- Options ----
struct Options {
    // existing
    int  delay;
    int  numbers;
    int  startMove;
    int  endMove;
    int  cellW;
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

    // Parse "--split" argument. Grammar matches Windows original.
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

    // Resolve --theme to base RGB.  Writes r, g, b.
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
```

- [ ] **Step 2: Compile**

```bash
cd newsrc && make
```

Expected: compiles cleanly (new fields are harmless — code doesn't use them yet).

---

### Task 2: Add CLI parsing for new flags

**Files:**
- Modify: `newsrc/main.cc:289-358` (parseArgs and printUsage)

- [ ] **Step 1: Add flag parsing to `parseArgs()`**

Insert these `else if` blocks inside the `for` loop in `parseArgs()` (after the existing `--output` block at line 321):

```cpp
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
```

- [ ] **Step 2: Update `printUsage()`**

Replace the current `printUsage` body (lines 338–358) with:

```cpp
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
```

- [ ] **Step 3: Compile**

```bash
cd newsrc && make
```

Expected: compiles cleanly. New flags parsed but not yet used.

---

### Task 3: Add splitting orchestrator

**Files:**
- Modify: `newsrc/main.cc:57-98` (main function)

- [ ] **Step 1: Add helper to format split filenames**

Insert this function before `main()` (after the Options struct, around line 52):

```cpp
static std::string makeSplitPath(const std::string& srcPath,
                                  int firstNum, int lastNum) {
    char buf1[16], buf2[16];
    snprintf(buf1, sizeof(buf1), "%03d", firstNum);
    snprintf(buf2, sizeof(buf2), "%03d", lastNum);
    // Strip extension (same logic as sgf_parser.cc's removeExtension).
    size_t dot = srcPath.rfind('.');
    std::string base = (dot != std::string::npos)
                       ? srcPath.substr(0, dot) : srcPath;
    return base + "(" + buf1 + "-" + buf2 + ").gif";
}
```

- [ ] **Step 2: Add ConvertSplit orchestrator**

Insert this function before `main()`:

```cpp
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
```

- [ ] **Step 3: Wire ConvertSplit into `main()`**

Replace line 91 (`if (!convert(game, opt)) {`) with:

```cpp
    if (!ConvertSplit(game, opt)) {
```

- [ ] **Step 4: Compile**

```bash
cd newsrc && make
```

Expected: compiles cleanly. Run `./sgf2gif --split "*50" test/testgame.sgf` to verify splitting produces correctly-named output files.

---

### Task 4: Declare `fillCircleShaded` in `image_buffer.h`

**Files:**
- Modify: `newsrc/image_buffer.h:30`

- [ ] **Step 1: Add declaration**

Insert after line 30 (`void fillCircle(...)`):

```cpp
    // Shaded / 3D lenticular filled circle with radial gradient.
    // inner colour → outer colour, bright centre → dark rim.
    void fillCircleShaded(int cx, int cy, int radius,
                          uint8_t innerR, uint8_t innerG, uint8_t innerB,
                          uint8_t outerR, uint8_t outerG, uint8_t outerB);
```

- [ ] **Step 2: Compile** (will fail on missing implementation — expected)

```bash
cd newsrc && make
```

---

### Task 5: Implement `fillCircleShaded` in `image_buffer.cc`

**Files:**
- Modify: `newsrc/image_buffer.cc` (after `fillCircle`, before `drawCircle`)

- [ ] **Step 1: Add `lerp` and `smoothstep` helper functions**

Insert after the `#include` block:

```cpp
static inline float lerp(float a, float b, float t) { return a + (b - a) * t; }

static inline float smoothstep(float edge0, float edge1, float x) {
    float t = (x - edge0) / (edge1 - edge0);
    if (t < 0.0f) t = 0.0f;
    if (t > 1.0f) t = 1.0f;
    return t * t * (3.0f - 2.0f * t);
}
```

- [ ] **Step 2: Implement `fillCircleShaded`**

Insert after the `fillCircle` method:

```cpp
void ImageBuffer::fillCircleShaded(int cx, int cy, int radius,
                                    uint8_t innerR, uint8_t innerG, uint8_t innerB,
                                    uint8_t outerR, uint8_t outerG, uint8_t outerB) {
    const float PI = 3.14159265f;
    int y0 = std::max(0, cy - radius - 1);
    int y1 = std::min(m_height, cy + radius + 2);
    for (int y = y0; y < y1; y++) {
        for (int x = std::max(0, cx - radius - 1);
             x < std::min(m_width, cx + radius + 2); x++) {
            float dx = (float)(x - cx) + 0.5f;
            float dy = (float)(y - cy) + 0.5f;
            float dist = sqrtf(dx * dx + dy * dy);
            if (dist > (float)radius + 0.5f) continue;

            float t = dist / (float)radius;
            if (t > 1.0f) t = 1.0f;

            float light = 0.25f * cosf(t * PI) + 0.60f;

            float r = lerp((float)innerR, (float)outerR, t) * light;
            float g = lerp((float)innerG, (float)outerG, t) * light;
            float b = lerp((float)innerB, (float)outerB, t) * light;

            float alpha = smoothstep((float)radius + 0.5f,
                                     (float)radius - 0.5f, dist);
            setPixelAA(x, y, (uint8_t)r, (uint8_t)g, (uint8_t)b, alpha);
        }
    }
}
```

- [ ] **Step 3: Compile**

```bash
cd newsrc && make
```

Expected: compiles cleanly.

---

### Task 6: Update `board_renderer.h` signatures

**Files:**
- Modify: `newsrc/board_renderer.h:25-39`

- [ ] **Step 1: Update three function declarations**

Replace lines 25–41 with:

```cpp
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
```

- [ ] **Step 2: Compile** (will fail on mismatch with .cc — expected, fixed next)

```bash
cd newsrc && make
```

---

### Task 7: Implement theme-aware `drawBoardBackground`

**Files:**
- Modify: `newsrc/board_renderer.cc:27-52`

- [ ] **Step 1: Replace `drawBoardBackground` implementation**

Replace lines 27–52 with:

```cpp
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
```

- [ ] **Step 2: Compile** (will fail on call sites — fixed in Task 11)

```bash
cd newsrc && make
```

---

### Task 8: Implement shaded stone branch in `drawCell`

**Files:**
- Modify: `newsrc/board_renderer.cc:54-100`

- [ ] **Step 1: Replace `drawCell` implementation**

Replace lines 54–100 with:

```cpp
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
```

- [ ] **Step 2: Compile** (will fail on call sites — fixed in Tasks 9–11)

```bash
cd newsrc && make
```

---

### Task 9: Implement display toggles in `drawLabels`

**Files:**
- Modify: `newsrc/board_renderer.cc:102-134`

- [ ] **Step 1: Replace `drawLabels` implementation**

Replace lines 102–134 with:

```cpp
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
```

- [ ] **Step 2: Compile** (will fail on call sites — fixed in Tasks 10–11)

```bash
cd newsrc && make
```

---

### Task 10: Update `drawAllCells`

**Files:**
- Modify: `newsrc/board_renderer.cc:136-143`

- [ ] **Step 1: Replace `drawAllCells` implementation**

Replace lines 136–143 with:

```cpp
void drawAllCells(ImageBuffer& img, int BS, int cellW,
                  StoneColor board[MAX_BOARD_SIZE][MAX_BOARD_SIZE],
                  bool shaded) {
    for (int i = 0; i < BS; i++)
        for (int j = 0; j < BS; j++)
            drawCell(img, BS, board[i][j], i, j,
                     BOARD_LEFT + cellW * i, BOARD_TOP + cellW * j,
                     cellW, 0, shaded);
}
```

- [ ] **Step 2: Compile** (will fail on call site in main.cc — fixed in Task 11)

```bash
cd newsrc && make
```

---

### Task 11: Wire new options through `convert()` pipeline

**Files:**
- Modify: `newsrc/main.cc:100-148` (convert function body)

- [ ] **Step 1: Resolve theme colours at top of `convert()`**

After the `const int BH` line (105), add:

```cpp
    // Resolve theme.
    uint8_t themeR, themeG, themeB;
    opt.getThemeRGB(themeR, themeG, themeB);
    bool shaded = (opt.stoneStyle == "shaded");
```

- [ ] **Step 2: Update `drawBoardBackground` call**

Replace line 141 (`drawBoardBackground(fullBoard);`) with:

```cpp
    drawBoardBackground(fullBoard, themeR, themeG, themeB);
```

- [ ] **Step 3: Update `drawLabels` call**

Replace line 142 (`drawLabels(fullBoard, BS, CW, game.getTitle());`) with:

```cpp
    drawLabels(fullBoard, BS, CW, game.getTitle(),
               opt.hideTitle, opt.hideCoords, opt.labelFontSize);
```

- [ ] **Step 4: Update `drawAllCells` call**

Replace line 143 (`drawAllCells(fullBoard, BS, CW, board);`) with:

```cpp
    drawAllCells(fullBoard, BS, CW, board, shaded);
```

- [ ] **Step 5: Update cell-frame `drawCell` calls (removal + new stone)**

Find the first cell-frame `drawCell` call (around line 197, the number-removal path). Change:

```cpp
                        drawCell(cellImg, BS, board[rm.x][rm.y], rm.x, rm.y, 0, 0, CW, 0);
```

to:

```cpp
                        drawCell(cellImg, BS, board[rm.x][rm.y], rm.x, rm.y,
                                 0, 0, CW, 0, shaded);
```

Find the second cell-frame `drawCell` call (around line 212, the changed-cell path). Change:

```cpp
                drawCell(cellImg, BS, board[ci2][cj2], ci2, cj2, 0, 0, CW, stoneNum);
```

to:

```cpp
                drawCell(cellImg, BS, board[ci2][cj2], ci2, cj2,
                         0, 0, CW, stoneNum, shaded);
```

- [ ] **Step 6: Compile**

```bash
cd newsrc && make
```

Expected: compiles cleanly with zero warnings.

---

### Task 12: Test all features end-to-end

- [ ] **Step 1: Backward compatibility**

```bash
./sgf2gif test/testgame.sgf -o /tmp/test_default.gif
```

Expected: output identical to pre-enhancement version (diff the hex or visually).

- [ ] **Step 2: Splitting — periodic**

```bash
./sgf2gif --split "*50" test/testgame.sgf
```

Expected: multiple `testgame(001-052).gif`, `testgame(053-102).gif`, etc. Each has 52 moves (50 + 2 overlap). Verify with `ls -la`.

- [ ] **Step 3: Splitting — explicit**

```bash
./sgf2gif --split "50 100 150" test/testgame.sgf
```

Expected: `testgame(001-052).gif`, `testgame(053-102).gif`, `testgame(103-152).gif`.

- [ ] **Step 4: Theme — named presets**

```bash
./sgf2gif --theme bamboo test/testgame.sgf -o /tmp/test_bamboo.gif
./sgf2gif --theme slate test/testgame.sgf -o /tmp/test_slate.gif
./sgf2gif --theme parchment test/testgame.sgf -o /tmp/test_parchment.gif
```

Expected: each GIF has a visibly different board colour. Open in image viewer.

- [ ] **Step 5: Theme — custom RGB**

```bash
./sgf2gif --theme custom:128,128,128 test/testgame.sgf -o /tmp/test_gray.gif
```

Expected: grey-toned board.

- [ ] **Step 6: Shaded stones**

```bash
./sgf2gif --stone-style shaded test/testgame.sgf -o /tmp/test_shaded.gif
```

Expected: stones have a visible 3D highlight gradient. Move numbers still readable.

- [ ] **Step 7: Display toggles**

```bash
./sgf2gif --hide-title --hide-coords test/testgame.sgf -o /tmp/test_hidden.gif
```

Expected: no title bar, no row/column labels. Board grid + stones only.

- [ ] **Step 8: Label font size**

```bash
./sgf2gif --label-font-size 16 test/testgame.sgf -o /tmp/test_labels.gif
```

Expected: coordinate labels are larger (scale=2, 16px).

- [ ] **Step 9: Combination**

```bash
./sgf2gif --split "*100" --theme bamboo --stone-style shaded \
          --hide-coords test/testgame.sgf
```

Expected: all features work together.
