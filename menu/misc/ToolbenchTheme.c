/***************************************************************************
 *   XB-ToolBench BIOS: the RetroModz look.                                *
 *   This program is free software; you can redistribute it and/or modify  *
 *   it under the terms of the GNU General Public License as published by  *
 *   the Free Software Foundation; either version 2 of the License, or     *
 *   (at your option) any later version.                                   *
 ***************************************************************************/
#include "ToolbenchTheme.h"
#include "ToolbenchAssets.h"
#include "boot.h"
#include "memory_layout.h"
#include "string.h"
#include "video.h"

#ifdef SHOW_BETA_BADGE
#define LOGO_SPACE (PICLogo_W + 8 + BETA_W)
#else
#define LOGO_SPACE PICLogo_W
#endif
#define TITLE_SPACE (560 - LOGO_SPACE - 10)

typedef struct {
    const unsigned short *starts;
    const unsigned char  *glyphs;
    int                   stride, height, space;
} FontData;

static const FontData fonts[3] = {
    {startsS, glyphsS, FONTS_W, FONTS_H, FONTS_SPACE},
    {startsM, glyphsM, FONTM_W, FONTM_H, FONTM_SPACE},
    {startsL, glyphsL, FONTL_W, FONTL_H, FONTL_SPACE},
};

static const TBColours benchColours = {0x0b0e0a, 0x181e16, 0x6db92b, 0xedf2f4, 0xa9b5ad, 0xff8a3d, 0x222a1e, 0x6db92b};
static const TBColours diagColours  = {0x0f1213, 0x1b2125, 0x6cc93a, 0xffffff, 0xaab4b9, 0xf5a524, 0x232b30, 0x2a3135};
const TBColours       *tbColours    = &benchColours;

void TB_UseDiagLook(bool on) {
    tbColours = on ? &diagColours : &benchColours;
}

int TB_OffsetX(void) {
    return vmode.width > 640 ? (vmode.width - 640) / 2 : 0;
}

int TB_OffsetY(void) {
    return vmode.height > 480 ? (vmode.height - 480) / 2 : 0;
}

static unsigned int *pixelAt(int x, int y) {
    return (unsigned int *)FB_START + y * vmode.width + x;
}

// level: 0 (keep the background) to 15 (solid)
static unsigned int blend(unsigned int back, unsigned int front, unsigned int level) {
    unsigned int rb = ((back & 0xff00ff) * (15 - level) + (front & 0xff00ff) * level);
    unsigned int g  = ((back >> 8) & 0xff) * (15 - level) + ((front >> 8) & 0xff) * level;
    return 0xff000000 | (((rb >> 16) / 15) << 16) | ((g / 15) << 8) | ((rb & 0xffff) / 15);
}

void TB_FillRect(int x, int y, int w, int h, unsigned int colour) {
    int n;
    if (x < 0 || y < 0) {
        return;
    }
    if (x + w > vmode.width) {
        w = vmode.width - x;
    }
    for (; h > 0 && y < vmode.height; h--, y++) {
        volatile unsigned int *p = pixelAt(x, y);
        for (n = 0; n < w; n++) {
            p[n] = 0xff000000 | colour;
        }
    }
}

int TB_FontHeight(TBFont font) {
    return fonts[font].height;
}

int TB_CharWidth(TBFont font, unsigned char c) {
    if (c == '\n' || c == '\2') {
        return 0;
    }
    if (c < 0x21 || c > 0x7e) {
        return fonts[font].space;
    }
    return fonts[font].starts[c - 0x20] - fonts[font].starts[c - 0x21];
}

int TB_TextWidth(TBFont font, const char *text) {
    int width = 0;
    while (*text) {
        width += TB_CharWidth(font, *text++);
    }
    return width;
}

void TB_Glyph(unsigned int *dest, unsigned int pitchBytes, TBFont font, unsigned char c, unsigned int colour) {
    const FontData *f = &fonts[font];
    int             x, y, width, start;
    if (c < 0x21 || c > 0x7e) {
        return;
    }
    width = TB_CharWidth(font, c);
    start = f->starts[c - 0x21];
    for (y = 0; y < f->height; y++) {
        for (x = 0; x < width; x++) {
            int          i     = y * f->stride + start + x;
            unsigned int level = (i & 1) ? (f->glyphs[i >> 1] & 15) : (f->glyphs[i >> 1] >> 4);
            if (level == 15) {
                dest[x] = 0xff000000 | (colour & 0xffffff);
            } else if (level) {
                dest[x] = blend(dest[x], colour, level);
            }
        }
        dest = (unsigned int *)((unsigned char *)dest + pitchBytes);
    }
}

void TB_Text(TBFont font, int x, int y, unsigned int colour, const char *text) {
    if (y < 0 || y + fonts[font].height > vmode.height) {
        return;
    }
    for (; *text; text++) {
        int width = TB_CharWidth(font, *text);
        if (x < 0 || x + width > vmode.width) {
            return;
        }
        TB_Glyph(pixelAt(x, y), vmode.width * 4, font, *text, colour);
        x += width;
    }
}

void TB_TextRight(TBFont font, int xRight, int y, unsigned int colour, const char *text) {
    TB_Text(font, xRight - TB_TextWidth(font, text), y, colour, text);
}

static void drawPicture(const unsigned char *data, int w, int h, int x0, int y0) {
    int x, y, i = 0;
    if (x0 < 0 || y0 < 0 || x0 + w > vmode.width || y0 + h > vmode.height) {
        return;
    }
    for (y = 0; y < h; y++) {
        for (x = 0; x < w; x++, i++) {
            unsigned int v = (i & 1) ? (data[i >> 1] & 15) : (data[i >> 1] >> 4);
            if (v) {
                unsigned int *p = pixelAt(x0 + x, y0 + y);
                *p              = blend(*p, (v & 1) ? TB_GREEN : TB_WHITE, ((v >> 1) * 15 + 3) / 7);
            }
        }
    }
}

void TB_Icon(const unsigned char *data, int w, int h, int x0, int y0, unsigned int colour) {
    int x, y, i = 0;
    if (x0 < 0 || y0 < 0 || x0 + w > vmode.width || y0 + h > vmode.height) {
        return;
    }
    for (y = 0; y < h; y++) {
        for (x = 0; x < w; x++, i++) {
            unsigned int v = (i & 1) ? (data[i >> 1] & 15) : (data[i >> 1] >> 4);
            if (v) {
                unsigned int *p = pixelAt(x0 + x, y0 + y);
                *p              = blend(*p, colour, v);
            }
        }
    }
}

// How much of a pixel is inside a corner, 0 to 15. dx and dy are pixels in from the box's corner.
static unsigned int corner(int dx, int dy, int radius) {
    int sx, sy, n = 0;
    for (sy = 0; sy < 4; sy++) {
        for (sx = 0; sx < 4; sx++) {
            int ex = radius * 8 - (dx * 8 + sx * 2 + 1), ey = radius * 8 - (dy * 8 + sy * 2 + 1);
            n += ex * ex + ey * ey <= radius * radius * 64;
        }
    }
    return n * 15 / 16;
}

static unsigned int inside(int px, int py, int w, int h, int radius) {
    if (px < 0 || py < 0 || px >= w || py >= h) {
        return 0;
    }
    px = px < w - 1 - px ? px : w - 1 - px;
    py = py < h - 1 - py ? py : h - 1 - py;
    return px < radius && py < radius ? corner(px, py, radius) : 15;
}

void TB_Box(int x0, int y0, int w, int h, int radius, int ring, unsigned int colour) {
    int x, y;
    if (x0 < 0 || y0 < 0 || x0 + w > vmode.width || y0 + h > vmode.height) {
        return;
    }
    for (y = 0; y < h; y++) {
        for (x = 0; x < w; x++) {
            unsigned int level = inside(x, y, w, h, radius);
            if (ring > 0) {
                unsigned int hole = inside(x - ring, y - ring, w - ring * 2, h - ring * 2, radius - ring);
                level             = level > hole ? level - hole : 0;
            }
            if (level) {
                unsigned int *p = pixelAt(x0 + x, y0 + y);
                *p              = level == 15 ? 0xff000000 | colour : blend(*p, colour, level);
            }
        }
    }
}

void TB_DrawZ(int x, int y) {
    drawPicture(picZ, PICZ_W, PICZ_H, x, y);
}

void TB_DrawLogo(int x, int y) {
    drawPicture(picLogo, PICLogo_W, PICLogo_H, x, y);
#ifdef SHOW_BETA_BADGE
    TB_Icon(betaShape, BETA_W, BETA_H, x + PICLogo_W + 8, y + (PICLogo_H - BETA_H) / 2, 0xe8a33d);
    TB_Icon(betaInk, BETA_W, BETA_H, x + PICLogo_W + 8, y + (PICLogo_H - BETA_H) / 2, 0x1a1206);
#endif
}

// XB-Diag pages: title on the left, full logo on the right, coloured button hints
static void diagPage(const char *title) {
    int ox = TB_OffsetX(), oy = TB_OffsetY();
    TB_FillRect(0, 0, vmode.width, vmode.height, TB_BG);
    TB_DrawLogo(ox + 600 - LOGO_SPACE, oy + 22);
    if (title != NULL) {
        TBFont font = TB_TextWidth(TB_LARGE, title) < TITLE_SPACE ? TB_LARGE : TB_TextWidth(TB_MEDIUM, title) < TITLE_SPACE ? TB_MEDIUM : TB_SMALL;
        TB_Text(font, ox + 40, oy + 46 - TB_FontHeight(font) / 2, TB_WHITE, title);
    }
    TB_FillRect(ox + 40, oy + 80, 560, 1, TB_LINE);
    VIDEO_CURSOR_POSX = vmode.xmargin << 2;
    VIDEO_CURSOR_POSY = oy + 96;
}

// Hints are separated by several spaces. One that starts with a lone A, B, X or Y gets a coloured button.
static int hints(int x, int y, const char *text) {
    char word[2] = {0, 0}, rest[64];
    int  n;
    while (*text) {
        unsigned int fill = 0;
        while (*text == ' ') {
            text++;
        }
        if (*text == 0) {
            break;
        }
        if (text[1] == ' ' && text[2] != ' ') {
            fill = *text == 'A' ? TB_GREEN : *text == 'B' ? 0xe5484d : *text == 'X' ? 0x3b8be0 : *text == 'Y' ? 0xf2c037 : 0;
        }
        if (fill) {
            word[0] = *text;
            TB_Box(x, y, 18, 18, 9, 0, fill);
            TB_Text(TB_SMALL, x + 9 - TB_TextWidth(TB_SMALL, word) / 2, y + 1, *text == 'B' || *text == 'X' ? TB_WHITE : TB_BG, word);
            x += 24;
            text += 2;
        }
        for (n = 0; *text && !(text[0] == ' ' && text[1] == ' ') && n < 63; n++) {
            rest[n] = *text++;
        }
        rest[n] = 0;
        TB_Text(TB_SMALL, x, y + 1, TB_GREY, rest);
        x += TB_TextWidth(TB_SMALL, rest) + 18;
    }
    return x;
}

static void diagFooter(const char *left, const char *right) {
    int ox = TB_OffsetX(), oy = TB_OffsetY();
    TB_FillRect(ox + 40, oy + 434, 560, 20, TB_BG);
    hints(ox + 40, oy + 435, right);
    TB_TextRight(TB_SMALL, ox + 600, oy + 436, TB_GREY, left);
}

static void benchPage(const char *title) {
    int ox = TB_OffsetX(), oy = TB_OffsetY();
    TB_FillRect(0, 0, vmode.width, vmode.height, TB_BG);
    TB_DrawLogo(ox + 40, oy + 26);
    if (title != NULL) {
        // Long titles drop to the smaller font so they do not reach the logo
        if (TB_TextWidth(TB_LARGE, title) < TITLE_SPACE) {
            TB_TextRight(TB_LARGE, ox + 600, oy + 35, TB_WHITE, title);
        } else {
            TB_TextRight(TB_TextWidth(TB_MEDIUM, title) < TITLE_SPACE ? TB_MEDIUM : TB_SMALL, ox + 600, oy + 39, TB_WHITE, title);
        }
    }
    TB_FillRect(ox + 40, oy + 82, 560, 2, TB_GREEN);
    VIDEO_CURSOR_POSX = vmode.xmargin << 2;
    VIDEO_CURSOR_POSY = oy + 96;
}

void TB_Footer(const char *left, const char *right) {
    if (tbColours == &diagColours) {
        diagFooter(left, right);
        return;
    }
    int ox = TB_OffsetX(), oy = TB_OffsetY();
    TB_FillRect(ox + 40, oy + 436, 560, 18, TB_BG);
    TB_Text(TB_SMALL, ox + 40, oy + 437, TB_GREY, left);
    TB_TextRight(TB_SMALL, ox + 600, oy + 437, TB_WHITE, right);
}


void TB_Page(const char *title) {
    if (tbColours == &diagColours) {
        diagPage(title);
    } else {
        benchPage(title);
    }
}

void TB_Row(int x, int y, int w, int h, bool selected) {
    TB_FillRect(x, y, w, h, selected ? TB_SELECT : TB_BG);
    if (selected) {
        TB_FillRect(x, y, 4, h, TB_GREEN);
    }
}

void TB_TextCentre(TBFont font, int xMiddle, int y, unsigned int colour, const char *text) {
    TB_Text(font, xMiddle - TB_TextWidth(font, text) / 2, y, colour, text);
}
