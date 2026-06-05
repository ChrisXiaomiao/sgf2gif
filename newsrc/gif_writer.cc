// Animated GIF writer using giflib.
#include "gif_writer.h"
#include "color_quantizer.h"
#include <gif_lib.h>
#include <cstring>
#include <cstdio>

GifWriter::GifWriter() : m_gif(nullptr), m_open(false),
    m_screenW(0), m_screenH(0), m_paletteSet(false), m_paletteCount(0), m_loopCount(0) {}

GifWriter::~GifWriter() {
    if (m_open) close();
}

bool GifWriter::open(const char* filename, int screenW, int screenH) {
    int err;
    // Defer header + LSD + GCT writes until setGlobalPalette() has the palette.
    m_gif = EGifOpenFileName(filename, false, &err);
    if (!m_gif) {
        fprintf(stderr, "EGifOpenFileName failed: error %d\n", err);
        return false;
    }

    GifFileType* gif = (GifFileType*)m_gif;
    gif->SWidth = screenW;
    gif->SHeight = screenH;
    gif->SColorResolution = 8;
    gif->SBackGroundColor = 0;

    m_screenW = screenW;
    m_screenH = screenH;
    m_open = true;
    return true;
}

void GifWriter::setGlobalPalette(const RGBColor* palette, int count) {
    if (!m_open) return;

    GifFileType* gif = (GifFileType*)m_gif;
    ColorMapObject* cmap = GifMakeMapObject(256, nullptr);
    for (int i = 0; i < count; i++) {
        cmap->Colors[i].Red   = palette[i].r;
        cmap->Colors[i].Green = palette[i].g;
        cmap->Colors[i].Blue  = palette[i].b;
    }
    for (int i = count; i < 256; i++) {
        cmap->Colors[i].Red = cmap->Colors[i].Green = cmap->Colors[i].Blue = 0;
    }

    // Set SColorMap before writing anything.
    gif->SColorMap = cmap;

    // giflib does NOT write the header automatically. We must call
    // EGifPutScreenDesc explicitly to emit "GIF89a" + LSD + GCT.
    EGifSetGifVersion(gif, true);
    EGifPutScreenDesc(gif,
                      gif->SWidth, gif->SHeight,
                      gif->SColorResolution, gif->SBackGroundColor,
                      gif->SColorMap);

    // NETSCAPE 2.0 loop extension.
    EGifPutExtensionLeader(gif, APPLICATION_EXT_FUNC_CODE);
    const char appId[12] = "NETSCAPE2.0";
    EGifPutExtensionBlock(gif, 11, (const GifByteType*)appId);
    // Loop count: 0 = infinite, otherwise play (loopCount) times.
    // The NETSCAPE spec stores (count - 1) in little-endian, so 0 means infinite.
    GifByteType loopData[3] = {
        1,
        (GifByteType)(m_loopCount & 0xFF),
        (GifByteType)((m_loopCount >> 8) & 0xFF)
    };
    EGifPutExtensionBlock(gif, 3, loopData);
    EGifPutExtensionBlock(gif, 0, nullptr);

    m_paletteSet = true;
    m_paletteCount = count;
}

void GifWriter::setLoopCount(int count) {
    m_loopCount = (count < 0) ? 0 : count;
}

bool GifWriter::addFrame(const uint8_t* indexed, int w, int h,
                          int offsetX, int offsetY, int delayCs) {
    if (!m_open) return false;

    GifFileType* gif = (GifFileType*)m_gif;

    // Write Graphics Control Extension.
    // Byte 0: disposal method (2=restore to background? 0=none). We use 0 (leave in place).
    //         packed: (disposal << 2) | user_input_flag | transparent_color_flag
    // We use disposal=1 (do not dispose), no transparency.
    uint8_t gce[4] = {
        0x04,  // disposal=1 (keep), no transparent color, no user input
        (uint8_t)(delayCs & 0xFF),
        (uint8_t)((delayCs >> 8) & 0xFF),
        0      // transparent color index (unused)
    };
    GifByteType ext[4];
    memcpy(ext, gce, 4);
    EGifPutExtension(gif, GRAPHICS_EXT_FUNC_CODE, 4, ext);

    // Write Image Descriptor.
    EGifPutImageDesc(gif, offsetX, offsetY, w, h, false, nullptr);

    // Write pixel rows as palette indices.
    for (int y = 0; y < h; y++) {
        if (EGifPutLine(gif, (GifPixelType*)(indexed + y * w), w) == GIF_ERROR) {
            fprintf(stderr, "EGifPutLine failed at row %d\n", y);
            return false;
        }
    }

    return true;
}

bool GifWriter::close() {
    if (!m_open) return false;
    GifFileType* gif = (GifFileType*)m_gif;

    int err;
    if (EGifCloseFile(gif, &err) == GIF_ERROR) {
        fprintf(stderr, "EGifCloseFile failed: error %d\n", err);
        m_gif = nullptr;
        m_open = false;
        return false;
    }
    // Note: giflib frees SColorMap via GifFreeMapObject inside EGifCloseFile.
    m_gif = nullptr;
    m_open = false;
    return true;
}
