// Adapted median-cut color quantizer for Linux.
// Based on CQuantizer (c) 1996-1997 Jeff Prosise.
#ifndef COLOR_QUANTIZER_H
#define COLOR_QUANTIZER_H

#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <vector>

struct RGBColor {
    uint8_t r, g, b;
};

class ColorQuantizer {
public:
    ColorQuantizer(unsigned maxColors, unsigned colorBits);
    ~ColorQuantizer();

    // Feed 24-bit RGB pixel data into the quantizer.
    void processImage(const uint8_t* rgb, int width, int height);

    // Number of leaf nodes (unique colors retained).
    unsigned getColorCount() const;

    // Extract the palette. 'palette' must have space for maxColors entries.
    // Returns the actual number of colors written.
    unsigned getPalette(RGBColor* palette);

private:
    struct Node {
        bool isLeaf;
        unsigned pixelCount;
        unsigned redSum, greenSum, blueSum;
        Node* child[8];
        Node* next;
    };

    Node* m_tree;
    unsigned m_leafCount;
    Node* m_reducibleNodes[9];
    unsigned m_maxColors;
    unsigned m_outputMaxColors;
    unsigned m_colorBits;

    void addColor(Node** ppNode, uint8_t r, uint8_t g, uint8_t b,
                  unsigned nColorBits, unsigned nLevel,
                  unsigned* pLeafCount, Node** pReducibleNodes);
    void* createNode(unsigned nLevel, unsigned nColorBits,
                     unsigned* pLeafCount, Node** pReducibleNodes);
    void reduceTree(unsigned nColorBits, unsigned* pLeafCount,
                    Node** pReducibleNodes);
    void deleteTree(Node** ppNode);
    void getPaletteColors(Node* pTree, RGBColor* palette,
                          unsigned* pIndex);
};

// Build a 32x32x32 reverse lookup table for fast palette mapping.
// For each 5-bit RGB triplet, stores the nearest palette index.
void buildPaletteLookup(const RGBColor* palette, unsigned count,
                        uint8_t lookup[32][32][32]);

// Map a 24-bit RGB pixel to a palette index using the lookup table.
inline uint8_t mapToPalette(uint8_t r, uint8_t g, uint8_t b,
                            const uint8_t lookup[32][32][32]) {
    return lookup[r >> 3][g >> 3][b >> 3];
}

#endif
