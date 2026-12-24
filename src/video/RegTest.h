#ifndef REG_TEST_H_
#define REG_TEST_H_

#include <Arduino.h>

// (after v111) Developer: chip registers nobody used yet, tried by hand (2026-11-17: the motion adaptive
// deinterlacer's MADPT_* bits and VDS_HALF_EN). Nothing is saved; a preset load writes them all back.
void regTestNext();            // the next register of the list
void regTestPrev();            // (after v127c) the previous one
void regTestGroup(uint8_t g);  // (after v127c) the first of a group: 0 deinterlacer, 1 noise reduction, 2 fine sharpness
void regTestStep(int8_t dir);  // its value + 1 / - 1 (wraps round)
void regTestUndo();            // every register touched back to what it was before the first press
void regTestForget();          // called at preset load: the preset wrote them again
void regTestVtap(int8_t dir); // (after v148f) vertical filter strength of the deinterlacer, -1 / +1, wraps 0..15
void regTestAngular();        // (after v148h) DEINT_00 0x19 <-> 0x00
void regTestMiOffset(int8_t dir); // MADPT_Y_MI_OFFSET -1 / +1, wraps 0..127
void regTestInterp(uint8_t item); // (after v148n) 0 = 1st, 1 = 2nd scaler interpolation: bypass on / off
extern bool deintWeaveHold; // (after v150b) the motion detection stays bypassed across a reload of the deinterlacer
void regTestDeint(uint8_t item);              // (after v150) 0 motion detection, 1 VT_SEL_PRGV, 2 field memories
void regTestDeintMode(int8_t dir);            // (after v150e) the mode register 2_00, -1 / +1
void regTestMask1Bit(uint8_t item);           // (after v150g) the map of the one bit motion indicator: 0..4
void regTestRffOffset(int8_t dir);            // (after v150h) the offset between the two fields in memory, 4_57, -1 / +1 line
void regTestVdsField(uint8_t item);           // (after v150i) the field bits of the output, 3_00: 0 A/B, 1 double, 2 flip
void regTestVdsFieldReport(char *buf, size_t n);
void regTestPldyByps();                       // (after v151) the black the scanlines mix against, 2_00_7
void regTestMask1BitReport(char *buf, size_t n);
void regTestMaskPulse();                      // (after v150f) reproduces the sequence that draws the vertical mask
void regTestDeintPhase();                     // (after v150c) a pulse on the deinterlacer's reset: draws the field phase again
void regTestDeintReport(char *buf, size_t n); // (after v150) their state for the data line
void regTestReport(char *buf, size_t n); // " rt=index:value:before:touched" for the data line

#endif
