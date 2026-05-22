// RGBA pixel buffer with 2D drawing primitives.
#ifndef IMAGE_BUFFER_H
#define IMAGE_BUFFER_H

#include <cstdint>
#include <string>
#include <vector>

class ImageBuffer {
public:
    ImageBuffer(int w, int h);
    ImageBuffer(const ImageBuffer& other);
    ~ImageBuffer();

    int width() const { return m_width; }
    int height() const { return m_height; }

    // Draw a pixel with alpha blending onto existing content.
    void setPixel(int x, int y, uint8_t r, uint8_t g, uint8_t b);
    void setPixelAA(int x, int y, uint8_t r, uint8_t g, uint8_t b, float alpha);

    // Filled rectangle.
    void fillRect(int x, int y, int w, int h, uint8_t r, uint8_t g, uint8_t b);

    // Horizontal / vertical line segments (Bresenham not needed for axis-aligned).
    void drawHLine(int x1, int x2, int y, uint8_t r, uint8_t g, uint8_t b);
    void drawVLine(int x, int y1, int y2, uint8_t r, uint8_t g, uint8_t b);

    // Anti-aliased filled circle (distance-based alpha).
    void fillCircle(int cx, int cy, int radius, uint8_t r, uint8_t g, uint8_t b);

    // Shaded / 3D lenticular filled circle with radial gradient.
    // inner colour → outer colour, bright centre → dark rim.
    void fillCircleShaded(int cx, int cy, int radius,
                          uint8_t innerR, uint8_t innerG, uint8_t innerB,
                          uint8_t outerR, uint8_t outerG, uint8_t outerB);

    // Anti-aliased circle outline with given thickness.
    void drawCircle(int cx, int cy, int radius, uint8_t r, uint8_t g, uint8_t b,
                    float thickness = 1.0f);

    // Text rendering with embedded 5x8 bitmap font.
    // Returns the pixel width consumed.
    int drawChar(int x, int y, char c, uint8_t r, uint8_t g, uint8_t b, int scale = 1);
    int drawText(int x, int y, const std::string& s, uint8_t r, uint8_t g, uint8_t b,
                 int scale = 1);

    // Get raw RGB (24-bit) data. Caller frees with delete[].
    uint8_t* toRGB() const;

    // Convert to indexed (8-bit) data using a palette lookup table.
    // Caller frees with delete[].
    uint8_t* toIndexed(const uint8_t lookup[32][32][32]) const;

    // Access raw RGBA pixel data directly.
    const uint8_t* data() const { return m_data.data(); }
    uint8_t* data() { return m_data.data(); }

private:
    int m_width, m_height;
    std::vector<uint8_t> m_data; // RGBA, row-major
};

// Get pixel width of text rendered at the given scale.
int textWidth(const std::string& s, int scale = 1);
int fontCharWidth() ;  // base width of one character (including spacing)
int fontCharHeight();  // base height of one character

#endif
