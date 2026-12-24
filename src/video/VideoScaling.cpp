#include "VideoScaling.h"
#include "../core/Globals.h"
#include "../web/SerialMirror.h"
#include "VideoShifting.h"
#include "../gbs/tv5725.h"

// [patch fine-scale] when set, every horizontal scale step is 1 instead of 2
bool scaleHorizontalFine = false;
// [patch perfect-scale] suppresses the per-step console output while scaleHorizontalTo() runs
static bool scaleQuiet = false;

// (after v148v) the parity rule of the scaling step, on its own: with HScale below 512 the blanking edges want a parity that
// depends on the scale and on the line total (HB ST even; HB SP odd or even following the HScale and HT parity; DIS HB ST not
// under HB ST). The scale buttons applied it on every touch, so a mode loaded from a table with the wrong parity for the HT
// of that load (HT changes with the input rate, 2156 / 2159 on the same Saturn mode) came out with faint vertical bands until the
// scale was touched. Called after a mode of ours is written, with the HT in force.
void fixHorizontalParity(uint16_t hscale, uint16_t htotal)
{
    typedef TV5725<GBS_ADDR> GBS;
    if (hscale < 512) {
        if (hscale % 2 == 0) { // hscale 512 / even
            if (GBS::VDS_HB_ST::read() % 2 == 1) {
                GBS::VDS_HB_ST::write(GBS::VDS_HB_ST::read() + 1);
            }
            if (htotal % 2 == 1) {
                if (GBS::VDS_HB_SP::read() % 2 == 0) {
                    GBS::VDS_HB_SP::write(GBS::VDS_HB_SP::read() - 1);
                }
            } else {
                if (GBS::VDS_HB_SP::read() % 2 == 1) {
                    GBS::VDS_HB_SP::write(GBS::VDS_HB_SP::read() - 1);
                }
            }
        } else { // hscale 499 / uneven
            if (GBS::VDS_HB_ST::read() % 2 == 1) {
                GBS::VDS_HB_ST::write(GBS::VDS_HB_ST::read() + 1);
            }
            if (htotal % 2 == 0) {
                if (GBS::VDS_HB_SP::read() % 2 == 1) {
                    GBS::VDS_HB_SP::write(GBS::VDS_HB_SP::read() - 1);
                }
            } else {
                if (GBS::VDS_HB_SP::read() % 2 == 0) {
                    GBS::VDS_HB_SP::write(GBS::VDS_HB_SP::read() - 1);
                }
            }
        }
        // if scaling was < 512 and HB_ST moved, align with VDS_DIS_HB_ST
        if (GBS::VDS_DIS_HB_ST::read() < GBS::VDS_HB_ST::read()) {
            GBS::VDS_DIS_HB_ST::write(GBS::VDS_HB_ST::read());
        }
    }

}

void scaleHorizontal(uint16_t amountToScale, bool subtracting)
{
    typedef TV5725<GBS_ADDR> GBS;
    uint16_t hscale = GBS::VDS_HSCALE::read();

    if (scaleHorizontalFine) {
        amountToScale = 1;
    }

    // smooth out areas of interest
    if (subtracting && (hscale == 513 || hscale == 512))
        amountToScale = 1;
    if (!subtracting && (hscale == 511 || hscale == 512))
        amountToScale = 1;

    if (subtracting && (((int)hscale - amountToScale) <= 256)) {
        hscale = 256;
        GBS::VDS_HSCALE::write(hscale);
        if (!scaleQuiet)
            SerialM.println(F("limit"));
        return;
    }

    if (subtracting && (hscale - amountToScale > 255)) {
        hscale -= amountToScale;
    } else if (hscale + amountToScale < 1023) {
        hscale += amountToScale;
    } else if (hscale + amountToScale == 1023) { // exact max > bypass but apply VDS fetch changes
        hscale = 1023;
        GBS::VDS_HSCALE::write(hscale);
        GBS::VDS_HSCALE_BYPS::write(1);
    } else if (hscale + amountToScale > 1023) { // max + overshoot > bypass and no VDS fetch adjust
        hscale = 1023;
        GBS::VDS_HSCALE::write(hscale);
        GBS::VDS_HSCALE_BYPS::write(1);
        if (!scaleQuiet)
            SerialM.println(F("limit"));
        return;
    }

    // will be scaling
    GBS::VDS_HSCALE_BYPS::write(0);

    // move within VDS VB fetch area (within reason)
    uint16_t htotal = GBS::VDS_HSYNC_RST::read();
    uint16_t toShift = 0;
    if (hscale < 540)
        toShift = 4;
    else if (hscale < 640)
        toShift = 3;
    else
        toShift = 2;

    if (subtracting) {
        shiftHorizontal(toShift, true);
        if ((GBS::VDS_HB_ST::read() + 5) < GBS::VDS_DIS_HB_ST::read()) {
            GBS::VDS_HB_ST::write(GBS::VDS_HB_ST::read() + 5);
        } else if ((GBS::VDS_DIS_HB_ST::read() + 5) < htotal) {
            GBS::VDS_DIS_HB_ST::write(GBS::VDS_DIS_HB_ST::read() + 5);
            GBS::VDS_HB_ST::write(GBS::VDS_DIS_HB_ST::read()); // dis_hbst = hbst
        }

        // fix HB_ST > HB_SP conditions
        if (GBS::VDS_HB_SP::read() < (GBS::VDS_HB_ST::read() + 16)) { // HB_SP < HB_ST
            if ((GBS::VDS_HB_SP::read()) > (htotal / 2)) {            // but HB_SP > some small value
                GBS::VDS_HB_ST::write(GBS::VDS_HB_SP::read() - 16);
            }
        }
    }

    // !subtracting check just for readability
    if (!subtracting) {
        shiftHorizontal(toShift, false);
        if ((GBS::VDS_HB_ST::read() - 5) > 0) {
            GBS::VDS_HB_ST::write(GBS::VDS_HB_ST::read() - 5);
        }
    }

    fixHorizontalParity(hscale, htotal);

    if (!scaleQuiet) {
        SerialM.print(F("HScale: "));
        SerialM.println(hscale);
    }
    GBS::VDS_HSCALE::write(hscale);
}

// [patch perfect-scale] move HScale to an exact value using the normal scaling routine, so the
// blanking / shift adjustments done on every step are applied exactly as if the scale buttons were pressed
bool scaleHorizontalTo(uint16_t target)
{
    typedef TV5725<GBS_ADDR> GBS;
    scaleQuiet = true;
    uint16_t cur = GBS::VDS_HSCALE::read();
    for (uint16_t guard = 0; guard < 700 && cur != target; guard++) {
        uint16_t diff = (cur > target) ? (cur - target) : (target - cur);
        scaleHorizontal(diff >= 2 ? 2 : 1, cur > target);
        uint16_t now = GBS::VDS_HSCALE::read();
        if (now == cur) {
            break; // no progress (limit reached)
        }
        cur = now;
    }
    scaleQuiet = false;
    return cur == target;
}

void scaleVertical(uint16_t amountToScale, bool subtracting)
{
    typedef TV5725<GBS_ADDR> GBS;
    uint16_t vscale = GBS::VDS_VSCALE::read();

    // least invasive "is vscaling enabled" check
    if (vscale == 1023) {
        GBS::VDS_VSCALE_BYPS::write(0);
    }

    // smooth out areas of interest
    if (subtracting && (vscale == 513 || vscale == 512))
        amountToScale = 1;
    if (subtracting && (vscale == 684 || vscale == 683))
        amountToScale = 1;
    if (!subtracting && (vscale == 511 || vscale == 512))
        amountToScale = 1;
    if (!subtracting && (vscale == 682 || vscale == 683))
        amountToScale = 1;

    if (subtracting && (vscale - amountToScale > 128)) {
        vscale -= amountToScale;
    } else if (subtracting) {
        vscale = 128;
    } else if (vscale + amountToScale <= 1023) {
        vscale += amountToScale;
    } else if (vscale + amountToScale > 1023) {
        vscale = 1023;
        // don't enable vscale bypass here, since that disables ie line filter
    }

    if (!scaleQuiet) {
        SerialM.print(F("VScale: "));
        SerialM.println(vscale);
    }
    GBS::VDS_VSCALE::write(vscale);
}

// [patch 1080p-integer] step VScale to an exact value (steps of 2, 1 near the end)
bool scaleVerticalTo(uint16_t target)
{
    typedef TV5725<GBS_ADDR> GBS;
    scaleQuiet = true;
    uint16_t cur = GBS::VDS_VSCALE::read();
    for (uint16_t guard = 0; guard < 700 && cur != target; guard++) {
        uint16_t diff = (cur > target) ? (cur - target) : (target - cur);
        scaleVertical(diff >= 2 ? 2 : 1, cur > target);
        uint16_t now = GBS::VDS_VSCALE::read();
        if (now == cur) {
            break;
        }
        cur = now;
    }
    scaleQuiet = false;
    return cur == target;
}

