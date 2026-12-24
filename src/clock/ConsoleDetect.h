#ifndef CONSOLE_DETECT_H_
#define CONSOLE_DETECT_H_

#include <stdint.h>

// (after v155h) THE CONSOLE DETECTION AS A TABLE. Plain C++ with no hardware access: the readings come in a struct and the two
// costly ones (the sync pulse, the broad pulses of the vertical sync) through functions that are called only when a row needs them.
//
// Result codes (the same as rto->consoleDetected): 0 = none of the following, 1 = SNES / NES, 2 = PC Engine, 3 = Dreamcast,
// 4 = GameCube, 5 = Saturn. md = the Mega Drive (consoleIsMd). The two are independent: a Mega Drive is console 0 with md set.

struct DetectIn {
    float rate;           // field rate, smoothed (Hz)
    bool is15k;           // a 15 kHz source (videoStandardInput 1 or 2)
    bool csync;           // composite sync
    uint16_t vp;          // VPERIOD_IF (lines per frame of the input formatter)
    uint8_t prevConsole;  // what was recognised before
    bool prevMd;
    uint32_t (*pulse)();  // sync pulse as a share of the line x10000 ("hsr"): middle of five readings
    uint16_t (*broad)();  // broad pulses of the vertical sync (hsr units), 0 = none caught
};

struct DetectOut {
    uint8_t console;
    bool md;
};

DetectOut consoleDetect(const DetectIn &in);

#endif
