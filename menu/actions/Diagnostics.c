/***************************************************************************
 *   XB-ToolBench: built-in hardware tests.                                *
 *   Test ideas follow XbDiag by Darkone83 (MIT licence); this code is new *
 *   because XbDiag needs the Microsoft kernel, which is not present here. *
 *   This program is free software; you can redistribute it and/or modify  *
 *   it under the terms of the GNU General Public License as published by  *
 *   the Free Software Foundation; either version 2 of the License, or     *
 *   (at your option) any later version.                                   *
 ***************************************************************************/
#include "Diagnostics.h"
#include "BootIde.h"
#include "MenuActions.h"
#include "ProgressBar.h"
#include "ToolbenchTheme.h"
#include "boot.h"
#include "i2c.h"
#include "lib/LPCMod/BootLPCMod.h"
#include "lib/cromwell/cromSystem.h"
#include "lib/time/timeManagement.h"
#include "memory_layout.h"
#include "string.h"
#include "video.h"
#include "xblast/HardwareIdentifier.h"

#define MB        (1024 * 1024)
#define TEMP_STOP 75
#define PASSES    8

DiagResult  diagResults[DIAG_COUNT];
static bool runningAll = false;

const char *DiagResultText(DiagResult result) {
    static const char *const names[] = {"", "Passed", "Failed", "Skipped", "Stopped"};
    return names[result];
}

static unsigned int resultColour(DiagResult result) {
    return result == DIAG_PASSED ? TB_GREEN : result == DIAG_FAILED ? TB_ORANGE : TB_GREY;
}

static bool pressed(unsigned char button) {
    return risefall_xpad_BUTTON(button) == 1;
}

static bool wantsOut(void) {
    cromwellLoop();
    return pressed(TRIGGER_XPAD_KEY_B) || risefall_xpad_STATE(XPAD_STATE_BACK) == 1;
}

// One line of text at y, replacing what was there
static void line(int y, unsigned int colour, const char *text) {
    int x = TB_OffsetX() + 40;
    y += TB_OffsetY();
    TB_FillRect(x, y, 560, 18, TB_BG);
    TB_Text(TB_SMALL, x, y, colour, text);
}

static void field(int y, const char *name, const char *value, unsigned int colour) {
    int x = TB_OffsetX() + 40;
    y += TB_OffsetY();
    TB_FillRect(x, y, 560, 24, TB_PANEL);
    TB_Text(TB_SMALL, x + 14, y + 4, TB_GREY, name);
    TB_TextRight(TB_SMALL, x + 546, y + 4, colour, value);
}

// Shows the verdict and, unless "Run all tests" is in charge, waits for B
static void finish(DiagTest test, DiagResult result) {
    diagResults[test] = result;
    TB_FillRect(TB_OffsetX() + 490, TB_OffsetY() + 96, 110, 26, TB_BG);
    TB_TextRight(TB_MEDIUM, TB_OffsetX() + 600, TB_OffsetY() + 96, resultColour(result), DiagResultText(result));
    if (runningAll) {
        wait_ms(1200);
    } else {
        UIFooter();
    }
}

/* ------------------------------------------------------------------ RAM */

typedef struct {
    unsigned int start, end;
} Range;

typedef struct {
    unsigned int errors[4]; // one count for each chip: they take turns, 16 bytes each
    unsigned int address, expected, actual;
} RamErrors;

static inline unsigned int pattern(int pass, unsigned int a) {
    unsigned int v;
    if (pass < 2) {
        v = a * 0x9E3779B1u;                                // different at every address
    } else if (pass < 4) {
        v = (a & 4) ? 0x55555555 : 0xAAAAAAAA;              // neighbouring lines opposite
    } else {
        v = 1u << (((a >> 4) + (pass >> 1) * 11) & 31);     // one data line at a time
    }
    return (pass & 1) ? ~v : v;
}

// The only memory a test may write to: above the first MB and below the stack, or the extra chips.
// The first MB holds the GDT and the interrupt table. Overwriting those froze v0.6.
static bool rangeAllowed(const Range *range) {
    if (range->start >= range->end || (range->start & 63) || (range->end & 63)) {
        return false;
    }
    return (range->start >= KERNEL_PM_CODE && range->end <= STACK_TOP - MB) ||
           (range->start >= 64 * MB && range->end <= 256 * MB);
}

static void flushCache(void) {
    __asm__ __volatile__("wbinvd" : : : "memory");
}

// Returns false if the person pressed B, or if a range is not allowed
static bool ramRun(const Range *ranges, int count, RamErrors *found) {
    unsigned int total = 0, done = 0, a, end;
    int          pass, phase, r;
    char         text[64];

    for (r = 0; r < count; r++) {
        if (!rangeAllowed(&ranges[r])) {
            return false;
        }
        total += (ranges[r].end - ranges[r].start + MB - 1) / MB; // one step for each MB or part of one
    }
    for (pass = 0; pass < PASSES; pass++) {
        sprintf(text, "Pattern %d of %d", pass + 1, PASSES);
        line(368, TB_GREY, text);
        // Write everything first, then read it back, so mixed-up address lines show too
        for (phase = 0; phase < 2; phase++) {
            for (r = 0; r < count; r++) {
                for (a = ranges[r].start; a < ranges[r].end;) {
                    end = a + MB < ranges[r].end ? a + MB : ranges[r].end;
                    if (phase == 0) {
                        for (; a < end; a += 4) {
                            *(volatile unsigned int *)a = pattern(pass, a);
                        }
                    } else {
                        for (; a < end; a += 4) {
                            unsigned int got = *(volatile unsigned int *)a, want = pattern(pass, a);
                            if (got != want) {
                                if ((found->errors[0] | found->errors[1] | found->errors[2] | found->errors[3]) == 0) {
                                    found->address  = a;
                                    found->expected = want;
                                    found->actual   = got;
                                }
                                found->errors[(a >> 4) & 3]++;
                            }
                        }
                    }
                    done++;
                    DisplayProgressBar(done, total * PASSES * 2, 0);
                    if (wantsOut()) {
                        return false;
                    }
                }
            }
            flushCache();
        }
    }
    return true;
}

static void chipBlock(int chip, const char *result, unsigned int colour) {
    int  x = TB_OffsetX() + 40 + chip * 143, y = TB_OffsetY() + 156;
    char name[8];
    bool plain = colour == TB_PANEL;
    TB_FillRect(x, y, 131, 76, colour);
    sprintf(name, "Chip %d", chip + 1);
    TB_Text(TB_SMALL, x + 12, y + 10, plain ? TB_GREY : TB_BG, name);
    TB_Text(TB_MEDIUM, x + 12, y + 36, plain ? TB_WHITE : TB_BG, result);
}

// Where each chip sits on a 1.0 to 1.5 board. Hundredths of the board's width and height.
static void drawBoardMap(bool extra, const RamErrors *found) {
    static const struct { unsigned char side, x, y; } place[2][4] = {
        {{1, 65, 27}, {0, 46, 71}, {0, 34, 45}, {1, 37, 71}}, // original chips
        {{0, 35, 27}, {1, 54, 71}, {1, 66, 44}, {0, 63, 71}}, // extra chips
    };
    int side, chip, x, y = TB_OffsetY() + 126;
    UiHeader("Chip map");
    for (side = 0; side < 2; side++) {
        x = TB_OffsetX() + 40 + side * 288;
        TB_Text(TB_SMALL, x, y - 24, TB_WHITE, side ? "Bottom of board" : "Top of board");
        TB_FillRect(x, y, 272, 244, TB_PANEL);
        TB_Text(TB_SMALL, x + 72, y + 4, TB_GREY, "AV socket edge");
        TB_Text(TB_SMALL, x + 62, y + 224, TB_GREY, "Controller edge");
        if (side == 0) {
            TB_FillRect(x + 134, y + 76, 52, 56, TB_BG);
            TB_Text(TB_SMALL, x + 144, y + 96, TB_GREY, "GPU");
            TB_FillRect(x + 212, y + 80, 40, 40, TB_BG);
            TB_Text(TB_SMALL, x + 217, y + 92, TB_GREY, "CPU");
        }
    }
    for (chip = 0; chip < 4; chip++) {
        int  cx = TB_OffsetX() + 40 + place[extra][chip].side * 288 + place[extra][chip].x * 272 / 100 - 14;
        int  cy = y + place[extra][chip].y * 244 / 100 - 14;
        char n[2] = {'1' + chip, 0};
        TB_FillRect(cx, cy, 28, 28, found->errors[chip] ? TB_ORANGE : TB_GREEN);
        TB_Text(TB_MEDIUM, cx + 9, cy + 1, TB_BG, n);
    }
    line(388, TB_WHITE, "Orange chips failed. Check their solder joints and traces first.");
    line(408, TB_GREY, "For board versions 1.0 to 1.5.");
    UIFooter();
}

static void ramVerdict(DiagTest test, bool finished, const RamErrors *found, const char *coverage) {
    char text[96];
    int  chip, bad = 0;
    bool stacked = getMotherboardRevision() == XboxMotherboardRevision_1_6;

    for (chip = 0; chip < 4; chip++) {
        if (found->errors[chip]) {
            bad++;
            chipBlock(chip, "Failed", TB_ORANGE);
        } else if (finished) {
            chipBlock(chip, "Passed", TB_GREEN);
        } else {
            chipBlock(chip, "Stopped", TB_PANEL);
        }
    }
    line(248, TB_GREY, coverage);
    line(368, TB_GREY, "");
    if (bad) {
        sprintf(text, "First fault at 0x%08X: wrote %08X, read %08X", found->address, found->expected, found->actual);
        line(272, TB_ORANGE, text);
        line(296, TB_WHITE, "Check for solder splashes, lifted pins and damaged traces.");
        if (test != DIAG_RAM64 && stacked) {
            line(320, TB_WHITE, "Also check the chip select wire on each stacked chip.");
        }
        if (!runningAll && !stacked && test != DIAG_RAM256) {
            diagResults[test] = DIAG_FAILED;
            TB_Footer("", "A Chip map    B Back");
            while (cromwellLoop()) {
                if (pressed(TRIGGER_XPAD_KEY_A)) {
                    drawBoardMap(test == DIAG_RAM128, found);
                    return;
                }
                if (wantsOut()) {
                    return;
                }
            }
        }
    }
    finish(test, bad ? DIAG_FAILED : finished ? DIAG_PASSED : DIAG_STOPPED);
}

static void ramPage(const char *title, const char *what) {
    char text[64];
    int  chip;
    UiHeader((char *)title);
    sprintf(text, "Board %s, %u MB found", getMotherboardRevisionString(), xbox_ram);
    TB_Text(TB_MEDIUM, TB_OffsetX() + 40, TB_OffsetY() + 96, TB_WHITE, text);
    line(128, TB_GREY, what);
    for (chip = 0; chip < 4; chip++) {
        chipBlock(chip, "Testing", TB_PANEL);
    }
    DisplayProgressBar(0, 100, 0);
    TB_Footer("Testing", "B Stop");
}

void DiagRam64(void *ignored) {
    // Memory that ToolBench does not use, plus whatever can be borrowed from the heap
    Range        ranges[2 + 24] = {{KERNEL_PM_CODE, MEMORYMANAGERSTART}, {HEAP_REAL_END, STACK_TOP - MB}};
    void        *borrowed[24];
    int          n, count = 2;
    unsigned int total = 0;
    RamErrors    found;
    bool         finished;
    char         text[80];

    memset(&found, 0, sizeof(found));
    ramPage("64MB RAM test", "Original chips");
    for (n = 0; n < 24; n++) {
        borrowed[n] = malloc(MB);
        if (borrowed[n] == NULL) {
            break;
        }
        ranges[count].start = ((unsigned int)borrowed[n] + 63) & ~63;
        ranges[count].end   = ((unsigned int)borrowed[n] + MB) & ~63;
        count++;
    }
    // Hand one block back, so the controller driver still has memory to work with
    if (n > 0) {
        free(borrowed[--n]);
        count--;
    }
    for (int r = 0; r < count; r++) {
        total += (ranges[r].end - ranges[r].start + 1023) / 1024;
    }
    finished = ramRun(ranges, count, &found);
    while (n > 0) {
        free(borrowed[--n]);
    }
    sprintf(text, "Tested %u MB. The rest is in use by this program and the screen.", total / 1024);
    ramVerdict(DIAG_RAM64, finished, &found, text);
}

static void setRamWindow(unsigned int size) {
    PciWriteDword(BUS_0, DEV_0, FUNC_0, 0x84, size * MB - 1);
}

// True if memory at base is just the lower memory showing up twice.
// Testing it then would overwrite ToolBench itself.
static bool isMirror(unsigned int base) {
    volatile unsigned int *high = (volatile unsigned int *)(base + 0x200000);
    unsigned int           low;
    for (low = 0x200000; low < base; low += 64 * MB) {
        volatile unsigned int *p = (volatile unsigned int *)low;
        *p                       = 0x13579BDF;
        flushCache();
        *high = 0xECA86420;
        flushCache();
        if (*p != 0x13579BDF) {
            return true;
        }
    }
    return false;
}

static void extraRam(DiagTest test, const char *title, const char *what, unsigned int base) {
    Range     range = {base, base * 2};
    RamErrors found;
    bool      finished;
    char      text[48];

    memset(&found, 0, sizeof(found));
    if (xbox_ram < base * 2 / MB) {
        int x = TB_OffsetX() + 40, y = TB_OffsetY();
        if (runningAll) {
            diagResults[test] = DIAG_SKIPPED;
            return;
        }
        UiHeader((char *)title);
        sprintf(text, "Board %s, %u MB found", getMotherboardRevisionString(), xbox_ram);
        TB_Text(TB_MEDIUM, x, y + 96, TB_WHITE, text);
        line(136, TB_WHITE, "No working extra RAM was found. That is normal if none is fitted.");
        line(160, TB_GREY, "If you have fitted extra chips, press A to test them.");
        TB_Footer("", "A Test anyway    B Back");
        while (!pressed(TRIGGER_XPAD_KEY_A)) {
            if (wantsOut()) {
                return;
            }
        }
    }
    ramPage(title, what);
    setRamWindow(base * 2 / MB);
    if (isMirror(base)) {
        setRamWindow(xbox_ram);
        for (int chip = 0; chip < 4; chip++) {
            chipBlock(chip, "No answer", TB_PANEL);
        }
        line(248, TB_ORANGE, "The extra memory is not answering, so it cannot be tested.");
        line(272, TB_WHITE, "Check the chips are fitted, and check their chip select connections.");
        finish(test, DIAG_FAILED);
        return;
    }
    finished = ramRun(&range, 1, &found);
    setRamWindow(xbox_ram);
    sprintf(text, "Tested all %u MB of extra memory.", base / MB);
    ramVerdict(test, finished, &found, finished ? text : "Stopped early.");
}

void DiagRam128(void *ignored) {
    extraRam(DIAG_RAM128, "128MB RAM test",
             getMotherboardRevision() == XboxMotherboardRevision_1_6 ? "Extra chips, stacked on the originals" : "Extra chips",
             64 * MB);
}

void DiagRam256(void *ignored) {
    extraRam(DIAG_RAM256, "256MB RAM test", "Upper 128MB", 128 * MB);
}

/* ------------------------------------------------------------------ CPU */

static unsigned int mixWords(unsigned int *data, int words) {
    unsigned int a = 0x6A09E667, b = 0xBB67AE85;
    int          round, i;
    for (round = 0; round < 6; round++) {
        for (i = 0; i < words; i++) {
            a       = ((a << 7) | (a >> 25)) + (data[i] ^ b);
            b       = b * 0x01000193 + a;
            data[i] = a ^ (b >> 3);
        }
    }
    return a ^ b;
}

static unsigned int floatWork(void) {
    double       x = 0.7390851332, sum = 0;
    unsigned int out[2];
    int          i;
    for (i = 1; i < 6000; i++) {
        double r;
        __asm__ __volatile__("fsqrt" : "=t"(r) : "0"(x * i + 1.0));
        __asm__ __volatile__("fsin" : "=t"(x) : "0"(r));
        sum += x * r / (i + 0.5);
    }
    memcpy(out, &sum, sizeof(out));
    return out[0] ^ out[1];
}

// Four sums at a time. Interrupts wait, because their handlers do not save these registers.
static unsigned int sseWork(void) {
    static const float start[4] __attribute__((aligned(16))) = {1.1f, 2.3f, 3.7f, 5.9f};
    static const float scale[4] __attribute__((aligned(16))) = {0.99951f, 0.99949f, 0.99947f, 0.99943f};
    static const float add[4] __attribute__((aligned(16)))   = {0.0013f, 0.0017f, 0.0019f, 0.0023f};
    unsigned int       out[4], loops                         = 20000;
    __asm__ __volatile__(
        "pushfl\n cli\n"
        "movaps (%1), %%xmm0\n movaps (%2), %%xmm1\n movaps (%3), %%xmm2\n movaps %%xmm0, %%xmm3\n"
        "1: mulps %%xmm1, %%xmm0\n addps %%xmm2, %%xmm0\n mulps %%xmm1, %%xmm3\n sqrtps %%xmm3, %%xmm4\n"
        "addps %%xmm4, %%xmm0\n addps %%xmm2, %%xmm3\n mulps %%xmm1, %%xmm0\n decl %0\n jnz 1b\n"
        "movups %%xmm0, (%4)\n popfl\n"
        : "+r"(loops)
        : "r"(start), "r"(scale), "r"(add), "r"(out)
        : "memory", "cc");
    return out[0] ^ out[1] ^ out[2] ^ out[3];
}

static void cpuUnit(unsigned int *buffer, unsigned int out[3]) {
    int i;
    for (i = 0; i < 65536; i++) {
        buffer[i] = i * 0x9E3779B1u;
    }
    out[0] = mixWords(buffer, 65536);
    out[1] = floatWork();
    out[2] = sseWork();
}

void DiagCpu(void *ignored) {
    unsigned int  seconds = runningAll ? 60 : 180;
    unsigned int  want[3], got[3], start, shown = 0, loops = 0, errors = 0, elapsed = 0;
    int           cpu = 0, board = 0, peak = 0;
    bool          stopped = false, hot = false, noReading = false;
    unsigned int *buffer = malloc(65536 * 4);
    char          text[48];

    UiHeader("CPU stress test");
    TB_Footer("Testing", "B Stop");
    if (buffer == NULL) {
        line(130, TB_ORANGE, "Not enough free memory.");
        finish(DIAG_CPU, DIAG_SKIPPED);
        return;
    }
    cpuUnit(buffer, want);
    start = getMS();
    do {
        cpuUnit(buffer, got);
        loops++;
        if (memcmp(want, got, sizeof(want))) {
            errors++;
        }
        elapsed = getMS() - start;
        if (shown == 0 || elapsed - shown > 1000) {
            shown     = elapsed ? elapsed : 1;
            noReading = !I2CGetTemperature(&cpu, &board);
            if (!noReading && cpu > peak) {
                peak = cpu;
            }
            sprintf(text, "%u of %u seconds", elapsed / 1000 > seconds ? seconds : elapsed / 1000, seconds);
            field(140, "Time", text, TB_WHITE);
            sprintf(text, noReading ? "No reading" : "%d C", cpu);
            field(168, "CPU temperature", text, cpu >= 65 ? TB_ORANGE : TB_WHITE);
            sprintf(text, "%d C", peak);
            field(196, "Hottest", text, TB_WHITE);
            sprintf(text, noReading ? "No reading" : "%d C", board);
            field(224, "Board temperature", text, TB_WHITE);
            sprintf(text, "%u%%", I2CGetFanSpeed());
            field(252, "Fan", text, TB_WHITE);
            sprintf(text, "%u", loops);
            field(280, "Checks done", text, TB_WHITE);
            sprintf(text, "%u", errors);
            field(308, "Wrong answers", text, errors ? TB_ORANGE : TB_GREEN);
            DisplayProgressBar(elapsed / 1000, seconds, 0);
            hot = !noReading && cpu >= TEMP_STOP;
        }
        stopped = wantsOut();
    } while (!stopped && !hot && elapsed < seconds * 1000);
    free(buffer);
    if (hot) {
        line(346, TB_ORANGE, "Stopped at 75 C to protect the CPU. Check the fan, heatsink and paste.");
    } else if (errors) {
        line(346, TB_ORANGE, "The CPU gave wrong answers. Suspect the CPU, its power or RAM.");
    }
    finish(DIAG_CPU, errors || hot ? DIAG_FAILED : stopped ? DIAG_STOPPED : DIAG_PASSED);
}

/* ----------------------------------------------------------- Hard drive */

#define SAMPLES 300

static unsigned int smartRaw(const unsigned char *data, unsigned char id, bool *found) {
    int i;
    for (i = 0; i < 30; i++) {
        const unsigned char *a = data + 2 + i * 12;
        if (a[0] == id) {
            *found = true;
            return a[5] | (a[6] << 8) | (a[7] << 16) | ((unsigned int)a[8] << 24);
        }
    }
    *found = false;
    return 0;
}

void DiagHardDrive(void *ignored) {
    tsHarddiskInfo *drive = &tsaHarddiskInfo[0];
    unsigned char   buffer[512];
    char            text[64];
    int             i, bad = 0, status;
    unsigned int    start, sectorsMB, pending = 0;
    bool            found, warn = false, stopped = false;

    UiHeader("Hard drive test");
    if (drive->m_fDriveExists == 0 || drive->m_fAtapi) {
        line(130, TB_WHITE, "No hard drive found.");
        finish(DIAG_HDD, DIAG_SKIPPED);
        return;
    }
    TB_Text(TB_MEDIUM, TB_OffsetX() + 40, TB_OffsetY() + 96, TB_WHITE, "Read only, nothing is changed");
    memcpy(text, drive->m_szIdentityModelNumber, 40);
    text[40] = 0;
    for (i = 39; i >= 0 && text[i] == ' '; i--) {
        text[i] = 0;
    }
    field(130, "Model", text, TB_WHITE);
    sectorsMB = (unsigned int)(drive->m_dwCountSectorsTotal >> 11);
    sprintf(text, "%u GB", (unsigned int)(((uint64_t)sectorsMB * 1048576) / 1000000000));
    field(158, "Size", text, TB_WHITE);

    status = drive->m_fHasSMARTcapabilities && drive->m_fSMARTEnabled ? driveSMARTRETURNSTATUS(0) : -1;
    field(186, "SMART health", status == 0 ? "Good" : status == 1 ? "FAILING" : "Not available", status == 1 ? TB_ORANGE : TB_WHITE);
    if (status >= 0 && BootIdeReadSmart(0, buffer) == 0) {
        unsigned int v = smartRaw(buffer, 9, &found);
        sprintf(text, found ? "%u" : "Not reported", v & 0xFFFFFF);
        field(214, "Hours used", text, TB_WHITE);
        v = smartRaw(buffer, 194, &found);
        sprintf(text, found ? "%u C" : "Not reported", v & 0xFF);
        field(242, "Drive temperature", text, found && (v & 0xFF) >= 55 ? TB_ORANGE : TB_WHITE);
        v = smartRaw(buffer, 5, &found);
        sprintf(text, found ? "%u" : "Not reported", v);
        field(270, "Replaced sectors", text, v ? TB_ORANGE : TB_WHITE);
        warn    = v != 0;
        pending = smartRaw(buffer, 197, &found);
        sprintf(text, found ? "%u" : "Not reported", pending);
        field(298, "Unreadable sectors", text, pending ? TB_ORANGE : TB_WHITE);
    }

    if (drive->m_securitySettings & 0x0002) {
        line(346, TB_WHITE, "The drive is locked, so the read test was skipped.");
        finish(DIAG_HDD, status == 1 ? DIAG_FAILED : DIAG_SKIPPED);
        return;
    }
    TB_Footer("Testing", "B Stop");
    start = getMS();
    for (i = 0; i < SAMPLES && !stopped; i++) {
        uint64_t lba = (drive->m_dwCountSectorsTotal - 1) * i / (SAMPLES - 1);
        if (BootIdeTestSector(0, buffer, lba)) {
            bad++;
        }
        DisplayProgressBar(i + 1, SAMPLES, 0);
        stopped = wantsOut();
    }
    sprintf(text, "%d spots read across the drive, %d failed, %u ms each", i, bad, (getMS() - start) / (i ? i : 1));
    line(330, bad ? TB_ORANGE : TB_WHITE, text);
    if (bad || pending || status == 1) {
        line(354, TB_ORANGE, "This drive should be replaced. Copy your files off it first.");
    } else if (warn) {
        line(354, TB_ORANGE, "It works, but it has replaced some sectors. Keep an eye on it.");
    }
    finish(DIAG_HDD, bad || pending || status == 1 ? DIAG_FAILED : stopped ? DIAG_STOPPED : DIAG_PASSED);
}

/* ---------------------------------------------------------------- Video */

void DiagVideo(void *ignored) {
    static const unsigned int bars[8]  = {0xFFFFFF, 0xFFFF00, 0x00FFFF, 0x00FF00, 0xFF00FF, 0xFF0000, 0x0000FF, 0x000000};
    static const unsigned int solid[5] = {0xFF0000, 0x00FF00, 0x0000FF, 0xFFFFFF, 0x000000};
    int                       page = 0, i, w = vmode.width, h = vmode.height;

    while (1) {
        if (page == 0) {
            for (i = 0; i < 8; i++) {
                TB_FillRect(w * i / 8, 0, w * (i + 1) / 8 - w * i / 8, h, bars[i]);
            }
            TB_FillRect(w / 2 - 190, h - 74, 380, 30, TB_BG);
            TB_Text(TB_SMALL, w / 2 - 170, h - 67, TB_WHITE, "Video patterns    A Next    B Back");
        } else if (page <= 5) {
            TB_FillRect(0, 0, w, h, solid[page - 1]);
        } else if (page == 6) {
            for (i = 0; i < 32; i++) {
                TB_FillRect(w * i / 32, 0, w * (i + 1) / 32 - w * i / 32, h, (i * 255 / 31) * 0x010101);
            }
        } else {
            TB_FillRect(0, 0, w, h, 0);
            for (i = 0; i <= 16; i++) {
                TB_FillRect((w - 1) * i / 16, 0, 1, h, 0xFFFFFF);
            }
            for (i = 0; i <= 12; i++) {
                TB_FillRect(0, (h - 1) * i / 12, w, 1, 0xFFFFFF);
            }
        }
        while (1) {
            if (wantsOut()) {
                return;
            }
            if (pressed(TRIGGER_XPAD_KEY_A)) {
                page = (page + 1) % 8;
                break;
            }
        }
    }
}

/* ----------------------------------------------------------- Controller */

static void padButton(int col, int row, const char *name, int value) {
    int x = TB_OffsetX() + 40 + col * 113, y = TB_OffsetY() + 130 + row * 36;
    TB_FillRect(x, y, 107, 30, value > 20 ? TB_GREEN : TB_PANEL);
    TB_Text(TB_SMALL, x + 10, y + 7, value > 20 ? TB_BG : TB_GREY, name);
}

static void stick(int col, const char *name, int sx, int sy) {
    int  x = TB_OffsetX() + 40 + col * 150, y = TB_OffsetY() + 262;
    char text[24];
    TB_FillRect(x, y, 110, 110, TB_PANEL);
    TB_FillRect(x + 55, y, 1, 110, TB_BG);
    TB_FillRect(x, y + 55, 110, 1, TB_BG);
    TB_FillRect(x + 50 + sx * 50 / 32768, y + 50 - sy * 50 / 32768, 10, 10, TB_GREEN);
    TB_FillRect(x, y + 114, 140, 36, TB_BG);
    TB_Text(TB_SMALL, x, y + 114, TB_WHITE, name);
    sprintf(text, "%d, %d", sx, sy);
    TB_Text(TB_SMALL, x, y + 132, TB_GREY, text);
}

static void trigger(int row, const char *name, int value) {
    int  x = TB_OffsetX() + 350, y = TB_OffsetY() + 270 + row * 52;
    char text[8];
    TB_FillRect(x, y, 250, 42, TB_BG);
    TB_Text(TB_SMALL, x, y, TB_WHITE, name);
    sprintf(text, "%d", value);
    TB_TextRight(TB_SMALL, x + 250, y, TB_GREY, text);
    TB_FillRect(x, y + 20, 250, 14, TB_PANEL);
    TB_FillRect(x, y + 20, 250 * value / 255, 14, TB_GREEN);
}

void DiagController(void *ignored) {
    static const char *const names[6] = {"A", "B", "X", "Y", "Black", "White"};
    struct xpad_data         last, now;
    unsigned int             held = 0;
    bool                     first = true;
    int                      i;

    UiHeader("Controller test");
    TB_Text(TB_SMALL, TB_OffsetX() + 40, TB_OffsetY() + 98, TB_GREY, "Press everything. Sticks should rest close to 0, 0.");
    TB_Footer("", "Hold Start and Back to finish");
    memset(&last, 0, sizeof(last));
    while (cromwellLoop()) {
        memcpy(&now, &XPAD_current[0], sizeof(now));
        now.timestamp = 0;
        if (first || memcmp(&now, &last, sizeof(now))) {
            first = false;
            last  = now;
            for (i = 0; i < 5; i++) {
                padButton(i, 0, names[i], now.keys[i]);
            }
            padButton(0, 1, names[5], now.keys[5]);
            padButton(1, 1, "Start", (now.state & XPAD_STATE_START) ? 255 : 0);
            padButton(2, 1, "Back", (now.state & XPAD_STATE_BACK) ? 255 : 0);
            padButton(3, 1, "L stick", (now.state & XPAD_STATE_LEFT) ? 255 : 0);
            padButton(4, 1, "R stick", (now.state & XPAD_STATE_RIGHT) ? 255 : 0);
            padButton(0, 2, "Up", (now.pad & XPAD_PAD_UP) ? 255 : 0);
            padButton(1, 2, "Down", (now.pad & XPAD_PAD_DOWN) ? 255 : 0);
            padButton(2, 2, "Left", (now.pad & XPAD_PAD_LEFT) ? 255 : 0);
            padButton(3, 2, "Right", (now.pad & XPAD_PAD_RIGHT) ? 255 : 0);
            stick(0, "Left stick", now.stick_left_x, now.stick_left_y);
            stick(1, "Right stick", now.stick_right_x, now.stick_right_y);
            trigger(0, "Left trigger", now.trig_left);
            trigger(1, "Right trigger", now.trig_right);
        }
        if ((now.state & 3) != 3) {
            held = 0;
        } else if (held == 0) {
            held = getMS() | 1;
        } else if (getMS() - held > 1000) {
            break;
        }
    }
    // Let go before the menu comes back, or it would see these presses
    while (XPAD_current[0].state & 3) {
        cromwellLoop();
    }
    risefall_xpad_STATE(XPAD_STATE_START);
    for (i = 0; i <= TRIGGER_XPAD_TRIGGER_LEFT; i++) {
        risefall_xpad_BUTTON(i);
    }
}

/* ------------------------------------------------------------------ Fan */

void DiagFan(void *ignored) {
    static const unsigned char speeds[5] = {20, 40, 60, 80, 100};
    int                        i, t, cpu = 0, board = 0, wrong = 0;
    bool                       stopped = false;
    char                       name[24], text[48];

    UiHeader("Fan test");
    TB_Text(TB_MEDIUM, TB_OffsetX() + 40, TB_OffsetY() + 96, TB_WHITE, "Listen for it speeding up");
    TB_Footer("Testing", "B Stop");
    for (i = 0; i < 5 && !stopped; i++) {
        I2CSetFanSpeed(speeds[i]);
        for (t = 0; t < 50 && !stopped; t++) {
            wait_ms(100);
            stopped = wantsOut();
            DisplayProgressBar(i * 50 + t + 1, 250, 0);
        }
        if (stopped) {
            break;
        }
        sprintf(name, "Set to %u%%", speeds[i]);
        t = I2CGetFanSpeed();
        if (I2CGetTemperature(&cpu, &board)) {
            sprintf(text, "Reads %d%%    CPU %d C    Board %d C", t, cpu, board);
        } else {
            sprintf(text, "Reads %d%%", t);
        }
        if (t < speeds[i] - 4 || t > speeds[i] + 4) {
            wrong++;
        }
        field(140 + i * 28, name, text, TB_WHITE);
    }
    I2CSetFanSpeed(LPCmodSettings.OSsettings.fanSpeed);
    line(300, TB_GREY, "The Xbox cannot sense if the fan is really turning, so check it by eye.");
    if (wrong) {
        line(324, TB_ORANGE, "The console did not accept every speed.");
    }
    finish(DIAG_FAN, wrong ? DIAG_FAILED : stopped ? DIAG_STOPPED : DIAG_PASSED);
}

/* -------------------------------------------------------------- Run all */

void DiagRunAll(void *ignored) {
    static const struct {
        DiagTest    test;
        const char *name;
        void (*run)(void *);
    } list[] = {
        {DIAG_RAM64, "64MB RAM", DiagRam64},
        {DIAG_RAM128, "128MB RAM", DiagRam128},
        {DIAG_RAM256, "256MB RAM", DiagRam256},
        {DIAG_CPU, "CPU stress", DiagCpu},
        {DIAG_HDD, "Hard drive", DiagHardDrive},
        {DIAG_FAN, "Fan", DiagFan},
    };
    int  i, failed = 0, missed = 0;
    char text[48];

    runningAll = true;
    for (i = 0; i < 6; i++) {
        diagResults[list[i].test] = DIAG_NOT_RUN;
    }
    for (i = 0; i < 6; i++) {
        list[i].run(NULL);
        if (diagResults[list[i].test] == DIAG_STOPPED) {
            break;
        }
    }
    runningAll = false;

    UiHeader("Results");
    for (i = 0; i < 6; i++) {
        DiagResult r = diagResults[list[i].test];
        field(132 + i * 30, list[i].name, r == DIAG_NOT_RUN ? "Not run" : DiagResultText(r), resultColour(r));
        failed += r == DIAG_FAILED;
        missed += r == DIAG_NOT_RUN || r == DIAG_STOPPED;
    }
    if (failed) {
        sprintf(text, "%d failed", failed);
    } else {
        strcpy(text, missed ? "Stopped early" : "Nothing failed");
    }
    TB_Text(TB_MEDIUM, TB_OffsetX() + 40, TB_OffsetY() + 96, failed ? TB_ORANGE : missed ? TB_WHITE : TB_GREEN, text);
    sprintf(text, "Board %s, %u MB, %s", getMotherboardRevisionString(), xbox_ram, getModchipName());
    line(326, TB_GREY, text);
    line(350, TB_GREY, "Now run the video and controller tests yourself.");
    UIFooter();
}
