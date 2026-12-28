/***************************************************************************
 *                                                                         *
 *   This program is free software; you can redistribute it and/or modify  *
 *   it under the terms of the GNU General Public License as published by  *
 *   the Free Software Foundation; either version 2 of the License, or     *
 *   (at your option) any later version.                                   *
 *                                                                         *
 ***************************************************************************/

#include "ToolbenchTheme.h"
#include "InfoMenuActions.h"
#include "BootEEPROM.h"
#include "FlashUi.h"
#include "MenuActions.h"
#include "boot.h"
#include "i2c.h"
#include "lib/LPCMod/BootLPCMod.h"
#include "lib/LPCMod/xblastDebug.h"
#include "lib/cromwell/cromString.h"
#include "lib/time/timeManagement.h"
#include "string.h"
#include "video.h"
#include "xblast/settings/xblastSettingsChangeTracker.h"
#include "xblast/settings/xblastSettingsImportExport.h"
#include <stddef.h>

void ShowTemperature(void *whatever) {
    int c, cx;
    int f, fx;
    UiHeader("Temperature");
    I2CGetTemperature(&c, &cx);
    f          = ((9.0 / 5.0) * c) + 32.0;
    fx         = ((9.0 / 5.0) * cx) + 32.0;
    VIDEO_ATTR = 0xffc8c8c8;
    printk("\n           CPU temperature: ");
    VIDEO_ATTR = 0xff6db92b;
    printk("%d°C / %d°F", c, f);
    VIDEO_ATTR = 0xffc8c8c8;
    printk("\n           Board temperature: ");
    VIDEO_ATTR = 0xff6db92b;
    printk("%d°C / %d°F", cx, fx);
    UIFooter();
}

void ShowVideo(void *whatever) {
    UiHeader("Video");
    VIDEO_ATTR = 0xffc8c8c8;
    printk("\n           Encoder: ");
    VIDEO_ATTR = 0xff6db92b;
    printk("%s  ", VideoEncoderName());
    VIDEO_ATTR = 0xffc8c8c8;
    printk("Cable: ");
    VIDEO_ATTR = 0xff6db92b;
    printk("%s  ", AvCableName());
    UIFooter();
}

void ShowEeprom(void *whatever) {
    UiHeader("EEPROM");
    BootEepromPrintInfo();
    UIFooter();
}

void ShowFlashChip(void *whatever) {
    UiHeader("Flash device");
    BootShowFlashDevice();
    UIFooter();
}

void ShowSMC(void *unused) {
    UiHeader("SMC");
    VIDEO_ATTR = 0xffc8c8c8;

    printk("           SMC version string: ");
    WriteToSMBus(0x10, 1, 1, 0);
    uint32_t data;
    ReadfromSMBus(0x10, 1, 1, &data);
    printk("%c", (char)data);
    ReadfromSMBus(0x10, 1, 1, &data);
    printk("%c", (char)data);
    ReadfromSMBus(0x10, 1, 1, &data);
    printk("%c", (char)data);
    printk("\n");

    UIFooter();
}

// XB-ToolBench: credits screen
void ShowAbout(void *whatever) {
    static const char *const who[][2] = {
        {"XBlast OS", "psyko_chewbacca / bennydiamond"},
        {"RAM tester", "Prehistoricman"},
        {"OS updates", "edlf"},
        {"XbDiag", "Darkone83"},
        {"Cromwell", "Xbox Linux Project"},
        {"Gentoox Loader", "The Gentoox team"},
        {"Font", "Chakra Petch project (OFL)"},
    };
    int x = TB_OffsetX() + 40, y = TB_OffsetY(), i;

    UiHeader("About");
    TB_Text(TB_LARGE, x, y + 98, TB_WHITE, DISPLAY_NAME);
    TB_Text(TB_SMALL, x, y + 132, TB_GREY, "Version " DISPLAY_VERSION " by RetroModz");
    TB_Text(TB_MEDIUM, x, y + 168, TB_GREEN, "With thanks to");
    for (i = 0; i < 7; i++) {
        TB_Text(TB_SMALL, x, y + 204 + i * 24, TB_WHITE, who[i][0]);
        TB_Text(TB_SMALL, x + 140, y + 204 + i * 24, TB_GREY, who[i][1]);
    }
    TB_Text(TB_SMALL, x, y + 392, TB_GREY, "Free software under GPL version 2. No warranty.");
    TB_DrawZ(x + 460, y + 200);
    UIFooter();
}
