#include "../gbs/GBSRegister.h"
#include "VideoTiming.h"
#include "../core/Globals.h"
#include "../web/SerialMirror.h"
#include "../gbs/GBSController.h"
#include "../gbs/GBSSync.h"
#include "../video/VideoInput.h"
#include "../video/ModeTable.h"
#include "../video/Integer1080.h" // v88: memClockMhzFor() for the MEM line of the dump
#include "../gbs/tv5725.h"
#include "framesync.h"
#include <Arduino.h>

typedef TV5725<GBS_ADDR> GBS;

void setHSyncStartPosition(uint16_t value)
{
    if (rto->outModeHdBypass) {
        //GBS::HD_HS_ST::write(value);
        GBS::SP_CS_HS_ST::write(value);
    } else {
        GBS::VDS_HS_ST::write(value);
    }
}

void setHSyncStopPosition(uint16_t value)
{
    if (rto->outModeHdBypass) {
        //GBS::HD_HS_SP::write(value);
        GBS::SP_CS_HS_SP::write(value);
    } else {
        GBS::VDS_HS_SP::write(value);
    }
}

void setMemoryHblankStartPosition(uint16_t value)
{
    GBS::VDS_HB_ST::write(value);
    GBS::HD_HB_ST::write(value);
}

void setMemoryHblankStopPosition(uint16_t value)
{
    GBS::VDS_HB_SP::write(value);
    GBS::HD_HB_SP::write(value);
}

void setDisplayHblankStartPosition(uint16_t value)
{
    GBS::VDS_DIS_HB_ST::write(value);
}

void setDisplayHblankStopPosition(uint16_t value)
{
    GBS::VDS_DIS_HB_SP::write(value);
}

void setVSyncStartPosition(uint16_t value)
{
    GBS::VDS_VS_ST::write(value);
    GBS::HD_VS_ST::write(value);
}

void setVSyncStopPosition(uint16_t value)
{
    GBS::VDS_VS_SP::write(value);
    GBS::HD_VS_SP::write(value);
}

void setMemoryVblankStartPosition(uint16_t value)
{
    GBS::VDS_VB_ST::write(value);
    GBS::HD_VB_ST::write(value);
}

void setMemoryVblankStopPosition(uint16_t value)
{
    GBS::VDS_VB_SP::write(value);
    GBS::HD_VB_SP::write(value);
}

void setDisplayVblankStartPosition(uint16_t value)
{
    GBS::VDS_DIS_VB_ST::write(value);
}

void setDisplayVblankStopPosition(uint16_t value)
{
    GBS::VDS_DIS_VB_SP::write(value);
}

void setCsVsStart(uint16_t start)
{
    GBS::SP_SDCS_VSST_REG_H::write(start >> 8);
    GBS::SP_SDCS_VSST_REG_L::write(start & 0xff);
}

void setCsVsStop(uint16_t stop)
{
    GBS::SP_SDCS_VSSP_REG_H::write(stop >> 8);
    GBS::SP_SDCS_VSSP_REG_L::write(stop & 0xff);
}

uint16_t getCsVsStart()
{
    return (GBS::SP_SDCS_VSST_REG_H::read() << 8) + GBS::SP_SDCS_VSST_REG_L::read();
}

uint16_t getCsVsStop()
{
    return (GBS::SP_SDCS_VSSP_REG_H::read() << 8) + GBS::SP_SDCS_VSSP_REG_L::read();
}

static void printVideoTimingsBody()
{
    if (rto->presetID < 0x20) {
        SerialM.println(F(""));
        SerialM.print(F("HT / scale   : "));
        SerialM.print(GBS::VDS_HSYNC_RST::read());
        SerialM.print(F(" "));
        SerialM.println(GBS::VDS_HSCALE::read());
        SerialM.print(F("HS ST/SP     : "));
        SerialM.print(GBS::VDS_HS_ST::read());
        SerialM.print(F(" "));
        SerialM.println(GBS::VDS_HS_SP::read());
        SerialM.print(F("HB ST/SP(d)  : "));
        SerialM.print(GBS::VDS_DIS_HB_ST::read());
        SerialM.print(F(" "));
        SerialM.println(GBS::VDS_DIS_HB_SP::read());
        SerialM.print(F("HB ST/SP     : "));
        SerialM.print(GBS::VDS_HB_ST::read());
        SerialM.print(F(" "));
        SerialM.println(GBS::VDS_HB_SP::read());
        SerialM.println(F("------"));
        // vertical
        SerialM.print(F("VT / scale   : "));
        SerialM.print(GBS::VDS_VSYNC_RST::read());
        SerialM.print(F(" "));
        SerialM.println(GBS::VDS_VSCALE::read());
        SerialM.print(F("VS ST/SP     : "));
        SerialM.print(GBS::VDS_VS_ST::read());
        SerialM.print(F(" "));
        SerialM.println(GBS::VDS_VS_SP::read());
        SerialM.print(F("VB ST/SP(d)  : "));
        SerialM.print(GBS::VDS_DIS_VB_ST::read());
        SerialM.print(F(" "));
        SerialM.println(GBS::VDS_DIS_VB_SP::read());
        SerialM.print(F("VB ST/SP     : "));
        SerialM.print(GBS::VDS_VB_ST::read());
        SerialM.print(F(" "));
        SerialM.println(GBS::VDS_VB_SP::read());
        // IF V offset
        SerialM.print(F("IF VB ST/SP  : "));
        SerialM.print(GBS::IF_VB_ST::read());
        SerialM.print(F(" "));
        SerialM.println(GBS::IF_VB_SP::read());
        // [4x5x-v20] input side horizontal position (changed by the "move" buttons)
        SerialM.print(F("IF HBIN ST/SP: "));
        SerialM.print(GBS::IF_HBIN_ST::read());
        SerialM.print(F(" "));
        SerialM.println(GBS::IF_HBIN_SP::read());
        SerialM.print(F("IF HRST/LINE : "));
        SerialM.print(GBS::IF_HSYNC_RST::read());
        SerialM.print(F(" "));
        SerialM.println(GBS::IF_LINE_SP::read());
        SerialM.print(F("IF HB ST2/SP2: "));
        SerialM.print(GBS::IF_HB_ST2::read());
        SerialM.print(F(" "));
        SerialM.println(GBS::IF_HB_SP2::read());
    } else {
        SerialM.println(F(""));
        SerialM.print(F("HD_HSYNC_RST : "));
        SerialM.println(GBS::HD_HSYNC_RST::read());
        SerialM.print(F("HD_INI_ST    : "));
        SerialM.println(GBS::HD_INI_ST::read());
        SerialM.print(F("HS ST/SP     : "));
        SerialM.print(GBS::SP_CS_HS_ST::read());
        SerialM.print(F(" "));
        SerialM.println(GBS::SP_CS_HS_SP::read());
        SerialM.print(F("HB ST/SP     : "));
        SerialM.print(GBS::HD_HB_ST::read());
        SerialM.print(F(" "));
        SerialM.println(GBS::HD_HB_SP::read());
        SerialM.println(F("------"));
        // vertical
        SerialM.print(F("VS ST/SP     : "));
        SerialM.print(GBS::HD_VS_ST::read());
        SerialM.print(F(" "));
        SerialM.println(GBS::HD_VS_SP::read());
        SerialM.print(F("VB ST/SP     : "));
        SerialM.print(GBS::HD_VB_ST::read());
        SerialM.print(F(" "));
        SerialM.println(GBS::HD_VB_SP::read());
    }

    SerialM.print(F("CsVT         : "));
    SerialM.println(GBS::STATUS_SYNC_PROC_VTOTAL::read());
    SerialM.print(F("CsVS_ST/SP   : "));
    SerialM.print(getCsVsStart());
    SerialM.print(F(" "));
    SerialM.println(getCsVsStop());
    // v88: the SDRAM clock and phase belong in the dump. In the PAL 1080p x4 mode the picture is positioned by moving the
    // capture window left, away from the sync garbage at the right of the line, and then shifts the WHOLE block back to the
    // right with the memory phase: the phase is part of the placement there, not just a cleanliness setting. Without these two
    // numbers in the dump, a dump describes only half of the state and the picture cannot be reproduced from it.
    {
        const uint8_t pllMs = GBS::PLL_MS::read();
        const uint8_t phase = (uint8_t)((GBS::MEM_INTER_DLYCELL_SEL::read() << 0) |
                                        (GBS::MEM_CLK_DLYCELL_SEL::read() << 1) |
                                        (GBS::MEM_FBK_CLK_DLYCELL_SEL::read() << 2) |
                                        (GBS::MEM_PAD_CLK_INVERT::read() << 3));
        SerialM.print(F("MEM clk/phase: PLL_MS "));
        SerialM.print(pllMs);
        SerialM.print(F(" = "));
        const uint16_t mhz = memClockMhzFor(pllMs);
        if (mhz) {
            SerialM.print(mhz);
            SerialM.print(F(" MHz"));
        } else {
            SerialM.print(F("feedback clock")); // (after v153r) PLL_MS 2 has no fixed frequency: it runs from the output clock
        }
        SerialM.print(F(" | phase "));
        SerialM.print(phase);
        SerialM.print(F("/15 (bits inter/clk/fbk/invert "));
        SerialM.print((phase >> 0) & 1);
        SerialM.print((phase >> 1) & 1);
        SerialM.print((phase >> 2) & 1);
        SerialM.print((phase >> 3) & 1);
        SerialM.println(')');
    }
    // (after v148n) the ADC clock and sampling phase belong in the dump too: with them a measured mode can bring its phase back,
    // as it does with the memory. PA_ADC_S has 32 steps (0..31), read from the chip, whether it was chosen by hand or automatically.
    SerialM.print(F("ADC clk/phase: PLLAD_MD "));
    SerialM.print(GBS::PLLAD_MD::read());
    SerialM.print(F(" | phase "));
    SerialM.print(GBS::PA_ADC_S::read());
    SerialM.println(F("/31"));
    // (after v153o) the phase of the sync processor (5_19), which the automatic search picks at every lock and which was
    // only readable in the hex of the register block. 32 steps (0..31)
    SerialM.print(F("Sync phase: PA_SP_S "));
    SerialM.print(GBS::PA_SP_S::read());
    SerialM.println(F("/31"));
    // (after v154i) the firmware's own state, which the registers do not show: the dump of a picture with a fault and the dump of the
    // same picture clean came out identical register by register, so what differs lives here (loads, frame time lock, flags)
    SerialM.print(F("Load        : full loads since start "));
    SerialM.print(diagLoadCount());
    SerialM.print(F(" | last one finished "));
    SerialM.print(diagMsSinceLoad());
    SerialM.println(F(" ms ago"));
    SerialM.print(F("Input       : HT "));
    SerialM.print(GBS::STATUS_SYNC_PROC_HTOTAL::read());
    SerialM.print(F(" VT "));
    SerialM.print(GBS::STATUS_SYNC_PROC_VTOTAL::read());
    SerialM.print(F(" | IF VT "));
    SerialM.print(GBS::VPERIOD_IF::read());
    SerialM.print(F(" | out HT "));
    SerialM.print(GBS::VDS_HSYNC_RST::read());
    SerialM.print(F(" VT "));
    SerialM.println(GBS::VDS_VSYNC_RST::read());
    SerialM.print(F("Norm        : "));
    SerialM.print(modeTableNormName());
    SerialM.print(F(" | field rate "));
    SerialM.println(modeTableLastRate(), 4);
    {
        char key[120];
        modeTableDescribe(key, sizeof(key));
        SerialM.print(F("Row         : "));
        SerialM.println(key);
    }
    SerialM.print(F("FTL         : on "));
    SerialM.print(uopt->enableFrameTimeLock ? 1 : 0);
    SerialM.print(F(" method "));
    SerialM.print(uopt->frameTimeLockMethod);
    SerialM.print(F(" | last correction "));
    SerialM.print(FrameSync::getSyncLastCorrection());
    SerialM.print(F(" | target phase "));
    SerialM.print(g_ftlTargetPhase);
    // (after v154l) the unit of the lock's measure is the processor's clock cycles, not microseconds: the phase is given in degrees
    // of the input frame (the target is 90) and the period in ticks
    SerialM.print(F(" | measured phase "));
    {
        const int32_t per = FrameSync::getLastMeasuredPeriod();
        if (per > 0)
            SerialM.print((float)FrameSync::getLastMeasuredPhase() * 360.0f / (float)per, 1);
        else
            SerialM.print(F("n/a"));
    }
    SerialM.print(F(" deg of a "));
    SerialM.print(FrameSync::getLastMeasuredPeriod());
    SerialM.print(F("-tick period"));
    SerialM.print(F(" | autoBestHtotal "));
    SerialM.print(rto->autoBestHtotalEnabled ? 1 : 0);
    SerialM.print(F(" lock fail ignore "));
    SerialM.println(rto->syncLockFailIgnore);
    SerialM.print(F("Flags       : no-sync "));
    SerialM.print(rto->noSyncCounter);
    SerialM.print(F(" stable "));
    SerialM.print(rto->continousStableCounter);
    SerialM.print(F(" retries "));
    SerialM.print(rto->failRetryAttempts);
    SerialM.print(F(" | frozen "));
    SerialM.print(rto->videoIsFrozen ? 1 : 0);
    SerialM.print(F(" clamp set "));
    SerialM.print(rto->clampPositionIsSet ? 1 : 0);
    SerialM.print(F(" coast set "));
    SerialM.print(rto->coastPositionIsSet ? 1 : 0);
    SerialM.print(F(" phase set "));
    SerialM.print(rto->phaseIsSet ? 1 : 0);
    SerialM.print(F(" scanlines "));
    SerialM.println(rto->scanlinesEnabled ? 1 : 0);
    // (after v148s) the video registers close the dump, so two modes can be compared register by register
    printRegisterBlock();
}

// (after v155i) the block of the diagnostics goes out in RELIABLE MODE of the log mirror: its lines wait for the free memory instead of
// being dropped when a burst of frames takes it under 11 KB (dumps came out missing their first lines: HB, HB(d), HScale...)
void printVideoTimings()
{
    SerialM.setReliable(true);
    printVideoTimingsBody();
    SerialM.flush();
    SerialM.setReliable(false);
}

void set_htotal(uint16_t htotal)
{
    // ModeLine "1280x960" 108.00 1280 1376 1488 1800 960 961 964 1000 +HSync +VSync
    // front porch: H2 - H1: 1376 - 1280
    // back porch : H4 - H3: 1800 - 1488
    // sync pulse : H3 - H2: 1488 - 1376

    uint16_t h_blank_display_start_position = htotal - 1;
    uint16_t h_blank_display_stop_position = htotal - ((htotal * 3) / 4);
    uint16_t center_blank = ((h_blank_display_stop_position / 2) * 3) / 4; // a bit to the left
    uint16_t h_sync_start_position = center_blank - (center_blank / 2);
    uint16_t h_sync_stop_position = center_blank + (center_blank / 2);
    uint16_t h_blank_memory_start_position = h_blank_display_start_position - 1;
    uint16_t h_blank_memory_stop_position = h_blank_display_stop_position - (h_blank_display_stop_position / 50);

    GBS::VDS_HSYNC_RST::write(htotal);
    GBS::VDS_HS_ST::write(h_sync_start_position);
    GBS::VDS_HS_SP::write(h_sync_stop_position);
    GBS::VDS_DIS_HB_ST::write(h_blank_display_start_position);
    GBS::VDS_DIS_HB_SP::write(h_blank_display_stop_position);
    GBS::VDS_HB_ST::write(h_blank_memory_start_position);
    GBS::VDS_HB_SP::write(h_blank_memory_stop_position);
}

void set_vtotal(uint16_t vtotal)
{
    uint16_t VDS_DIS_VB_ST = vtotal - 2;                         // just below vtotal
    uint16_t VDS_DIS_VB_SP = (vtotal >> 6) + 8;                  // positive, above new sync stop position
    uint16_t VDS_VB_ST = ((uint16_t)(vtotal * 0.016f)) & 0xfffe; // small fraction of vtotal
    uint16_t VDS_VB_SP = VDS_VB_ST + 2;                          // always VB_ST + 2
    uint16_t v_sync_start_position = 1;
    uint16_t v_sync_stop_position = 5;
    // most low line count formats have negative sync!
    // exception: 1024x768 (1344x806 total) has both sync neg. // also 1360x768 (1792x795 total)
    if ((vtotal < 530) || (vtotal >= 803 && vtotal <= 809) || (vtotal >= 793 && vtotal <= 798)) {
        uint16_t temp = v_sync_start_position;
        v_sync_start_position = v_sync_stop_position;
        v_sync_stop_position = temp;
    }

    GBS::VDS_VSYNC_RST::write(vtotal);
    GBS::VDS_VS_ST::write(v_sync_start_position);
    GBS::VDS_VS_SP::write(v_sync_stop_position);
    GBS::VDS_VB_ST::write(VDS_VB_ST);
    GBS::VDS_VB_SP::write(VDS_VB_SP);
    GBS::VDS_DIS_VB_ST::write(VDS_DIS_VB_ST);
    GBS::VDS_DIS_VB_SP::write(VDS_DIS_VB_SP);

    // VDS_VSYN_SIZE1 + VDS_VSYN_SIZE2 to VDS_VSYNC_RST + 2
    GBS::VDS_VSYN_SIZE1::write(GBS::VDS_VSYNC_RST::read() + 2);
    GBS::VDS_VSYN_SIZE2::write(GBS::VDS_VSYNC_RST::read() + 2);
}

void fastGetBestHtotal()
{
    uint32_t inStart, inStop;
    signed long inPeriod = 1;
    double inHz = 1.0;
    GBS::TEST_BUS_SEL::write(0xa);
    if (FrameSync::vsyncInputSample(&inStart, &inStop)) {
        inPeriod = (inStop - inStart) >> 1;
        if (inPeriod > 1) {
            inHz = (double)1000000 / (double)inPeriod;
        }
        SerialM.print(F("inPeriod: "));
        SerialM.println(inPeriod);
        SerialM.print(F("in hz: "));
        SerialM.println(inHz);
    } else {
        SerialM.println(F("error"));
    }

    uint16_t newVtotal = GBS::VDS_VSYNC_RST::read();
    double bestHtotal = 108000000 / ((double)newVtotal * inHz); // 107840000
    double bestHtotal50 = 108000000 / ((double)newVtotal * 50);
    double bestHtotal60 = 108000000 / ((double)newVtotal * 60);
    SerialM.print(F("newVtotal: "));
    SerialM.println(newVtotal);
    // display clock probably not exact 108mhz
    SerialM.print(F("bestHtotal: "));
    SerialM.println(bestHtotal);
    SerialM.print(F("bestHtotal50: "));
    SerialM.println(bestHtotal50);
    SerialM.print(F("bestHtotal60: "));
    SerialM.println(bestHtotal60);
    if (bestHtotal > 800 && bestHtotal < 3200) {
        //applyBestHTotal((uint16_t)bestHtotal);
        //FrameSync::resetWithoutRecalculation(); // was single use of this function, function has changed since
    }
}

boolean runAutoBestHTotal()
{
    if (!FrameSync::ready() && rto->autoBestHtotalEnabled == true && rto->videoStandardInput > 0 && rto->videoStandardInput < 15) {

        //Serial.println(F("running"));
        //unsigned long startTime = millis();

        boolean stableNow = 1;

        for (uint8_t i = 0; i < 64; i++) {
            if (!getStatus16SpHsStable()) {
                stableNow = 0;
                //Serial.println(F("prevented: !getStatus16SpHsStable"));
                break;
            }
        }

        if (stableNow) {
            if (GBS::STATUS_INT_SOG_BAD::read()) {
                //Serial.println(F("prevented_2!"));
                resetInterruptSogBadBit();
                delay(40);
                stableNow = false;
            }
            resetInterruptSogBadBit();

            if (stableNow && (getVideoMode() == rto->videoStandardInput)) {
                uint8_t testBusSelBackup = GBS::TEST_BUS_SEL::read();
                uint8_t vdsBusSelBackup = GBS::VDS_TEST_BUS_SEL::read();
                uint8_t ifBusSelBackup = GBS::IF_TEST_SEL::read();

                if (testBusSelBackup != 0)
                    GBS::TEST_BUS_SEL::write(0); // needs decimation + if
                if (vdsBusSelBackup != 0)
                    GBS::VDS_TEST_BUS_SEL::write(0); // VDS test # 0 = VBlank
                if (ifBusSelBackup != 3)
                    GBS::IF_TEST_SEL::write(3); // IF averaged frame time

                yield();
                uint16_t bestHTotal = FrameSync::init(); // critical task
                yield();

                GBS::TEST_BUS_SEL::write(testBusSelBackup); // always restore from backup (TB has changed)
                if (vdsBusSelBackup != 0)
                    GBS::VDS_TEST_BUS_SEL::write(vdsBusSelBackup);
                if (ifBusSelBackup != 3)
                    GBS::IF_TEST_SEL::write(ifBusSelBackup);

                if (GBS::STATUS_INT_SOG_BAD::read()) {
                    //Serial.println(F("prevented_5 INT_SOG_BAD!"));
                    stableNow = false;
                }
                for (uint8_t i = 0; i < 16; i++) {
                    if (!getStatus16SpHsStable()) {
                        stableNow = 0;
                        //Serial.println(F("prevented_5: !getStatus16SpHsStable"));
                        break;
                    }
                }
                resetInterruptSogBadBit();

                if (bestHTotal > 4095) {
                    if (!rto->forceRetime) {
                        stableNow = false;
                    } else {
                        // roll with it
                        bestHTotal = 4095;
                    }
                }

                if (stableNow) {
                    for (uint8_t i = 0; i < 24; i++) {
                        delay(1);
                        if (!getStatus16SpHsStable()) {
                            stableNow = false;
                            //Serial.println(F("prevented_3!"));
                            break;
                        }
                    }
                }

                if (bestHTotal > 0 && stableNow) {
                    const uint16_t htotalBefore = GBS::VDS_HSYNC_RST::read(); // (after v111b)
                    boolean success = applyBestHTotal(bestHTotal);
                    if (success) {
                        // (after v111b) 2026-11-17 (240p suite -> 480i, 720p x3, FTL on): IN 59.8076, OUT stuck
                        // at 59.73. The new best HTotal follows the input (262 -> 262.5 lines a field, 0.19 %), so every
                        // output frame takes that many clocks more; the frame time lock's "clock per output frame" was
                        // measured with the old HTotal and is now 0.19 % off, more than the 0.06 % it may correct, so it
                        // slipped a frame every few seconds forever. A new HTotal now drops that figure, and the output
                        // rate steering measures it again (externalClockGenRateModeTick).
                        if (GBS::VDS_HSYNC_RST::read() != htotalBefore)
                            FrameSync::clearFrequency();
                        rto->syncLockFailIgnore = 16;
                        //Serial.print(F("ok, took: "));
                        //Serial.println(millis() - startTime);
                        return true; // success
                    }
                }
            }
        }

        // reaching here can happen even if stableNow == 1
        if (!stableNow) {
            FrameSync::reset(uopt->frameTimeLockMethod);

            if (rto->syncLockFailIgnore > 0) {
                rto->syncLockFailIgnore--;
                if (rto->syncLockFailIgnore == 0) {
                    GBS::DAC_RGBS_PWDNZ::write(1); // xth chance
                    if (!uopt->wantOutputComponent) {
                        GBS::PAD_SYNC_OUT_ENZ::write(0); // enable sync out // xth chance
                    }
                    rto->autoBestHtotalEnabled = false;
                }
            }
            Serial.print(F("bestHtotal retry ("));
            Serial.print(rto->syncLockFailIgnore);
            Serial.println(F(")"));
        }
    } else if (FrameSync::ready()) {
        // FS ready but mode is 0 or 15 or autoBestHtotal is off
        return true;
    }

    if (rto->continousStableCounter != 0 && rto->continousStableCounter != 255) {
        rto->continousStableCounter++; // stop repetitions
    }

    return false;
}

boolean applyBestHTotal(uint16_t bestHTotal)
{
    if (rto->outModeHdBypass) {
        return true; // false? doesn't matter atm
    }

    uint16_t orig_htotal = GBS::VDS_HSYNC_RST::read();
    int diffHTotal = bestHTotal - orig_htotal;
    uint16_t diffHTotalUnsigned = abs(diffHTotal);

    if (((diffHTotalUnsigned == 0) || (rto->extClockGenDetected && diffHTotalUnsigned == 1)) && // all this
        !rto->forceRetime)                                                                      // and that
    {
        if (!uopt->enableFrameTimeLock) { // FTL can double throw this when it resets to adjust
            SerialM.print(F("HTotal Adjust (skipped)"));

            if (!rto->extClockGenDetected) {
                float sfr = getSourceFieldRate(0);
                yield(); // wifi
                float ofr = getOutputFrameRate();
                if (sfr < 1.0f) {
                    sfr = getSourceFieldRate(0); // retry
                }
                if (ofr < 1.0f) {
                    ofr = getOutputFrameRate(); // retry
                }
                SerialM.print(F(", source Hz: "));
                SerialM.print(sfr, 3); // prec. 3
                SerialM.print(F(", output Hz: "));
                SerialM.println(ofr, 3); // prec. 3
            } else {
                SerialM.println();
            }
        }
        return true; // nothing to do
    }

    // (after v148zk) a mode of ours carries a measured window, so the recalculation of the rest of this function, which moves
    // the four blanking edges and the HSync in proportion to the new HT, must not reach it: that is what corrupted the Saturn
    // 720p x3 4:3 of 352 px. Only the new HT is written here, at the start of a field as the rest of the function does.
    // (after v148zl) no parity step either: with the HT at 2414 after a cut of signal (Thunder Force at the start of a level)
    // it took the HB SP of that mode from the measured 153 to 152 and corrupted the picture (the dump 13:18). And the HT
    // cannot be left alone altogether, as v148zl did: it is this adjust that brings it to the value the mode was measured on
    if (rto->integer1080Active || rto->integer720Active || rto->integerLowActive) {
        uint16_t timeout = 0;
        while ((GBS::STATUS_VDS_FIELD::read() == 1) && (++timeout < 400))
            ;
        while ((GBS::STATUS_VDS_FIELD::read() == 0) && (++timeout < 800))
            ;
        GBS::VDS_HSYNC_RST::write(bestHTotal); // (after v148zl) without a line in the log: it fires on every resync
        return true;
    }

    if (GBS::GBS_OPTION_PALFORCED60_ENABLED::read() == 1) {
        // source is 50Hz, preset has to stay at 60Hz: return
        return true;
    }

    boolean isLargeDiff = (diffHTotalUnsigned > (orig_htotal * 0.06f)) ? true : false; // typical diff: 1802 to 1794 (=8)

    if (isLargeDiff && (getVideoMode() == 8 || rto->videoStandardInput == 14)) {
        // arcade stuff syncs down from 60 to 52 Hz..
        isLargeDiff = (diffHTotalUnsigned > (orig_htotal * 0.16f)) ? true : false;
    }

    if (isLargeDiff) {
        SerialM.println(F("ABHT: large diff"));
    }

    // rto->forceRetime = true means the correction should be forced (command '.')
    if (isLargeDiff && (rto->forceRetime == false)) {
        if (rto->videoStandardInput != 14) {
            rto->failRetryAttempts++;
            if (rto->failRetryAttempts < 8) {
                SerialM.println(F("retry"));
                FrameSync::reset(uopt->frameTimeLockMethod);
                delay(60);
            } else {
                SerialM.println(F("give up"));
                rto->autoBestHtotalEnabled = false;
            }
        }
        return false; // large diff, no forced
    }

    // bestHTotal 0? could be an invald manual retime
    if (bestHTotal == 0) {
        Serial.println(F("bestHTotal 0"));
        return false;
    }

    if (rto->forceRetime == false) {
        if (GBS::STATUS_INT_SOG_BAD::read() == 1) {
            //Serial.println(F("prevented in apply"));
            return false;
        }
    }

    rto->failRetryAttempts = 0; // else all okay!, reset to 0

    // move blanking (display)
    uint16_t h_blank_display_start_position = GBS::VDS_DIS_HB_ST::read();
    uint16_t h_blank_display_stop_position = GBS::VDS_DIS_HB_SP::read();
    uint16_t h_blank_memory_start_position = GBS::VDS_HB_ST::read();
    uint16_t h_blank_memory_stop_position = GBS::VDS_HB_SP::read();

    // h_blank_memory_start_position usually is == h_blank_display_start_position
    if (h_blank_memory_start_position == h_blank_display_start_position) {
        h_blank_display_start_position += (diffHTotal / 2);
        h_blank_display_stop_position += (diffHTotal / 2);
        h_blank_memory_start_position = h_blank_display_start_position; // normal case
        h_blank_memory_stop_position += (diffHTotal / 2);
    } else {
        h_blank_display_start_position += (diffHTotal / 2);
        h_blank_display_stop_position += (diffHTotal / 2);
        h_blank_memory_start_position += (diffHTotal / 2); // the exception (currently 1280x1024)
        h_blank_memory_stop_position += (diffHTotal / 2);
    }

    if (diffHTotal < 0) {
        h_blank_display_start_position &= 0xfffe;
        h_blank_display_stop_position &= 0xfffe;
        h_blank_memory_start_position &= 0xfffe;
        h_blank_memory_stop_position &= 0xfffe;
    } else if (diffHTotal > 0) {
        h_blank_display_start_position += 1;
        h_blank_display_start_position &= 0xfffe;
        h_blank_display_stop_position += 1;
        h_blank_display_stop_position &= 0xfffe;
        h_blank_memory_start_position += 1;
        h_blank_memory_start_position &= 0xfffe;
        h_blank_memory_stop_position += 1;
        h_blank_memory_stop_position &= 0xfffe;
    }

    // don't move HSync with small diffs
    uint16_t h_sync_start_position = GBS::VDS_HS_ST::read();
    uint16_t h_sync_stop_position = GBS::VDS_HS_SP::read();

    // fix over / underflows
    if (h_blank_display_start_position > (bestHTotal - 8) || isLargeDiff) {
        // typically happens when scaling Hz up (60 to 70)
        //Serial.println(F("overflow h_blank_display_start_position"));
        h_blank_display_start_position = bestHTotal * 0.936f;
    }
    if (h_blank_display_stop_position > bestHTotal || isLargeDiff) {
        //Serial.println(F("overflow h_blank_display_stop_position"));
        h_blank_display_stop_position = bestHTotal * 0.178f;
    }
    if ((h_blank_memory_start_position > bestHTotal) || (h_blank_memory_start_position > h_blank_display_start_position) || isLargeDiff) {
        //Serial.println(F("overflow h_blank_memory_start_position"));
        h_blank_memory_start_position = h_blank_display_start_position * 0.971f;
    }
    if (h_blank_memory_stop_position > bestHTotal || isLargeDiff) {
        //Serial.println(F("overflow h_blank_memory_stop_position"));
        h_blank_memory_stop_position = h_blank_display_stop_position * 0.64f;
    }

    // check whether HS spills over HBSPD
    if (h_sync_start_position > h_sync_stop_position && (h_sync_start_position < (bestHTotal / 2))) { // is neg HSync
        if (h_sync_start_position >= h_blank_display_stop_position) {
            h_sync_start_position = h_blank_display_stop_position * 0.8f;
            h_sync_stop_position = 4; // good idea to move this close to 0 as well
        }
    } else {
        if (h_sync_stop_position >= h_blank_display_stop_position) {
            h_sync_stop_position = h_blank_display_stop_position * 0.8f;
            h_sync_start_position = 4; //
        }
    }

    // just fix HS
    if (isLargeDiff) {
        if (h_sync_start_position > h_sync_stop_position && (h_sync_start_position < (bestHTotal / 2))) { // is neg HSync
            h_sync_stop_position = 4;
            // stop = at least start, then a bit outwards
            h_sync_start_position = 16 + (h_blank_display_stop_position * 0.3f);
        } else {
            h_sync_start_position = 4;
            h_sync_stop_position = 16 + (h_blank_display_stop_position * 0.3f);
        }
    }

    if (diffHTotal != 0) { // apply
        // delay the change to field start, a bit more compatible
        uint16_t timeout = 0;
        while ((GBS::STATUS_VDS_FIELD::read() == 1) && (++timeout < 400))
            ;
        while ((GBS::STATUS_VDS_FIELD::read() == 0) && (++timeout < 800))
            ;

        GBS::VDS_HSYNC_RST::write(bestHTotal);
        GBS::VDS_DIS_HB_ST::write(h_blank_display_start_position);
        GBS::VDS_DIS_HB_SP::write(h_blank_display_stop_position);
        GBS::VDS_HB_ST::write(h_blank_memory_start_position);
        GBS::VDS_HB_SP::write(h_blank_memory_stop_position);
        GBS::VDS_HS_ST::write(h_sync_start_position);
        GBS::VDS_HS_SP::write(h_sync_stop_position);
    }

    boolean print = 1;
    if (uopt->enableFrameTimeLock) {
        if ((GBS::GBS_RUNTIME_FTL_ADJUSTED::read() == 1) && !rto->forceRetime) {
            // FTL enabled and regular update, so don't print
            print = 0;
        }
        GBS::GBS_RUNTIME_FTL_ADJUSTED::write(0);
    }

    rto->forceRetime = false;

    if (print) {
        SerialM.print(F("HTotal Adjust: "));
        if (diffHTotal >= 0) {
            SerialM.print(F(" ")); // formatting to align with negative value readouts
        }
        SerialM.print(diffHTotal);

        if (!rto->extClockGenDetected) {
            float sfr = getSourceFieldRate(0);
            delay(0);
            float ofr = getOutputFrameRate();
            if (sfr < 1.0f) {
                sfr = getSourceFieldRate(0); // retry
            }
            if (ofr < 1.0f) {
                ofr = getOutputFrameRate(); // retry
            }
            SerialM.print(F(", source Hz: "));
            SerialM.print(sfr, 3); // prec. 3
            SerialM.print(F(", output Hz: "));
            SerialM.println(ofr, 3); // prec. 3
        } else {
            SerialM.println();
        }
    }

    return true;
}

