#include <Arduino.h>
#include "ModeTable.h"
#include "ConsoleModes.h"
#include "VideoScaling.h" // fixHorizontalParity
#include "Integer1080.h" // settingsProfile()
#include "Scanlines.h"    // disableScanlines
#include "../core/Globals.h"
#include "../web/SerialMirror.h"
#include "../gbs/tv5725.h"
#include "../gbs/GBSController.h" // latchPLLAD
#include "../gbs/GBSPhase.h"      // clamp and coast after a clock change
#include "SyncPresets.h"

// (after v153) THE ROWS. Only data: every number here was measured on the board, with the grid of the width of its own
// button, and the dump it came from is named. A row with no measurement does not exist, so the console keeps the factory
// preset instead of borrowing anybody's values.
//
// THE PC ENGINE, 720p x3, the eight states, measured 2026-12-17. Three dot clocks: 5.37 MHz (the 256 px button, 341.33
// pixels on a line, whole multiples only every three: 1024, 2048, 3072), 7.16 MHz (the 320 and 352 px buttons, 455 pixels,
// multiples 2275, 2730...) and 10.74 MHz. 2730 is out: the board corrupts the first lines above 2275 / 2048, so the LOWEST
// whole multiple that places the picture right is the one to use. The CRT step takes the 256 px mode as its reference, the
// one most games use, and lets the others fill what they fill, which is what a set did: its scan is fixed and the dot clock
// only decides how many pixels fit in the same time.
// (after v155j) THE TABLE LIVES IN FLASH. On the ESP8266 a const array with no PROGMEM takes RAM for good: 78 rows of about 58 bytes were
// 4.5 KB of the ~13 KB the board has free, and the log, the bar and the web's own requests step aside under 11 / 10.5 / 10 KB, so every
// row added took the board closer to a silent page. Now the rows are read one at a time with memcpy_P (rowAt); the only RAM is the copy
// of the row in use (g_rowInUse) and one on the stack where a row is walked. A new row is written exactly as before.
static const ModeRow kRows[] PROGMEM = {
    // profile 3 = PC Engine. output 720 / 1080, then the norm (NORM_PAL50, NORM_PAL60 or NORM_NTSC). scaling 1 = x3 4:3, 4 = x3 16:9, 3 = x4, 2 = x5.
    // button, with the firmware's own codes, one only at a time: 2 = 256 px, 5 = CRT, 3 = 320 px, 4 = 352 px
    // prof  out  norm  sc  bt   adc  ifHrst st2  sp2   hscale vscale  hbSt hbSp  dHbSt dHbSp  dVbSt dVbSp  ifVb   hbin  mem    multiple, error
    {3, 720, NORM_NTSC, 1, 2, 2345, 1172, 1124, 116,  604, 683, 2185, 360, 2130,  468,  745, 27, 23, 25, 126,  2, 13, false,  0, 16, 144, 14, 16}, // 4:3 256 px TEST: the horizontal side of the manual preset made from the branch preset (dump of 2026-12-21 11:50, loaded clean): stock ADC clock 2345, HScale 604 (603 in the manual preset: 527.24 x 2345 / 2048 = 603.7), IF HRST 1172, IF HB 1124/116, HBIN 126, memory feedback clock phase 13. Vertical kept from the measured row. Shape and position not measured at this clock. Before: 2048 1024 974 116 HScale 527 HB 2167/402 d 2167/513 HBIN 160 memory 162 MHz phase 12 // vertical position from dump 2026-12-21 13:34 (scanlines did not fall right at 747/27, IF VB 22/24): VB(d) 745/27, IF VB 23/25
    {3, 720, NORM_NTSC, 1, 5,  2048, 1024,  974, 116,  422, 683, 2396, 144, 2400,  382,  747, 27, 23, 25, 122,  3, 13, true,  -63, 16, 144, 14, 16}, // 4:3 CRT, dump 21:30. 4.9969 against 5.000, the whole width for 256 px. Memory 162 MHz phase 13, of the dump of 2026-12-19 08:20 (it was 185 13) // IF VB 23/25 from dump 2026-12-21 13:35 (scanlines did not fall right at 22/24); the rest unchanged
    {3, 720, NORM_NTSC, 1, 3, 2275, 1137, 1082, 116,  439, 683, 2398, 116, 2402,  378,  747, 27, 23, 25, 162,  5, 13, true,   25, 16, 144, 14, 16}, // 4:3 320 px, dump 21:10. 4.0010 against 4.000, the best of the eight // IF VB 23/25 from dump 2026-12-21 13:34 (scanlines did not fall right at 22/24); the rest unchanged
    {3, 720, NORM_NTSC, 4, 2, 2345, 1172, 1124, 116,  804, 683, 1910, 585, 1910,  700,  747, 27, 23, 25, 128,  2, 13, false,  0, 16, 144, 14, 16}, // 16:9 256 px at ADC 2345: horizontal set measured from the 4:3 256 px row scaled by hand to 16:9 (dump 2026-12-21 12:30): HScale 804, HB 1910/585, HB(d) 1910/700, HBIN 128, memory feedback clock phase 13; VB(d) 747/27 (dump 12:31: bottom border opened two steps from the 745 of the scaled preset; same value as the 2048 row). Grid: 96 x 96 px cells, square. Before (test, 12:17): HScale 805, HB 1850/600, d 1899/741, HBIN 158. Before that, ADC 2048 / memory 162 MHz phase 12 // IF VB 23/25 from dump 2026-12-21 13:36 (scanlines did not fall right at 22/24); the rest unchanged
    {3, 720, NORM_NTSC, 4, 5,  2048, 1024,  974, 116,  562, 683, 1983, 440, 2036,  592,  747, 27, 23, 25, 142,  4, 12, true,   61, 16, 144, 14, 16}, // 16:9 CRT, dump 21:52. 3.7523 against 3.750, the 4:3 shape on a 16:9 canvas. (after v153q) centred by hand, dump of 2026-12-20 18:49: HB 1983/440 and HBIN 142 (2031/488 and 76 before, it sat far to the right); picture on the 16-column grid centred on 640.5 of 1280 // IF VB 23/25 from dump 2026-12-21 13:36 (scanlines did not fall right at 22/24); the rest unchanged
    {3, 720, NORM_NTSC, 4, 3, 2275, 1137, 1088,  80,  585, 683, 2074, 286, 2115,  517,  747, 27, 23, 25, 102,  2, 13, true,   40, 16, 144, 14, 16}, // x3 16:9 320 / 352 px, one button, dump of 2026-12-21 03:09, measured on the 352 grid: cell 96.04 wide by 96.0 tall (2.9999 columns per pixel), +0.04 %, centred on 1280.5 of 2560. It came from 586 (-0.13 %), so 585 is the better of the two steps. Memory of the 352 px dump // IF VB 23/25 from dump 2026-12-21 13:36 (scanlines did not fall right at 22/24); the rest unchanged
    // (after v153f) THE VERTICAL IS THE SAME IN EVERY ROW OF A MODE. Several of them were eating a useful line at the
    // bottom: the border and the vertical position were placed one by one and each row ended up with its own pair. The
    // x3 goes with DIS VB 747 / 27 and IF VB 22 / 24, and the x4, which has its own crop, with 747 / 27 and 83 / 85,
    // measured on the CRT 352 of 2026-12-19 09:44. A row that needs another pair is a row with something to explain.
    // THE 720p x4, its own four rows. In 720p only the x3 has the two shapes: the x4 is a 16:9 mode, so there are four
    // buttons and not eight. The clock of each button is the one of its dot clock, which depends on the console's line and
    // not on the output, so it does not change between x3 and x4.
    // These rows are COMPLETE and are not read from anywhere else: the x4 does not take the x3's placement and change the
    // vertical scale on top, which is what the old code did. The numbers come from the arithmetic of the proportional zoom
    // (scale x 3/4, VScale 512, the window 4/3 wider around the same centre) and are a STARTING POINT to measure, the same
    // way a new mode has always been started from one that works. The vertical crop is the one placed by hand for this
    // console's x4. The memory pair waits for the dump of each button: with 0 / 0 the mode keeps what the preset loads,
    // which is what it did until now, and it goes in the row as soon as each dump arrives.
    {3, 720, NORM_NTSC, 3, 2, 2345, 1172, 1124, 116,  604, 512, 2101, 367, 2101,  532,  747, 27, 84, 86, 140,  2, 13, false,   0, 16, 144, 14, 16}, // x4 256 px at ADC 2345 (was 2048: the line that flickers), made by hand from the x3 16:9 256 px and centred by hand, dump of 2026-12-23 17:57. Grid of 256: cell 128.0 x 128.0 of capture (4.000 per pixel, square), vertical centred. Memory feedback clock phase 13 of that dump. Before (2048): HScale 527, HB 2111/388, HB(d) 2111/545, IF VB 83/85, HBIN 146, memory 162 MHz phase 11.
    {3, 720, NORM_NTSC, 3, 5, 2345, 1172, 1124, 116,  483, 512, 2398, 150, 2402,  368,  747, 27, 84, 86, 142,  2, 13, false,   0, 16, 144, 14, 16}, // x4 CRT at ADC 2345 (was 2048), made by hand from the x3 and centred by hand, dump of 2026-12-23 18:09. Grid of 256: cell 159.9 x 128.0 of capture (5.000 per pixel against 5.000; with HScale 484 it was 4.989, one step narrow). Memory feedback clock phase 13 of that dump. Before (2048): HScale 422, HB 2388/160, HB(d) 2402/373, IF VB 83/85, HBIN 138, memory 162 MHz phase 13.
    {3, 720, NORM_NTSC, 3, 3, 2275, 1137, 1086, 116,  439, 512, 2376, 132, 2402,  373,  747, 27, 83, 85, 178,  4, 13, true,  100, 16, 144, 14, 16}, // x4 320 px, dump of 2026-12-19 09:53, placed by hand. 4.000 measured on the grid. Memory 144 MHz phase 13
    // (after v155i) THE 720p x5 OF THE PC ENGINE, 256 px only (button 2), back after being taken out for its complications. Made by hand at ADC 2345, dump of 2026-12-23 18:29.
    // Grid of 256: cells 159.9 x 160.0 of capture (5.000 per pixel in both directions), centred within 1 px. HScale 483 and VScale 410 as calculated (604 x 4/5 and 2048 / 5).
    // It crops top and bottom by design (144 lines fit). The other widths have no x5 row: the web does not offer them
    {3, 720, NORM_NTSC, 2, 2, 2345, 1172, 1124, 116,  483, 410, 2262, 118, 2262,  376,  745, 27, 121, 123, 110,  2, 13, false,   0, 16, 144, 14, 16}, // x5 16:9 256 px, memory feedback clock phase 13 of that dump
    // (after v153e) THE SECOND STOP OF THE CRT CYCLE, button 6: the same width of screen as the CRT one, sampled with the
    // 7.16 MHz dot clock (ADC 2275 = 455 x 5) for the games that run at it. The scale is the one that gives that same width
    // with 352 pixels of console: 4:3 the whole 1280 (3.636 px per pixel, HScale 483) and 16:9 the 961 px of its CRT
    // (2.730 px per pixel, HScale 644). The rest of the placement starts from the CRT row of each mode. STARTING VALUES
    {3, 720, NORM_NTSC, 1, 6, 2275, 1137, 1082, 116,  483, 683, 2396, 144, 2400,  382,  747, 27, 23, 25,  90,  3, 13, true,    0, 16, 144, 14, 16}, // x3 4:3 CRT 352, dump of 2026-12-19 09:12, placed by hand. 1277 px wide, the whole width. Memory 162 MHz phase 13 // IF VB 23/25 from dump 2026-12-21 13:35 (scanlines did not fall right at 22/24); the rest unchanged
    {3, 720, NORM_NTSC, 4, 6, 2275, 1137, 1088,  80,  644, 683, 1963, 420, 2048,  558,  747, 27, 23, 25, 168,  4, 12, true,    0, 16, 144, 14, 16}, // x3 16:9 CRT 352, dump of 2026-12-19 09:05, placed by hand. 958 px wide against the 961 of its CRT. Memory 144 MHz phase 12 // IF VB 23/25 from dump 2026-12-21 13:37 (scanlines did not fall right at 22/24); the rest unchanged
    {3, 720, NORM_NTSC, 3, 6, 2275, 1137, 1086, 116,  484, 512, 2294, 188, 2402,  373,  747, 27, 83, 85, 138,  3, 13, true,    0, 16, 144, 14, 16}, // x4 CRT 352, dump of 2026-12-19 09:44, placed by hand. 1278 px wide, the same as its CRT. Memory 162 MHz phase 13
    // THE 1080p, its own rows. Another output, so another preset in the chip (0x05) and another line: HT 1601 against the
    // 2402 of the 720p, and VT 1125. Nothing here is read from the 720p rows.
    // scaling 3 = x4 16:9, 7 = x4 4:3, 4 = x5
    {3, 1080, NORM_NTSC, 3, 2, 1991, 1001,  948, 104, 1023, 512, 1290, 310, 1224,  462, 1068, 102, 27, 29,  71,  7, 13, false,   0, 20,  72, 94, 96, 1}, // x4 16:9 256 px, dump of 2026-12-19 17:59. 4.000 measured on the grid. Memory 129 MHz phase 13. CLOCK NOT A WHOLE MULTIPLE, AND IT STAYS THAT WAY: 1991 against the 1024 / 2048 / 3072 of this console. 2048 cannot be used, because the scale would need 1052 and the ceiling is 1023, and 1024 was tried on 2026-12-19 and the picture came out so broken that there was nowhere to place it, which fits the clock being far below the 1750 that is the lowest one in use. Do not propose it again without a reason
    {3, 1080, NORM_NTSC, 3, 3, 2275, 1137, 1010, 104,  877, 512, 1368, 230, 1368,  319, 1064, 103, 27, 29, 208,  7, 13, true,    0, 20,  72, 94, 96}, // x4 16:9 320 / 352 px, dump of 2026-12-19 18:12. 4.000 measured on the grid, with a whole multiple clock (455 x 5). It came from 2489 / 959, which was not a multiple and gave 4.003. Memory 129 MHz phase 13
    {3, 1080, NORM_NTSC, 3, 5, 2489, 1251, 1124, 104, 1023, 512, 1319, 264, 1319,  367, 1066, 103, 27, 29, 222,  7, 13, false,   0, 20,  72, 94, 96, 1}, // x4 16:9 CRT, dump of 2026-12-19 18:19. Memory 129 MHz phase 13. CLOCK NOT A WHOLE MULTIPLE, AND IT STAYS THAT WAY: 2489, with the scale pinned at its 1023 ceiling. 2048 with scale 842 was tried on 2026-12-19: the picture is right until the border is brought in, and the border this mode needs to cover what shows at the sides corrupts it there. It is not a matter of margin, it is a glitch of that placement. Do not propose it again without a reason
    {3, 1080, NORM_NTSC, 3, 6, 2275, 1137, 1010, 104,  935, 512, 1339, 268, 1339,  355, 1066, 103, 27, 29, 222,  7, 13, true,    0, 20,  72, 94, 96}, // x4 16:9 CRT 352, dump of 2026-12-19 18:32, with a whole multiple clock (455 x 5), its own 7.16 MHz dot clock, and the scale away from the ceiling. It came from 2489 / 1023. Memory 129 MHz phase 13
    {3, 1080, NORM_NTSC, 7, 2, 2489, 1251, 1124, 104,  958, 512, 1368, 205, 1368,  327, 1066, 103, 27, 29, 184,  7, 13, false,    0, 20,  72, 94, 96}, // x4 4:3 256 px, dump of 2026-12-19 20:06. 5.3333 measured on the grid, the exact 16/3 of this aspect, 0.000 %. It came from 959 (-0.056 %). Memory 129 MHz phase 13. CLOCK NOT A WHOLE MULTIPLE, AND IT STAYS THAT WAY: 2489. 2048 with scale 789 was tried and the picture corrupts as soon as the border is brought in, and changing the memory does not fix it: a glitch of that placement, the same as the CRT of the 16:9 of this output
    {3, 1080, NORM_NTSC, 7, 3, 2275, 1137, 1010, 104,  657, 512, 1547,  45, 1549,  158, 1064, 103, 27, 29, 210,  4, 13, true,    43, 20,  72, 94, 96}, // x4 4:3 320 / 352 px, dump of 2026-12-19 20:23, measured on the 320 grid. 5.3356 against the 5.3333 of this aspect, +0.043 %, with a whole multiple clock (455 x 5). It came from 658 (-0.087 %), so this is the better of the two steps. Memory 144 MHz phase 13
    {3, 1080, NORM_NTSC, 7, 5, 2489, 1252, 1124, 104,  767, 512, 1489,  91, 1489,  200, 1066, 103, 27, 29, 232,  7, 13, false,    0, 20,  72, 94, 96}, // x4 4:3 CRT, dump of 2026-12-19 20:45, measured on the 256 grid: 6.667 px per pixel, 256 fills 1707 px. That width is the reference of this mode's cycle. Memory 129 MHz phase 13. CLOCK: 2489 is not a whole multiple and there is no usable one (1024 breaks the picture, 2048 corrupts with the border, 3072 is over the board's ceiling)
    {3, 1080, NORM_NTSC, 7, 6, 2275, 1137, 1008, 104,  703, 512, 1494,  95, 1494,  200, 1064, 103, 27, 29, 220,  7, 13, true,    70, 20,  72, 94, 96}, // x4 4:3 CRT 352, dump of 2026-12-21 03:23, measured on the 352 grid: 4.8535 px per pixel (+0.07 %), 352 fills 1707 px, centred at 721.5 of 1440, the same width as its CRT with a 256 game, which is what the cycle is for. It came from 2489 / 792; with the clock at 2275 (455 x 5) the scale that gives the same width is 703, not the 724 of the proportional rule (the width goes with 1 / HScale). Memory 129 MHz phase 13
    // (after v153o) THE VERTICAL POSITION OF THE x5, from the dump of 2026-12-20 18:02 (x5 16:9 256 px): IF VB 51 / 53 and memory window
    // VB 32 / 34, one line higher and the capture start moved. The same pair goes to the x5 CRT and CRT 352 rows in 16:9.
    // The x5 4:3 has its own pair, from the dump of 18:06 (x5 4:3 256 px): IF VB 54 / 56 and VB 38 / 40, which its CRT and CRT 352 rows
    // carry too. (after v153q) the x5 16:9 320 / 352 px row carries the x5 16:9 pair too (IF VB 51 / 53, VB 32 / 34): its IF VB was 76 / 78
    {3, 1080, NORM_NTSC, 8, 5, 2489, 1261, 1124, 104,  614, 409, 1545, 1564, 1545,  146, 1120,  40, 54, 56, 286,  7, 13, false,    0, 20,  72, 38, 40}, // x5 4:3 CRT, dump of 2026-12-19 20:56, measured on a 455 line grid (19 columns), not the 256 one: 6.266 px per its pixel, which is 8.354 per a 256 mode pixel, so a 256 game fills 2139 px. That width is the reference of this mode's cycle. Memory 129 MHz phase 13. CLOCK: 2489, not a whole multiple
    {3, 1080, NORM_NTSC, 8, 2, 2489, 1261, 1124, 104,  767, 409, 1506,  76, 1506,  188, 1120,  40, 54, 56, 210,  3, 13, false,     8, 20,  72, 38, 40}, // x5 4:3 256 px, dump of 2026-12-19 21:11, measured on the 256 grid: cell 80.1 wide by 80.0 tall, square to +0.08 %. Memory 162 MHz phase 13. CLOCK: 2489, not a whole multiple
    {3, 1080, NORM_NTSC, 8, 6, 2489, 1251, 1124, 104,  633, 409, 1527, 1591, 1548,  146, 1120,  40, 54, 56, 278,  7, 13, false,    0, 20,  72, 38, 40}, // x5 4:3 CRT 352, dump of 2026-12-19 21:31, measured on the 352 grid: 6.081 px per pixel, 352 fills 2141 px against the 2139 of its CRT with a 256 game. It came from 614 (2207 px). Memory 129 MHz phase 13. CLOCK: 2489, not a whole multiple
    {3, 1080, NORM_NTSC, 4, 2, 2489, 1252, 1124, 104, 1023, 409, 1340, 262, 1340,  354, 1120,  40, 51, 53, 220,  7, 13, false,    -8, 20,  72, 32, 34, 1}, // x5 16:9 256 px, dump of 2026-12-19 21:36, measured on the 256 grid at 1920: cell 79.9 wide by 80.0 tall, square to -0.08 %, and a step is 0.1 %, so there is nothing to gain. The scale is pinned at its 1023 ceiling anyway. Memory 129 MHz phase 13. CLOCK: 2489, not a whole multiple
    {3, 1080, NORM_NTSC, 4, 5, 2489, 1251, 1124, 104,  818, 409, 1454, 148, 1454,  236, 1120,  40, 51, 53, 254,  7, 13, false,    0, 20,  72, 32, 34}, // x5 16:9 CRT, dump of 2026-12-19 21:38, measured on the 256 grid at 1920: 6.254 px per pixel, a 256 game fills 1601 px. That width is the reference of this mode's cycle. Memory 129 MHz phase 13. CLOCK: 2489, not a whole multiple
    {3, 1080, NORM_NTSC, 4, 6, 2489, 1251, 1124, 104,  844, 409, 1440, 166, 1440,  256, 1120,  40, 51, 53, 240,  7, 13, false,    0, 20,  72, 32, 34}, // x5 16:9 CRT 352, dump of 2026-12-19 21:41, measured on the 352 grid at 1920: 4.550 px per pixel, 352 fills 1602 px against the 1601 of its CRT with a 256 game. It came from 818 (1652 px). Memory 129 MHz phase 13. CLOCK: 2489, not a whole multiple
    {3, 1080, NORM_NTSC, 4, 3, 2489, 1251, 1124, 104,  768, 409, 1493,  93, 1508,  188, 1120,  40, 51, 53, 222,  7, 13, false,     8, 20,  72, 32, 34}, // x5 16:9 320 / 352 px, dump of 2026-12-19 21:44, measured on the 352 grid at 1920: cell 80.03 wide by 79.96 tall, square to +0.08 %. It came from 767 (+0.20 %), and the step the other way makes it worse. Memory 129 MHz phase 13. CLOCK: 2489, not a whole multiple (after v154c) IF HRST 1241 -> 1251, the value of every other row at this clock: with 1241 the picture froze (IN 59.8248 Hz, OUT 59.8551 Hz, never locked).

    // THE SATURN, 720p, the sixteen states: 50 Hz (preset 0x13) and 60 Hz (preset 0x03), x3 4:3, x3 16:9, x4 and x5, each at
    // 320 px (button 1) and 352 px (button 4). Its two widths are two buttons with a clock of their own: the 320 px line has
    // 427 pixels, so 2562 = 427 x 6 is a whole multiple; the 352 px line has 455, so 2275 = 455 x 5 is. IF HB SP2 is 116 in
    // all of them (the two dumps of 2026-12-20 09:05 and 09:06 read 1232 / 116 at 60 and at 50 Hz, and the code leaves the
    // preset's own value in the rest). The 60 Hz rows were measured on a PAL console that reads 59.41 Hz; no NTSC Saturn has
    // been measured, so these are its "60 Hz, any console" rows. Errors from the quality table of CLAUDE.md
    // 50 Hz, 320 px
    {5, 720, NORM_PAL50,  1, 1, 2562, 1281, 1232, 116,  586, 683, 2100, 197, 2104,  338,  748, 24, 68, 70, 228,  7, 13, true,    50, 16, 144, 14, 16}, // x3 4:3 320 px, measured on the 320 grid, cells 96.05 x 96.0 (+0.05 %)
    {5, 720, NORM_PAL50,  4, 1, 2562, 1281, 1232, 116,  782, 683, 1806, 434, 1837,  530,  746, 24, 68, 70, 234,  7, 13, true,   -50, 16, 144, 14, 16}, // x3 16:9 320 px, dump of 2026-12-20 09:06. Cells 47.97 x 48.0. Memory 129 MHz phase 13
    {5, 720, NORM_PAL50,  3, 1, 2562, 1281, 1232, 116,  586, 512, 2094, 206, 2104,  338,  745, 24, 130, 132, 238, 7, 13, true,     0, 16, 144, 14, 16}, // x4 320 px. Cells 64.0 x 64.0
    {5, 720, NORM_PAL50,  2, 1, 2275, 1137, 1088, 116,  417, 410, 2022, 185, 2055,  259,  745, 26, 166, 168, 388, 3,  8, false,  -60, 16, 144, 14, 16}, // x5 320 px, dump of 2026-12-12 21:36. NOT a whole multiple of 427 (5.33 samples per pixel); memory 162 MHz phase 8
    // 50 Hz, 352 px
    {5, 720, NORM_PAL50,  1, 4, 2275, 1137, 1088, 116,  488, 683, 2152,  13, 2156,  338,  747, 23, 68, 70,  94,  7, 13, true,   100, 16, 144, 14, 16}, // x3 4:3 352 px. Cells 96.10 x 96.0. HScale 488 is even, so the parity rule does not touch it
    {5, 720, NORM_PAL50,  4, 4, 2275, 1137, 1088, 116,  651, 683, 1852, 322, 1898,  474,  747, 23, 68, 70, 134,  7, 13, true,    80, 16, 144, 14, 16}, // x3 16:9 352 px, dump of 17:52, measured 2026-12-13. Cells 48.04 x 48.0
    {5, 720, NORM_PAL50,  3, 4, 2275, 1137, 1088, 116,  489, 512, 2154,  23, 2155,  338,  746, 24, 130, 132, 100, 7, 13, true,   -40, 16, 144, 14, 16}, // x4 352 px, measured 2026-12-13. Cells 63.97 x 64.0
    {5, 720, NORM_PAL50,  2, 4, 2275, 1137, 1088, 116,  392, 410, 2020, 133, 2055,  259,  745, 26, 166, 168, 392, 7,  8, true,  -160, 16, 144, 14, 16}, // x5 352 px, measured 2026-12-13. Cells 159.50 x 159.75. HScale 391 would be better (+0.10 %) but breaks the picture
    // 60 Hz, 320 px
    {5, 720, NORM_PAL60, 1, 1, 2562, 1281, 1232, 116,  523, 683,  145, 244, 2383,  386,  746, 24, 10, 12, 246,  7, 13, true,   110, 16, 144, 14, 16}, // x3 4:3 320 px, measured on the 320 grid. Cells 96.06 x 95.96. Memory 129 MHz phase 13. It worked as it was before the table; with the table it comes out with garbage on the left (2026-12-20), cause not found yet
    {5, 720, NORM_PAL60, 4, 1, 2562, 1281, 1232, 116,  697, 683, 2029, 500, 2039,  606,  746, 24, 10, 12, 244,  8, 13, true,    70, 16, 144, 14, 16}, // x3 16:9 320 px, dump of 2026-12-20 09:05, IN 59.41 Hz. Cells 96.07 x 96.0. Memory 108 MHz phase 13
    {5, 720, NORM_PAL60, 3, 1, 2562, 1281, 1232, 116,  523, 512, 2395, 272, 2402,  375,  746, 24, 73, 75, 276,  2, 13, true,    50, 16, 144, 14, 16}, // x4 320 px, measured on the 320 grid. Cells 128.06 x 128.0. Memory feedback phase 13. It worked as it was before the table; with the table it comes out with garbage on the left (2026-12-20), cause not found yet
    {5, 720, NORM_PAL60, 2, 1, 2562, 1281, 1232, 116,  419, 410, 2284, 145, 2352,  386,  745, 26, 110, 112, 374, 4, 14, true,    10, 16, 144, 14, 16}, // x5 320 px, dump of 2026-12-11, remeasured 12-13. Cells 159.83 x 159.81. Memory 144 MHz phase 14
    // 60 Hz, 352 px
    {5, 720, NORM_PAL60, 1, 4, 2275, 1137, 1088, 116,  436, 683,   62, 153, 2366,  354,  748, 24, 10, 12, 205,  7, 13, true,    40, 16, 144, 14, 16}, // x3 4:3 352 px, measured on the 352 grid. Cells 96.0 x 95.96. Garbage on the left in this mode (2026-12-20): it does not fit in the free space of the line, a shift of the windows does not cure it
    {5, 720, NORM_PAL60, 4, 4, 2275, 1137, 1088, 116,  581, 683, 2098, 363, 2118,  534,  746, 24, 10, 12, 130,  7, 13, true,    60, 16, 144, 14, 16}, // x3 16:9 352 px, dump of 16:27. Cells 96.05 x 96.0
    {5, 720, NORM_PAL60, 3, 4, 2275, 1137, 1088, 116,  436, 512, 2270, 187, 2378,  339,  746, 24, 73, 75, 234,  4, 13, true,     0, 16, 144, 14, 16}, // x4 352 px. Cells 128.0 x 128.0. Memory 144 MHz phase 13
    {5, 720, NORM_PAL60, 2, 4, 2400, 1200, 1150, 116,  368, 410, 2330, 131, 2330,  387,  745, 26, 110, 112, 398,  7, 13, false,   80, 16, 144, 14, 16}, // x5 352 px, measured on the 352 grid. Cells 160.0 x 159.88. 2400 is NOT a whole multiple: none of 455 fits here (2275 and 2562 / 2730 leave garbage over the sides)
    // THE JAPANESE SATURN, NTSC (59.8257 Hz, 262 lines). Measured on a real Japanese console on 2026-12-23, one mode at a time. These rows are NOT used yet: modeTableNorm still returns PAL60 for every 60 Hz Saturn, until the automatic detection of the norm and the manual selector exist. The 720p is complete; the 1080p is being measured mode by mode (the rows of the PAL 60 serve until then)
    {5, 720, NORM_NTSC, 4, 1, 2562, 1281, 1232, 116,  702, 683, 2014, 510, 2039,  606,  747, 24, 12, 14, 264,  8, 13, true,     0, 16, 144, 14, 16}, // NTSC x3 16:9 320 px. Cells 96.0 x 96.0, centred (margins 320 / 319). Memory 108 MHz phase 13. A first try at 692 went the wrong way: a bigger scale is a narrower picture
    {5, 720, NORM_NTSC, 4, 4, 2345, 1172, 1122, 116,  603, 683, 2201, 409, 2201,  533,  746, 24, 12, 14, 188,  7, 13, false,   30, 16, 144, 14, 16}, // NTSC x3 16:9 352 px. Cells 96.03 x 96.0, centred (margins 223 / 222). CLOCK 2345, NOT A WHOLE MULTIPLE: at 2275 a line appeared with scales 581 and 585; at 2345 it did not. If it comes back, try 1820 (scale 468). Memory 129 MHz phase 13
    {5, 720, NORM_NTSC, 1, 1, 2562, 1281, 1232, 116,  526, 683,  135, 244, 2383,  378,  746, 24, 10, 12, 250,  7, 13, true,   -60, 16, 144, 14, 16}, // NTSC x3 4:3 320 px. Cells 95.94 x 96.0, centred. Memory 129 MHz phase 13
    {5, 720, NORM_NTSC, 1, 4, 2345, 1172, 1122, 116,  453, 683, 2394, 118, 2400,  354,  746, 24, 12, 14, 180,  7, 13, false, -90, 16, 144, 14, 16}, // NTSC x3 4:3 352 px. Cells 95.92 x 96.0, centred (452 gave +0.15 %). CLOCK 2345, NOT A WHOLE MULTIPLE: at 2275 the picture broke on selecting it (vertically doubled lines) and the window that cures it leaves garbage on screen; the HB window wraps the end of the line (HB ST > HB SP). Memory 129 MHz phase 13
    {5, 720, NORM_NTSC, 3, 1, 2562, 1281, 1232, 116,  527, 512, 2393, 280, 2401,  375,  745, 24, 73, 75, 284,  2, 13, true,     0, 16, 144, 14, 16}, // NTSC x4 320 px, dump 07:58 + 320 grid. Cells 128.0 x 128.0, centred (+1 px). It started from the row of the PAL 60 (HScale 523, cells 128.97: the Japanese console's dot clock is 0.58 % faster) and 527 closes it. Memory feedback clock phase 13
    {5, 720, NORM_NTSC, 3, 4, 2275, 1137, 1088, 116,  439, 512, 2270, 198, 2378,  339,  746, 24, 73, 75, 246,  4, 13, true,    20, 16, 144, 14, 16}, // NTSC x4 352 px, dump 08:02 + 352 grid. Cells 128.03 x 128.0, centred. It started from the row of the PAL 60 (HScale 436, cells 128.92: the Japanese console's dot clock is 0.58 % faster) and 439 closes it. ADC 2275 (455 x 5). Memory 144 MHz phase 13
    {5, 720, NORM_NTSC, 2, 1, 2562, 1281, 1232, 116,  422, 410, 2284, 156, 2354,  380,  745, 26, 110, 112, 382,  4, 14, true,     0, 16, 144, 14, 16}, // NTSC x5 320 px, dump 08:06 + 320 grid. Cells 159.86 x 159.86, square and centred, placed by hand (borders -6 / +2 kept from the mode, HBIN 382). It started from the row of the PAL 60 (HScale 419, cells 161.0 x 159.8: the Japanese console's dot clock is 0.58 % faster) and 422 closes it. ADC 2562 (427 x 6). Memory 144 MHz phase 14
    {5, 720, NORM_NTSC, 2, 4, 2400, 1200, 1150, 116,  371, 410, 2324, 136, 2332,  380,  745, 26, 110, 112, 402,  7, 13, false,    0, 16, 144, 14, 16}, // NTSC x5 352 px, dump 08:10 + 352 grid. Cells 159.86 x 159.86, square and centred, placed by hand (HB 2324/136, HBIN 402). It started from the row of the PAL 60 (HScale 368, cells 161.14 x 159.86: the Japanese console's dot clock is 0.58 % faster) and 371 closes it. 2400 is NOT a whole multiple: none of 455 fits here (2275 and 2562 / 2730 leave garbage over the sides). Memory 129 MHz phase 13
    {5, 1080, NORM_NTSC, 3, 1, 2275, 1137, 1084, 104,  937, 512, 1268, 225, 1389, 336, 1063, 97, 15, 17, 142,  2, 13, true,     0, 20, 72, 94, 96}, // NTSC 1080p x4 16:9 320 px, dump 09:19 + 320 grid. Cells 64.0 x 64.0, square and centred (321 to 1599 of 1920), placed by hand (HB 1268/225, HB(d) 1389/336). It started from the row of the PAL 60 (HScale 930, cells 64.47: the Japanese console's dot clock is 0.58 % faster) and 937 closes it. ADC 2275 (455 x 5). Memory feedback clock phase 13 (108 MHz showed the intermittent horizontal line after moving the border; changing the memory cleared it)
    {5, 1080, NORM_NTSC, 3, 4, 2275, 1137, 1084, 104,  879, 512, 1348, 170, 1389, 320, 1063, 97, 15, 17, 114,  7, 13, true,     0, 20, 72, 94, 96}, // NTSC 1080p x4 16:9 352 px, dump 09:23 + 352 grid. Cells 64.0 x 64.0, square and centred (257 to 1663 of 1920). It started from the row of the PAL 60 (HScale 872, cells 64.53: the Japanese console's dot clock is 0.58 % faster); 878 gave 64.08 and 879 closes it. ADC 2275 (455 x 5). Memory 129 MHz phase 13
    {5, 1080, NORM_NTSC, 7, 4, 2275, 1137, 1084, 104,  660, 512, 1518, 1555, 1551, 156, 1063, 97, 15, 17, 100,  3, 13, true,   -90, 20, 72, 94, 96}, // NTSC 1080p x4 4:3 352 px, dump 09:57 + 352 grid on a 4:3 capture (1440 x 1080). Cells 63.94 x 64.0, centred on 720.0 (-0.09 %). It started from the row of the PAL 60 (HScale 655, cells 64.44: the Japanese console's dot clock is 0.58 % faster); 659 gave 64.06 (+0.09 %, centre 721.5) and 660 is the same distance the other way, centred. ADC 2275 (455 x 5). Memory 162 MHz phase 13
    {5, 1080, NORM_NTSC, 7, 1, 2275, 1137, 1084, 104,  703, 512, 1505,   38, 1554, 156, 1063, 97, 15, 17, 144,  4, 13, true,   -50, 20, 72, 94, 96}, // NTSC 1080p x4 4:3 320 px, dump 09:59 + 320 grid on a 4:3 capture (1440 x 1080). Cells 63.97 x 64.0, centred on 720.5 (-0.05 %). It started from the row of the PAL 60 (HScale 697, cells 64.53: the Japanese console's dot clock is 0.58 % faster) and 703 closes it (702 would give 64.08). ADC 2275 (455 x 5). Memory 144 MHz phase 13
    {5, 1080, NORM_NTSC, 4, 1, 2275, 1137, 1084, 104,  750, 410, 1458,   69, 1488, 191, 1123, 33, 38, 40, 122,  8, 13, true,   -80, 20, 72, 28, 30}, // NTSC 1080p x5 16:9 320 px, dump 10:02 + 320 grid. Cells 79.94 x 80.0, centred on 959.5 (-0.08 %). It started from the row of the PAL 60 (HScale 745, cells 80.47: the Japanese console's dot clock is 0.58 % faster); 749 gave 80.06 (+0.08 %) and 750 is the same distance the other way. ADC 2275 (455 x 5). Memory 108 MHz phase 13
    {5, 1080, NORM_NTSC, 4, 4, 2275, 1137, 1084, 104,  703, 410, 1497,   33, 1517, 191, 1119, 33, 38, 40, 140,  7, 13, true,    70, 20, 72, 28, 30}, // NTSC 1080p x5 16:9 352 px, dump 10:05 + 352 grid. Cells 80.06 x 80.0, centred on 960.0 (+0.07 %). It started from the row of the PAL 60 (HScale 699, cells 80.5: the Japanese console's dot clock is 0.58 % faster) and 703 closes it (704 would give 79.93, no better). ADC 2275 (455 x 5). Memory 129 MHz phase 13
    // (after v153n) THE SATURN'S 1080p, the 16 rows of its 8 modes (x4 and x5, 16:9 and 4:3, at 50 and at 60 Hz) in both widths.
    // They come from the old Saturn code (sat1080Write, removed after v155b), run through a script that follows it line by line for each state, so
    // they are the values the board was running and not a transcription by hand. The 320 px button of the Saturn in 1080p uses
    // the line of the 352 px one (ADC 2275), with its own scale and windows, and that is why its clock is not a whole multiple of
    // its 427 pixel line. The sync and the blanking are the ones the preset loads: 1080p 60 Hz 20 / 72 and VB 94 / 96 (x4) or
    // 28 / 30 (x5), 1080p 50 Hz 8 / 56 and VB 80 / 82 (x4) or 30 / 32 (x5). The memory is what the old list GAVE: in the 60 Hz x5
    // the line of its case ended in a comment that swallowed the rest, so that slot fell into the one of the x4 and ran the
    // pair of the x4, not the one its note describes (162 15 for the 4:3 of 320 px, 144 13 for the 352 px one, 129 13 for the 16:9)
    {5, 1080, NORM_PAL50, 3, 1, 2236, 1118, 1062,  104, 1023,  512, 1322,  198, 1225,  283, 1062,  100,   64,   66,  168,  3, 15, false,  -16, 8, 56, 80, 82}, // 50 Hz 1080p x4 16:9 320 px. Measured with the 320 grid (cells 64 x 64 px, centred, error under 0.1 %); the dump matches the values of the old code
    {5, 1080, NORM_PAL50, 3, 4, 2275, 1137, 1082,  104,  977,  512, 1214,  154, 1230,  279, 1062,  100,   64,   66,  150,  8, 15, true,   47, 8, 56, 80, 82}, // 50 Hz 1080p x4 16:9 352 px. Measured with the 352 grid (cells 64 x 64 px, error under 0.1 %); the dump matches the values of the old code
    {5, 1080, NORM_PAL50, 7, 1, 2275, 1137, 1084,  104,  781,  512, 1292,    3, 1380,  123, 1061,   99,   65,   67,  122,  3, 15, false,   47, 8, 56, 80, 82}, // 50 Hz 1080p x4 4:3 320 px. Measured with the 320 grid on a 4:3 capture (cells 64 x 64 px, centred, error under 0.1 %); the dump matches the values of the old code
    {5, 1080, NORM_PAL50, 7, 4, 2275, 1137, 1084,  104,  733,  512, 1355, 1401, 1380,  123, 1061,   99,   65,   67,  128,  3, 15, true,   40, 8, 56, 80, 82}, // 50 Hz 1080p x4 4:3 352 px. Measured with the 352 grid on a 4:3 capture (cells 64 x 64 px, centred, error under 0.1 %); the dump matches the values of the old code
    {5, 1080, NORM_PAL50, 4, 1, 2275, 1137, 1082,  104,  833,  410,    9,   30, 1315,  183, 1120,   32,   94,   96,   98,  8, 15, false,  -13, 8, 56, 30, 32}, // 50 Hz 1080p x5 16:9 320 px. Measured with the 320 grid (cells 80 x 80 px, centred, error under 0.1 %). HScale 833, HB 9/30 and IF HBIN 98 come from the dump; the old code had 834, 6/32 and 100
    {5, 1080, NORM_PAL50, 4, 4, 2275, 1137, 1084,  104,  783,  410, 1277,   13, 1380,  123, 1119,   37,   96,   98,  138,  3, 15, true,  -30, 8, 56, 30, 32}, // 50 Hz 1080p x5 16:9 352 px. Measured with the 352 grid (cells 80 x 80 px, centred, error under 0.1 %); the dump matches the values of the old code
    {5, 1080, NORM_PAL50, 8, 1, 2275, 1137, 1084,  104,  625,  410, 1330, 1346, 1380,  117, 1119,   37,   96,   98,  214,  3, 15, false,   38, 8, 56, 30, 32}, // 50 Hz 1080p x5 4:3 320 px. Measured with the 320 grid on a 4:3 capture (cells 80 x 80 px, centred, error under 0.1 %); the dump matches the values of the old code
    {5, 1080, NORM_PAL50, 8, 4, 2275, 1137, 1084,  174,  587,  410, 1439,   22, 1440,   52, 1120,   42,   96,   98,  268,  7, 13, true,   30, 8, 56, 30, 32}, // 50 Hz 1080p x5 4:3 352 px. Measured with the 352 grid on a 4:3 capture (cells 80 x 80 px, centred, error under 0.1 %); the dump matches the values of the old code
    {5, 1080, NORM_PAL60, 3, 1, 2275, 1137, 1084,  104,  930,  512, 1291,  228, 1389,  320, 1063,   97,   15,   17,  142,  8, 13, false,   70, 20, 72, 94, 96}, // 60 Hz 1080p x4 16:9 320 px. Measured with the 320 grid, PAL console at 59.41 Hz (cells 64 x 64 px, centred, error under 0.1 %); the dump matches the values of the old code
    {5, 1080, NORM_PAL60, 3, 4, 2275, 1137, 1084,  104,  872,  512, 1381,  168, 1389,  320, 1063,   97,   15,   17,  110,  7, 13, true,   20, 20, 72, 94, 96}, // 60 Hz 1080p x4 16:9 352 px. Measured with the 352 grid, PAL console at 59.41 Hz (cells 64 x 64 px, centred, error under 0.1 %); the dump matches the values of the old code
    {5, 1080, NORM_PAL60, 7, 1, 2275, 1137, 1084,  104,  697,  512, 1514,   32, 1554,  156, 1063,   97,   15,   17,  138,  4, 13, false,   78, 20, 72, 94, 96}, // 60 Hz 1080p x4 4:3 320 px. Measured with the 320 grid on a 4:3 capture, PAL console at 59.41 Hz (cells 64 x 64 px, centred, error under 0.1 %); the dump has IF HBIN 138 where the old code had 136
    {5, 1080, NORM_PAL60, 7, 4, 2275, 1137, 1084,  104,  655,  512, 1543, 1565, 1551,  156, 1063,   97,   15,   17,   98,  3, 13, true,  -70, 20, 72, 94, 96}, // 60 Hz 1080p x4 4:3 352 px. Measured with the 352 grid on a 4:3 capture, PAL console at 59.41 Hz (cells 64 x 64 px, centred, error under 0.1 %); the dump matches the values of the old code
    {5, 1080, NORM_PAL60, 4, 1, 2275, 1137, 1084,  104,  745,  410, 1483,   69, 1488,  191, 1123,   33,   38,   40,  120,  8, 13, false, -100, 20, 72, 28, 30}, // 60 Hz 1080p x5 16:9 320 px. Measured with the 320 grid, PAL console at 59.41 Hz (cells 80 x 80 px, centred, error under 0.1 %); the dump has IF HBIN 120 where the old code had 118
    {5, 1080, NORM_PAL60, 4, 4, 2275, 1137, 1084,  104,  699,  410, 1509,   25, 1517,  191, 1119,   33,   38,   40,  126,  7, 13, true,  -80, 20, 72, 28, 30}, // 60 Hz 1080p x5 16:9 352 px. Measured with the 352 grid, PAL console at 59.41 Hz (cells 80 x 80 px, centred, error under 0.1 %); the dump matches the values of the old code
    {5, 1080, NORM_PAL60, 8, 1, 2275, 1137, 1084,  104,  558,  410, 1503, 1519, 1553,  117, 1119,   29,   39,   41,  214,  4, 13, false,    0, 20, 72, 28, 30}, // 60 Hz 1080p x5 4:3 320 px. Taken from the old Saturn code by running it. NOT measured: carried over from the 50 Hz mode and scaled (HScale 625 / 1.12)
    {5, 1080, NORM_PAL60, 8, 4, 2275, 1137, 1084,  174,  524,  410,    0,   23, 1611,   52, 1119,   29,   39,   41,  272,  3, 13, true,    0, 20, 72, 28, 30}, // 60 Hz 1080p x5 4:3 352 px. Taken from the old Saturn code by running it. NOT measured: the 50 Hz state carried over (experimental, broken line seen at 60 Hz)
    // (after v153n) THE SATURN'S DOLOR, four rows (PAL, 320 px only: lines = 2). Each one carries everything it needs: the clock
    // and the IF of its normal mode (the DOLOR does not write a clock of its own), the horizontal placement as it was measured
    // and the vertical squashed so that the whole PAL frame of 288 lines fits: the picture takes 83.3 % of the lines it takes in
    // the normal mode (VScale 822 in 720p, 614 in 1080p, measured on the 960 lines the picture occupies there). Dumps of
    // 2026-12-13 (17:15 the 720p 4:3, 17:55 the 720p 16:9, 18:25 the 1080p 16:9, 18:35 the 1080p 4:3). The shape error is not
    // recorded: a squashed picture has no cell to measure it with. DOLOR is never remembered; it lives in RAM until the next mode
    {5, 720,  NORM_PAL50,  1, 1, 2562, 1281, 1232, 116,  586, 822, 2100, 197, 2104,  338,  744, 24, 11, 13, 228,  7, 13, true,     0, 16, 144, 14, 16, 0, 2}, // DOLOR 720p x3 4:3 320 px
    {5, 720,  NORM_PAL50,  4, 1, 2562, 1281, 1232, 116,  782, 822, 1806, 434, 1837,  530,  746, 24, 18, 20, 234,  7, 13, true,     0, 16, 144, 14, 16, 0, 2}, // DOLOR 720p x3 16:9 320 px
    {5, 1080, NORM_PAL50,  3, 1, 2236, 1118, 1062, 104, 1023, 614, 1322, 198, 1225,  279, 1062, 100, 15, 17, 168,  3, 15, false,    0,  8,  56, 80, 82, 0, 2}, // DOLOR 1080p x4 16:9 320 px (HScale 1023 with the bypass off, like its normal mode)
    {5, 1080, NORM_PAL50,  7, 1, 2275, 1137, 1084, 104,  781, 614, 1292,   3, 1380,  123, 1061,  99, 16, 18, 122,  3, 15, false,    0,  8,  56, 80, 82, 0, 2}, // DOLOR 1080p x4 4:3 320 px
};

// WHICH BUTTON IS PRESSED, in one single place. The buttons of a mode are exclusive, so this gives ONE value, and with the
// codes the firmware already uses in rto->integer1080Centered: 1 = 320 px, 2 = 256 px, 3 = 320 px whole pixel, 4 = 352 px
// whole pixel, and 5 = CRT, the next free number of the same list. They are all widths, the CRT one too: that button is the
// width a set of the period showed, and it has no code in that switch only because the chip records it in the step. The
// width is kept AS IT IS, with no numbering of our own and no gaps. 6 is the second stop of the CRT cycle (width 5).
// What has to be translated is the step of the size cycle, because it does NOT mean the same thing in every console: in the
// PC Engine and the SNES step 1 is the CRT button, while in the Mega Drive step 1 is its 320 px button. That translation
// lives here and nowhere else, so a console is added by writing its line in this function and its rows in the table.
uint8_t modeTableButton()
{
    const uint8_t width = rto->integer1080Centered; // 0 = none, and 1..4 as above
    const uint8_t step = (uint8_t)(uopt->sizeStep & 3);
    switch (settingsProfile()) {
        case 3: // the PC Engine: 256 px, CRT, 320 px and 352 px. The SNES: narrow button and CRT, no widths of its own
        case 2: // In NTSC the four buttons go by the width alone and the CRT one is width 1 (the bar reads it «320 px»,
                // which in these two consoles IS the CRT button); in PAL the CRT is step 1 with the width still at 0 or 1
            // (after v155i) the PC Engine's 720p x5 has ONE button, 256 px: whatever width was left from another mode, this is its row
            if (settingsProfile() == 3 && (rto->presetID == 0x03 || rto->presetID == 0x13) && uopt->integer720 == 2)
                return 2;
            if (width == 5)
                return 6; // (after v153e) the second stop of the CRT cycle: the same width of screen at 7.16 MHz
            if (width == 4)
                return 3; // (after v153f) 320 px and 352 px are ONE button: the same dot clock of 7.16 MHz and the same
                          // target, so the same scale and the same window. They were two because they were measured apart
            return (width == 1 || (step == 1 && width == 0)) ? 5 : width;
        case 5: // the Saturn: two buttons, 320 px and 352 px, each with its own clock. Whatever else the switch says, it is the 320 px one
            return (width == 4) ? 4 : 1;
        case 1: // the Mega Drive: here step 1 IS the 320 px button, there is no CRT step
            return (step == 1 && width <= 1) ? 1 : width;
        default:
            // a console still to be measured: the width as it stands. Its step is not read until its line is written here
            return width;
    }
}

// (after v155d) THE NORM OF THE MACHINE THAT IS CONNECTED. A PAL preset means PAL at 50 Hz. At 60 Hz the choice is between a PAL
// console running at 60 Hz and an NTSC one, and the field rate of the input settles it for the Saturn, the only console with
// both machines measured: the PAL Saturn at 60 Hz reads 59.41 Hz and the Japanese one 59.83 Hz (262 lines both). The rate
// comes from the status loop (modeTableNoteRate) already smoothed, and a hysteresis keeps it from flipping at the border.
// The other consoles that have rows are NTSC consoles. A choice by hand is still to be built and replaces this reading and nothing else
static bool g_satNtsc = false; // the Saturn at 60 Hz reads as NTSC: set by modeTableNoteRate
static float g_lastRate = 0.0f;

bool modeTableNoteRate(float rate)
{
    g_lastRate = rate;
    // below 59.0 or above 61.0 it is not a 60 Hz source at all: nothing is decided, what was known stays
    if (rate < 59.0f || rate > 61.0f)
        return false;
    // the border between 59.41 (PAL console at 60 Hz) and 59.83 (NTSC) is 59.62; each side holds 0.08 Hz past it
    const bool now = g_satNtsc ? (rate > 59.54f) : (rate > 59.70f);
    const bool changed = (now != g_satNtsc);
    g_satNtsc = now;
    return changed;
}

const char *modeTableNormName()
{
    if (rto->presetID == 0x13 || rto->presetID == 0x15)
        return "PAL 50";
    return g_satNtsc ? "NTSC" : "PAL 60";
}

float modeTableLastRate()
{
    return g_lastRate;
}

static uint8_t modeTableNorm(uint8_t profile)
{
    if (rto->presetID == 0x13 || rto->presetID == 0x15)
        return NORM_PAL50;
    if (profile == 5)
        return g_satNtsc ? NORM_NTSC : NORM_PAL60;
    return NORM_NTSC;
}

#define K_ROWS (sizeof(kRows) / sizeof(kRows[0]))
// (after v155j) row i of the table, copied out of flash
static void rowAt(uint8_t i, ModeRow &out)
{
    memcpy_P(&out, &kRows[i], sizeof(ModeRow));
}
// the row that modeTableFind hands out: a copy in RAM of the one found (the table itself is in flash). It stays valid until the next
// lookup, which in the same state of the board finds the same row; modeTableApply takes its own copy anyway
static ModeRow g_rowInUse;

// THE LOOKUP, one function for the two tries of modeTableFind
static const ModeRow *modeTableLookup(uint8_t profile, uint16_t output, uint8_t norm, uint8_t scaling, uint8_t button, uint8_t lines)
{
    ModeRow r;
    for (uint8_t i = 0; i < K_ROWS; i++) {
        rowAt(i, r);
        if (r.profile == profile && r.output == output && r.norm == norm &&
            r.scaling == scaling && r.button == button && r.lines == lines) {
            g_rowInUse = r;
            return &g_rowInUse;
        }
    }
    return nullptr;
}

// (after v155d) THE KEY OF THE LAST LOOKUP, for the dump: which row the firmware looked for and whether it found one, so a mode
// that was not placed by a row can be told from one that was
static uint8_t g_keyProfile, g_keyNorm, g_keyScaling, g_keyButton, g_keyLines;
static uint16_t g_keyOutput;
static bool g_keyFallback;

void modeTableDescribe(char *buf, size_t n)
{
    const ModeRow *r = modeTableFind(); // looks again, so the key is the one in force now
    snprintf_P(buf, n, PSTR("profile %u %up norm %u scale %u button %u lines %u -> %s"), (unsigned)g_keyProfile, (unsigned)g_keyOutput,
             (unsigned)g_keyNorm, (unsigned)g_keyScaling, (unsigned)g_keyButton, (unsigned)g_keyLines,
             r == nullptr ? "NO ROW" : (g_keyFallback ? "row of the PAL 60 (provisional)" : "own row"));
}

// (after v155i) WHICH BUTTONS HAVE A ROW, FOR THE WEB. The status line carries " rw=" and 16 hex digits: one byte per (output, scale)
// in this order, 720p x3 4:3 (1), x5 (2), x4 (3), x3 16:9 (4), then 1080p x4 16:9 (3), x5 16:9 (4), x4 4:3 (7), x5 4:3 (8). In each
// byte, bit 0 is button 1, bit 1 is button 2 and so on up to button 6 (the codes of the table: 1 = 320 px, 2 = 256 px, 3 = 320 / 352
// px, 4 = 352 px, 5 = CRT, 6 = CRT 352). A bit is set when the console has a row of its own for that button in the norm connected
// now, the normal one (not DOLOR). A console with no row at all in the table sends nothing: the web keeps its old rules for it.
// The fallback of the Saturn is NOT counted: only rows that exist
void modeTableRowsReport(char *buf, size_t n)
{
    if (buf == nullptr || n < 24)
        return;
    const uint8_t profile = settingsProfile();
    bool any = false;
    ModeRow r;
    for (uint8_t i = 0; i < K_ROWS; i++) {
        rowAt(i, r);
        if (r.profile == profile) {
            any = true;
            break;
        }
    }
    if (!any)
        return;
    const uint8_t norm = modeTableNorm(profile);
    static const uint8_t k720[4] = {1, 2, 3, 4};
    static const uint8_t k1080[4] = {3, 4, 7, 8};
    uint8_t mask[8] = {0, 0, 0, 0, 0, 0, 0, 0};
    for (uint8_t i = 0; i < K_ROWS; i++) {
        rowAt(i, r);
        if (r.profile != profile || r.norm != norm || r.lines != 0 || r.button < 1 || r.button > 6)
            continue;
        const uint8_t *list = (r.output == 720) ? k720 : ((r.output == 1080) ? k1080 : nullptr);
        if (list == nullptr)
            continue;
        for (uint8_t j = 0; j < 4; j++) {
            if (list[j] == r.scaling)
                mask[(r.output == 720 ? 0 : 4) + j] |= (uint8_t)(1u << (r.button - 1));
        }
    }
    snprintf_P(buf, n, PSTR(" rw=%02X%02X%02X%02X%02X%02X%02X%02X"), mask[0], mask[1], mask[2], mask[3], mask[4], mask[5], mask[6], mask[7]);
}

const ModeRow *modeTableFind()
{
    // THE STATE IN FORCE, read the same way for every console. The output comes from the preset in the chip, not from the
    // mode switches: uopt->integer720 keeps the 720p mode that was chosen while the output is 1080p, and uopt->integer1080
    // does the same the other way round, so the output has to be settled first and the scale read from the switch that
    // belongs to it. Otherwise a mode finds a row of the other output and takes its clock and its memory
    uint16_t output = 0;
    if (rto->presetID == 0x03 || rto->presetID == 0x13)
        output = 720;
    else if (rto->presetID == 0x05 || rto->presetID == 0x15)
        output = 1080;
    else
        return nullptr; // a stock preset: nothing of ours to place
    // the console's own profile, never another's
    const uint8_t profile = settingsProfile();
    // (after v155) THE NORM: which of the console's three machines is connected, PAL at 50 Hz, a PAL console at 60 Hz or an
    // NTSC one. Each has rows of its own and none shares anything with another
    const uint8_t norm = modeTableNorm(profile);
    // THE SCALE, with the aspect inside. In 720p the aspect is already part of it (1 = x3 4:3, 4 = x3 16:9), but in 1080p
    // integer1080 only says 3 for the x4 and 4 for the x5, and the 4:3 of the x4 travels in another switch. Without a code
    // of its own the two aspects of the x4 would share one row and lay their values over each other, so the 4:3 gets 7
    uint8_t scaling = uopt->integer720;
    if (output == 1080) {
        scaling = uopt->integer1080;
        if (scaling == 3 && tv43Active())
            scaling = 7; // 1080p x4 4:3
        else if (scaling == 4 && tv43Active())
            scaling = 8; // 1080p x5 4:3, which this console has of its own since v123e
    }
    const uint8_t button = modeTableButton();
    // (after v153n) the lines state is part of the key: 2 while DOLOR is on in this mode, 0 otherwise
    const uint8_t lines = linesDolorActive() ? 2 : 0;
    g_keyProfile = profile;
    g_keyOutput = output;
    g_keyNorm = norm;
    g_keyScaling = scaling;
    g_keyButton = button;
    g_keyLines = lines;
    g_keyFallback = false;
    const ModeRow *found = modeTableLookup(profile, output, norm, scaling, button, lines);
    // TEMPORARY, UNTIL THEY ARE MEASURED: the Japanese Saturn has rows for its 720p x3 only. A mode of it with no row yet uses the
    // row of the PAL Saturn at 60 Hz, which was checked to be a fair fit on the NTSC machine (dot clock 0.58 % apart). Each NTSC row
    // that gets measured takes its place and this fallback goes away when the last one is in
    if (found == nullptr && profile == 5 && norm == NORM_NTSC) {
        found = modeTableLookup(profile, output, NORM_PAL60, scaling, button, lines);
        g_keyFallback = (found != nullptr);
    }
    return found;
}

// (after v154c) THE ADC CLOCK ON ITS OWN, so that it can go before the memory of the mode: the PLL relock disturbs the lines
// that the SDRAM reset has just left, and a jump to another width (320 / 352 px or CRT to 256 px) left one corrupt line on
// the screen until the placement was written again 700 ms later
void modeTableClock(const ModeRow *row)
{
    if (row == nullptr)
        return;
    if (GBS::PLLAD_MD::read() != row->adc) {
        GBS::PLLAD_MD::write(row->adc);
        latchPLLAD();
        delay(1);
        updateClampPosition();
        updateCoastPosition(0);
    }
}

void modeTableApply(const ModeRow *rowIn)
{
    if (rowIn == nullptr)
        return;
    const ModeRow rowCopy = *rowIn; // (after v155j) its own copy: what is written below cannot change under it
    const ModeRow *row = &rowCopy;

    // 1. THE CLOCK, FIRST AND ONCE. Everything written afterwards is built on the clock already in force; the other way
    // round the PLL relocks after the placement and what was written stops being worth anything. (If the caller has already
    // written it, before the memory, this does nothing)
    modeTableClock(row);
    GBS::IF_HSYNC_RST::write(row->ifHrst);
    GBS::IF_LINE_SP::write(row->ifHrst + 65);
    GBS::IF_HB_ST2::write(row->ifHbSt2);
    GBS::IF_HB_SP2::write(row->ifHbSp2);

    // 2. THE PLACEMENT. The vertical scale goes as measured and is never touched to tune the shape
    GBS::VDS_HSCALE::write(row->hscale);
    GBS::VDS_HSCALE_BYPS::write(row->hscaleByps);
    GBS::VDS_VSCALE::write(row->vscale);
    GBS::VDS_VSCALE_BYPS::write(0);
    GBS::VDS_HS_ST::write(row->hsSt);
    GBS::VDS_HS_SP::write(row->hsSp);
    GBS::VDS_HB_ST::write(row->hbSt);
    GBS::VDS_HB_SP::write(row->hbSp);
    GBS::VDS_DIS_HB_ST::write(row->dHbSt);
    GBS::VDS_DIS_HB_SP::write(row->dHbSp);
    GBS::VDS_VS_ST::write(1);
    GBS::VDS_VS_SP::write(6);
    GBS::VDS_DIS_VB_ST::write(row->dVbSt);
    GBS::VDS_DIS_VB_SP::write(row->dVbSp);
    GBS::VDS_VB_ST::write(row->vbSt);
    GBS::VDS_VB_SP::write(row->vbSp);
    GBS::IF_VB_ST::write(row->ifVbSt);
    GBS::IF_VB_SP::write(row->ifVbSp);
    GBS::IF_HBIN_ST::write(0);
    GBS::IF_HBIN_SP::write(row->hbinSp);

    // 3. THE PARITY RULE OF THE SCALE, for every console and every row. With HScale below 512 the blanking edges want a
    // parity that depends on the scale and on the line total, and without it the picture comes out with faint vertical
    // bands that clear up as soon as the scale is touched, because the scale buttons do apply it. It does nothing above
    // 512, so it is called always and the row does not have to say anything. It goes HERE, after the placement and with
    // the HT in force, never before. It was found on the Saturn, whose HT changes with the input rate (2156 / 2159 on the
    // same mode), but it is a rule of the chip: six rows of the PC Engine are below 512 and were missing it
    fixHorizontalParity(GBS::VDS_HSCALE::read(), GBS::VDS_HSYNC_RST::read());

    // 4. THE MEMORY of this mode is not written here: the saved values of the user come first, and the pair of the row is
    // what the defaults read (memDefaultFor), so what the user sets always wins, as everywhere else

    // 5. THE LOG, the same line for every console. Only what says which mode was placed: the scale, whether the clock is a
    // whole multiple and the shape error are a record kept in the row, for the work of measuring, and have no place in a log
    // that the person using the firmware reads
    // (after v153n) THE RULE OF THE DOLOR ROWS, for every console: no scanlines. They cannot line up with 2.5 or 3.75 output
    // lines per console line. The preference is left alone, so they come back by themselves on leaving DOLOR
    if (row->lines == 2)
        disableScanlines();
    // (after v154e) THE COAST OF THE SYNC GOES BACK. A change of the ADC clock above moves the coast window; the sync in force
    // (the ODV recipe or the saved state) has its own, and it goes in again here, not two seconds later with the recipe
    syncCoastHold();
    SerialM.println(F("[3x4x-v153] mode placed from the table"));
}
