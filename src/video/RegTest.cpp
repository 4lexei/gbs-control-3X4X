#include "RegTest.h"
#include "Scanlines.h"
#include "../core/Globals.h"
#include "../web/SerialMirror.h"
#include "../gbs/tv5725.h"

typedef TV5725<GBS_ADDR> GBS;

// (after v111) the registers under test. None of them is written anywhere else in the firmware (checked against the whole
// tree on 2026-11-17). What each one does is guessed from its name only: there is no datasheet.
struct RegTestEntry
{
    // (after v111d) no name here: the names cost RAM on the ESP8266; the web shows them (REGTEST_NAMES in index.ts)
    uint8_t (*rd)();
    void (*wr)(uint8_t);
    uint8_t max;
};

// (after v156c) template functions instead of lambdas: the table is in flash, so its addresses must be known when compiling
template <class R> static uint8_t regRead() { return (uint8_t)R::read(); }
template <class R> static void regWrite(uint8_t v) { R::write(v); }
#define REGTEST(R, M) { &regRead<GBS::R>, &regWrite<GBS::R>, M }

static constexpr RegTestEntry regs[] PROGMEM = {
    // the motion adaptive deinterlacer (segment 2)
    REGTEST(MADPT_STILL_NOISE_EST_EN, 1),
    REGTEST(MADPT_MI_1BIT_BYPS, 1),
    REGTEST(MADPT_MI_1BIT_FRAME2_EN, 1),
    REGTEST(MADPT_MI_1BIT_DLY, 3),
    REGTEST(MADPT_VT_FILTER_CNTRL, 1),
    REGTEST(MADPT_HTAP_BYPS, 1),
    REGTEST(MADPT_BIT_STILL_EN, 1),
    REGTEST(MADPT_VTAP2_BYPS, 1),
    REGTEST(MADPT_VTAP2_ROUND_SEL, 1),
    REGTEST(MADPT_EN_NOUT_FOR_STILL, 1),
    REGTEST(MADPT_EN_NOUT_FOR_LESS_STILL, 1),
    REGTEST(MADPT_DD0_SEL, 1),
    REGTEST(MADPT_NRD_VIIR_PD_BYPS, 1),
    REGTEST(MADPT_UVDLY_PD_BYPS, 1),
    REGTEST(MADPT_CMP_EN, 1),
    REGTEST(MADPT_EN_STILL_FOR_NRD, 1),
    // the output fields: the one of the field group never tried in the two rounds of 15-11 (v107x / v107y)
    REGTEST(VDS_HALF_EN, 1),
    // (after v127) the noise reduction of the output (VDS_NR_*), never written by the firmware (checked
    // against the whole tree on 2026-11-24). For the ODV-II composite noise; what each does is guessed from its name.
    REGTEST(VDS_NR_Y_BYPS, 1),
    REGTEST(VDS_NR_C_BYPS, 1),
    REGTEST(VDS_NR_DIF_LPF5_BYPS, 1),
    REGTEST(VDS_NR_MI_TH_EN, 1),
    REGTEST(VDS_NR_MI_OFFSET, 127),
    REGTEST(VDS_NR_MIG_USER_EN, 1),
    REGTEST(VDS_NR_MI_GAIN, 15),
    REGTEST(VDS_NR_STILL_GAIN, 15),
    REGTEST(VDS_NR_MI_THRES, 15),
    REGTEST(VDS_NR_EN_H_NOISY, 1),
    REGTEST(VDS_NR_EN_GLB_STILL, 1),
    REGTEST(VDS_NR_GLB_STILL_MENU, 1),
    REGTEST(VDS_NR_NOISY_OFFSET, 127),
    // (after v127b) the fine sharpness bands of the output (VDS_PK_HL / HB / HH), never written by the
    // firmware (checked 2026-11-24). GAIN = strength, CORE = small changes (noise) left alone, CMP = guessed from the name.
    REGTEST(VDS_PK_HL_GAIN, 63),
    REGTEST(VDS_PK_HL_CORE, 7),
    REGTEST(VDS_PK_HL_CMP, 31),
    REGTEST(VDS_PK_HB_GAIN, 63),
    REGTEST(VDS_PK_HB_CORE, 7),
    REGTEST(VDS_PK_HB_CMP, 31),
    REGTEST(VDS_PK_HH_GAIN, 63),
    REGTEST(VDS_PK_HH_CORE, 7),
    REGTEST(VDS_PK_HH_CMP, 31),
    // (after v127d) the switches the bands above may need (guessed from names and positions: the bands may
    // be the vertical peaking, off while the preset leaves its bypass at 1). Never written by the firmware (2026-11-24).
    REGTEST(VDS_PK_Y_V_BYPS, 1),
    REGTEST(VDS_PK_RAM_BYPS, 1),
    REGTEST(VDS_PK_VH_HL_SEL, 1),
    REGTEST(VDS_PK_VH_HH_SEL, 1),
    // (after v127d) the scaler's two interpolators (Rama left them commented out: "disable RGB stage
    // interpolator" / "disable YUV stage interpolator"). In whole-pixel scaling they might give OSSC-like hard pixels.
    REGTEST(VDS_1ST_INT_BYPS, 1),
    REGTEST(VDS_2ND_INT_BYPS, 1),
};
static const uint8_t REG_COUNT = sizeof(regs) / sizeof(regs[0]);

// (after v156c) the table lives in flash: one row, copied out
static RegTestEntry regAt(uint8_t i)
{
    RegTestEntry e;
    memcpy_P(&e, &regs[i], sizeof(e));
    return e;
}

static uint8_t sel = 0;
static uint8_t before[REG_COUNT];
static bool touched[REG_COUNT];

static void logReg(const char *what, uint8_t i, uint8_t from, uint8_t to)
{
    SM_PRINTF("[3x4x-v156e] test %s: register %u %u -> %u (before the tests %u)\n", what, (unsigned)(i + 1), (unsigned)from,
                   (unsigned)to, (unsigned)(touched[i] ? before[i] : from));
}

void regTestNext()
{
    sel = (uint8_t)((sel + 1) % REG_COUNT);
    const RegTestEntry e = regAt(sel);
    const uint8_t v = e.rd();
    SM_PRINTF("[3x4x-v156e] test register %u of %u = %u (0..%u)\n", (unsigned)(sel + 1), (unsigned)REG_COUNT,
                   (unsigned)v, (unsigned)e.max);
}

static void logSel()
{
    const RegTestEntry e = regAt(sel);
    const uint8_t v = e.rd();
    SM_PRINTF("[3x4x-v156e] test register %u of %u = %u (0..%u)\n", (unsigned)(sel + 1), (unsigned)REG_COUNT,
                   (unsigned)v, (unsigned)e.max);
}

// (after v127c) the previous register, and a jump to the first one of each group (no clicking round the
// whole list). The group starts follow the order of regs[] above: keep them in step with it.
void regTestPrev()
{
    sel = (uint8_t)((sel == 0) ? REG_COUNT - 1 : sel - 1);
    logSel();
}

void regTestGroup(uint8_t g)
{
    static const uint8_t first[] = {0, 17, 30}; // MADPT_STILL_NOISE_EST_EN, VDS_NR_Y_BYPS, VDS_PK_HL_GAIN
    if (g < sizeof(first))
        sel = first[g];
    logSel();
}

void regTestStep(int8_t dir)
{
    const RegTestEntry r = regAt(sel);
    const uint8_t v = r.rd();
    if (!touched[sel]) {
        before[sel] = v;
        touched[sel] = true;
    }
    const uint8_t n = (dir > 0) ? (v >= r.max ? 0 : v + 1) : (v == 0 ? r.max : v - 1);
    r.wr(n);
    logReg("set", sel, v, r.rd());
}

void regTestUndo()
{
    uint8_t count = 0;
    for (uint8_t i = 0; i < REG_COUNT; i++) {
        if (!touched[i])
            continue;
        const RegTestEntry e = regAt(i);
        const uint8_t v = e.rd();
        e.wr(before[i]);
        logReg("undo", i, v, e.rd());
        touched[i] = false;
        count++;
    }
    if (!count)
        SerialM.println(F("[3x4x-v156e] test undo: nothing was changed"));
}

void regTestForget()
{
    memset(touched, 0, sizeof(touched));
}

void regTestReport(char *buf, size_t n)
{
    uint8_t count = 0;
    for (uint8_t i = 0; i < REG_COUNT; i++)
        count += touched[i] ? 1 : 0;
    const RegTestEntry e = regAt(sel);
    const uint8_t v = e.rd();
    // (after v148f) " vt=" is the deinterlacer's vertical filter strength (its own buttons), 0..15
    // (after v148h) " dp=" the other deinterlacer parameters with their own buttons: angular (1 = DEINT_00 0x00), Y motion offset
    // (the VIIR is only in the advanced scanlines block)
    // (after v151) " dp=" had three fields and only two values, so the third printed whatever was on the stack
    snprintf_P(buf, n, PSTR(" rt=%u:%u:%u:%u vt=%u dp=%u:%u"), (unsigned)sel, (unsigned)v, (unsigned)(touched[sel] ? before[sel] : v), (unsigned)count,
             (unsigned)GBS::MADPT_VTAP2_COEFF::read(), (unsigned)(GBS::DEINT_00::read() == 0x00 ? 1 : 0),
             (unsigned)GBS::MADPT_Y_MI_OFFSET::read());
    // (after v148j) " sx=" the advanced scanline settings in use (bypass of the boost, gain, white level, chroma mixing, VIIR bypass,
    // VIIR coefficient) and a bitmask of the ones the user set
    const size_t used = strlen(buf);
    if (used < n)
        snprintf_P(buf + used, n - used, PSTR(" sx=%u:%u:%u:%u:%u:%u:%u"), (unsigned)scanAdvValue(0), (unsigned)scanAdvValue(1), (unsigned)scanAdvValue(2),
                 (unsigned)scanAdvValue(3), (unsigned)scanAdvValue(4), (unsigned)scanAdvValue(5), (unsigned)uopt->scanAdvMask);
    // (after v148n) " ni=" 1st / 2nd scaler interpolation bypass (1 = bypassed)
    const size_t used3 = strlen(buf);
    if (used3 < n)
        snprintf_P(buf + used3, n - used3, PSTR(" ni=%u:%u"), (unsigned)GBS::VDS_1ST_INT_BYPS::read(), (unsigned)GBS::VDS_2ND_INT_BYPS::read());
}

// (after v148f) own buttons for the deinterlacer's vertical filter strength (MADPT_VTAP2_COEFF, 0..15), for 480i / 576i.
// The firmware writes 6 (NTSC) or 4 (PAL) whenever it switches the deinterlacer on again.
void regTestVtap(int8_t dir)
{
    int16_t v = (int16_t)GBS::MADPT_VTAP2_COEFF::read() + dir;
    if (v < 0)
        v = 15;
    if (v > 15)
        v = 0;
    GBS::MADPT_VTAP2_COEFF::write((uint8_t)v);
    SerialM.print(F("[3x4x-v156e] deinterlacer vertical filter strength: "));
    SerialM.println((int)v);
}

// (after v148h) own buttons for the rest of the deinterlacer's parameters. None is saved: the firmware writes its usual values
// whenever it switches the deinterlacer on again. MADPT_Y_MI_OFFSET shares its register with the scanline strength.
void regTestAngular()
{
    const bool on = GBS::DEINT_00::read() != 0x00;
    GBS::DEINT_00::write(on ? 0x00 : 0x19);
    SerialM.println(on ? F("[3x4x-v156e] deinterlacer angular interpolation: ON (DEINT_00 0x00)")
                       : F("[3x4x-v156e] deinterlacer angular interpolation: OFF (DEINT_00 0x19)"));
}

void regTestMiOffset(int8_t dir)
{
    int16_t v = (int16_t)GBS::MADPT_Y_MI_OFFSET::read() + dir;
    if (v < 0)
        v = 127;
    if (v > 127)
        v = 0;
    GBS::MADPT_Y_MI_OFFSET::write((uint8_t)v);
    SerialM.print(F("[3x4x-v156e] deinterlacer Y motion offset: "));
    SerialM.println((int)v);
}

// (after v148n) own buttons to try the scaler's two interpolation stages for sharpness: VDS_1ST_INT_BYPS and VDS_2ND_INT_BYPS (3_40 bits 0 and 1).
// item 0 = first stage, 1 = second. Each press flips it (1 = bypassed). Nothing is saved: the firmware writes its usual values whenever it loads a mode.
void regTestInterp(uint8_t item)
{
    if (item == 0) {
        const uint8_t v = GBS::VDS_1ST_INT_BYPS::read() ? 0 : 1;
        GBS::VDS_1ST_INT_BYPS::write(v);
        SerialM.println(v ? F("[3x4x-v148n] scaler 1st interpolation: BYPASSED") : F("[3x4x-v148n] scaler 1st interpolation: active"));
    } else {
        const uint8_t v = GBS::VDS_2ND_INT_BYPS::read() ? 0 : 1;
        GBS::VDS_2ND_INT_BYPS::write(v);
        SerialM.println(v ? F("[3x4x-v148n] scaler 2nd interpolation: BYPASSED") : F("[3x4x-v148n] scaler 2nd interpolation: active"));
    }
}

bool deintWeaveHold = false; // (after v150b) see regTestDeint(): the bypass of the motion detection has to survive a reload

// (after v150) THE DEINTERLACER, ONE SWITCH AT A TIME (Developer). The two modes of the firmware are built from these same
// registers: Bob sets MAPDT_VT_SEL_PRGV to 1 and turns the field memories off, so there is nothing to compare against and the
// picture flickers; the motion adaptive one keeps them on and decides, field by field, whether to weave the two fields or to
// separate them. Having the three switches apart opens two things that cannot be reached from the buttons: weaving always
// (motion detection bypassed, which is what the datasheets suggest and what a thread of the original project proposed), and a
// Bob that does not jump. Nothing is saved: the firmware rewrites all of it whenever it loads the deinterlacer
void regTestDeint(uint8_t item)
{
    if (item == 0) { // motion detection: bypassed = the picture is always taken as still = weave
        const uint8_t v = GBS::MADPT_Y_MI_DET_BYPS::read() ? 0 : 1;
        GBS::MADPT_Y_MI_DET_BYPS::write(v);
        // (after v150b) the sync watcher switches the motion adaptive deinterlacer on and off by itself, and every time it
        // switches it on it writes this register back to automatic, so the bypass undid itself after a few seconds and there
        // was no way to judge the result. While it is on, the deinterlacer keeps it bypassed on every load
        deintWeaveHold = (v != 0);
        SerialM.println(v ? F("[3x4x] motion detection: BYPASSED (weave, kept)") : F("[3x4x] motion detection: active"));
    } else if (item == 1) { // the line of the field: what Bob sets to 1
        const uint8_t v = GBS::MAPDT_VT_SEL_PRGV::read() ? 0 : 1;
        GBS::MAPDT_VT_SEL_PRGV::write(v);
        SerialM.print(F("[3x4x] VT_SEL_PRGV: "));
        SerialM.println(v);
    } else { // the field memories, off in Bob and on in the motion adaptive one
        const uint8_t v = GBS::RFF_ENABLE::read() ? 0 : 1;
        GBS::WFF_ENABLE::write(v);
        GBS::RFF_ENABLE::write(v);
        SerialM.println(v ? F("[3x4x] field memories: on") : F("[3x4x] field memories: off"));
    }
}

// (after v150c) a pulse on the deinterlacer's own reset, which restarts its field counter. In Bob the scanlines land in place
// only when the phase of the field falls on the right side, and that was happening by chance for half a second at a time:
// this is a way of drawing again on demand until the picture settles
void regTestDeintPhase()
{
    GBS::SFTRST_DEINT_RSTZ::write(0);
    delay(2);
    GBS::SFTRST_DEINT_RSTZ::write(1);
    SerialM.println(F("[3x4x] field phase: drawn again"));
}

// (after v150e) the mode register of the deinterlacer, 2_00, one step at a time. Comparing two dumps of the same source
// in 480i, the whole difference between the two modes is concentrated here: Bob leaves it at 0x7F and the motion adaptive one
// at 0x19, and the rest of the differences in segment 2 follow from that. Walking it value by value is the way to find which
// bit decides the flicker, instead of adding switches one by one
void regTestDeintMode(int8_t dir)
{
    const uint8_t v = (uint8_t)(GBS::DEINT_00::read() + dir); // wraps round on its own, 0x00 to 0xFF
    GBS::DEINT_00::write(v);
    SerialM.print(F("[3x4x] deinterlacer 2_00: 0x"));
    SerialM.println(v, HEX);
}

// (after v150f) THE VERTICAL MASK. Found by hand: with the motion detection bypassed and a 480i source, the deinterlacer
// draws a vertical grid of one dark column every four output pixels, about half the strength of the scanlines, and crossed
// with them it gives the look of the phosphor mask of a CRT. It only appears if it is born in 480i: coming back to 240p it
// stays, but starting from 240p it never appears, because what sets it is not a register but the content of the field memory,
// which only fills that way while the deinterlacer is writing fields. This reproduces the sequence from 240p: the memories are
// let run for a moment with the detection bypassed and then put back as they were, leaving the pattern behind. The strength is
// the motion offset, which decides how many pixels fire: 0 is the strongest, 127 is barely there
void regTestMaskPulse()
{
    const uint8_t mi = GBS::MADPT_Y_MI_DET_BYPS::read();
    const uint8_t wff = GBS::WFF_ENABLE::read();
    const uint8_t rff = GBS::RFF_ENABLE::read();
    GBS::MADPT_Y_MI_DET_BYPS::write(1);
    deintWeaveHold = true; // so the firmware does not put the detection back on its next pass
    GBS::WFF_ENABLE::write(1);
    GBS::RFF_ENABLE::write(1);
    delay(150); // a few fields, which is what fills the memory
    GBS::WFF_ENABLE::write(wff);
    GBS::RFF_ENABLE::write(rff);
    SerialM.print(F("[3x4x] vertical mask: field memories pulsed (detection was "));
    SerialM.print(mi ? F("bypassed") : F("active"));
    SerialM.println(F(")"));
}

// (after v150g) THE MAP OF THE ONE BIT MOTION INDICATOR. What draws the vertical mask is this map: the deinterlacer marks each
// pixel as moving or still and what is seen is that pattern. Driving it from here, instead of from the content of the field
// memory, is the only way for the effect to stop depending on the moment the button is pressed. 0 bypass of the indicator,
// 1 the second frame, 2 its delay (0..3, the candidate for moving where the columns fall), 3 and 4 what is sent out in the
// still areas and in the less still ones
void regTestMask1Bit(uint8_t item)
{
    switch (item) {
        case 0: {
            const uint8_t v = GBS::MADPT_MI_1BIT_BYPS::read() ? 0 : 1;
            GBS::MADPT_MI_1BIT_BYPS::write(v);
            SerialM.print(F("[3x4x] 1bit indicator: "));
            SerialM.println(v ? F("bypassed") : F("working"));
            break;
        }
        case 1: {
            const uint8_t v = GBS::MADPT_MI_1BIT_FRAME2_EN::read() ? 0 : 1;
            GBS::MADPT_MI_1BIT_FRAME2_EN::write(v);
            SerialM.print(F("[3x4x] 1bit second frame: "));
            SerialM.println(v);
            break;
        }
        case 2: {
            const uint8_t v = (uint8_t)((GBS::MADPT_MI_1BIT_DLY::read() + 1) & 0x03);
            GBS::MADPT_MI_1BIT_DLY::write(v);
            SerialM.print(F("[3x4x] 1bit delay: "));
            SerialM.println(v);
            break;
        }
        case 3: {
            const uint8_t v = GBS::MADPT_EN_NOUT_FOR_STILL::read() ? 0 : 1;
            GBS::MADPT_EN_NOUT_FOR_STILL::write(v);
            SerialM.print(F("[3x4x] out for still: "));
            SerialM.println(v);
            break;
        }
        default: {
            const uint8_t v = GBS::MADPT_EN_NOUT_FOR_LESS_STILL::read() ? 0 : 1;
            GBS::MADPT_EN_NOUT_FOR_LESS_STILL::write(v);
            SerialM.print(F("[3x4x] out for less still: "));
            SerialM.println(v);
            break;
        }
    }
}

// (after v150h) THE OFFSET BETWEEN THE TWO FIELDS IN MEMORY, 4_57. This is the distance in lines between where a field is
// written and where it is read, and it is the only register of the deinterlacer nobody has walked: the firmware writes 0x100
// at every load of the motion adaptive mode, with a comment calling it a scanline fix, and nothing ever moves it again. It
// shifts in whole lines, so it cannot cancel the half line jump of Bob, but it is what aligns the two fields of the motion
// adaptive mode: if the combing of 480i sits one line off, this is where it is. In Bob it does nothing, because the field
// memories are off. Step of 1 line; the register holds 10 bits, so it wraps at 1024
void regTestRffOffset(int8_t dir)
{
    const uint16_t v = (uint16_t)((GBS::RFF_WFF_OFFSET::read() + dir) & 0x03FF);
    GBS::RFF_WFF_OFFSET::write(v);
    SerialM.print(F("[3x4x] field offset 4_57: "));
    SerialM.println(v);
}

// (after v150i) THE FIELD BITS OF THE OUTPUT, 3_00. These three are in the scaler's own block, not in the deinterlacer, so
// they work in Bob as well, where the field memories are off and nothing of the deinterlacer can be reached. The firmware
// never writes any of them: FIELDAB_EN comes on from the preset and the other two come off. What they do exactly is not
// documented here; FIELD_FLIP is the candidate for the half line jump of Bob, which is what makes the picture shake, because
// it is on the output side, with no memory to fill and no cycle to catch. 0 FIELDAB_EN, 1 DFIELD_EN, 2 FIELD_FLIP
void regTestVdsField(uint8_t item)
{
    if (item == 0) {
        const uint8_t v = GBS::VDS_FIELDAB_EN::read() ? 0 : 1;
        GBS::VDS_FIELDAB_EN::write(v);
        SerialM.print(F("[3x4x] VDS field A/B: "));
        SerialM.println(v);
    } else if (item == 1) {
        const uint8_t v = GBS::VDS_DFIELD_EN::read() ? 0 : 1;
        GBS::VDS_DFIELD_EN::write(v);
        SerialM.print(F("[3x4x] VDS double field: "));
        SerialM.println(v);
    } else {
        const uint8_t v = GBS::VDS_FIELD_FLIP::read() ? 0 : 1;
        GBS::VDS_FIELD_FLIP::write(v);
        SerialM.print(F("[3x4x] VDS field flip: "));
        SerialM.println(v);
    }
}

// (after v151) THE BLACK THE SCANLINES MIX AGAINST, 2_00_7. The scanlines are the deinterlacer mixing the picture with the
// previous field, and what makes them a dark line instead of a deinterlace is that the previous field comes out black. That
// black comes from this bypass of the field memory. Turning the scanlines on writes 0 here, which counts on the path being
// empty already; with a 480p source the memory holds a picture, so what gets mixed in is a displaced copy of the frame
// itself and the picture doubles. Writing 1 is the bypass that should deliver black
void regTestPldyByps()
{
    const uint8_t v = GBS::DIAG_BOB_PLDY_RAM_BYPS::read() ? 0 : 1;
    GBS::DIAG_BOB_PLDY_RAM_BYPS::write(v);
    SerialM.print(F("[3x4x-v156e] scanline black (2_00_7 bypass): "));
    SerialM.println(v);
}

void regTestVdsFieldReport(char *buf, size_t n)
{
    snprintf_P(buf, n, PSTR(" vfa=%u vfd=%u vff=%u vpb=%u"), (unsigned)GBS::VDS_FIELDAB_EN::read(),
             (unsigned)GBS::VDS_DFIELD_EN::read(), (unsigned)GBS::VDS_FIELD_FLIP::read(),
             (unsigned)GBS::DIAG_BOB_PLDY_RAM_BYPS::read()); // (after v151) the black the scanlines mix against
}

void regTestMask1BitReport(char *buf, size_t n)
{
    snprintf_P(buf, n, PSTR(" m1b=%u m1f=%u m1d=%u m1s=%u m1l=%u"),
             (unsigned)(GBS::MADPT_MI_1BIT_BYPS::read() ? 0 : 1), (unsigned)GBS::MADPT_MI_1BIT_FRAME2_EN::read(),
             (unsigned)GBS::MADPT_MI_1BIT_DLY::read(), (unsigned)GBS::MADPT_EN_NOUT_FOR_STILL::read(),
             (unsigned)GBS::MADPT_EN_NOUT_FOR_LESS_STILL::read());
}

void regTestDeintReport(char *buf, size_t n)
{
    snprintf_P(buf, n, PSTR(" dtm=%u dtv=%u dtf=%u dt0=%u dto=%u"),
             (unsigned)(GBS::MADPT_Y_MI_DET_BYPS::read() ? 0 : 1), (unsigned)GBS::MAPDT_VT_SEL_PRGV::read(),
             (unsigned)(GBS::RFF_ENABLE::read() ? 1 : 0), (unsigned)GBS::DEINT_00::read(),
             (unsigned)GBS::RFF_WFF_OFFSET::read()); // (after v150h) the offset between the two fields
}
