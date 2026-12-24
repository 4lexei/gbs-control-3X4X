#include "Scanlines.h"
#include "../core/Globals.h"
#include "../web/SerialMirror.h"
#include "../gbs/tv5725.h"
#include "Integer1080.h" // v107n: no scanlines in DOLOR

uint8_t scanlineOffsetForLevel(uint8_t level)
{
    if (level < 1)
        level = 1;
    if (level > 20)
        level = 20;
    return (uint8_t)(((20 - level) * 96 + 9) / 19);
}

uint8_t scanlineLevel(uint8_t offset)
{
    if (offset > 96)
        offset = 96;
    int n = 20 - (((int)offset * 19 + 48) / 96);
    if (n < 1)
        n = 1;
    if (n > 20)
        n = 20;
    return (uint8_t)n;
}

// ===== (after v148j) "Scanlines avanzado": the user's own values, kept in the preferences =====
#include "../storage/PreferencesManager.h"

static const uint8_t saMax[6] = {1, 255, 255, 127, 1, 127};

static uint8_t saRegRead(uint8_t i)
{
    typedef TV5725<GBS_ADDR> GBS;
    switch (i) {
        case 0: return GBS::VDS_W_LEV_BYPS::read();
        case 1: return GBS::VDS_WLEV_GAIN::read();
        case 2: return GBS::VDS_W_LEV::read();
        case 3: return GBS::MADPT_UV_MI_OFFSET::read();
        case 4: return GBS::MADPT_VIIR_BYPS::read();
        default: return GBS::MADPT_VIIR_COEF::read();
    }
}

static void saRegWrite(uint8_t i, uint8_t v)
{
    typedef TV5725<GBS_ADDR> GBS;
    switch (i) {
        case 0: GBS::VDS_W_LEV_BYPS::write(v); break;
        case 1: GBS::VDS_WLEV_GAIN::write(v); break;
        case 2: GBS::VDS_W_LEV::write(v); break;
        case 3: GBS::MADPT_UV_MI_OFFSET::write(v); break;
        case 4: GBS::MADPT_VIIR_BYPS::write(v); break;
        default: GBS::MADPT_VIIR_COEF::write(v); break;
    }
}

// what the scanline set-up itself writes (the white level it never touches: whatever the chip holds)
static uint8_t saFactory(uint8_t i)
{
    switch (i) {
        case 0: return 0; // boost on
        case 1: return 8;
        case 2: return saRegRead(2);
        case 3: return (uopt->scanlineStrength > 127) ? 127 : uopt->scanlineStrength;
        case 4: return 0; // VIIR on
        default: return 8;
    }
}

bool scanAdvIsSet(uint8_t i)
{
    return i < 6 && (uopt->scanAdvMask & (1 << i));
}

uint8_t scanAdvValue(uint8_t i)
{
    if (i >= 6)
        return 0;
    if (scanAdvIsSet(i))
        return uopt->scanAdvVal[i];
    return rto->scanlinesEnabled ? saRegRead(i) : saFactory(i);
}

uint8_t scanUvOffsetNow()
{
    return scanAdvIsSet(3) ? uopt->scanAdvVal[3] : uopt->scanlineStrength;
}

void scanAdvApply()
{
    for (uint8_t i = 0; i < 6; i++)
        if (scanAdvIsSet(i))
            saRegWrite(i, uopt->scanAdvVal[i]);
}

static void saSet(uint8_t i, uint8_t v)
{
    typedef TV5725<GBS_ADDR> GBS;
    uopt->scanAdvVal[i] = v;
    uopt->scanAdvMask |= (uint8_t)(1 << i);
    if (rto->scanlinesEnabled && GBS::GBS_OPTION_SCANLINES_ENABLED::read() == 1)
        saRegWrite(i, v);
    saveUserPrefs();
    SerialM.print(F("[3x4x-v155l] advanced scanlines, item "));
    SerialM.print((int)i);
    SerialM.print(F(" = "));
    SerialM.println((int)v);
}

void scanAdvToggle(uint8_t i)
{
    if (i != 0 && i != 4)
        return;
    saSet(i, scanAdvValue(i) ? 0 : 1);
}

void scanAdvStep(uint8_t i, int8_t dir)
{
    if (i >= 6 || saMax[i] == 1)
        return;
    int16_t v = (int16_t)scanAdvValue(i) + dir;
    if (v < 0)
        v = saMax[i];
    if (v > saMax[i])
        v = 0;
    saSet(i, (uint8_t)v);
}

void scanAdvReset()
{
    typedef TV5725<GBS_ADDR> GBS;
    uopt->scanAdvMask = 0;
    for (uint8_t i = 0; i < 6; i++)
        uopt->scanAdvVal[i] = 0;
    if (rto->scanlinesEnabled && GBS::GBS_OPTION_SCANLINES_ENABLED::read() == 1) {
        for (uint8_t i = 0; i < 6; i++)
            if (i != 2)
                saRegWrite(i, saFactory(i));
    }
    saveUserPrefs();
    SerialM.println(F("[3x4x-v155l] advanced scanlines: back to the set-up's own values"));
}

void enableScanlines()
{
    typedef TV5725<GBS_ADDR> GBS;
    // v107n: DOLOR squashes the picture to 2.5 / 3.75 output lines per line, where scanlines cannot line up. The sync
    // watcher calls this from several places whenever the user wants scanlines and they are off, so the refusal lives here,
    // in the one place they all go through. rto->scanlinesEnabled stays 0, so they come back on leaving DOLOR.
    if (linesDolorActive()) {
        return;
    }
    if (GBS::GBS_OPTION_SCANLINES_ENABLED::read() == 0) {
        // following lines set up UV deinterlacer (on top of normal Y)
        GBS::MADPT_UVDLY_PD_SP::write(0);     // 2_39 0..3
        GBS::MADPT_UVDLY_PD_ST::write(0);     // 2_39 4..7
        GBS::MADPT_EN_UV_DEINT::write(1);     // 2_3a 0
        GBS::MADPT_UV_MI_DET_BYPS::write(1);  // 2_3a 7 enables 2_3b adjust
        GBS::MADPT_UV_MI_OFFSET::write(scanUvOffsetNow());      // 2_3b offset (mixing factor here)
        GBS::MADPT_MO_ADP_UV_EN::write(1);    // 2_16 5 (try to do this some other way?)

        GBS::DIAG_BOB_PLDY_RAM_BYPS::write(0); // 2_00 7 enabled, looks better
        GBS::MADPT_PD_RAM_BYPS::write(0);      // 2_24 2
        GBS::RFF_YUV_DEINTERLACE::write(1);    // scanline fix 2
        GBS::MADPT_Y_MI_DET_BYPS::write(1);    // make sure, so that mixing works
        GBS::VDS_WLEV_GAIN::write(0x08);                       // 3_58
        GBS::VDS_W_LEV_BYPS::write(0);                         // brightness
        GBS::MADPT_VIIR_COEF::write(0x08);                     // 2_27 VIIR filter strength
        GBS::MADPT_Y_MI_OFFSET::write(uopt->scanlineStrength); // 2_0b offset (mixing factor here)
        GBS::MADPT_VIIR_BYPS::write(0);                        // 2_26 6 VIIR line fifo // 1 = off
        GBS::RFF_LINE_FLIP::write(1);                          // clears potential garbage in rff buffer

        scanAdvApply(); // (after v148j) what the user set in "Scanlines avanzado" goes over the set-up's own values
        GBS::MAPDT_VT_SEL_PRGV::write(0);
        GBS::GBS_OPTION_SCANLINES_ENABLED::write(1);
    }
    rto->scanlinesEnabled = 1;
}

// v92: the scanlines live in the RFF buffer of the SDRAM (see RFF_LINE_FLIP above, whose own comment is "clears potential
// garbage in rff buffer"), and ResetSDRAM reinitialises exactly that. So every memory reset while scanlines are on leaves
// the buffer scrambled, which is the "broken scanlines" seen whenever the signal is shifted or changes
// the size: both of those now change the clock or the phase. Re-kicking the line flip puts the buffer back without touching
// anything else, and costs one register write.
void scanlinesAfterSdramReset()
{
    typedef TV5725<GBS_ADDR> GBS;
    if (!rto->scanlinesEnabled || GBS::GBS_OPTION_SCANLINES_ENABLED::read() == 0) {
        return;
    }
    GBS::RFF_LINE_FLIP::write(0);
    GBS::RFF_LINE_FLIP::write(1);
}

void disableScanlines()
{
    typedef TV5725<GBS_ADDR> GBS;
    if (GBS::GBS_OPTION_SCANLINES_ENABLED::read() == 1) {
        GBS::MAPDT_VT_SEL_PRGV::write(1);

        // following lines set up UV deinterlacer (on top of normal Y)
        GBS::MADPT_UVDLY_PD_SP::write(4); // 2_39 0..3
        GBS::MADPT_UVDLY_PD_ST::write(4); // 2_39 4..7
        GBS::MADPT_EN_UV_DEINT::write(0);     // 2_3a 0
        GBS::MADPT_UV_MI_DET_BYPS::write(0);  // 2_3a 7 enables 2_3b adjust
        GBS::MADPT_UV_MI_OFFSET::write(4);    // 2_3b
        GBS::MADPT_MO_ADP_UV_EN::write(0);    // 2_16 5

        GBS::DIAG_BOB_PLDY_RAM_BYPS::write(1); // 2_00 7
        GBS::VDS_W_LEV_BYPS::write(1);         // brightness
        GBS::MADPT_Y_MI_OFFSET::write(0xff); // 2_0b offset 0xff disables mixing
        GBS::MADPT_VIIR_BYPS::write(1);      // 2_26 6 disable VIIR
        GBS::MADPT_PD_RAM_BYPS::write(1);
        GBS::RFF_LINE_FLIP::write(0); // back to default

        GBS::GBS_OPTION_SCANLINES_ENABLED::write(0);
    }
    rto->scanlinesEnabled = 0;
}

