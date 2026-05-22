# Main Algorithm — sgf2gif.cc

## Overview

The program converts an SGF file (Smart Game Format, used by Go/Weiqi and Renju) into an animated GIF showing the game move-by-move. The pipeline has six stages:

1. **SGF Parsing** — read and tokenize the SGF text file into a `Game` struct
2. **Game Logic** — replay moves onto a board array, handling Go stone capture
3. **Board Rendering** — draw the initial board state with wood-grain texture
4. **Differential Frame Construction** — compute per-intersection changes and build GIF frames
5. **Color Quantization** — build a shared 256-color palette across all frames
6. **GIF Encoding** — write the final animated GIF

---

## 1. SGF Parsing

**Location:** `LoadSimpleSGF()` — line 413

**Goal:** Convert a raw SGF text file into the `Game` struct containing board size, game type, player info, result, and the full move sequence.

### Algorithm: Single-pass pushdown parser

The parser uses an index pointer `i` walking left to right through the file content. It skips the SGF opening `(;` sequence, then enters a property-reading loop.

```
while i < size and src[i] != ')':
    skip whitespace, ';', '('
    read propName (uppercase A-Z)
    dispatch on propName
```

**Property dispatch table:**

| Property | Action |
|----------|--------|
| `GM` | Set game type: 1 → Go (19×19 default), 4 → Renju (15×15 default) |
| `SZ` | Set board size, clamped to [3, 27] |
| `AB` / `AW` | Parse coordinates into `Move` with `addition=true` (setup stones) |
| `B` / `W` | Parse coordinates into `Move` with `addition=false` (played moves) |
| `PB` / `PW` / `BR` / `WR` | Read player names and ranks as strings |
| `KM` | Read komi value as string |
| `RE` | Parse result: extract winner from `B+...` or `W+...`, detect `+R` (resign) |
| `C` | Read and print comment |
| *unknown* | Skip past the closing `]` |

**Coordinate parsing (`ReadMove`):** SGF encodes board positions as two lowercase letters (`[ab]` → column `a`, row `b`, both 0-indexed). `tt` conventionally means "pass" (outside 19×19 range), but the parser still records it — the game logic later treats out-of-bounds coordinates as a pass.

**String reading (`ReadStringValue`):** Reads content between `[` and `]`, handling SGF escape sequences (`\\` → `\`) and treating consecutive high-byte characters as a multi-byte sequence (though UTF-8/CJK encoding is not formally handled).

**RENJU_ONLY mode:** When the `RENJU_ONLY` preprocessor macro is defined (commented out by default), all games are treated as Renju regardless of the `GM` tag, and the board defaults to 15×15.

---

## 2. Game Logic — Stone Placement and Capture

**Location:** `PutStoneWeiqi()`, `HasLiberty()`, `CheckTakeStone()` — lines 599–755

### 2.1 Liberty check: Depth-first flood fill

`HasLiberty(BS, board, flags, x, y)` determines whether the group containing the stone at `(x, y)` has at least one liberty (empty adjacent intersection).

```
HasLiberty(x, y):
    flags[x][y] = true
    for each of the 4 cardinal neighbors (nx, ny):
        if neighbor is same color AND not visited:
            if HasLiberty(nx, ny) → return true
        else if neighbor is empty (None):
            return true
    return false
```

This is a classic recursive DFS on the group's connected component. The `flags` array serves dual purpose: visited tracking during the flood fill, and (after the function returns false) a mask of all stones to remove.

**Design notes:**
- Uses fixed-size stack-allocated `bool[MAX_BOARD_SIZE][MAX_BOARD_SIZE]` — no heap allocation per call.
- The comment on line 598 explicitly acknowledges this is not optimized ("此函数的性能特别差") since it runs once per move on data small enough that it doesn't matter.

### 2.2 Stone capture: Remove a dead group

`CheckTakeStone(BS, board, x, y)` checks whether the stone at `(x, y)` should be captured, and if so removes its entire group:

1. Clear the `flags` array
2. Call `HasLiberty(x, y)` — the DFS marks all stones in the group in `flags`
3. If no liberty: iterate the entire `flags` grid; every marked cell is set to `None`

### 2.3 Weiqi (Go) stone placement

`PutStoneWeiqi(BS, board, m)`:

1. If move is out-of-bounds → treat as pass, return false
2. Place stone at `(m.x, m.y)` with `m.color`
3. For each of the 4 adjacent intersections: **if the neighbor belongs to the opponent**, call `CheckTakeStone` on that neighbor. This correctly implements the rule that opponent stones are captured before checking self-capture.
4. Note: **suicide is NOT rejected** — a placed stone with no liberties that captures nothing is left in place. Ko is not enforced either. These simplifications are acceptable because the SGF already contains valid moves.

### 2.4 Renju stone placement

`PutStoneRenju(BS, board, m)`: Places stone unconditionally, no capture logic. Renju stones are never removed — they stay on the board after a line-of-five is formed (foul rules are irrelevant for animation purposes).

---

## 3. Board Background — Simplex Noise Wood Texture

**Location:** `DrawBoardBG()` — line 890

### Algorithm: Fractal simplex noise with tuned color mapping

For every pixel `(i, j)` in the board rectangle:

```
x = i * sx + 1 + x0
y = j * sy + 1 + y0
v = 0
for k in 1..4:                          // 4 octaves
    m = 2^k                             // frequency doubling per octave
    v += noise(x*m, y*m) / m            // amplitude halving per octave
v = (v + 1.0) * 0.5                     // normalize to [0, 1]

r = v * 30 + 230                        // range: [230, 260] → clamped in practice
g = v * 15 + 207                        // range: [207, 222]
b = v * 8 + 120                         // range: [120, 128]
SetPixel(i, j, RGB(r, g, b))
```

**Key details:**
- `x0`, `y0`, `sx`, `sy` are random per-panel to produce different-looking boards each run. `sx` and `sy` control the "scale" of the wood grain — `sx` is approximately 0.00007–0.00008, producing horizontal elongation; `sy` is approximately 0.07–0.17, producing more vertical variation.
- The color base (245, 216, 126) was chosen so that even at peak noise amplitude (v=1.0, adding +30/+15/+8), the RGB channels stay below 255, ensuring no clamping artifacts in the final GIF palette. This was explicitly corrected from an earlier version that produced values reaching exactly 255 (note on line 929–930).

---

## 4. Board Rendering — Per-Cell Drawing

**Location:** `DrawCell()` — line 823

### Algorithm: Mixed GDI / GDI+ rendering per intersection

For each board intersection `(i, j)`:

**If occupied by a stone:**
- White: GDI+ `FillEllipse` with white `SolidBrush`, black text color, then `DrawEllipse` for outline
- Black: GDI+ `FillEllipse` with black `SolidBrush`, white text color, then `DrawEllipse` for outline
- Both use `SmoothingModeAntiAlias` for smooth edges
- If `num > 0`, draw the move number centered on the stone via GDI `DrawText` with `DT_CENTER | DT_SINGLELINE | DT_VCENTER`

**If empty:**
- Draw intersection lines: horizontal from `(left, cy)` to `(right, cy)`, vertical from `(cx, top)` to `(cx, bottom)`. At the board edge, lines stop at `cx` (center) instead of extending to the edge of the cell.
- **Star points:** boards of size 9, 13, 19 have standard hoshi positions drawn as small 3×3 filled rectangles centered on the intersection.

**Grid coordinates:** Row labels (`A`–`Z` across the bottom, using column index as letter offset) and column labels (`BS` down to 1 on the right) are drawn separately in `Convert()` before the cells.

---

## 5. Animated GIF Construction — Differential Frame Algorithm

**Location:** `Convert(Game & game, string dstPath, int firstNum, int lastNum)` — line 944

This is the core algorithm of the entire program. It produces the animated GIF.

### Phase 1: Initial board image

1. Create two off-screen HBITMAPs: `hBmpBoard` (full board size) and `hBmpCell` (one cell size, `CW()×CW()`)
2. Select `hBmpBoard` into the memory DC, draw the wood-grain background, title bar, grid labels
3. Place all setup stones (`addition=true`) onto the board array
4. Fast-forward past moves before `firstNum`: replay each move onto the board array (updating game state) but do NOT generate frames for them. Track the 1-indexed move counter `num` (skipping passes).
5. Build a `num_to_index` mapping: `num_to_index[k]` = the `moves[]` array index for the k-th actual stone placement. Entry 0 is dummy (-1).
6. Draw all cells on `hBmpBoard` → create first `CxImage` frame (100ms delay)

### Phase 2: Move-by-move differential frames

For each subsequent move (up to `lastNum`):

1. **Save board snapshot:** `memcpy(preBoard, board, ...)` — preserve pre-move state
2. **Apply move:** call `PutStone()`. If successful and not a setup stone, increment `num` and update `num_to_index`.
3. **Compute diff:** iterate the entire board; any cell where `preBoard[i][j] != board[i][j]` is a "change point". Collect them into a `vector<Cross> changes`. Sorting order matters:
   - **New stones** (where `preBoard == None`): insert at front of `changes` — so the placed stone draws before opponent captures
   - **Captured stones** (where `board == None` after capture): push to back of `changes`

4. **For each change point, produce a cell-sized frame:**

   a. **Remove old move number** (only on the *first* change of each move, if number display is enabled):
      - Find the move `g_options.numbers` steps back from `num`
      - Render that cell again on `hBmpCell` *without* the number (redrawing the wood-grain background underneath, then the stone)
      - Create a `CW()×CW()` CxImage frame with `SetOffset(...)` to position it over the stone's location on the board, delay = 0

   b. **Draw the changed cell:**
      - Render `hBmpCell` with background + new stone state + optional move number
      - Create a `CW()×CW()` CxImage frame with offset, delay = 0

   c. **Set delay on the previous frame** (only on the first change of each move):
      - First move of the sequence: 150ms
      - Subsequent moves: user-configured delay (default 50ms)

5. **Last frame:** delay set to 400ms to visually mark the end-of-game before the GIF loops.

### Why per-cell frames?

GIF's "disposal method" combined with frame offsets allows the new cell image to overwrite only the changed pixels on the previous frame, while the rest of the board remains visible. This is more compact than full-board frames and simpler to implement than a proper diff-based compression scheme. The tradeoff is potential "smearing" if disposal isn't set correctly — but CxImageGIF handles undrawn (dispose-to-background equivalent) by letting transparent pixels show through to previous frames.

### Frame delay semantics

- **0ms delay** on intermediate cell frames within a single move: these non-zero-delay frames display for the minimum render time, creating the visual effect of simultaneous update (or near-simultaneous, depending on the GIF viewer's minimum frame delay)
- **User delay** (default 50ms) between moves: sets the animation speed
- **150ms** on the first displayed move: lets the viewer register the initial position
- **400ms** on the final frame: pause before loop restart

---

## 6. Color Quantization

**Location:** end of `Convert()` — line 1178

### Algorithm: Median-cut quantization with shared palette

1. **Collect all frames:** Each `CxImage*` in the `images` vector is passed to `CQuantizer::ProcessImage()`, which accumulates a 3D color histogram (RGB space).
2. **Build palette:** `CQuantizer(256, 8)` requests 256 palette entries with 8 significant bits per channel. `SetColorTable(ppal)` extracts the median-cut result into a `RGBQUAD[256]`.
3. **Apply to all frames:** Each frame's DIB is reduced to 8bpp via `DecreaseBpp(8, true, ppal, 256)`, using the shared palette. This ensures all frames share an identical color table — critical for GIF encoding.
4. **Encode:** `CxImageGIF::Encode()` writes the multi-frame GIF with infinite loop (`SetLoops(0)`).

**Why a shared palette matters:** Each frame in a GIF must use the same global color table (or local tables, but global is simpler). The median-cut quantizer processes all frames' pixel data together so the 256 colors are chosen to minimize error across the entire animation, not per-frame.

---

## 7. File Splitting

**Location:** `Convert(string srcPath)` — line 1225

When the user configures split points, a single SGF can produce multiple GIF files:

- **Periodic mode** (`*N`): Every N moves produces a new GIF, named `filename(001-050).gif`, `filename(051-100).gif`, etc. Each file includes 2 extra moves at the end for context overlap.
- **Explicit points** (`120 170 260`): GIFs split at the given move numbers: `filename(001-122).gif`, `filename(123-262).gif`, etc.

Both modes call the same `Convert(Game&, string, firstNum, lastNum)` overload with the appropriate range.

---

## Algorithm Complexity Summary

| Stage | Time | Space |
|-------|------|-------|
| SGF parsing | O(N) where N = file size | O(N) for file contents + O(M) for moves |
| Stone placement per move | O(BS²) — flood fill may visit entire board | O(BS²) for recursion stack + flags |
| Board background | O(BW × BH) — one `SetPixel` per pixel | O(1) |
| Differential frames | O(M × BS²) for diff computation | O(M × CW²) for cell images |
| Color quantization | O(F × CW² + 256³) for histogram + median cut | O(F × CW²) for frame data |

Where: BS = board size, M = number of moves, F = number of frames, CW = cell width in pixels, BW/BH = board width/height in pixels.
