#ifndef SCANLINES_H
#define SCANLINES_H

#include <Arduino.h>
#include "../core/State.h"

// Scanlines functions
void enableScanlines();
void disableScanlines();

// (after v147c) 20 intensity levels (1 = faintest, 20 = strongest) over the offset of MADPT_Y_MI_OFFSET (96 .. 0, about 5 per
// level). Level 20 is the old level 10 (offset 0); the faintest levels go past the old minimum (offset 0x50).
uint8_t scanlineOffsetForLevel(uint8_t level);
uint8_t scanlineLevel(uint8_t offset); // the nearest level of a saved offset

// v92: put the RFF buffer back after a ResetSDRAM, or the scanlines come back scrambled. Does nothing when they are off.
void scanlinesAfterSdramReset();

#endif // SCANLINES_H


// (after v148j) "Scanlines avanzado": what the scanline set-up writes besides the mixing strength, kept by the user.
// Items: 0 boost bypass (1 = boost off), 1 boost gain, 2 white level, 3 chroma mixing, 4 VIIR bypass, 5 VIIR coefficient.
uint8_t scanAdvValue(uint8_t item);        // what is in use now (the user's value, or what the scanline set-up writes)
bool scanAdvIsSet(uint8_t item);           // the user changed it
void scanAdvToggle(uint8_t item);          // items 0 and 4
void scanAdvStep(uint8_t item, int8_t dir); // items 1, 2, 3, 5: -1 / +1, wraps
void scanAdvReset();                       // back to the scanline set-up's own values
uint8_t scanUvOffsetNow();                 // the chroma mixing to write: the user's, or the scanline strength
