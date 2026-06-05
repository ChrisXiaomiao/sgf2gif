# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

## Build

```bash
make        # compile
make clean  # remove objects and binary
```

Dependencies: `libgif-dev`, `libfreetype-dev`.

## Architecture

**Pipeline** (`main.cc`): SGF → parse → replay on board[] → render frames → quantize colors → write GIF.

**Key design decisions:**

- **Cell-sized diff frames**: Each frame only covers changed cells (via GIF disposal=keep + offset). The rest of the board retains from the previous frame. This is why `drawCell()` renders a `CW×CW` patch, not the full board.
- **Shared 256-color palette**: `ColorQuantizer` processes all frames together via median-cut octree before any frame is written. `GifWriter` writes 8-bit indexed pixels using this global palette.
- **Go/Renju engine** (`game_engine.cc`): DFS liberty detection, single-capture ko tracking via `(koX, koY, koActive)`.
- **Simplex noise wood grain** (`board_renderer.cc`): 4-octave noise per-pixel, color-clamped to GIF-safe range [230,260]/[207,222]/[120,128].
- **Text rendering** (`text_renderer.cc`): ASCII via built-in 5×8 bitmap font; CJK via FreeType + iconv GBK→UTF8 fallback.

## File roles

| File | Role |
|------|------|
| `main.cc` | CLI, argument parsing, frame pipeline orchestration |
| `sgf_parser.cc` | Hand-written pushdown parser for SGF |
| `game_engine.cc` | Go/Renju rules: putStone, tryCapture, ko detection |
| `board_renderer.cc` | Board drawing: wood grain, grid, stones, coordinates |
| `image_buffer.cc` | RGBA pixel buffer, primitives, built-in ASCII font |
| `gif_writer.cc` | giflib wrapper: screen desc, frames with offsets/ delays |
| `color_quantizer.cc` | Median-cut octree quantizer, palette lookup table |
| `text_renderer.cc` | FreeType + iconv for CJK text |
| `simplexnoise1234.cc` | Simplex noise (wood grain source) |
