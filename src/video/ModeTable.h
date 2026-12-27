#pragma once
#include <Arduino.h>

// (after v153) THE MODE TABLE: ONE TEMPLATE FOR EVERY CONSOLE
//
// Why this exists. Until now each console was placed by its own piece of code, scattered through a file of nearly five
// thousand lines with forty-odd places that write mode values. Every lesson learned had to be applied by hand in each of
// them, and the one that was missed came back as a fault: the window rewritten behind our back, two clock relocks in a row,
// a console reading another console's values. Here the code is the same for all and only the DATA changes.
//
// The rules of the house, which hold by construction for any console that goes through this path:
//  - THE ADC CLOCK IS SET ONCE AND FIRST, before a single value of the mode is written. Two relocks in a row lost the sync
//    on the Saturn (green screen) and left the PC Engine loading garbage until the scale was nudged by hand.
//  - NOBODY REWRITES THE WINDOW of one of our modes afterwards: the HT adjust only writes the HT (see applyBestHTotal).
//  - EVERY MODE CARRIES ITS OWN MEMORY, the pair its dump was measured with. No mode inherits another one's.
//  - THE VERTICAL SCALE IS NOT TOUCHED to tune the shape: whole lines per console line, or the scanlines break. Shape is
//    adjusted on the horizontal.
//  - NO CONSOLE READS ANOTHER CONSOLE'S VALUES. A console with no measurements of its own keeps the factory preset.
//  - The row records what was measured: whether the clock is a whole multiple of the console's line and the shape error, so
//    the state of each mode is in the table and not in anybody's memory.
//
// Adding a console is adding rows. Measuring a mode again is changing one row.

// FIXED RULE: every mode keeps its own memory (RAM clock and phase), always, to avoid trouble. It is never shared between
// modes, never shared between widths and never left to the preset. A row without memClock / memPhase is an unfinished row,
// so the pair is asked for together with the rest of the measurement, never as a question of its own.
// THE PARITY RULE OF THE SCALE IS PART OF THE TEMPLATE, not of any console. With HScale below 512 the blanking edges
// want a parity that depends on the scale and on the line total; without it the picture shows faint vertical bands that
// clear as soon as the scale is touched. modeTableApply calls fixHorizontalParity after every placement, so no row and
// no console has to remember it. It was found on the Saturn only because its HT changes with the input rate.
//
// WHICH GRID EACH BUTTON IS MEASURED WITH. Every button that runs at the 7.16 MHz dot clock (the 320 / 352 px one and
// the CRT 352 stop) is measured AND bordered with the 352 GRID, never the 320 one. For the scale alone either would do,
// because both widths share that clock and so the cell is the same 16 pixels of console; but the 320 grid shows less
// screen, so a border placed on it covers ground that a 352 game does use. The narrow button goes with the 256 grid.
//
// WHAT THE CRT CYCLE IS FOR, so it is not worked out wrong again. The CRT button is a FIXED WIDTH OF SCREEN, the one a
// set of the period gave. Its two stops are two ways of filling that same width: the first for the games of the 5.37 MHz
// dot clock and the second for those of 7.16 MHz. So the rule for measuring is this one and no other:
//
//     each stop, showing ITS OWN kind of game, has to take up the same width of screen as the other.
//
// Which means they do NOT look the same with one pattern in front: each is scaled for a different number of columns. A
// 352 column game on the first stop runs off the sides, and that is the reason the second stop exists, not a fault.
// (after v155) the three norms of a row
const uint8_t NORM_PAL50 = 0;
const uint8_t NORM_PAL60 = 1;
const uint8_t NORM_NTSC = 2;

struct ModeRow {
    // what the row is for
    uint8_t profile;    // the console's profile, as settingsProfile() gives it
    uint16_t output;    // 720 or 1080: the output the row was measured on (preset 0x03 / 0x13 against 0x05 / 0x15)
    // THE NORM: which of the console's three machines the row was measured on. Each has rows of its own and shares nothing with
    // another one: NORM_PAL50 = the console in PAL at 50 Hz, NORM_PAL60 = a PAL console running at 60 Hz, NORM_NTSC = an NTSC
    // console (always 60 Hz)
    uint8_t norm;
    // THE SCALE, with the aspect inside: 720p 1 = x3 4:3, 4 = x3 16:9, 3 = x4, 2 = x5. 1080p 3 = x4 16:9, 7 = x4 4:3, 8 = x5 4:3
    // (a code of its own, because that aspect does not travel in integer1080), 4 = x5
    uint8_t scaling;
    // WHICH BUTTON. One only at a time: the buttons of a mode are exclusive, so the row carries ONE value and not a width
    // plus a switch that could contradict it. They are all widths, the CRT one too: that button is the width a set of the
    // period showed. The codes are the ones the firmware already uses in rto->integer1080Centered, not a numbering of our
    // own: 1 = 320 px, 2 = 256 px, 3 = 320 px whole pixel, 4 = 352 px whole pixel, and 5 = CRT, the next free number of the
    // same list (that switch has no code for it only because the chip records it in the step of the size cycle).
    // Which buttons a console has is each console's business: it simply has no row for the rest
    uint8_t button;

    // the clock, written FIRST
    uint16_t adc;       // PLLAD_MD
    uint16_t ifHrst;    // IF_HSYNC_RST; IF_LINE_SP goes to ifHrst + 65
    uint16_t ifHbSt2;   // IF_HB_ST2
    uint16_t ifHbSp2;   // IF_HB_SP2

    // the placement
    // THE SCALE. It is a DIVISOR: lowering it widens the picture. Its ceiling is 1023 and it is the chip's, not the
    // firmware's: VDS_HSCALE (3_16) is a field of 10 bits, so 1023 is simply all that fits in the register. A mode pinned
    // at 1023 has no room left to widen: the only way out is lowering the ADC clock, because the scale rises with it
    uint16_t hscale, vscale;
    uint16_t hbSt, hbSp;     // memory blanking
    uint16_t dHbSt, dHbSp;   // display window, horizontal
    uint16_t dVbSt, dVbSp;   // display window, vertical
    uint16_t ifVbSt, ifVbSp; // IF vertical blanking
    uint16_t hbinSp;         // IF horizontal start

    // the memory of this mode, as its dump carried it
    uint8_t memClock;   // 0 = do not write (the one in force stays), 8 = 108 MHz, 1 = 81, 2 = feedback, 3 = 162, 4 = 144, 5 = 185, 6 = 216, 7 = 129
    uint8_t memPhase;

    // what was measured, for the record
    bool wholeMultiple;   // the clock is a whole multiple of the console's line
    int16_t errorPerMille;
    // (after v153g) THE SYNC AND THE BLANKING OF THE OUTPUT, in the row and not in the code. They were written fixed with
    // the values of the 720p (16 / 144 and 14 / 16), so placing a 1080p mode wrote the 720p sync over it and the picture
    // only came back by reloading the preset, which put them right again. They belong to the mode: 1080p goes 20 / 72 and
    // 94 / 96. A value that is not the same in every mode has no business being a constant
    uint16_t hsSt, hsSp;   // VDS_HS_ST / SP
    uint16_t vbSt, vbSp;   // VDS_VB_ST / SP // shape error of the cell, in thousandths of a percent (25 = +0.025 %)
    // (after v153n) THE BYPASS OF THE HORIZONTAL SCALE, in the row and not deduced from the value. 1023 is the number at which
    // the scale buttons switch the bypass on, but it is also a perfectly good divisor: the Saturn's 1080p x4 16:9 of 320 px
    // was measured at 1023 with the bypass OFF, while the PC Engine's old code wrote 1023 with it ON. The same value, two
    // pictures, so the state has to be said by the row. 0 unless the row says otherwise (a row that leaves it out is 0)
    uint8_t hscaleByps;
    // (after v153n) THE LINES STATE OF THE ROW: 0 = the normal mode, 2 = DOLOR (the whole PAL frame of 288 lines squashed in
    // the vertical, as a PAL TV showed a game that was not adapted). It is part of what finds the row, like the scale or the
    // button, so a DOLOR mode is a row of its own that carries everything it needs (clock, IF, window, memory) and takes
    // nothing from the normal row at run time. A row that leaves it out is 0. The rule that goes with it lives in the
    // template: a DOLOR row never has scanlines (they cannot line up with a fractional number of output lines per line)
    uint8_t lines;
};

// Looks for the row of the state in force. Returns nullptr when this console has no measured row for it, and then the
// caller keeps doing what it did before: no console is left reading another one's values.
uint8_t modeTableButton();
const ModeRow *modeTableFind();
// (after v155d) THE NORM BY THE FIELD RATE: the status loop passes the smoothed rate of the input; returns true when the Saturn's
// norm changed (PAL console at 60 Hz <-> NTSC console), so the caller places the mode again with the rows of the new one
bool modeTableNoteRate(float rate);
const char *modeTableNormName(); // "PAL 50", "PAL 60" or "NTSC", for the dump
float modeTableLastRate();
void modeTableDescribe(char *buf, size_t n); // the key of the lookup in force and what it found, for the dump
// (after v155i) WHICH BUTTONS HAVE A ROW, FOR THE WEB. The status line (imageTuningReport) ends with " rw=" and 16 hex digits: one byte
// for each of eight modes, in this order: 720p x3 4:3, 720p x5, 720p x4, 720p x3 16:9, 1080p x4 16:9, 1080p x5 16:9, 1080p x4 4:3,
// 1080p x5 4:3. In a byte, bit 0 is button 1 (320 px), bit 1 = 256 px, bit 2 = 320 / 352 px, bit 3 = 352 px, bit 4 = CRT, bit 5 = CRT
// 352 (the button codes of the rows). A bit is set only if the console has a row OF ITS OWN for that button in the norm connected now
// (the Saturn's fallback to the PAL 60 rows is not counted, and neither are the DOLOR rows). A console with no row in the table sends
// nothing, and the web keeps its old rules for it. THE WEB HIDES A BUTTON THAT HAS NO ROW (it could only place nothing), and it
// does so for every console that sends the field, so a console moved to the table gets this by itself: there is nothing to add in
// the firmware, and in the web only the bit of its own 320 / 352 px buttons if they differ from the PC Engine's (bit 2) and the Saturn's
// (bits 0 and 3): see tableNo320 / tableNo352 in webui/src/index.ts. The line has room for this field: Si5351Manager.cpp, sendStatusBar
void modeTableRowsReport(char *buf, size_t n);

// The six steps, always the same and in this order: clock, placement, memory, log.
// (after v154c) only the ADC clock of the row, for the callers that write the memory of the mode first
void modeTableClock(const ModeRow *row);
void modeTableApply(const ModeRow *row);
