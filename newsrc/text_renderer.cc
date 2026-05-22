// UTF-8 text rendering via FreeType + GB2312→UTF-8 conversion.
#include "text_renderer.h"
#include "image_buffer.h"

#include <ft2build.h>
#include FT_FREETYPE_H
#include <iconv.h>
#include <cerrno>
#include <cstring>
#include <cstdlib>

// ---- Candidate CJK font paths (checked in order) ----
static const char* kFontPaths[] = {
    "/usr/share/fonts/truetype/wqy/wqy-zenhei.ttc",
    "/usr/share/fonts/truetype/wqy/wqy-microhei.ttc",
    "/usr/share/fonts/opentype/noto/NotoSansCJK-Regular.ttc",
    "/usr/share/fonts/opentype/noto/NotoSansCJK-Bold.ttc",
    "/usr/share/fonts/truetype/droid/DroidSansFallbackFull.ttf",
    "/usr/share/fonts/truetype/arphic/uming.ttc",
    "/usr/share/fonts/truetype/arphic/ukai.ttc",
    "/usr/share/fonts/truetype/wqy/wqy-zenhei.ttf",
    nullptr
};

// ---- UTF-8 decoding ---------------------------------------------------
static int decodeUTF8(const uint8_t* p, const uint8_t* end, uint32_t& cp) {
    if (p >= end) return -1;
    if ((*p & 0x80) == 0) { cp = *p; return 1; }

    int len;
    if      ((*p & 0xE0) == 0xC0) { len = 2; cp = *p & 0x1F; }
    else if ((*p & 0xF0) == 0xE0) { len = 3; cp = *p & 0x0F; }
    else if ((*p & 0xF8) == 0xF0) { len = 4; cp = *p & 0x07; }
    else return -1;

    if (p + len > end) return -1;
    for (int i = 1; i < len; i++) {
        if ((p[i] & 0xC0) != 0x80) return -1;
        cp = (cp << 6) | (p[i] & 0x3F);
    }
    return len;
}

// ---- TextRenderer -----------------------------------------------------
TextRenderer::TextRenderer() : m_ft(nullptr), m_face(nullptr), m_loaded(false) {
    if (FT_Init_FreeType((FT_Library*)&m_ft) != 0) return;

    for (int i = 0; kFontPaths[i]; i++) {
        if (FT_New_Face((FT_Library)m_ft, kFontPaths[i], 0,
                        (FT_Face*)&m_face) == 0) {
            m_loaded = true;
            break;
        }
    }
}

TextRenderer::~TextRenderer() {
    if (m_face) FT_Done_Face((FT_Face)m_face);
    if (m_ft)   FT_Done_FreeType((FT_Library)m_ft);
}

TextRenderer& TextRenderer::instance() {
    static TextRenderer inst;
    return inst;
}

int TextRenderer::drawText(ImageBuffer& img, int x, int y,
                            const std::string& utf8,
                            uint8_t r, uint8_t g, uint8_t b, int pixelHeight) {
    if (!m_loaded || utf8.empty()) return 0;

    FT_Face face = (FT_Face)m_face;
    FT_Set_Pixel_Sizes(face, 0, pixelHeight);

    int penX = x;
    int baseline = y + pixelHeight;
    const uint8_t* p = (const uint8_t*)utf8.data();
    const uint8_t* end = p + utf8.size();

    while (p < end) {
        uint32_t cp;
        int n = decodeUTF8(p, end, cp);
        if (n < 0) { p++; penX += pixelHeight / 2; continue; }
        p += n;

        if (cp < 32) { penX += pixelHeight / 4; continue; } // ctrl chars

        FT_UInt gidx = FT_Get_Char_Index(face, cp);
        if (gidx == 0 || FT_Load_Glyph(face, gidx, FT_LOAD_RENDER) != 0) {
            penX += pixelHeight / 2; // missing glyph slot
            continue;
        }

        FT_GlyphSlot slot = face->glyph;
        FT_Bitmap* bmp = &slot->bitmap;
        int gx = penX + slot->bitmap_left;
        int gy = baseline - slot->bitmap_top;

        for (unsigned row = 0; row < bmp->rows; row++) {
            for (unsigned col = 0; col < bmp->width; col++) {
                uint8_t a = bmp->buffer[row * bmp->pitch + col];
                if (a) img.setPixelAA(gx + (int)col, gy + (int)row,
                                      r, g, b, a / 255.0f);
            }
        }
        penX += (int)(slot->advance.x >> 6);
    }
    return penX - x;
}

int TextRenderer::textWidth(const std::string& utf8, int pixelHeight) {
    if (!m_loaded || utf8.empty()) return 0;

    FT_Face face = (FT_Face)m_face;
    FT_Set_Pixel_Sizes(face, 0, pixelHeight);

    int w = 0;
    const uint8_t* p = (const uint8_t*)utf8.data();
    const uint8_t* end = p + utf8.size();

    while (p < end) {
        uint32_t cp;
        int n = decodeUTF8(p, end, cp);
        if (n < 0) { p++; continue; }
        p += n;

        FT_UInt gidx = FT_Get_Char_Index(face, cp);
        if (gidx && FT_Load_Glyph(face, gidx, FT_LOAD_DEFAULT) == 0)
            w += (int)(face->glyph->advance.x >> 6);
        else
            w += pixelHeight / 2;
    }
    return w;
}

// ---- Encoding helpers -------------------------------------------------

bool isValidUTF8(const std::string& raw) {
    const uint8_t* p = (const uint8_t*)raw.data();
    const uint8_t* end = p + raw.size();
    while (p < end) {
        uint32_t cp;
        int n = decodeUTF8(p, end, cp);
        if (n < 0) return false;
        p += n;
    }
    return true;
}

std::string legacyToUTF8(const std::string& raw) {
    if (raw.empty() || isValidUTF8(raw)) return raw;

    // Try GBK (superset of GB2312), then fall back to GB2312.
    const char* fromEnc = "GBK";
    iconv_t cd = iconv_open("UTF-8", fromEnc);
    if (cd == (iconv_t)-1) {
        fromEnc = "GB2312";
        cd = iconv_open("UTF-8", fromEnc);
    }
    if (cd == (iconv_t)-1) return raw;   // iconv unavailable

    size_t inLen  = raw.size();
    size_t outLen = inLen * 3 + 4;
    std::string out(outLen, '\0');

    char* inPtr  = const_cast<char*>(raw.data());
    char* outPtr = &out[0];
    size_t inLeft  = inLen;
    size_t outLeft = outLen;

    size_t ret = iconv(cd, &inPtr, &inLeft, &outPtr, &outLeft);
    iconv_close(cd);

    if (ret == (size_t)-1) return raw;
    out.resize(outPtr - &out[0]);
    return out;
}
