# Phase 1 Enhancement Design — sgf2gif Linux CLI

**Date:** 2026-05-15
**Scope:** File splitting + board colour themes + stone style + display toggles

## Overview

Add four new capability areas to the Linux CLI sgf2gif tool without changing the core
conversion pipeline. All new features are driven by CLI flags parsed into an extended
`Options` struct in `main.cc`; rendering functions read from `Options`.

## New CLI flags

```
--split <PATTERN>        Split output into multiple GIFs.
                         Explicit: "120 170 260"
                         Periodic: "*50"  (every 50 moves)
                         Default: unset (no splitting, one output file)

--theme <NAME>           Board colour theme.  Values:
                           wood      (default, warm amber 230,207,120)
                           bamboo    (210,200,140)
                           slate     (180,190,200)
                           parchment (220,215,200)
                           custom:RR,GG,BB

--stone-style <STYLE>    Stone rendering style.  Values:
                           flat    (default, current behaviour)
                           shaded  (radial gradient, 3D lenticular)

--hide-title             Suppress the title bar (player names, result).

--hide-coords            Suppress row/column coordinate labels.

--label-font-size N      Font pixel height for coordinate labels (default 8).
                         Does NOT affect stone move numbers (those stay at the
                         embedded font's native size for legibility inside cells).
```

Backward compatibility: omitting any new flag preserves the current default behaviour.

## Module-by-module changes

### 1. `main.cc` — CLI parsing and splitting orchestration

**Options struct** (extend):

```cpp
struct Options {
    // ... existing fields: delay, numbers, startMove, endMove, cellW, inputPath, outputPath ...

    // --- new Phase 1 fields ---
    bool        splitPeriodically = false;
    int         splitCount = 0;
    int         splitPoints[20] = {};

    std::string theme = "wood";       // named preset or "custom:RR,GG,BB"
    std::string stoneStyle = "flat"; // "flat" | "shaded"
    bool        hideTitle   = false;
    bool        hideCoords  = false;
    int         labelFontSize = 8;

    // Derived: returns true if any split mode is active.
    bool realSplit() const { return splitPeriodically || splitCount > 0; }

    // Parse "--split" argument string (same grammar as the Windows original).
    void setSplitString(const std::string& s);

    // Parse "--theme custom:RR,GG,BB" → store RGB components.
    void parseTheme();

    // Resolve theme name to RGB base colour.  Writes into r, g, b.
    void getThemeRGB(uint8_t& r, uint8_t& g, uint8_t& b) const;
};
```

**Splitting orchestrator** (new function in `main.cc`):

```
ConvertSplit(game, opt):
    if opt.realSplit() is false → single Convert() call, behaviour unchanged

    finalNum = game.getRealMoveCount()
    firstNum = opt.startMove

    if opt.splitPeriodically:
        while firstNum <= finalNum:
            lastNum = firstNum + opt.splitPoints[0] - 1
            dst = "(001-050).gif"  ← formatted with firstNum / lastNum
            Convert(game, dst, firstNum, lastNum+2)  ← +2 for overlap
            firstNum = lastNum + 1
    else:  // explicit points
        for i in 0..splitCount:
            lastNum = splitPoints[i] - 1
            dst = "(NNN-MMM).gif"
            Convert(game, dst, firstNum, lastNum+2)
            firstNum = lastNum + 1
```

This matches the Windows original exactly. The two-move overlap ensures each
split file starts with a populated board rather than an empty one.

File naming: `RemoveExtension(srcPath) + "(001-050).gif"` — same as the original.

### 2. `board_renderer.h/cc` — Theme, stone style, display toggles

**drawBoardBackground signature change:**

```cpp
void drawBoardBackground(ImageBuffer& img,
                         uint8_t baseR, uint8_t baseG, uint8_t baseB);
```

The current hardcoded `(230, 207, 120)` base is replaced by the `baseR/G/B`
parameters. The simplex-noise modulation formula is unchanged:

```
r = v * 30 + baseR
g = v * 15 + baseG
b = v * 8  + baseB
```

The random seeds (x0, y0, sx, sy) remain generated per-call as before.

**drawCell signature change:**

```cpp
void drawCell(ImageBuffer& img, int BS, StoneColor color,
              int i, int j, int x0, int y0, int cellW,
              int num = 0, bool shaded = false);
```

When `shaded == true` and a stone is drawn, `fillCircle` is replaced by a new
`fillCircleShaded` (defined in `image_buffer.cc`). The black outline and move
number are drawn identically regardless of style.

**drawLabels signature change:**

```cpp
void drawLabels(ImageBuffer& img, int BS, int cellW,
                const std::string& title,
                bool hideTitle, bool hideCoords, int labelFontSize);
```

- If `hideTitle`, skip the title rendering.
- If `hideCoords`, skip row-label and column-label loops entirely.
- `labelFontSize` is used as `scale` for the coordinate text (default 8 → scale=1
  with the 8px embedded font; 16 → scale=2, etc.). FreeType path uses the pixel
  height directly.

### 3. `image_buffer.h/cc` — Shaded stone rendering

**New primitive: `fillCircleShaded`**

```
fillCircleShaded(img, cx, cy, radius, innerR, innerG, innerB,
                 outerR, outerG, outerB):
    For each pixel (px, py) within (cx ± radius+1, cy ± radius+1):
        dist = sqrt((px-cx)² + (py-cy)²)
        if dist > radius + 0.5:  continue   // outside stone

        // t ranges from 0 (centre) to 1 (edge)
        t = clamp(dist / radius, 0.0, 1.0)

        // Cosine falloff: bright at centre, dark at rim, 3D "lenticular" look.
        // cos(t*PI): 1 (centre) → -1 (edge)
        // light:     0.85 (centre) → 0.35 (edge)
        light = 0.25 * cos(t * PI) + 0.60

        // Interpolate between inner and outer colour, then apply light.
        // Black stones: inner(80,80,80) → outer(0,0,0)
        // White stones: inner(255,255,255) → outer(200,200,200)
        r = lerp(innerR, outerR, t) * light
        g = lerp(innerG, outerG, t) * light
        b = lerp(innerB, outerB, t) * light

        // Anti-alias: fade alpha near the circle edge
        alpha = smoothstep(radius + 0.5, radius - 0.5, dist)
        setPixelAA(px, py, r, g, b, alpha)
```

For black stones the inner colour is `(80, 80, 80)` (highlight centre) and
outer is `(0, 0, 0)` (dark rim), creating the classic polished-stone look.
White stones use `(255, 255, 255)` inner and `(210, 210, 210)` outer, giving
a subtle shell-texture gradient.

The `lerp(a, b, t)` helper interpolates linearly; `smoothstep(edge0, edge1, x)`
provides anti-aliased edge fading.

### 4. `main.cc` — Passing options through the pipeline

The `convert()` function signature does NOT change — all new options flow through
the existing `Options` parameter. Within `convert()`:

- `drawBoardBackground(fullBoard, themeR, themeG, themeB)` — theme base passed in
- `drawLabels(... hideTitle, hideCoords, labelFontSize)` — display toggles
- All `drawCell(...)` calls pass `shaded = (opt.stoneStyle == "shaded")`
- Number-removal cells also pass `shaded` so the removal frame matches the
  stone appearance

### 5. `sgf_parser.h/cc`, `game_engine.h/cc`, `gif_writer.h/cc`, `color_quantizer.h/cc`

**No changes.** These modules are untouched by Phase 1 features.

## Edge cases & error handling

| Scenario | Behaviour |
|----------|-----------|
| `--theme custom:abc` (non-numeric) | Print warning, fall back to `wood` |
| `--theme custom:255,255` (only 2 values) | Print warning, fall back to `wood` |
| `--stone-style gradient` (unknown value) | Print warning, fall back to `flat` |
| `--split "*3"` (period < 5) | Clamp to 5 (same as Windows original) |
| `--split` with duplicate / out-of-order points | Last valid point wins; out-of-order ignored |
| `--split` produces zero files | Print warning, fall back to single-output mode |
| `--label-font-size 0` | Treated as "hide labels" (zero-height text) |
| `--hide-title` with empty title | No-op (title was already empty) |

## Testing strategy

1. **Unit / manual tests per flag:** Run `sgf2gif` with each new flag in isolation
   against `test/testgame.sgf` and visually inspect the output GIF.

2. **Splitting:** Run `--split "*50"` and `--split "50 100 150"` against a
   200+ move SGF. Verify the correct number of output files, correct naming,
   and the 2-move overlap in each file.

3. **Theme verification:** Generate GIFs with each named theme. Verify the
   colour is visibly different. Test `--theme custom:128,128,128`.

4. **Shaded stones:** Compare `--stone-style flat` vs `--stone-style shaded`
   output. Verify the 3D gradient is visible and the black outline / move
   numbers are drawn correctly on top.

5. **Display toggles:** Verify `--hide-title` removes the title bar, and
   `--hide-coords` removes row/column labels. Test with `--label-font-size 12`
   and verify labels are larger.

6. **Combinations:** Test `--split "*50" --theme bamboo --stone-style shaded
   --hide-coords` together. Verify all features work concurrently.

7. **Backward compatibility:** Run without any new flags. Verify the output is
   pixel-identical to the current version.
