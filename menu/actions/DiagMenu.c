/***************************************************************************
 *   XB-Diag: tile menu, system info and SMBus scan.          *
 *   Layout, device list and test ideas follow XbDiag by Darkone83 (MIT    *
 *   licence, see LICENSE-XbDiag.txt) in its RetroModz theme. The code is  *
 *   new, because XbDiag needs the Microsoft kernel.                       *
 *   This program is free software; you can redistribute it and/or modify  *
 *   it under the terms of the GNU General Public License as published by  *
 *   the Free Software Foundation; either version 2 of the License, or     *
 *   (at your option) any later version.                                   *
 ***************************************************************************/
#include "DiagMenu.h"
#include "BootEEPROM.h"
#include "BootIde.h"
#include "DiagIcons.h"
#include "Diagnostics.h"
#include "MenuActions.h"
#include "ResetMenuActions.h"
#include "ToolbenchTheme.h"
#include "boot.h"
#include "i2c.h"
#include "lib/cromwell/cromSystem.h"
#include "lib/time/timeManagement.h"
#include "string.h"
#include "video.h"
#include "xblast/HardwareIdentifier.h"

#define TB_RED 0xf0554a

static bool pressed(unsigned char button) {
    return risefall_xpad_BUTTON(button) == 1;
}

static bool wantsOut(void) {
    return pressed(TRIGGER_XPAD_KEY_B) || risefall_xpad_STATE(XPAD_STATE_BACK) == 1;
}

// Text that stops before it runs into the next column
static void textIn(int x, int y, int width, unsigned int colour, const char *text) {
    char part[64];
    strncpy(part, text, sizeof(part) - 1);
    part[sizeof(part) - 1] = 0;
    while (part[0] && TB_TextWidth(TB_SMALL, part) > width) {
        part[strlen(part) - 1] = 0;
    }
    TB_Text(TB_SMALL, x, y, colour, part);
}

/* ---------------------------------------------------------------- SMBus */

// One read, one try. The driver's own read retries 50 times and can wait forever, which is
// no good when most addresses are empty. Interrupts wait, because their handler uses this bus too.
static bool busRead(unsigned char address, unsigned char reg, unsigned char *value) {
    unsigned int  flags;
    int           wait;
    unsigned char status = 0;
    bool          ok     = false;

    __asm__ __volatile__("pushfl\n popl %0\n cli" : "=r"(flags) : : "memory");
    for (wait = 0; wait < 500 && (IoInputWord(I2C_IO_BASE + 0) & 0x0800); wait++) {
        wait_us_blocking(10);
    }
    if (wait < 500) {
        IoOutputByte(I2C_IO_BASE + 4, (address << 1) | 1);
        IoOutputByte(I2C_IO_BASE + 8, reg);
        IoOutputWord(I2C_IO_BASE + 0, IoInputWord(I2C_IO_BASE + 0)); // clear old errors
        IoOutputByte(I2C_IO_BASE + 2, 0x0a);
        for (wait = 0; wait < 1000; wait++) {
            status = IoInputByte(I2C_IO_BASE + 0);
            if (status & 0x37) {
                break;
            }
            wait_us_blocking(10);
        }
        if ((status & 0x10) && !(status & 0x27)) {
            *value = IoInputByte(I2C_IO_BASE + 6);
            ok     = true;
        }
        IoOutputWord(I2C_IO_BASE + 0, IoInputWord(I2C_IO_BASE + 0));
    }
    __asm__ __volatile__("pushl %0\n popfl" : : "r"(flags) : "memory", "cc");
    return ok;
}

typedef struct {
    unsigned char reg;
    const char   *name;
} Reg;

typedef struct {
    unsigned char address;
    const char   *name, *about;
    Reg           regs[8];
} Device;

#define ENCODER_REGS {{0x00, "Chip ID"}, {0x01, "Power"}, {0x11, "Mode"}, {0x30, "Output mode"}}

static const Device devices[] = {
    {0x10, "System controller (SMC)", "Power, AV pack, eject, fan, front light and temperatures",
     {{0x01, "Version"}, {0x03, "Tray"}, {0x04, "AV pack"}, {0x09, "CPU temp"}, {0x0a, "Board temp"}, {0x10, "Fan speed"}, {0x06, "Fan mode"}}},
    {0x45, "Conexant video encoder", "CX25871, on 1.0 to 1.3 boards", ENCODER_REGS},
    {0x4c, "Temperature sensor", "ADM1032, reads the board and the CPU. 1.0 to 1.5 boards.",
     {{0x00, "Board temp"}, {0x01, "CPU temp"}, {0x10, "CPU fraction"}, {0x02, "Status"}, {0x05, "Board high"}, {0x07, "CPU high"}, {0x19, "CPU limit"}, {0x20, "Board limit"}}},
    {0x54, "EEPROM", "Serial number, region, MAC address and hard drive key",
     {{0x34, "Serial 1"}, {0x35, "Serial 2"}, {0x40, "MAC 1"}, {0x41, "MAC 2"}, {0x42, "MAC 3"}, {0x43, "MAC 4"}, {0x44, "MAC 5"}, {0x45, "MAC 6"}}},
    {0x5a, "XB-HDMI board", "RetroModz HDMI board", {{0x00, "Hello"}, {0x01, "Version 1"}, {0x02, "Version 2"}, {0x03, "Version 3"}}},
    {0x68, "Clock add-on (X-RTC)", "DS1307 battery clock, an optional extra",
     {{0x00, "Seconds"}, {0x01, "Minutes"}, {0x02, "Hours"}, {0x07, "Control"}}},
    {0x69, "Clock chip or X-HD", "ICS clock generator, or an X-HD HDMI board at the same address",
     {{0x00, "Byte 0"}, {0x01, "Byte 1"}, {0x02, "Byte 2"}, {0x03, "Byte 3"}, {0x04, "Byte 4"}, {0x05, "Byte 5"}}},
    {0x6a, "Focus video encoder", "FS454 or FS455, on 1.4 and 1.5 boards", {{0}}},
    {0x70, "Xcalibur video encoder", "On 1.6 boards", {{0}}},
    {0x43, "HDMI board", "Internal HDMI add-on", {{0x57, "Version 1"}, {0x58, "Version 2"}, {0x59, "Version 3"}}},
    {0x44, "HDMI board", "Internal HDMI add-on", {{0x57, "Version 1"}, {0x58, "Version 2"}, {0x59, "Version 3"}}},
    {0x27, "LCD screen", "PCF8574 adapter for character screens", {{0}}},
    {0x3c, "OLED screen", "SSD1306 or SSD1309", {{0}}},
    {0x3d, "OLED screen", "SSD1306 or SSD1309", {{0}}},
};
#define DEVICE_COUNT ((int)(sizeof(devices) / sizeof(devices[0])))

enum { BUS_WAITING, BUS_EMPTY, BUS_FOUND, BUS_RESERVED };
static unsigned char bus[128];

static const Device *deviceAt(int address) {
    int i;
    for (i = 0; i < DEVICE_COUNT; i++) {
        if (devices[i].address == address) {
            return &devices[i];
        }
    }
    return NULL;
}

static bool is16(void) {
    return getMotherboardRevision() == XboxMotherboardRevision_1_6;
}

static void busProbe(int address) {
    // The Xcalibur is easily upset, so it is asked once and the answer is kept
    static int    xcalibur = -1;
    unsigned char value;
    bool          found;
    if (address == 0x70 && xcalibur >= 0) {
        found = xcalibur;
    } else {
        if (is16()) {
            wait_us_blocking(500);
        }
        found = busRead(address, 0, &value);
        if (is16()) {
            wait_us_blocking(address == 0x70 ? 800 : 300);
        }
    }
    if (address == 0x70) {
        xcalibur = found;
    }
    bus[address] = found ? BUS_FOUND : BUS_EMPTY;
}

static void busCell(int address, bool cursor) {
    int          x = TB_OffsetX() + 40 + (address & 15) * 35, y = TB_OffsetY() + 92 + (address >> 4) * 21;
    unsigned int back = TB_PANEL, ink = 0x707a7f;
    char         text[4];
    if (bus[address] == BUS_FOUND) {
        back = deviceAt(address) ? TB_GREEN : TB_ORANGE;
        ink  = TB_BG;
    } else if (bus[address] != BUS_EMPTY) {
        back = TB_BG;
        ink  = 0x4a555b;
    }
    TB_FillRect(x, y, 34, 20, cursor ? TB_WHITE : back);
    if (cursor) {
        TB_FillRect(x + 2, y + 2, 30, 16, back);
    }
    sprintf(text, "%02X", address);
    TB_Text(TB_SMALL, x + 17 - TB_TextWidth(TB_SMALL, text) / 2, y + 2, ink, text);
}

static void busDetails(int address, bool registers) {
    int           x = TB_OffsetX() + 40, y = TB_OffsetY() + 294, i;
    const Device *device = deviceAt(address);
    char          text[48];
    unsigned char value;

    TB_FillRect(x, y, 560, 128, TB_PANEL);
    sprintf(text, "0x%02X", address);
    TB_Text(TB_MEDIUM, x + 14, y + 8, TB_WHITE, text);
    if (bus[address] == BUS_FOUND) {
        TB_Text(TB_MEDIUM, x + 84, y + 8, device ? TB_GREEN : TB_ORANGE, device ? device->name : "Unknown device");
        if (!registers) {
            textIn(x + 14, y + 42, 530, TB_GREY, device ? device->about : "Something answers here, but it is not on the list.");
            textIn(x + 14, y + 64, 530, TB_GREY, address == 0x70 ? "Its registers are left alone, because reading them can upset a 1.6." : "Press A to read its registers.");
            return;
        }
        for (i = 0; i < 8; i++) {
            Reg reg = {i, NULL};
            if (device != NULL && device->regs[0].name != NULL) {
                reg = device->regs[i];
                if (reg.name == NULL) {
                    break;
                }
            } else if (i >= 4) {
                break;
            }
            if (reg.name == NULL) {
                sprintf(text, "Register %02X", reg.reg);
            } else {
                strcpy(text, reg.name);
            }
            TB_Text(TB_SMALL, x + 14 + (i & 1) * 270, y + 42 + (i >> 1) * 20, TB_GREY, text);
            if (busRead(address, reg.reg, &value)) {
                sprintf(text, "0x%02X  (%u)", value, value);
            } else {
                strcpy(text, "No answer");
            }
            TB_Text(TB_SMALL, x + 134 + (i & 1) * 270, y + 42 + (i >> 1) * 20, TB_WHITE, text);
        }
        return;
    }
    textIn(x + 84, y + 13, 460, TB_GREY,
           bus[address] == BUS_RESERVED ? "Reserved address, never tested" :
           bus[address] == BUS_WAITING  ? "Not checked yet" :
           device                       ? "Nothing here" :
                                          "Empty");
    if (device != NULL && bus[address] == BUS_EMPTY) {
        sprintf(text, "This is where the %s would be.", device->name);
        textIn(x + 14, y + 42, 530, TB_GREY, text);
        textIn(x + 14, y + 64, 530, TB_GREY, device->about);
    }
}

static void busSummary(void) {
    int  i, found = 0, x = TB_OffsetX() + 40, y = TB_OffsetY() + 268;
    char text[48];
    for (i = 0; i < 128; i++) {
        found += bus[i] == BUS_FOUND;
    }
    TB_FillRect(x, y, 560, 20, TB_BG);
    sprintf(text, "%d found", found);
    TB_Text(TB_SMALL, x, y + 2, TB_WHITE, text);
    TB_FillRect(x + 330, y + 4, 12, 12, TB_GREEN);
    TB_Text(TB_SMALL, x + 348, y + 2, TB_GREY, "Known");
    TB_FillRect(x + 420, y + 4, 12, 12, TB_ORANGE);
    TB_Text(TB_SMALL, x + 438, y + 2, TB_GREY, "Not on the list");
}

static void busStart(void) {
    int i;
    for (i = 0; i < 128; i++) {
        bus[i] = i < 8 || i >= 0x78 ? BUS_RESERVED : BUS_WAITING;
        busCell(i, false);
    }
}

static void smbusScan(void *ignored) {
    int  cursor = 0x10, next = 8, move;
    bool registers = false;

    UiHeader("SMBus scan");
    busStart();
    busCell(cursor, true);
    busSummary();
    busDetails(cursor, false);
    TB_Footer("", "A Registers    X Scan again    B Back");
    while (cromwellLoop()) {
        if (next < 0x78) {
            busProbe(next);
            busCell(next, next == cursor);
            if (next == cursor) {
                busDetails(cursor, false);
            }
            if (bus[next] == BUS_FOUND) {
                busSummary();
            }
            next++;
        }
        move = pressed(TRIGGER_XPAD_PAD_LEFT) ? -1 : pressed(TRIGGER_XPAD_PAD_RIGHT) ? 1 : pressed(TRIGGER_XPAD_PAD_UP) ? -16 : pressed(TRIGGER_XPAD_PAD_DOWN) ? 16 : 0;
        if (move) {
            busCell(cursor, false);
            cursor    = (cursor + move) & 127;
            registers = false;
            busCell(cursor, true);
            busDetails(cursor, false);
        }
        if (pressed(TRIGGER_XPAD_KEY_A) && bus[cursor] == BUS_FOUND && cursor != 0x70) {
            registers = !registers;
            busDetails(cursor, registers);
        }
        if (pressed(TRIGGER_XPAD_KEY_X)) {
            registers = false;
            next      = 8;
            busStart();
            busCell(cursor, true);
            busSummary();
            busDetails(cursor, false);
        }
        if (wantsOut()) {
            return;
        }
    }
}

/* ---------------------------------------------------------- System info */

static void cpuid(unsigned int leaf, unsigned int r[4]) {
    __asm__ __volatile__("cpuid" : "=a"(r[0]), "=b"(r[1]), "=c"(r[2]), "=d"(r[3]) : "a"(leaf), "c"(0));
}

static void cpuName(char *out) {
    unsigned int r[4], model;
    char         brand[49];
    int          i;
    memset(brand, 0, sizeof(brand));
    cpuid(0x80000000u, r);
    if (r[0] >= 0x80000004u) {
        for (i = 0; i < 3; i++) {
            cpuid(0x80000002u + i, r);
            memcpy(brand + i * 16, r, 16);
        }
    }
    cpuid(1, r);
    model = (r[0] >> 4) & 0xff;
    if (((r[0] >> 8) & 15) == 6 && (model & 15) == 8) {
        strcpy(out, strstr(brand, "Celeron") ? "Celeron (Coppermine)" : "Pentium III 128K");
    } else if (((r[0] >> 8) & 15) == 6 && (model & 15) == 11) {
        strcpy(out, strstr(brand, "Celeron") ? "Celeron (Tualatin)" : "Tualatin 512K upgrade");
    } else {
        sprintf(out, "Unknown (%08X)", r[0]);
    }
}

// Copies a drive's name without the spaces it is padded with
static void trimmed(char *out, const unsigned char *in, int length) {
    while (length > 0 && *in == ' ') {
        in++;
        length--;
    }
    while (length > 0 && (in[length - 1] == ' ' || in[length - 1] == 0)) {
        length--;
    }
    memcpy(out, in, length);
    out[length] = 0;
}

static int rowY[2];

static void heading(int column, const char *name) {
    int x = TB_OffsetX() + 40 + column * 288;
    if (rowY[column] > 92) {
        rowY[column] += 7;
    }
    TB_Text(TB_SMALL, x, TB_OffsetY() + rowY[column], TB_GREEN, name);
    TB_FillRect(x, TB_OffsetY() + rowY[column] + 18, 272, 1, TB_LINE);
    rowY[column] += 22;
}

static void item(int column, const char *name, const char *value, unsigned int colour) {
    int x = TB_OffsetX() + 40 + column * 288, y = TB_OffsetY() + rowY[column];
    TB_FillRect(x, y, 272, 18, TB_BG);
    TB_Text(TB_SMALL, x, y, TB_GREY, name);
    textIn(x + 78, y, 194, colour, value);
    rowY[column] += 18;
}

static void hdmiBoard(char *out) {
    unsigned char mode, a, b, c, address = 0x44;
    if (busRead(0x5a, 0, &mode) && mode == 'X') { // XB-HDMI says hello with an X
        a = b = c = 0;
        busRead(0x5a, 1, &a);
        busRead(0x5a, 2, &b);
        busRead(0x5a, 3, &c);
        sprintf(out, "XB-HDMI %u.%u.%u", a, b, c);
    } else if (busRead(0x44, 0, &mode) || (address = 0x43, busRead(0x43, 0, &mode))) {
        a = b = c = 0;
        busRead(address, 0x57, &a);
        busRead(address, 0x58, &b);
        busRead(address, 0x59, &c);
        sprintf(out, "Version %u.%u.%u", a, b, c);
    } else if (!is16() && busRead(0x69, 5, &mode) && (mode == 1 || mode == 2)) {
        a = b = c = 0;
        busRead(0x69, 1, &a);
        busRead(0x69, 2, &b);
        busRead(0x69, 3, &c);
        sprintf(out, "X-HD %u.%u.%u", a, b, c);
    } else {
        strcpy(out, "Not found");
    }
}

static void systemInfo(void *ignored) {
    const tsHarddiskInfo *drive = &tsaHarddiskInfo[0];
    char                  text[64], encoder[24];
    unsigned char         id = 0, value;
    unsigned int          shown = 0;
    int                   thermalY, cpu, board;
    bool                  hasDrive = drive->m_fDriveExists && !drive->m_fAtapi;

    UiHeader("System info");
    TB_Footer("", "B Back");
    rowY[0] = rowY[1] = 92;

    heading(0, "CPU");
    sprintf(text, "%u MHz", getCPUSPeedInMHz());
    item(0, "Speed", text, TB_WHITE);
    cpuName(text);
    item(0, "Type", text, TB_WHITE);

    heading(0, "Memory");
    sprintf(text, "%u MB", xbox_ram);
    item(0, "Total", text, TB_WHITE);
    item(0, "Chips", xbox_ram > 64 ? "Upgraded" : "Original four", TB_WHITE);

    strcpy(encoder, VideoEncoderName());
    if (busRead(0x6a, 0, &id)) {
        strcpy(encoder, id == 0x09 ? "Focus FS455" : id == 0x54 ? "Focus FS454" : "Focus");
    }
    heading(0, "Board");
    strcpy(text, getMotherboardRevisionString());
    if (getMotherboardRevision() == XboxMotherboardRevision_1_4 && (id == 0x09 || id == 0x54)) {
        strcpy(text, id == 0x09 ? "1.5" : "1.4");
    }
    item(0, "Version", text, TB_GREEN);
    memcpy(text, eeprom.SerialNumber, 12);
    text[12] = 0;
    item(0, "Serial", text, TB_WHITE);
    sprintf(text, "%02X:%02X:%02X:%02X:%02X:%02X", eeprom.MACAddress[0], eeprom.MACAddress[1], eeprom.MACAddress[2],
            eeprom.MACAddress[3], eeprom.MACAddress[4], eeprom.MACAddress[5]);
    item(0, "MAC", text, TB_WHITE);
    item(0, "Modchip", getModchipName(), TB_WHITE);
    hdmiBoard(text);
    item(0, "HDMI", text, TB_WHITE);
    item(0, "Clock", busRead(0x68, 0, &value) ? "X-RTC fitted" : "No add-on", TB_WHITE);
    item(0, "Screen", busRead(0x3c, 0, &value) || busRead(0x3d, 0, &value) || busRead(0x27, 0, &value) ? "Fitted" : "No add-on", TB_WHITE);

    heading(1, "Video");
    item(1, "Encoder", encoder, TB_WHITE);
    item(1, "Cable", AvCableName(), TB_WHITE);
    sprintf(text, "%d x %d", vmode.width, vmode.height);
    item(1, "Picture", text, TB_WHITE);

    heading(1, "Temperature");
    thermalY = rowY[1];
    rowY[1] += 18 * 3;

    heading(1, "Hard drive");
    if (!hasDrive) {
        item(1, "Model", "None found", TB_ORANGE);
    } else {
        trimmed(text, drive->m_szIdentityModelNumber, 40);
        item(1, "Model", text, TB_WHITE);
        trimmed(text, drive->m_szSerial, 20);
        item(1, "Serial", text, TB_WHITE);
        sprintf(text, "%u GB", (unsigned int)(((uint64_t)(unsigned int)(drive->m_dwCountSectorsTotal >> 11) * 1048576) / 1000000000));
        item(1, "Size", text, TB_WHITE);
        item(1, "Lock", (drive->m_securitySettings & 0x0002) ? "Locked" : "Unlocked", (drive->m_securitySettings & 0x0002) ? TB_ORANGE : TB_WHITE);
        // Only a yes means anything: SATA adapters do not report the cable
        item(1, "Cable", drive->m_bCableConductors == 80 ? "80-wire" : "Not reported", TB_WHITE);
    }

    while (cromwellLoop()) {
        if (shown == 0 || getMS() - shown > 2000) {
            shown   = getMS() | 1;
            rowY[1] = thermalY;
            cpu = board = 0;
            I2CGetTemperature(&cpu, &board);
            sprintf(text, "%d C", cpu);
            item(1, "CPU", cpu > 0 && cpu < 120 ? text : "No reading", cpu >= 65 ? TB_ORANGE : TB_WHITE);
            sprintf(text, "%d C", board);
            item(1, "Board", board > 0 && board < 120 ? text : "No reading", board >= 60 ? TB_ORANGE : TB_WHITE);
            sprintf(text, "%u%%", I2CGetFanSpeed());
            item(1, "Fan", text, TB_WHITE);
        }
        if (wantsOut()) {
            return;
        }
    }
}

/* --------------------------------------------------------- Memory tests */

static void memoryTests(void *ignored) {
    static const struct {
        const char *name, *about;
        DiagTest    test;
        void (*run)(void *);
    } list[3] = {
        {"64MB test", "The four original chips", DIAG_RAM64, DiagRam64},
        {"128MB test", "The four extra chips on an upgraded board", DIAG_RAM128, DiagRam128},
        {"256MB test", "The upper half of a 256MB upgrade", DIAG_RAM256, DiagRam256},
    };
    int  selected = 0, i;
    bool draw     = true;
    char text[48];

    while (cromwellLoop()) {
        if (draw) {
            draw = false;
            UiHeader("Memory test");
            sprintf(text, "Board %s, %u MB found", getMotherboardRevisionString(), xbox_ram);
            TB_Text(TB_SMALL, TB_OffsetX() + 40, TB_OffsetY() + 96, TB_GREY, text);
            for (i = 0; i < 3; i++) {
                int        x = TB_OffsetX() + 40, y = TB_OffsetY() + 124 + i * 78;
                DiagResult r = diagResults[list[i].test];
                TB_Box(x, y, 560, 68, 8, 0, i == selected ? TB_SELECT : TB_PANEL);
                if (i == selected) {
                    TB_Box(x, y, 560, 68, 8, 2, TB_GREEN);
                }
                TB_Text(TB_MEDIUM, x + 18, y + 10, TB_WHITE, list[i].name);
                TB_Text(TB_SMALL, x + 18, y + 40, TB_GREY, list[i].about);
                TB_TextRight(TB_SMALL, x + 542, y + 16, r == DIAG_FAILED ? TB_RED : r == DIAG_PASSED ? TB_GREEN : TB_GREY, DiagResultText(r));
            }
            TB_Footer("", "A Start    B Back");
        }
        if (pressed(TRIGGER_XPAD_PAD_DOWN)) {
            selected = (selected + 1) % 3;
            draw     = true;
        } else if (pressed(TRIGGER_XPAD_PAD_UP)) {
            selected = (selected + 2) % 3;
            draw     = true;
        } else if (pressed(TRIGGER_XPAD_KEY_A)) {
            list[selected].run(NULL);
            draw = true;
        }
        if (wantsOut()) {
            return;
        }
    }
}

/* ---------------------------------------------------------------- About */

static void about(void *ignored) {
    static const char *const who[][2] = {
        {"XbDiag", "Darkone83"},
        {"XBlast OS", "psyko_chewbacca / bennydiamond"},
        {"RAM tester", "Prehistoricman"},
        {"OS updates", "edlf"},
        {"Cromwell", "Xbox Linux Project"},
        {"Font", "Chakra Petch project (OFL)"},
    };
    int x = TB_OffsetX() + 40, y = TB_OffsetY(), i;
    UiHeader("About");
    TB_Text(TB_LARGE, x, y + 98, TB_WHITE, "XB-Diag");
    TB_Text(TB_SMALL, x, y + 134, TB_GREY, "Version " DISPLAY_VERSION ", by RetroModz");
    TB_Text(TB_MEDIUM, x, y + 176, TB_GREEN, "With thanks to");
    for (i = 0; i < 6; i++) {
        TB_Text(TB_SMALL, x, y + 212 + i * 24, TB_WHITE, who[i][0]);
        TB_Text(TB_SMALL, x + 140, y + 212 + i * 24, TB_GREY, who[i][1]);
    }
    TB_Text(TB_SMALL, x, y + 384, TB_GREY, "Free software under GPL version 2. No warranty.");
    UIFooter();
}

/* ----------------------------------------------------------------- Menu */

static void turnOff(void *ignored) {
    PowerOff(NULL); // saves any changed settings first
}

static const struct {
    const char *name, *about;
    int         test; // whose result to show, or -1
    void (*run)(void *);
} tiles[12] = {
    {"System info", "Everything in this Xbox: CPU, board, memory, video and storage", -1, systemInfo},
    {"Memory test", "Finds bad RAM and points to the chip", -1, memoryTests},
    {"SMBus scan", "Finds and names every chip on the SMBus", -1, smbusScan},
    {"CPU test", "Works the CPU hard for three minutes. Stops at 75 C.", DIAG_CPU, DiagCpu},
    {"Hard drive", "Health and a read check. Nothing is written.", DIAG_HDD, DiagHardDrive},
    {"Fan test", "Steps the fan from 20% to 100%", DIAG_FAN, DiagFan},
    {"Video test", "Colour bars, solid colours, greys and a grid", -1, DiagVideo},
    {"Controllers", "Buttons, sticks and triggers", -1, DiagController},
    {"Run all", "RAM, CPU, hard drive and fan, about 3 minutes", -1, DiagRunAll},
    {"About", "Version and credits", -1, about},
    {"Turn off", "Turns the Xbox off", -1, turnOff},
    {"Exit", "Back to XB-ToolBench", -1, NULL},
};

static void drawTile(int i, bool on) {
    int          x = TB_OffsetX() + 40 + (i % 4) * 142, y = TB_OffsetY() + 94 + (i / 4) * 101;
    TB_FillRect(x, y, 134, 93, TB_BG);
    TB_Box(x, y, 134, 93, 8, 0, on ? TB_SELECT : TB_PANEL);
    if (on) {
        TB_Box(x, y, 134, 93, 8, 2, TB_GREEN);
    }
    TB_Icon(diagIcons[i], 24, 24, x + 13, y + 14, on ? TB_GREEN : 0xc3ccd0);
    TB_Text(TB_SMALL, x + 13, y + 65, on ? TB_WHITE : 0xc3ccd0, tiles[i].name);
    if (tiles[i].test >= 0) {
        DiagResult r = diagResults[tiles[i].test];
        TB_TextRight(TB_SMALL, x + 122, y + 16, r == DIAG_FAILED ? TB_RED : r == DIAG_PASSED ? TB_GREEN : TB_GREY, DiagResultText(r));
    }
}

static void drawAbout(int i) {
    TB_FillRect(TB_OffsetX() + 40, TB_OffsetY() + 401, 560, 20, TB_BG);
    TB_Text(TB_SMALL, TB_OffsetX() + 42, TB_OffsetY() + 402, TB_GREY, tiles[i].about);
}

static void drawMenu(int selected) {
    int i;
    UiHeader("XB-Diag");
    for (i = 0; i < 12; i++) {
        drawTile(i, i == selected);
    }
    drawAbout(selected);
    TB_Footer(DISPLAY_VERSION, "A Select    B Back to XB-ToolBench");
}

void DiagMenu(void *ignored) {
    int selected = 0, now;
    TB_UseDiagLook(true);
    drawMenu(selected);
    while (cromwellLoop()) {
        now = selected;
        if (pressed(TRIGGER_XPAD_PAD_RIGHT)) {
            now = (now & ~3) | ((now + 1) & 3);
        } else if (pressed(TRIGGER_XPAD_PAD_LEFT)) {
            now = (now & ~3) | ((now + 3) & 3);
        } else if (pressed(TRIGGER_XPAD_PAD_DOWN)) {
            now = (now + 4) % 12;
        } else if (pressed(TRIGGER_XPAD_PAD_UP)) {
            now = (now + 8) % 12;
        }
        if (now != selected) {
            drawTile(selected, false);
            drawTile(now, true);
            drawAbout(now);
            selected = now;
        }
        if (pressed(TRIGGER_XPAD_KEY_A) || risefall_xpad_STATE(XPAD_STATE_START) == 1) {
            if (tiles[selected].run == NULL) {
                break;
            }
            tiles[selected].run(NULL);
            drawMenu(selected);
        } else if (wantsOut()) {
            break;
        }
    }
    TB_UseDiagLook(false);
}
