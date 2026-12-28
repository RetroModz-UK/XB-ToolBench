/***************************************************************************
 *                                                                         *
 *   This program is free software; you can redistribute it and/or modify  *
 *   it under the terms of the GNU General Public License as published by  *
 *   the Free Software Foundation; either version 2 of the License, or     *
 *   (at your option) any later version.                                   *
 *                                                                         *
 ***************************************************************************/
/*
 * Redesigned icon menu, allowing icons to be added/removed at runtime.
 * 02/10/04 - David Pye dmp@davidmpye.dyndns.org
 * You should not need to edit this file in normal circumstances - icons are
 * added/removed via boot/IconMenuInit.c
 */

#include "IconMenu.h"
#include "Diagnostics.h"
#include "FlashMenuActions.h"
#include "DiagMenu.h"
#include "InfoMenuActions.h"
#include "TextMenu.h"
#include "ToolbenchTheme.h"
#include "i2c.h"
#include "BootFATX.h"
#include "BootIde.h"
#include "MenuActions.h"
#include "boot.h"
#include "config.h"
#include "cpu.h"
#include "lib/LPCMod/BootLCD.h"
#include "lib/LPCMod/BootLPCMod.h"
#include "lib/cromwell/cromString.h"
#include "lib/cromwell/cromSystem.h"
#include "lib/time/timeManagement.h"
#include "memory_layout.h"
#include "rc4.h"
#include "sha1.h"
#include "string.h"
#include "video.h"
#include "xblast/HardwareIdentifier.h"
#include "xblast/settings/xblastSettings.h"
#include "xblast/settings/xblastSettingsChangeTracker.h"
#include "xblast/settings/xblastSettingsDefs.h"


static int          iconTimeRemain = 0;
static unsigned int temp           = 1;

static void         generateIconMenuStructure(void);

ICON               *firstIcon;
ICON               *selectedIcon;

ICON               *icon512BankIcon;
ICON               *icon256BankIcon;
ICON               *iconFullTSOPBankIcon;
ICON               *iconSplitTSOPBank0Icon;
ICON               *iconSplitTSOPBank1Icon;
ICON               *advancedMenuIcon;

void                AddIcon(ICON *newIcon) {
    ICON *iconPtr     = firstIcon;
    ICON *currentIcon = NULL;

    while (iconPtr != NULL) {
        currentIcon = iconPtr;
        iconPtr     = iconPtr->nextIcon;
    }

    if (currentIcon == NULL) {
        // This is the first icon in the chain
        firstIcon = newIcon;
    } else // Append to the end of the chain
    {
        currentIcon->nextIcon = newIcon;
    }
    iconPtr               = newIcon;
    iconPtr->nextIcon     = NULL;
    iconPtr->previousIcon = currentIcon;
}

/* ---------------------------------------------------------------------
 * XB-ToolBench main screen: tabs across the top, one list under each.
 */
enum { TAB_BOOT, TAB_TEST, TAB_TOOLS, TAB_SETTINGS, TAB_POWER, TAB_COUNT };

#define MAX_ROWS   9
#define ROW_HEIGHT 28
#define LIST_TOP   130

typedef struct {
    const char *caption;
    const char *hint;
    const char *value;  // shown on the right, or NULL
    int         test;   // index into diagResults, or -1
    ICON       *icon;   // boot entries only
    void (*run)(void *);
    void *data;
} ROW;

static const char *const tabNames[TAB_COUNT] = {"Boot", "Test", "Tools", "Settings", "Power"};
static ROW               rows[MAX_ROWS];
static int               rowCount = 0, currentTab = TAB_BOOT, currentRow[TAB_COUNT];

static ROW              *addRow(const char *caption, const char *hint, void (*run)(void *), void *data) {
    ROW *row = &rows[rowCount];
    if (rowCount >= MAX_ROWS) {
        return row - 1;
    }
    memset(row, 0, sizeof(ROW));
    row->caption = caption;
    row->hint    = hint;
    row->run     = run;
    row->data    = data;
    row->test    = -1;
    rowCount++;
    return row;
}

static void addTest(const char *caption, const char *hint, const char *value, int test, void (*run)(void *)) {
    ROW *row   = addRow(caption, hint, run, NULL);
    row->value = value;
    row->test  = test;
}

// Borrow an entry that already exists in the settings menus, if this console has it
static void addFrom(TEXTMENU *menu, const char *name, const char *caption, const char *hint) {
    TEXTMENUITEM *item = menu == NULL ? NULL : menu->firstMenuItem;
    for (; item != NULL; item = item->nextMenuItem) {
        if (strcmp(item->szCaption, name) == 0) {
            addRow(caption, hint, item->functionPtr, item->functionDataPtr);
            return;
        }
    }
}

static TEXTMENU *submenu(TEXTMENU *menu, const char *name) {
    TEXTMENUITEM *item;
    for (item = menu->firstMenuItem; item != NULL; item = item->nextMenuItem) {
        if (strcmp(item->szCaption, name) == 0) {
            return (TEXTMENU *)item->functionDataPtr;
        }
    }
    return NULL;
}

static void buildRows(void) {
    TEXTMENU *all = (TEXTMENU *)advancedMenuIcon->functionDataPtr, *menu;
    ICON     *icon;

    rowCount      = 0;
    switch (currentTab) {
    case TAB_BOOT:
        generateIconMenuStructure();
        for (icon = firstIcon; icon != NULL; icon = icon->nextIcon) {
            ROW *row   = addRow(icon->szCaption,
                                icon == icon512BankIcon ? "Start the BIOS in the 512KB bank" :
                                                          "Start the BIOS on the motherboard",
                                icon->functionPtr, icon->functionDataPtr);
            row->icon  = icon;
            if (strncmp(icon->szCaption, "Boot ", 5) != 0) { // named by the owner, so say which bank it is
                row->value = icon == icon512BankIcon ? "512KB bank" : "Motherboard";
            }
        }
        addRow(DIAG_NAME, "Hardware tests and console details. No hard drive needed.", DiagMenu, NULL)->value = "Hardware tests";
        break;
    case TAB_TEST:
        addTest("Run all tests", "RAM, CPU, hard drive and fan, about 3 minutes", NULL, -1, DiagRunAll);
        addTest("64MB RAM test", "Tests the four original chips", "Original chips", DIAG_RAM64, DiagRam64);
        addTest("128MB RAM test", "Tests the four extra chips. Finds the board version by itself.", "All revisions, 1.0 to 1.6", DIAG_RAM128, DiagRam128);
        addTest("256MB RAM test", "Tests the upper half of a 256MB upgrade", "256MB upgrades only", DIAG_RAM256, DiagRam256);
        addTest("CPU stress test", "Works the CPU hard for three minutes. Stops at 75 C.", NULL, DIAG_CPU, DiagCpu);
        addTest("Hard drive test", "Health and a read check. Nothing is written.", NULL, DIAG_HDD, DiagHardDrive);
        addTest("Fan test", "Steps the fan from 20% to 100%", NULL, DIAG_FAN, DiagFan);
        addTest("Video patterns", "Colour bars, solid colours, greys and a grid", NULL, -1, DiagVideo);
        addTest("Controller test", "Buttons, sticks and triggers", NULL, -1, DiagController);
        break;
    case TAB_TOOLS:
        addFrom(all, "Flash menu", "Flash a BIOS", "Write a BIOS to a bank on the modchip");
        addFrom(all, "HDD menu", "Hard drive", "Info, lock, unlock and format");
        addFrom(all, "Tools", "EEPROM and scripts", "Back up, restore and edit the console's EEPROM");
        addFrom(all, "Info menu", "Console info", "Temperatures, video, EEPROM and flash details");
        addFrom(all, "CD menu", "CD drive", "Flash from a disc, or open the tray");
        addRow("About", "Version and credits", ShowAbout, NULL);
        break;
    case TAB_SETTINGS:
        menu = submenu(all, "System settings");
        addFrom(all, "BIOS settings", "Boot options", "What starts when you press power or eject");
        addFrom(all, "System settings", "System", "Ring colour, fan speed and regions");
        addFrom(menu, "Video settings", "Video", "Widescreen, resolutions and TV standard");
        addFrom(menu, "Network settings", "Network", "IP address for flashing over the network");
        addFrom(all, "LCD settings", "LCD", "Screen connected to the modchip");
        break;
    default:
        menu = (TEXTMENU *)submenu(all, "Power menu");
        for (TEXTMENUITEM *item = menu->firstMenuItem; item != NULL; item = item->nextMenuItem) {
            addRow(item->szCaption, strstr(item->szCaption, "without") ? "Throws away unsaved settings" : "Unsaved settings are saved first",
                   item->functionPtr, item->functionDataPtr);
        }
        break;
    }
    if (currentRow[currentTab] >= rowCount) {
        currentRow[currentTab] = 0;
    }
}

static int stripItem(int x, const char *name, const char *value) {
    int y = TB_OffsetY() + 425;
    TB_Text(TB_SMALL, x, y, TB_GREY, name);
    x += TB_TextWidth(TB_SMALL, name) + 5;
    TB_Text(TB_SMALL, x, y, TB_WHITE, value);
    return x + TB_TextWidth(TB_SMALL, value) + 15;
}

// The console's details, along the bottom
static void drawStrip(void) {
    int  x = TB_OffsetX() + 40, cpuTemp = 0, boardTemp = 0;
    char text[16];

    TB_FillRect(0, TB_OffsetY() + 418, vmode.width, 30, TB_PANEL);
    x = stripItem(x, "v", getMotherboardRevisionString());
    sprintf(text, "%u MB", xbox_ram);
    x = stripItem(x, "RAM", text);
    if (I2CGetTemperature(&cpuTemp, &boardTemp)) {
        sprintf(text, "%d C", cpuTemp);
        x = stripItem(x, "CPU", text);
        sprintf(text, "%d C", boardTemp);
        x = stripItem(x, "Board", text);
    }
    sprintf(text, "%u%%", I2CGetFanSpeed());
    x = stripItem(x, "Fan", text);
    if (tsaHarddiskInfo[0].m_fDriveExists == 0 || tsaHarddiskInfo[0].m_fAtapi) {
        stripItem(x, "HDD", "None");
    } else {
        stripItem(x, "HDD", (tsaHarddiskInfo[0].m_securitySettings & 0x0002) ? "Locked" : "Unlocked");
    }
}

static void drawTabs(void) {
    int i, x, y = TB_OffsetY() + 82;
    TB_FillRect(0, y, vmode.width, 36, TB_PANEL);
    for (i = 0; i < TAB_COUNT; i++) {
        x = TB_OffsetX() + 40 + i * 112;
        TB_TextCentre(TB_MEDIUM, x + 56, y + 4, i == currentTab ? TB_GREEN : TB_GREY, tabNames[i]);
        if (i == currentTab) {
            TB_FillRect(x + 8, y + 33, 96, 3, TB_GREEN);
        }
    }
}

static void drawRows(void) {
    int  i, x = TB_OffsetX() + 40, y;
    char note[48];

    for (i = 0; i < MAX_ROWS; i++) {
        bool         selected = i == currentRow[currentTab];
        const char  *value;
        unsigned int colour   = TB_GREY;
        y                     = TB_OffsetY() + LIST_TOP + i * ROW_HEIGHT;
        if (i >= rowCount) {
            TB_Row(x, y, 560, ROW_HEIGHT - 1, false);
            continue;
        }
        TB_Row(x, y, 560, ROW_HEIGHT - 1, selected);
        TB_Text(TB_MEDIUM, x + 16, y, selected ? TB_WHITE : TB_GREY, rows[i].caption);
        value = rows[i].value;
        if (rows[i].test >= 0 && diagResults[rows[i].test] != DIAG_NOT_RUN) {
            value  = DiagResultText(diagResults[rows[i].test]);
            colour = diagResults[rows[i].test] == DIAG_FAILED ? TB_ORANGE : diagResults[rows[i].test] == DIAG_PASSED ? TB_GREEN : TB_GREY;
        }
        if (value != NULL) {
            TB_TextRight(TB_SMALL, x + 548, y + 6, colour, value);
        }
    }
    y = TB_OffsetY() + 392;
    TB_FillRect(x, y, 560, 18, TB_BG);
    if (rowCount > 0) {
        TB_Text(TB_SMALL, x, y, TB_GREEN, rows[currentRow[currentTab]].hint);
    }

    if (temp != 0) {
        sprintf(note, "Starting in %i", iconTimeRemain);
    } else {
        unsigned char uncommittedChanges = LPCMod_CountNumberOfChangesInSettings(false, NULL);
        uncommittedChanges += generateEEPROMChangeList(false, NULL); // do not generate strings
        if (LPCMod_checkForBootScriptChanges()) {
            uncommittedChanges += 1;
        }
        if (LPCMod_checkForBackupEEPROMChange()) {
            uncommittedChanges += 1;
        }
        if (uncommittedChanges > 0) {
            sprintf(note, "Unsaved changes: %u", uncommittedChanges);
        } else {
            sprintf(note, "%s   v%s", getModchipName(), DISPLAY_VERSION);
        }
    }
    y = TB_OffsetY() + 453;
    TB_FillRect(x, y, 560, 18, TB_BG);
    TB_Text(TB_SMALL, x, y, TB_GREY, note);
    TB_TextRight(TB_SMALL, x + 560, y, TB_WHITE, "Left/Right Tab    A Select");
}

static void drawPage(void) {
    buildRows();
    TB_FillRect(0, 0, vmode.width, vmode.height, TB_BG);
    TB_DrawLogo(TB_OffsetX() + 40, TB_OffsetY() + 22);
    TB_TextRight(TB_MEDIUM, TB_OffsetX() + 600, TB_OffsetY() + 32, TB_WHITE, DISPLAY_NAME);
    drawTabs();
    drawRows();
    drawStrip();
}

static ROW *thisRow(void) {
    return &rows[currentRow[currentTab]];
}

bool IconMenu(void) {
    unsigned int COUNT_start, panelTime;
    int          oldIconTimeRemain = 0, i;
    char         bankString[20];
    unsigned int varBootTimeWait = LPCmodSettings.OSsettings.bootTimeout * 1000; // Just to have a default value.
    char         timeoutString[21];                                              // To display timeout countdown on xLCD
    timeoutString[20] = 0;

    if (LPCmodSettings.OSsettings.bootTimeout == 0 || isXBE() || LPCmodSettings.OSsettings.activeBank == BNKOS ||
        // No countdown if activeBank is set to a TSOP bank and TSOP boot icon are hidden.
        (LPCmodSettings.OSsettings.TSOPhide && (LPCmodSettings.OSsettings.activeBank == BNKTSOPSPLIT0 ||
                                                LPCmodSettings.OSsettings.activeBank == BNKTSOPSPLIT1 ||
                                                LPCmodSettings.OSsettings.activeBank == BNKFULLTSOP))) {
        varBootTimeWait = 0; // Disable boot timeout
        temp            = 0;
    }

    VIDEO_ATTR = 0xffffffff;
    currentTab = TAB_BOOT;
    buildRows();
    if (temp != 0) {
        // Counting down: stand on the bank that is about to start. If it is not there, do not count.
        for (i = 0; i < rowCount && (rows[i].icon == NULL || rows[i].icon->bankID != LPCmodSettings.OSsettings.activeBank); i++)
            ;
        if (i < rowCount) {
            currentRow[TAB_BOOT] = i;
        } else {
            varBootTimeWait = 0;
            temp            = 0;
        }
    }
    drawPage();

    COUNT_start = getMS();
    panelTime   = COUNT_start;
    int changed = 1;
    // Main menu event loop.
    while (cromwellLoop()) {
        int  tab      = currentTab;
        bool activate = false;

        if (risefall_xpad_BUTTON(TRIGGER_XPAD_PAD_DOWN) == 1) {
            if (rowCount > 0) {
                currentRow[currentTab] = (currentRow[currentTab] + 1) % rowCount;
            }
            changed = 1;
            temp    = 0;
        } else if (risefall_xpad_BUTTON(TRIGGER_XPAD_PAD_UP) == 1) {
            if (rowCount > 0) {
                currentRow[currentTab] = (currentRow[currentTab] + rowCount - 1) % rowCount;
            }
            changed = 1;
            temp    = 0;
        } else if (risefall_xpad_BUTTON(TRIGGER_XPAD_PAD_RIGHT) == 1 || risefall_xpad_BUTTON(TRIGGER_XPAD_TRIGGER_RIGHT) == 1) {
            tab = (currentTab + 1) % TAB_COUNT;
        } else if (risefall_xpad_BUTTON(TRIGGER_XPAD_PAD_LEFT) == 1 || risefall_xpad_BUTTON(TRIGGER_XPAD_TRIGGER_LEFT) == 1) {
            tab = (currentTab + TAB_COUNT - 1) % TAB_COUNT;
        }
        if (tab != currentTab) {
            currentTab = tab;
            temp       = 0;
            buildRows();
            drawTabs();
            changed = 1;
        }

        // Any press above stops the countdown.
        if (temp != 0) {
            temp              = getMS() - COUNT_start;
            temp              = temp ? temp : 1;
            oldIconTimeRemain = iconTimeRemain;
            iconTimeRemain    = temp < varBootTimeWait ? (varBootTimeWait - temp) / 1000 : 0;
            if (oldIconTimeRemain != iconTimeRemain) {
                changed = 1;
            }
        }

        activate = risefall_xpad_BUTTON(TRIGGER_XPAD_KEY_A) == 1 || risefall_xpad_STATE(XPAD_STATE_START) == 1 ||
                   (temp > varBootTimeWait && varBootTimeWait > 0);
        if (activate && rowCount > 0) {
            ROW *row = thisRow();
            temp     = 0;
            BootVideoClearScreen(&jpegBackdrop, 0, 0xffff);

            // Display custom boot message on LCD
            if (xLCD.enable == 1 && row->icon != NULL) {
                if (LPCmodSettings.LCDsettings.displayMsgBoot == 0) {
                    xLCD.Command(DISP_CLEAR);
                } else if (LPCmodSettings.LCDsettings.customTextBoot == 0) {
                    if (LPCmodSettings.LCDsettings.displayBIOSNameBoot == 0) {
                        xLCD.ClearLine(1);
                    } else {
                        LPCMod_LCDBankString(bankString, row->icon->bankID);
                        xLCD.PrintLine[1](CENTERSTRING, bankString);
                    }
                    xLCD.ClearLine(2);
                }
            }
            if (row->run != NULL) {
                row->run(row->data);
            }
            // If we come back to this menu, everything needs drawing again
            drawPage();
            changed = 1;
        }

        // Keep the temperatures and fan up to date
        if (getMS() - panelTime > 3000) {
            panelTime = getMS();
            drawStrip();
        }

        if (changed) {
            drawRows();
            if (xLCD.enable == 1 && LPCmodSettings.LCDsettings.customTextBoot == 0 && rowCount > 0) {
                xLCD.PrintLine[1](CENTERSTRING, (char *)thisRow()->caption);
                if (LPCmodSettings.LCDsettings.nbLines >= 4) {
                    if (temp != 0) {
                        sprintf(timeoutString, "Auto boot in %ds", iconTimeRemain);
                        xLCD.PrintLine[2](CENTERSTRING, timeoutString);
                    } else {
                        xLCD.ClearLine(2);
                    }
                    xLCD.ClearLine(3);
                }
            }
            changed = 0;
        }
    }

    return 1; // Always return 1 to stay in while loop in BootResetAction.
}

static void generateIconMenuStructure(void) {
    firstIcon                        = NULL;

    icon512BankIcon->nextIcon        = NULL;
    icon256BankIcon->nextIcon        = NULL;
    iconFullTSOPBankIcon->nextIcon   = NULL;
    iconSplitTSOPBank0Icon->nextIcon = NULL;
    iconSplitTSOPBank1Icon->nextIcon = NULL;
    advancedMenuIcon->nextIcon       = NULL;

    if (TSOPRecoveryMode == false) // Do not try to boot anything if in TSOP recovery.
    {
        if (isXBlastCompatible()) {
            // 512 bank
            if (strlen(LPCmodSettings.OSsettings.biosName512Bank) > 0) {
                icon512BankIcon->szCaption = LPCmodSettings.OSsettings.biosName512Bank;
            } else {
                icon512BankIcon->szCaption = "Boot 512KB bank";
            }
            AddIcon(icon512BankIcon);

            // The 256KB slot is hidden, so it is not listed
        }

        if (LPCmodSettings.OSsettings.TSOPhide == false) {
            if (isPureXBlast() && LPCmodSettings.OSsettings.TSOPcontrol) {
                if (strlen(LPCmodSettings.OSsettings.biosNameTSOPFullSplit0) > 0) {
                    iconSplitTSOPBank0Icon->szCaption = LPCmodSettings.OSsettings.biosNameTSOPFullSplit0;
                } else {
                    iconSplitTSOPBank0Icon->szCaption = "Boot onboard Bank0";
                }
                AddIcon(iconSplitTSOPBank0Icon);

                if (strlen(LPCmodSettings.OSsettings.biosNameTSOPSplit1) > 0) {
                    iconSplitTSOPBank1Icon->szCaption = LPCmodSettings.OSsettings.biosNameTSOPSplit1;
                } else {
                    iconSplitTSOPBank1Icon->szCaption = "Boot onboard Bank1";
                }
                AddIcon(iconSplitTSOPBank1Icon);
            } else // No split.
            {
                if (strlen(LPCmodSettings.OSsettings.biosNameTSOPFullSplit0) > 0) {
                    iconFullTSOPBankIcon->szCaption = LPCmodSettings.OSsettings.biosNameTSOPFullSplit0;
                } else {
                    iconFullTSOPBankIcon->szCaption = "Boot onboard BIOS";
                }
                AddIcon(iconFullTSOPBankIcon);
            }
        }
    }
}
