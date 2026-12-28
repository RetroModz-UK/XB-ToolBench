#include "ProgressBar.h"
#include "ToolbenchTheme.h"
#include "boot.h"

void DisplayProgressBar(int currentVal, int maxVal, unsigned long color) {
    int x = TB_OffsetX() + 40, y = TB_OffsetY() + 396;

    if (maxVal < 2) {
        return;
    }
    if (currentVal > maxVal) {
        currentVal = maxVal;
    }
    TB_FillRect(x, y, 560, 22, TB_PANEL);
    TB_FillRect(x, y, 560 * currentVal / maxVal, 22, TB_GREEN);
}
