// UTF-8 text rendering via FreeType.  Falls back gracefully when no
// CJK font is installed — non-ASCII characters render as nothing.
#ifndef TEXT_RENDERER_H
#define TEXT_RENDERER_H

#include <cstdint>
#include <string>

class ImageBuffer;

class TextRenderer {
public:
    static TextRenderer& instance();

    // True if a usable CJK font was loaded.
    bool ready() const { return m_loaded; }

    // Render UTF-8 text into the image.  Returns pixel width used.
    int drawText(ImageBuffer& img, int x, int y, const std::string& utf8,
                 uint8_t r, uint8_t g, uint8_t b, int pixelHeight);

    // Pixel width of the given UTF-8 string when rendered at pixelHeight.
    int textWidth(const std::string& utf8, int pixelHeight);

private:
    TextRenderer();
    ~TextRenderer();
    TextRenderer(const TextRenderer&) = delete;

    void* m_ft;    // FT_Library
    void* m_face;  // FT_Face
    bool  m_loaded;
};

// ---- Encoding helpers ----

// Returns true if raw is valid UTF-8.
bool isValidUTF8(const std::string& raw);

// Best-effort conversion of legacy (GB2312 / GBK) Chinese to UTF-8.
// If raw is already valid UTF-8 it is returned unchanged.
std::string legacyToUTF8(const std::string& raw);

#endif
