/* XB-ToolBench: built-in hardware tests. GPL version 2 or later. */
#ifndef _DIAGNOSTICS_H_
#define _DIAGNOSTICS_H_

typedef enum { DIAG_NOT_RUN, DIAG_PASSED, DIAG_FAILED, DIAG_SKIPPED, DIAG_STOPPED } DiagResult;
typedef enum { DIAG_RAM64, DIAG_RAM128, DIAG_RAM256, DIAG_CPU, DIAG_HDD, DIAG_FAN, DIAG_COUNT } DiagTest;

extern DiagResult diagResults[DIAG_COUNT];
const char       *DiagResultText(DiagResult result);

void              DiagRunAll(void *ignored);
void              DiagRam64(void *ignored);
void              DiagRam128(void *ignored);
void              DiagRam256(void *ignored);
void              DiagCpu(void *ignored);
void              DiagHardDrive(void *ignored);
void              DiagVideo(void *ignored);
void              DiagController(void *ignored);
void              DiagFan(void *ignored);
#endif
