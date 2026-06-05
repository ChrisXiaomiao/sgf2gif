// Animated GIF writer using giflib.
#ifndef GIF_WRITER_H
#define GIF_WRITER_H

#include <cstdint>
#include <vector>
#include <string>

struct RGBColor;

class GifWriter {
public:
    GifWriter();
    ~GifWriter();

    // Open the output file. screenW/screenH define the GIF logical screen size.
    bool open(const char* filename, int screenW, int screenH);

    // Set the global color table (up to 256 colors).
    void setGlobalPalette(const RGBColor* palette, int count);

    // Set loop count: 0 = infinite, 1 = play once, 2 = play twice, etc.
    // Must be called before setGlobalPalette().
    void setLoopCount(int count);

    // Add a frame. 'indexed' is 8-bit palette-indexed data of size w*h.
    // offsetX/Y is the frame's position on the canvas (for differential frames).
    // delayCs is frame delay in centiseconds (1/100 s).
    bool addFrame(const uint8_t* indexed, int w, int h,
                  int offsetX, int offsetY, int delayCs);

    // Finalize and close.
    bool close();

private:
    void* m_gif; // GifFileType* from giflib
    bool m_open;
    int m_screenW, m_screenH;
    bool m_paletteSet;
    int m_paletteCount;
    int m_loopCount;
};

#endif
