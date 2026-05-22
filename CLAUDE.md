# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

## Project overview

`sgf2gif` is a Windows desktop tool that converts SGF (Smart Game Format) files — used by board games Go (Weiqi) and Renju — into animated GIFs showing the game move-by-move. It is written in C++ for MS Visual Studio 2010, uses GDI+ for rendering and CxImage for GIF encoding. The UI and comments are in Chinese.

## Build

Open `sgf2gif.sln` in Visual Studio 2010 (or later with the v100 toolset). Build with either configuration:

- **Debug** → outputs `bin\sgf2gif_debug.exe`
- **Release** → outputs `bin\sgf2gif.exe`

The project links against `gdiplus.lib`, `comctl32.lib`, and standard Win32 libs. No external dependencies beyond what VS ships.

## Architecture

The entire program lives in a single file: **`sgf2gif.cc`** (~1450 lines). There is no separate library or module structure. Key sections:

### Data structures (`sgf2gif.cc:20-306`)
- `Options g_options` — global config: animation delay, how many move numbers to show, split rules, cell size in pixels. Persisted as raw binary to `sgf2gif.opt` beside the exe.
- `Game` — holds board size, game type (Go=1, Renju=4), winner/result, player names/ranks, and a flat array of `Move` structs parsed from the SGF. Max board size is 27×27, max moves = 27×27×4.
- `Move` / `Cross` — board coordinates (x,y) with color and an `addition` flag distinguishing setup stones (AB/AW) from played moves (B/W).

### SGF parsing (`sgf2gif.cc:413-595`, `LoadSimpleSGF`)
A hand-rolled pushdown parser that reads the raw SGF text file. It parses these properties: `GM` (game type), `SZ` (board size), `AB`/`AW` (added stones), `B`/`W` (moves), `PB`/`PW` (player names), `BR`/`WR` (ranks), `KM` (komi), `RE` (result), `C` (comment). Everything else is silently skipped. The `GM` property controls whether the board defaults to 19×19 (Go) or 15×15 (Renju). A `RENJU_ONLY` preprocessor define (commented out by default) forces Renju mode regardless of SGF content.

### Game logic (`sgf2gif.cc:598-755`)
- `PutStoneWeiqi` — places a stone and then checks all four adjacent groups for capture via flood-fill liberty counting (`HasLiberty` + `CheckTakeStone`). Does NOT enforce ko or suicide rules.
- `PutStoneRenju` — places a stone with no capture logic (Renju stones are never removed).

### Board rendering (`sgf2gif.cc:823-940`)
- `DrawBoardBG` — generates a wood-grain-style background using simplex noise (octaves 1–4), written pixel-by-pixel with `SetPixel`. The palette values are clamped to avoid exceeding GIF-safe colors.
- `DrawCell` — draws one intersection: empty (grid lines + star points), black stone, or white stone. Uses GDI+ for anti-aliased filled ellipses with a black outline. If `num > 0`, draws the move number centered on the stone.

### GIF construction (`sgf2gif.cc:944-1222`, `Convert`)
The core conversion pipeline:
1. Renders the initial board state (setup stones + empty grid) onto an off-screen HBITMAP → first GIF frame at 100ms delay.
2. For each subsequent move, computes a diff against the previous board state. Each changed intersection becomes a separate tiny `CW()×CW()` frame (a "cell image") with an offset, composited onto the previous frame by the GIF decoder.
3. Old move numbers are removed by rendering a new cell image without the number over the previous stone.
4. Uses `CQuantizer` (256 colors, 8-bit) to build a shared palette across all frames, then `DecreaseBpp` to apply it. Encodes via `CxImageGIF` with infinite looping.
5. Last frame gets a 400ms delay to mark the end before looping.

### Splitting (`sgf2gif.cc:1225-1282`)
Can produce multiple GIF files split at user-specified move numbers (e.g., moves 1–50, 51–100, etc.) or periodically every N moves.

### Entry point and UI (`sgf2gif.cc:1343-1451`)
- When run with command-line arguments (e.g., drag-and-drop), it processes each SGF file directly after showing the config dialog.
- When run with no arguments, it opens a standard Windows file-open dialog filtered to `*.sgf`, then shows the config dialog, then converts.
- Options are persisted to disk via raw `fread`/`fwrite` of the `Options` struct.

## Third-party code (`3rdpart/`)

| Directory/File | Purpose |
|---|---|
| `CxImage/` | Image class library (GIF, BMP, PNG, JPG, etc.). Only the GIF-relevant subset is compiled. |
| `Quantize.cpp/.h` | Median-cut color quantization for GIF palette generation. |
| `simplexnoise1234.cc/.h` | Simplex noise implementation used for the wood-grain board background. |

The CxImage code is NOT the full upstream library — files like `ximajas.cpp`, `ximajpg.cpp`, `ximapng.cpp`, etc. are present on disk but NOT listed in the .vcxproj and are not compiled.

## Precompiled header

`pch.h` includes Windows, STL, GDI+, and the third-party headers. `pch.cc` is the Create target. All other .cpp files are set to Use. If adding new .cpp files, configure them to use the PCH in the .vcxproj.

## Key constants

- `MAX_BOARD_SIZE` = 27 (defined in `sgf2gif.cc:16`)
- `CW()` — cell width in pixels, user-configurable 15–50, default 23
- Board texture RGB base: (230, 207, 120) with simplex noise modulation — chosen to stay within GIF-safe palette range
- Output GIF uses 256-color palette with infinite loop
