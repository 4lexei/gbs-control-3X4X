#include "ConsoleDetect.h"
#ifdef ARDUINO
#include <pgmspace.h>
#else // the test on a PC
#include <string.h>
#define PROGMEM
#define memcpy_P memcpy
#endif

// (after v155h) THE CONSOLE DETECTION AS A TABLE. It replaces the chain of ifs that lived in Si5351Manager.cpp, with the same result
// for every input (checked against the old code by a test over a grid of readings).
//
// HOW IT RUNS
//  1. RATE_CLASS: the field rate alone gives a first guess (SNES / NES, PC Engine, Mega Drive or none).
//  2. RULES: every row is a fingerprint. Rows are read IN ORDER, and a row that matches REWRITES the answer; the next rows see the
//     answer so far (fields `cur` and `curMd`) next to what was recognised before (`prev`, `prevMd`). The order is part of the
//     table: a later row beats an earlier one.
//     Rows with the same `group` (not 0) are alternatives: the first one that matches ends the group, the others are skipped.
//  3. A new console: add the rows of its fingerprint in the place where it has to beat the others (below the rows it must
//     override, above the ones it must not touch), with the numbers it was measured at, and write the measurement in the comment.
//
// Guards: -1 = any. Rate: lo < rate < hi (0, 0 = any). Pulse: pLo <= pulse <= pHi (pHi 0 = any). The pulse and the broad
// pulses are read only when a row asks for them and every cheaper guard of that row already holds.

namespace {

enum { ANY = -1 };

struct Window {
    float lo, hi;
    uint8_t console;
    bool md;
};

// (v39 / v62 / v107p / v123d) the rates that name a console by themselves. First match. The windows do not overlap.
const Window RATE_CLASS[] PROGMEM = {
    // SNES / NES: NTSC 60.10; PAL forced to 60 Hz 59.55; PAL 50.007
    {60.08f, 60.12f, 1, false},
    {59.50f, 59.60f, 1, false},
    {49.995f, 50.02f, 1, false},
    // PC Engine 59.80-59.84 (measured); the 262-line games (Bonk) 60.0532
    {59.80f, 59.84f, 2, false},
    {60.045f, 60.065f, 2, false},
    // Mega Drive: NTSC 59.92, PAL 49.70, NTSC at 50 Hz 50.158, PAL at 60 Hz 59.40
    {59.905f, 59.930f, 0, true},
    {49.60f, 49.80f, 0, true},
    {50.12f, 50.22f, 0, true},
    {59.35f, 59.45f, 0, true},
};

enum Act : uint8_t {
    SET,   // answer := (setCons, setMd)
    GCDC,  // the GameCube / Dreamcast pair, see below
};

enum Broad : uint8_t { B_ANY, B_LONG /* > 7000 */, B_NONE /* 0 */ };

struct Rule {
    uint8_t group;    // 0 = alone; otherwise the first row of the group that matches ends it
    int8_t inter;     // interlaced input: vp 520..528 or 620..628 and even, only for a 15 kHz source
    int8_t is15k;
    int8_t csync;
    float lo, hi;     // field rate, lo < rate < hi
    uint32_t pLo, pHi;
    int8_t cur;       // the answer so far
    int8_t curMd;
    int8_t live;      // 1 = the answer so far is something (a console or the Mega Drive)
    int8_t prev;      // what was recognised before
    int8_t prevMd;
    int8_t changed;   // 1 = the answer so far differs from what was recognised before
    int8_t vpOdd;     // 1 = vp odd
    uint16_t vpEq;    // vp exactly this (0 = any)
    uint8_t broad;
    Act act;
    uint8_t setCons;
    int8_t setMd;     // ANY = leave the Mega Drive flag as it is
};

// (after v156c) both tables live in flash (PROGMEM) and are read by copying one row at a time; the name of each row is a comment
// Field order: group, inter, is15k, csync, lo, hi, pLo, pHi, cur, curMd, live, prev, prevMd, changed, vpOdd, vpEq, broad, act, setCons, setMd
const Rule RULES[] PROGMEM = {
    // ---- group 1: an INTERLACED 15 kHz source (480i / 576i). Only one of these applies; none = the answer of the rate stays
    // only if it is what was recognised before (the last row of the group)
    // The Saturn in its high resolution. Pulse 720..742 parts it from the Mega Drive (~912) and from the Dreamcast over RGB (747..755)
    // PAL console at 60 Hz: fr 59.4102 (menu of Burning Rangers), vp 524, hsr 729.9, equalising 7.9 lines, broad 4537; "same field" mode 59.5234
    {/* Saturn 480i PAL60 */ 1, 1, ANY, 1, 59.35f, 59.56f, 720, 742, ANY, ANY, ANY, ANY, ANY, ANY, ANY, 0, B_ANY, SET, 5, 0},
    // PAL console at 50 Hz: fr 49.9997 (= the Dreamcast's window), vt 310, vp 624, hsr 729.9, broad 4263
    {/* Saturn 576i PAL */ 1, 1, ANY, 1, 49.85f, 50.01f, 720, 742, ANY, ANY, ANY, ANY, ANY, ANY, ANY, 0, B_ANY, SET, 5, 0},
    // Japanese console: fr 59.9396, vt 260, vp 524, hsr 729.7, equalising 6.6-7.6 lines, broad 2.8 lines (~4090-4180). Inside the Dreamcast's window
    {/* Saturn 480i NTSC */ 1, 1, ANY, 1, 59.93f, 59.95f, 720, 742, ANY, ANY, ANY, ANY, ANY, ANY, ANY, 0, B_ANY, SET, 5, 0},
    // once recognised it is kept while the pulse is not the Dreamcast's (745 or more): one odd reading on the jump from 240p cannot drop it
    {/* Saturn 480i NTSC (kept) */ 1, 1, ANY, 1, 59.93f, 59.95f, 0, 744, ANY, ANY, ANY, 5, ANY, ANY, ANY, 0, B_ANY, SET, 5, 0},
    // Dreamcast over RGB: PAL 49.9992-49.9994, PAL60 59.9392
    {/* Dreamcast 576i */ 1, 1, ANY, ANY, 49.996f, 50.002f, 0, 0, ANY, ANY, ANY, ANY, ANY, ANY, ANY, 0, B_ANY, SET, 3, 0},
    {/* Dreamcast 480i */ 1, 1, ANY, ANY, 59.936f, 59.942f, 0, 0, ANY, ANY, ANY, ANY, ANY, ANY, ANY, 0, B_ANY, SET, 3, 0},
    // a console already recognised keeps its profile between its interlaced rate and its progressive one
    // Mega Drive: NTSC 59.92 -> 59.81 (Sonic 2, two players, measured); PAL at 60 Hz 59.40 (not measured); PAL 49.70 -> ~49.78; NTSC at 50 Hz 50.158 -> 50.238
    {/* Mega Drive kept 60 */ 1, 1, ANY, ANY, 59.79f, 59.93f, 0, 0, ANY, ANY, ANY, ANY, 1, ANY, ANY, 0, B_ANY, SET, 0, 1},
    {/* Mega Drive kept PAL60 */ 1, 1, ANY, ANY, 59.23f, 59.50f, 0, 0, ANY, ANY, ANY, ANY, 1, ANY, ANY, 0, B_ANY, SET, 0, 1},
    {/* Mega Drive kept PAL */ 1, 1, ANY, ANY, 49.52f, 49.88f, 0, 0, ANY, ANY, ANY, ANY, 1, ANY, ANY, 0, B_ANY, SET, 0, 1},
    {/* Mega Drive kept NTSC50 */ 1, 1, ANY, ANY, 50.04f, 50.30f, 0, 0, ANY, ANY, ANY, ANY, 1, ANY, ANY, 0, B_ANY, SET, 0, 1},
    // SNES / NES (the few interlaced games): NTSC 60.10 -> 59.98; PAL forced to 60 Hz 59.55; PAL 50.007
    {/* SNES kept 60 */ 1, 1, ANY, ANY, 59.96f, 60.12f, 0, 0, ANY, ANY, ANY, 1, 0, ANY, ANY, 0, B_ANY, SET, 1, 0},
    {/* SNES kept PAL60 */ 1, 1, ANY, ANY, 59.38f, 59.65f, 0, 0, ANY, ANY, ANY, 1, 0, ANY, ANY, 0, B_ANY, SET, 1, 0},
    {/* SNES kept PAL */ 1, 1, ANY, ANY, 49.91f, 50.12f, 0, 0, ANY, ANY, ANY, 1, 0, ANY, ANY, 0, B_ANY, SET, 1, 0},
    // any other interlaced source is never a Mega Drive, SNES or PC Engine: if the rate says so and it was not so before, none
    {/* interlaced: nothing else */ 1, 1, ANY, ANY, 0, 0, 0, 0, ANY, ANY, 1, ANY, ANY, 1, ANY, 0, B_ANY, SET, 0, 0},

    // ---- the rest are read one after another
    // Dreamcast through VGA: fr 59.9392, separate sync, pulse 141 of 2341 (hsr 759.7). A PC at 640x480 has a far longer pulse
    {/* Dreamcast VGA 480p */ 0, ANY, ANY, 0, 59.936f, 59.942f, 740, 780, ANY, ANY, ANY, ANY, ANY, ANY, ANY, 0, B_ANY, SET, 3, 0},
    // Saturn PAL forced to 60 Hz (320 px): fr 59.4102, vt 262, hsr 733.5-737.7, broad 9286. It falls in the Mega Drive PAL60 window (pulse ~912)
    {/* Saturn 240p PAL60 */ 0, ANY, 1, 1, 59.35f, 59.56f, 720, 760, ANY, 1, ANY, ANY, ANY, ANY, ANY, 0, B_ANY, SET, 5, 0},
    // PC Engine window with a pulse of 745 or more: the Dreamcast over RGB (747..755) or the GameCube (754.5-754.8)
    {/* Dreamcast / GameCube 240p */ 0, ANY, ANY, 1, 0, 0, 745, 780, 2, ANY, ANY, ANY, ANY, ANY, ANY, 0, B_ANY, GCDC, 0, 0},
    // (after v155k) The window ends at 733: the PC Engine on composite straight into the GBS (no ODV-II) has the same rate, a pulse of 737.4 / 738.7
    // (eight readings, all 737.4 but one) and broad pulses of 9364..9899, and fell into this row. The Japanese Saturn measured 729.2. An American
    // Saturn is not measured: if one reads over 733 it will need its own row
    // Saturn NTSC in 240p (Japanese, RGB): fr 59.8257, vt 262, hsr 729.2, no equalising pulses, broad ~9280. The PC Engine through the ODV
    // (same rate, pulse 729..741) has vt 271 and broad ~4200: the broad pulses part them
    {/* Saturn 240p NTSC */ 0, ANY, 1, 1, 0, 0, 720, 733, 2, ANY, ANY, ANY, ANY, ANY, ANY, 0, B_LONG, SET, 5, 0},
    // once recognised it stays while no broad pulse is caught
    {/* Saturn 240p NTSC (kept) */ 0, ANY, 1, 1, 0, 0, 720, 733, 2, ANY, ANY, 5, ANY, ANY, ANY, 0, B_NONE, SET, 5, 0},
    // Dreamcast 288p: fr 49.9195, vt 312, hsr 748.9, vp 625 (progressive). The Saturn and the N64 PAL sit at the same rate
    {/* Dreamcast 288p */ 0, ANY, 1, 1, 49.90f, 49.94f, 745, 780, 0, 0, ANY, ANY, ANY, ANY, 1, 0, B_ANY, SET, 3, ANY},
    // Saturn PAL in 288p: fr 49.9198, vt 312 (vp 625), hsr 734.7, broad 6778. The N64 PAL has 311 lines
    {/* Saturn 288p PAL */ 0, ANY, 1, 1, 49.90f, 49.94f, 725, 742, 0, 0, ANY, ANY, ANY, ANY, 1, 625, B_ANY, SET, 5, ANY},
};

const int RULE_COUNT = (int)(sizeof(RULES) / sizeof(RULES[0]));

bool interlacedVp(uint16_t vp)
{
    return ((vp >= 520 && vp <= 528) || (vp >= 620 && vp <= 628)) && (vp % 2 == 0);
}

} // namespace

DetectOut consoleDetect(const DetectIn &in)
{
    DetectOut a = {0, false};
    for (int i = 0; i < (int)(sizeof(RATE_CLASS) / sizeof(RATE_CLASS[0])); i++) {
        Window w;
        memcpy_P(&w, &RATE_CLASS[i], sizeof(w));
        if (in.rate > w.lo && in.rate < w.hi) {
            a.console = w.console;
            a.md = w.md;
            break;
        }
    }

    const bool inter = in.is15k && interlacedVp(in.vp);
    bool groupDone[4] = {false, false, false, false};
    // the pulse and the broad pulses are read at most once per call
    bool havePulse = false, haveBroad = false;
    uint32_t pulse = 0;
    uint16_t broad = 0;

    for (int i = 0; i < RULE_COUNT; i++) {
        Rule r;
        memcpy_P(&r, &RULES[i], sizeof(r));
        if (r.group && groupDone[r.group])
            continue;
        // cheap guards first
        if (r.inter != ANY && (r.inter != 0) != inter)
            continue;
        if (r.is15k != ANY && (r.is15k != 0) != in.is15k)
            continue;
        if (r.csync != ANY && (r.csync != 0) != in.csync)
            continue;
        if (r.hi != 0 && !(in.rate > r.lo && in.rate < r.hi))
            continue;
        if (r.cur != ANY && r.cur != a.console)
            continue;
        if (r.curMd != ANY && (r.curMd != 0) != a.md)
            continue;
        if (r.live != ANY && (r.live != 0) != (a.console != 0 || a.md))
            continue;
        if (r.prev != ANY && r.prev != in.prevConsole)
            continue;
        if (r.prevMd != ANY && (r.prevMd != 0) != in.prevMd)
            continue;
        if (r.changed != ANY && (r.changed != 0) != (a.console != in.prevConsole || a.md != in.prevMd))
            continue;
        if (r.vpOdd != ANY && (r.vpOdd != 0) != (in.vp % 2 == 1))
            continue;
        if (r.vpEq && in.vp != r.vpEq)
            continue;
        // costly guards, read once and only when everything above held
        if (r.pHi != 0) {
            if (!havePulse) {
                pulse = in.pulse ? in.pulse() : 0;
                havePulse = true;
            }
            if (pulse < r.pLo || pulse > r.pHi)
                continue;
        }
        if (r.broad != B_ANY) {
            if (!haveBroad) {
                broad = in.broad ? in.broad() : 0;
                haveBroad = true;
            }
            if (r.broad == B_LONG && !(broad > 7000))
                continue;
            if (r.broad == B_NONE && broad != 0)
                continue;
        }

        // the row matches
        if (r.group)
            groupDone[r.group] = true;
        if (r.act == GCDC) {
            // The GameCube and the Dreamcast cannot be parted by the pulse, only by the last 0.0001 Hz of the field rate:
            // below ~59.82525 it is the GameCube, above it the Dreamcast. With a margin each way once one of them is
            // recognised, so the reading cannot flip while the rate settles. The field rate AND the broad pulses of the vertical
            // sync have to agree; when they disagree, or no broad pulse was caught, what was recognised before stays, with
            // nothing before, the Dreamcast.
            const float limit = (in.prevConsole == 4) ? 59.82535f : ((in.prevConsole == 3) ? 59.82515f : 59.82525f);
            const bool rateGc = in.rate < limit;
            if (!haveBroad) {
                broad = in.broad ? in.broad() : 0;
                haveBroad = true;
            }
            const bool pulseKnown = broad != 0;
            const bool pulseGc = broad > 6000;
            if (pulseKnown && rateGc == pulseGc)
                a.console = rateGc ? 4 : 3;
            else
                a.console = (in.prevConsole == 4 || in.prevConsole == 3) ? in.prevConsole : 3;
            a.md = false;
        } else {
            a.console = r.setCons;
            if (r.setMd != ANY)
                a.md = r.setMd != 0;
        }
    }
    return a;
}
