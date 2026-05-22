// Adapted median-cut color quantizer.
// Based on CQuantizer (c) 1996-1997 Jeff Prosise.
#include "color_quantizer.h"
#include <cmath>
#include <algorithm>

ColorQuantizer::ColorQuantizer(unsigned maxColors, unsigned colorBits)
    : m_tree(nullptr), m_leafCount(0)
{
    m_colorBits = colorBits < 8 ? colorBits : 8;
    for (int i = 0; i <= (int)m_colorBits; i++)
        m_reducibleNodes[i] = nullptr;
    m_maxColors = m_outputMaxColors = maxColors;
    if (m_maxColors < 16) m_maxColors = 16;
}

ColorQuantizer::~ColorQuantizer() {
    if (m_tree) deleteTree(&m_tree);
}

void ColorQuantizer::processImage(const uint8_t* rgb, int width, int height) {
    for (int y = 0; y < height; y++) {
        for (int x = 0; x < width; x++) {
            const uint8_t* p = rgb + (y * width + x) * 3;
            addColor(&m_tree, p[0], p[1], p[2],
                     m_colorBits, 0, &m_leafCount, m_reducibleNodes);
            while (m_leafCount > m_maxColors)
                reduceTree(m_colorBits, &m_leafCount, m_reducibleNodes);
        }
    }
}

unsigned ColorQuantizer::getColorCount() const {
    return m_leafCount;
}

unsigned ColorQuantizer::getPalette(RGBColor* palette) {
    unsigned nIndex = 0;
    if (m_outputMaxColors < 16) {
        // Special handling for very small palettes.
        RGBColor tmppal[16];
        unsigned nSum[16];
        unsigned nTmp = 0;
        getPaletteColors(m_tree, tmppal, &nTmp);
        if (nTmp > m_outputMaxColors) {
            for (unsigned j = 0; j < m_outputMaxColors; j++) {
                unsigned a = (j * m_leafCount) / m_outputMaxColors;
                unsigned b = ((j + 1) * m_leafCount) / m_outputMaxColors;
                unsigned nr = 0, ng = 0, nb = 0, ns = 0;
                for (unsigned k = a; k < b; k++) {
                    nr += tmppal[k].r * nSum[k];
                    ng += tmppal[k].g * nSum[k];
                    nb += tmppal[k].b * nSum[k];
                    ns += nSum[k];
                }
                palette[j].r = (uint8_t)(nr / ns);
                palette[j].g = (uint8_t)(ng / ns);
                palette[j].b = (uint8_t)(nb / ns);
            }
        } else {
            memcpy(palette, tmppal, nTmp * sizeof(RGBColor));
        }
        nIndex = m_outputMaxColors;
    } else {
        getPaletteColors(m_tree, palette, &nIndex);
    }
    return nIndex;
}

void ColorQuantizer::addColor(Node** ppNode, uint8_t r, uint8_t g, uint8_t b,
                               unsigned nColorBits, unsigned nLevel,
                               unsigned* pLeafCount, Node** pReducibleNodes) {
    static uint8_t mask[8] = {0x80, 0x40, 0x20, 0x10, 0x08, 0x04, 0x02, 0x01};

    if (*ppNode == nullptr)
        *ppNode = (Node*)createNode(nLevel, nColorBits, pLeafCount, pReducibleNodes);

    if ((*ppNode)->isLeaf) {
        (*ppNode)->pixelCount++;
        (*ppNode)->redSum   += r;
        (*ppNode)->greenSum += g;
        (*ppNode)->blueSum  += b;
    } else {
        int shift = 7 - nLevel;
        int nIndex = (int)(((r & mask[nLevel]) >> shift) << 2) |
                     (int)(((g & mask[nLevel]) >> shift) << 1) |
                     (int)((b & mask[nLevel]) >> shift);
        addColor(&((*ppNode)->child[nIndex]), r, g, b,
                 nColorBits, nLevel + 1, pLeafCount, pReducibleNodes);
    }
}

void* ColorQuantizer::createNode(unsigned nLevel, unsigned nColorBits,
                                  unsigned* pLeafCount, Node** pReducibleNodes) {
    Node* pNode = (Node*)calloc(1, sizeof(Node));
    if (!pNode) return nullptr;
    pNode->isLeaf = (nLevel == nColorBits);
    if (pNode->isLeaf) {
        (*pLeafCount)++;
    } else {
        pNode->next = pReducibleNodes[nLevel];
        pReducibleNodes[nLevel] = pNode;
    }
    return pNode;
}

void ColorQuantizer::reduceTree(unsigned nColorBits, unsigned* pLeafCount,
                                 Node** pReducibleNodes) {
    int i;
    for (i = nColorBits - 1; (i > 0) && (pReducibleNodes[i] == nullptr); i--) {}

    Node* pNode = pReducibleNodes[i];
    pReducibleNodes[i] = pNode->next;

    unsigned nRedSum = 0, nGreenSum = 0, nBlueSum = 0;
    unsigned nChildren = 0;

    for (i = 0; i < 8; i++) {
        if (pNode->child[i] != nullptr) {
            nRedSum   += pNode->child[i]->redSum;
            nGreenSum += pNode->child[i]->greenSum;
            nBlueSum  += pNode->child[i]->blueSum;
            pNode->pixelCount += pNode->child[i]->pixelCount;
            free(pNode->child[i]);
            pNode->child[i] = nullptr;
            nChildren++;
        }
    }

    pNode->isLeaf = true;
    pNode->redSum = nRedSum;
    pNode->greenSum = nGreenSum;
    pNode->blueSum = nBlueSum;
    *pLeafCount -= (nChildren - 1);
}

void ColorQuantizer::deleteTree(Node** ppNode) {
    for (int i = 0; i < 8; i++) {
        if ((*ppNode)->child[i] != nullptr)
            deleteTree(&((*ppNode)->child[i]));
    }
    free(*ppNode);
    *ppNode = nullptr;
}

void ColorQuantizer::getPaletteColors(Node* pTree, RGBColor* palette,
                                       unsigned* pIndex) {
    if (!pTree) return;
    if (pTree->isLeaf) {
        palette[*pIndex].r = (uint8_t)(pTree->redSum   / pTree->pixelCount);
        palette[*pIndex].g = (uint8_t)(pTree->greenSum / pTree->pixelCount);
        palette[*pIndex].b = (uint8_t)(pTree->blueSum  / pTree->pixelCount);
        (*pIndex)++;
    } else {
        for (int i = 0; i < 8; i++) {
            if (pTree->child[i] != nullptr)
                getPaletteColors(pTree->child[i], palette, pIndex);
        }
    }
}

void buildPaletteLookup(const RGBColor* palette, unsigned count,
                         uint8_t lookup[32][32][32]) {
    for (int r5 = 0; r5 < 32; r5++) {
        for (int g5 = 0; g5 < 32; g5++) {
            for (int b5 = 0; b5 < 32; b5++) {
                int r8 = (r5 << 3) | (r5 >> 2);  // expand 5-bit to 8-bit
                int g8 = (g5 << 3) | (g5 >> 2);
                int b8 = (b5 << 3) | (b5 >> 2);
                int bestIdx = 0;
                int bestDist = 2147483647;
                for (unsigned i = 0; i < count; i++) {
                    int dr = (int)palette[i].r - r8;
                    int dg = (int)palette[i].g - g8;
                    int db = (int)palette[i].b - b8;
                    int dist = dr * dr + dg * dg + db * db;
                    if (dist < bestDist) {
                        bestDist = dist;
                        bestIdx = (int)i;
                    }
                }
                lookup[r5][g5][b5] = (uint8_t)bestIdx;
            }
        }
    }
}
