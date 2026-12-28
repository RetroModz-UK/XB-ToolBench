/***************************************************************************
 *                                                                         *
 *   This program is free software; you can redistribute it and/or modify  *
 *   it under the terms of the GNU General Public License as published by  *
 *   the Free Software Foundation; either version 2 of the License, or     *
 *   (at your option) any later version.                                   *
 *                                                                         *
 ***************************************************************************/

#include "ConfirmDialog.h"
#include "ToolbenchTheme.h"
#include "boot.h"
#include "cromwell.h"
#include "lib/LPCMod/xblastDebug.h"
#include "lib/cromwell/cromSystem.h"
#include "string.h"
#include "video.h"

#define ComparebufSize 100
char bypassConfirmDialog[ComparebufSize]; // Arbitrary length

bool ConfirmDialog(char *string, bool critical) {
    unsigned int yPos         = 120;
    unsigned int stringLength = strlen(string);
    bool         result       = true; // True = cancel.

    stringLength              = stringLength > ComparebufSize ? ComparebufSize : stringLength;
    if (strncmp(string, bypassConfirmDialog, stringLength) == false && critical == false) {
        return false;
    }

    TB_Page("Are you sure?");
    yPos = TB_OffsetY() + 190;
    TB_FillRect(TB_OffsetX() + 40, yPos, 560, 70, TB_ORANGE);
    TB_Text(TB_TextWidth(TB_MEDIUM, string) < 530 ? TB_MEDIUM : TB_SMALL, TB_OffsetX() + 56, yPos + 22, TB_BG, string);
    TB_Footer("Hold Start to confirm", "Back to cancel");

    while (cromwellLoop()) {
        if (risefall_xpad_STATE(XPAD_STATE_START)) // white button
        {
            debugSPIPrint(DEBUG_GENERAL_UI, "All correct buttons pressed. Accepting.\n");
            strncpy(bypassConfirmDialog, string, stringLength);
            result = false;
            break;
        }

        if (risefall_xpad_STATE(XPAD_STATE_BACK) == 1) {
            break;
        }
    }
    BootVideoClearScreen(&jpegBackdrop, 0, 0xffff);

    return result;
}
