# sgf2gif — Linux CLI Edition

Converts SGF (Smart Game Format) game records — used by Go (Weiqi) and Renju — into animated GIFs showing the game move-by-move.

Ported from the Windows GDI+ original. **Pure C++ command-line tool**; all rendering is done in memory. No external graphics library dependency beyond giflib and FreeType.

## Dependencies

| Package | Purpose |
|---------|---------|
| `libgif-dev` (giflib 5.x) | GIF89a animation encoding (LZW compression, global palette) |
| `libfreetype-dev` | CJK glyph rendering (Chinese characters in the title bar) |
| glibc (built-in iconv) | GB2312 / GBK → UTF-8 transcoding |

```bash
# Debian / Ubuntu
sudo apt install libgif-dev libfreetype-dev

# A CJK font is recommended
sudo apt install fonts-wqy-zenhei
```

## Build

```bash
cd newsrc
make
```

Produces the `sgf2gif` binary.

## Usage

```
sgf2gif [options] <input.sgf>
```

| Option | Default | Description |
|--------|---------|-------------|
| `-d, --delay MS` | 50 | Delay between moves in milliseconds |
| `-n, --numbers N` | 1 | Show the last N move numbers on stones (0 = off) |
| `-s, --start N` | 1 | Start rendering from move N |
| `-e, --end N` | all | End rendering at move N |
| `-c, --cell-size N` | 23 | Cell width in pixels (15–50) |
| `-o, --output FILE` | input.gif | Output GIF path |
| `-h, --help` | — | Show help message |

```bash
./sgf2gif game.sgf                              # Convert entire game
./sgf2gif -d 100 -n 3 game.sgf                  # Slower animation, show last 3 numbers
./sgf2gif -s 50 -e 150 game.sgf                 # Moves 50–150 only
./sgf2gif -c 30 -o output.gif input.sgf         # Custom cell size and output path
```

## Architecture overview

The program is organised as a **pipeline**. Each `convert()` call executes these stages in order:

```
SGF file
  → parseSGF()            parse → Game struct
  → putStone() × N        replay moves onto board[][] array
  → drawBoardBackground()  wood-grain background (simplex noise)
  → drawLabels()           title bar + coordinate labels
  → drawAllCells()         full-board frame (frame 0)
  → per-move diff → drawCell() → per-cell frames (differential frames)
  → ColorQuantizer         shared 256-colour palette (median cut)
  → GifWriter              GIF89a animation output (giflib)
→ output GIF
```

### Module index

| File | Responsibility |
|------|---------------|
| `main.cc` | CLI entry point, argument parsing, pipeline orchestration |
| `sgf_parser.h/cc` | SGF file parser (hand-rolled pushdown parser) |
| `game_engine.h/cc` | Go capture logic + Renju placement + Ko rule |
| `board_renderer.h/cc` | Board rendering: wood-grain background, grid lines, stones, labels |
| `image_buffer.h/cc` | RGBA pixel buffer + drawing primitives (lines, anti-aliased circles, embedded 5×8 ASCII font) |
| `gif_writer.h/cc` | GIF89a animation output via giflib (global palette, frame offsets, infinite loop) |
| `color_quantizer.h/cc` | Median-cut colour quantisation (octree, adapted from the Windows original `Quantize.cpp`) |
| `text_renderer.h/cc` | FreeType text rendering (CJK fallback) + iconv GB2312→UTF-8 transcoding |
| `simplexnoise1234.h/cc` | Simplex noise, used for the wood-grain board background |

## Key algorithms

### 1. SGF parsing (`sgf_parser.cc`)

A hand-rolled **single-pass pushdown parser**. An index pointer `i` walks left to right through the file content. It skips the SGF opening `(;` sequence, then enters a property-reading loop:

```
while i < size and src[i] != ')':
    skip whitespace, ';', '('
    read property name (uppercase A–Z)
    dispatch on property name
```

Supported properties: `GM` (game type, Go=1 / Renju=4), `SZ` (board size, clamped to [3, 27]), `AB`/`AW` (added/setup stones) / `B`/`W` (played moves), `PB`/`PW`/`BR`/`WR` (player names and ranks), `KM` (komi), `RE` (result), `C` (comment — transcoded to UTF-8 and printed to the console).

Coordinate parsing (`readMove`): `[ab]` → x = 'a'−'a' = 0, y = 'b'−'a' = 1. The coordinate `tt` conventionally means a pass (falls outside the board).

### 2. Go stone capture (`game_engine.cc`)

**Liberty check (`hasLiberty`):** Recursive DFS that determines whether the group containing `(x, y)` has at least one liberty. A `visited` array (`bool[MAX_BOARD_SIZE][MAX_BOARD_SIZE]`) tracks visited stones; if any adjacent empty intersection is found, the function returns true immediately.

**Capture (`tryCapture`):** For an adjacent opponent group, calls `hasLiberty`. If the group has no liberties, iterates the entire `flags` grid, sets all marked intersections to `None`, and returns the number of stones captured. If exactly one stone was captured, its position is recorded via output parameters `(capX, capY)` — needed for Ko detection.

**Ko detection:** After a move, if (a) exactly one stone was captured, (b) the placed stone's group now has exactly one liberty, and (c) that liberty is the captured stone's position → mark that position as forbidden for the very next move. Before placing a stone, a **Ko pre-check** in `putStoneWeiqi` rejects the move if it targets the current forbidden point (returns false).

### 3. Board background — simplex-noise wood grain (`board_renderer.cc`)

For every pixel `(i, j)` in the board rectangle:

```
x = i * sx + 1 + x0
y = j * sy + 1 + y0
v = 0
for k in 1..4:                         # 4 octaves
    m = 2^k                            # frequency doubling per octave
    v += SimplexNoise1234::noise(x·m, y·m) / m   # amplitude halving
v = (v + 1.0) * 0.5                    # normalise to [0, 1]

r = v * 30 + 230                        # range: [230, 260] → clamped in practice
g = v * 15 + 207                        # range: [207, 222]
b = v * 8  + 120                        # range: [120, 128]
SetPixel(i, j, RGB(r, g, b))
```

`x0, y0, sx, sy` are randomised per run to produce a unique wood grain. The colour base (230, 207, 120) was chosen so that even at peak noise amplitude every RGB channel stays at or below 255, preventing clamping artefacts in the GIF-safe palette.

### 4. Differential-frame GIF construction (`main.cc`)

The core algorithm. Each successive frame contains only the intersections that changed:

**Phase 1 — Initial board image:**
1. Render wood-grain background, title bar, and coordinate labels onto an off-screen bitmap the size of the full board
2. Place all setup stones (`addition=true`) onto the board array
3. Fast-forward: replay moves 1 through `startMove−1` onto `board[][]` (updating game state, but generating no frames)
4. Build `numToIndex` mapping: `numToIndex[k]` = index in `moves[]` of the k-th actual stone placement (entry 0 is a dummy −1)
5. Draw all cells onto the full-board bitmap → create the first GIF frame (delay 100 ms, later revised to 150 ms)

**Phase 2 — Per-move differential frames:**
For each move (up to `endMove`):

1. **Save board snapshot:** `memcpy(preBoard, board, ...)`
2. **Apply move:** call `putStone()`. If successful (not a pass, not a setup stone), increment `num` and update `numToIndex`
3. **Compute diff:** scan the entire board; any intersection where `preBoard[i][j] != board[i][j]` is a change point. Collect them into `vector<Cross> changes`. Ordering:
   - **New stones** (`preBoard == None`): inserted at the front — placed stones are drawn before captures
   - **Captured stones** (`board == None`): appended to the back
4. **Generate a cell-sized frame for each change point:**
   - **Remove old move number** (only on the first change of each move): find the stone `num − numbers` moves ago, re-render that cell **without the number** (wood background first, then the stone), create a `CW×CW` frame with `SetOffset(...)` to the stone's board position, delay = 0
   - **Draw the changed cell:** render background + new board state + optional move number, create a `CW×CW` frame (with offset, delay = 0)
   - **Set the previous frame's delay** (only on the first change of each move): 150 ms for the first rendered move; user-configured delay (default 50 ms) thereafter
5. **Final frame:** delay set to 400 ms to mark end-of-game before the GIF loops

**Why cell-sized frames?** GIF's disposal method (keep) combined with frame offsets lets each new cell image overwrite only the pixels that changed, leaving the rest of the board visible from previous frames. This is more compact than full-board frames and simpler to implement than a proper diff-compression codec.

**Frame-delay semantics:**
- **0 ms delay** on intermediate cell frames within a single move: these frames display for the minimum render time, creating the visual effect of simultaneous (or near-simultaneous) update
- **User-configured delay** (default 50 ms) between moves: controls animation speed
- **150 ms** on the first rendered move: lets the viewer register the initial position
- **400 ms** on the final frame: a pause before the loop restarts

### 5. Colour quantisation (`color_quantizer.cc`)

Adapted from the Windows `Quantize.cpp` (Jeff Prosise, 1996–1997). Uses the **octree median-cut algorithm**, with the interface reworked to accept portable raw RGB data (instead of the original Windows DIB handles).

1. **Collect all frames:** feed every frame's RGB pixel data to `ColorQuantizer::processImage()`, building a 3D colour histogram in RGB space
2. **Build palette:** `ColorQuantizer(256, 8)` requests 256 palette entries with 8 significant bits per channel. `getPalette()` extracts the median-cut result into `RGBColor[256]`
3. **Build reverse lookup:** `buildPaletteLookup()` creates a 32×32×32 table mapping each 5-bit RGB triplet to the nearest palette index (Euclidean distance). Used for fast pixel-to-index conversion later
4. **Write GIF:** `GifWriter` explicitly writes the global colour table (768 bytes), GIF header, and Logical Screen Descriptor via `EGifPutScreenDesc()`, then writes each frame's 8-bit indexed pixel data

**Why a shared palette matters:** Every frame in an animated GIF must use the same global colour table (local tables are possible but global is simpler). The median-cut quantiser processes all frames' pixel data together so that the 256 colours are chosen to minimise error across the entire animation, not per-frame.

### 6. Text rendering (`text_renderer.cc` + `image_buffer.cc`)

Uses a **hybrid strategy**:
- **ASCII characters** (move numbers, coordinate labels): rendered with the embedded 5×8 bitmap font (95 glyphs, covering ASCII 0x20–0x7E) via `setPixel()`
- **Non-ASCII characters** (Chinese title): `drawText()` automatically delegates to `TextRenderer`, which loads a system CJK font via FreeType and renders each glyph with anti-aliased alpha blending

**Encoding transcoding (`legacyToUTF8()`):**
1. Checks whether the string is already valid UTF-8 via `isValidUTF8()`
2. If not, attempts GBK → UTF-8 conversion using `iconv` (GBK is a superset of GB2312 and covers most legacy Chinese SGF files)
3. If `iconv` fails, returns the original string (no crash)

Graceful degradation: if no CJK font is installed (`TextRenderer::ready() == false`), non-ASCII characters display as `?`.

### 7. Ko rule (`game_engine.cc`)

Ko forbids an immediate recapture that would return the board to the state before the opponent's last move. Detection logic:

1. **After placing a stone:** check all four adjacent positions for captures, accumulating the total number of stones captured (`totalCaptured`) and recording the position of any single-stone capture
2. **If exactly one stone was captured:** count liberties of the placed stone's group (`countGroupLiberties()`). If the group has exactly one liberty and that liberty is the captured stone's position → set `ko->active = true` with the captured stone's coordinates as the forbidden point
3. **Before the next stone placement:** if `ko->active` and the target position `(x, y)` equals `(ko->x, ko->y)`, **reject the move** (return false). Any other move (or any multi-stone capture) calls `ko->clear()` to reset the Ko state

## Comparison with the Windows original

| | Windows original | Linux CLI edition |
|---|---|---|
| Graphics API | GDI / GDI+ | In-memory RGBA buffer |
| UI | File-open dialog + config dialog | Pure command-line arguments |
| GIF library | CxImage (built-in LZW) | giflib (system library) |
| Chinese font | GDI system fonts | FreeType CJK glyph rendering |
| Encoding handling | System locale | iconv GB2312→UTF-8 transcoding |
| File structure | Single `sgf2gif.cc` (~1450 lines) | Modular: 8 headers + 8 implementation files |

## License

GNU General Public License v2. See the `LICENSE` file in the project root or in the original Windows `sgf2gif/` directory.
