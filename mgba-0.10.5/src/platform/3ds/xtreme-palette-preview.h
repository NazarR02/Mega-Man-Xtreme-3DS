#ifndef XTREME_PALETTE_PREVIEW_H
#define XTREME_PALETTE_PREVIEW_H

#include <stdint.h>

typedef void (*XtremePreviewRect)(int x, int y, int width, int height, uint32_t color);

static inline void xtremeDrawPalettePreview(const uint32_t colors[4], int scaleX, XtremePreviewRect rect) {
    // Indexed X silhouette from the Mega Man Xtreme Randomizer palette editor.
    // OBJ color 0 is transparent, so only indices 1 through 3 are drawn.
    static const char sprite[25][26] = {
        "............33333........",
        "..........332211133......",
        ".........32222222113.....",
        "........3222221222333....",
        "........32221111123113...",
        "........31313333112313...",
        ".......32313113133123....",
        "......33333311313133.....",
        ".....322233311111113333..",
        ".....3112232331311331313.",
        "....311332322233333313113",
        "....311332322233333313113",
        "...3223113122222133233113",
        "..32221133211133112213313",
        "..3221111132222333222133.",
        "...32111113222213333333..",
        "....331113133311133......",
        ".....333313...312223.....",
        "....322233.....32223.....",
        "...3222223....3222223....",
        "..32222223....3222223....",
        "..33332233....33223333...",
        ".32222333.....323322223..",
        "322222223.....3222222223.",
        "33333333.......333333333.",
    };
    const int scale = 7;
    const int left = (400 - 25 * scale) / 2;
    const int top = (240 - 25 * scale) / 2;
    for (int y = 0; y < 25; ++y) {
        for (int x = 0, end; x < 25; x = end) {
            const char pixel = sprite[y][x];
            for (end = x + 1; end < 25 && sprite[y][end] == pixel; ++end) {}
            if (pixel != '.') {
                rect((left + x * scale) * scaleX, top + y * scale,
                    (end - x) * scale * scaleX, scale, colors[pixel - '0']);
            }
        }
    }
}

#endif
