/* XB-ToolBench BIOS: the RetroModz look. GPL version 2 or later. */
#ifndef _TOOLBENCH_THEME_H_
#define _TOOLBENCH_THEME_H_

#include <stdbool.h>

// Two sets of colours: ToolBench's own, and the RetroModz XB-Diag ones
typedef struct {
    unsigned int bg, panel, green, white, grey, orange, select, line;
} TBColours;
extern const TBColours *tbColours;
#define TB_BG     (tbColours->bg)
#define TB_PANEL  (tbColours->panel)
#define TB_GREEN  (tbColours->green)
#define TB_WHITE  (tbColours->white)
#define TB_GREY   (tbColours->grey)
#define TB_ORANGE (tbColours->orange)
#define TB_SELECT (tbColours->select)
#define TB_LINE   (tbColours->line)
// Switches colours and page layout. XB-Diag turns it on, and off again when it closes.
void TB_UseDiagLook(bool on);

typedef enum { TB_SMALL, TB_MEDIUM, TB_LARGE } TBFont;

// The layout is drawn for 640x480 and centred on larger screens.
int  TB_OffsetX(void);
int  TB_OffsetY(void);

void TB_FillRect(int x, int y, int w, int h, unsigned int colour);
int  TB_TextWidth(TBFont font, const char *text);
int  TB_CharWidth(TBFont font, unsigned char c);
int  TB_FontHeight(TBFont font);
void TB_Glyph(unsigned int *dest, unsigned int pitchBytes, TBFont font, unsigned char c, unsigned int colour);
void TB_Text(TBFont font, int x, int y, unsigned int colour, const char *text);
void TB_TextRight(TBFont font, int xRight, int y, unsigned int colour, const char *text);
void TB_DrawZ(int x, int y);
void TB_DrawLogo(int x, int y);
// Background, logo and page title. Leaves the text cursor under the header.
void TB_Page(const char *title);
// Background of one menu row, with the green marker when it is selected
void TB_Row(int x, int y, int w, int h, bool selected);
void TB_TextCentre(TBFont font, int xMiddle, int y, unsigned int colour, const char *text);
void TB_Footer(const char *left, const char *right);
// Rounded box. ring > 0 draws only an outline that thick.
void TB_Box(int x, int y, int w, int h, int radius, int ring, unsigned int colour);
// Shape made of 4-bit levels, two pixels a byte
void TB_Icon(const unsigned char *data, int w, int h, int x, int y, unsigned int colour);

#endif
