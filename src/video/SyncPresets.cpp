#include "SyncPresets.h"
#include "../core/Globals.h"
#include "../web/SerialMirror.h"
#include "../gbs/tv5725.h"
#include "../gbs/GBSPhase.h"
#include "../gbs/GBSVideoProcessing.h" // (after v148zp) toggleIfAutoOffset(): the IF auto offset goes with the ODV switch
#include "Integer1080.h"
#include "SyncWatcher.h"
#include <LittleFS.h>

typedef TV5725<GBS_ADDR> GBS;

// The stored state. Keep the field order: it is the file format too.
struct SyncPreset
{
    uint8_t valid;
    uint8_t sogLevel;
    uint8_t sogMode;
    uint8_t cstStLo; // SP_H_CST_ST (12 bits)
    uint8_t cstStHi;
    uint8_t cstSpLo; // SP_H_CST_SP (12 bits)
    uint8_t cstSpHi;
    uint8_t preCoast;
    uint8_t postCoast;
    uint8_t pulseIgnore;
    uint8_t hProtect;
    uint8_t noCoast;
    uint8_t phaseSP;
    uint8_t phaseADC;
    uint8_t coastWasSet;  // the flags decide whether the watcher recomputes what was captured
    uint8_t clampWasSet;
};

#define SYNC_PRESET_FIELDS 16

static SyncPreset slots[SYNC_PRESET_SLOTS];

// consoleSlot() / consoleSlotName() (Integer1080.cpp): the same answer as every other memory. An unknown console has a sync
// state of its own (slot 0); it no longer shares the Mega Drive's.
static uint8_t activeSlot()
{
    return consoleSlot();
}

static String slotName(uint8_t slot)
{
    return String(consoleSlotName(slot));
}

static void saveToFile()
{
    File f = LittleFS.open("/syncv1.txt", "w");
    if (!f) {
        SerialM.println(F("sync states: open file failed"));
        return;
    }
    const char *hex = "0123456789ABCDEF";
    for (uint8_t s = 0; s < SYNC_PRESET_SLOTS; s++) {
        const uint8_t *raw = (const uint8_t *)&slots[s];
        for (uint8_t i = 0; i < SYNC_PRESET_FIELDS; i++) {
            f.write(hex[(raw[i] >> 4) & 0x0f]);
            f.write(hex[raw[i] & 0x0f]);
        }
        f.write('\n');
    }
    f.close();
}

static uint8_t nibble(int c)
{
    if (c >= '0' && c <= '9') return (uint8_t)(c - '0');
    if (c >= 'A' && c <= 'F') return (uint8_t)(c - 'A' + 10);
    if (c >= 'a' && c <= 'f') return (uint8_t)(c - 'a' + 10);
    return 0;
}

// (after v123i) the PC Engine's sync state, captured on 2026-11-22 ("sync state, all fields" line), in file order:
// valid, SOG level 14, SOG mode 1, coast 16/256, pre/post coast 7/3, pulse ignore 2, H protect 0, no coast 0,
// phase SP/ADC 11/16, coast set 1, clamp set 1. Written by the «receta» button («olvidar sync» leaves the
// console with no saved state; the firmware's one comes back only through that button).
// PCE_FACTORY_SYNC (not used since 2026-11-22, kept as reference): {1, 14, 1, 16, 0, 0, 1, 7, 3, 2, 0, 0, 11, 16, 1, 1}

// (after v148u) one bit per console profile (0..18), 0 = no ODV-II. The file is only written once the user flips a console.
static uint32_t odvUseMask = 0;

bool odvUseOn(uint8_t profile)
{
    return profile < 32 && (odvUseMask & (1UL << profile)) != 0;
}

void odvUseToggle()
{
    const uint8_t p = settingsProfile();
    if (p >= 32)
        return;
    odvUseMask ^= (1UL << p);
    File f = LittleFS.open("/odvc.bin", "w");
    if (f) {
        f.write((const uint8_t *)&odvUseMask, sizeof(odvUseMask));
        f.close();
    }
    // (after v148zp) a picture that comes through the ODV-II needs the IF auto offset: it follows the switch, on when the
    // console is marked as using the transcoder and off when it is not, instead of having to be set by hand in Developer
    {
        typedef TV5725<GBS_ADDR> GBS;
        const bool want = odvUseOn(p);
        if ((GBS::IF_AUTO_OFST_EN::read() != 0) != want)
            toggleIfAutoOffset();
    }
    SerialM.print(F("[3x4x-v148u] ODV-II with this console ("));
    SerialM.print(consoleProfileName(p));
    SerialM.println(odvUseOn(p) ? F("): YES, the sync storm rule may write the recipe or the saved state")
                                : F("): NO, the sync storm rule writes nothing"));
    // (after v153) SWITCHING IT ON IMPOSES THE RECIPE, there and then: the saved state of this console if it has one,
    // and the 9/9 recipe if it has none. Before this the switch only marked the console, so the coast stayed at the
    // generic 7/3 and the recipe had to be written by hand afterwards
    if (odvUseOn(p)) {
        if (!syncPresetReapply())
            syncPresetApplyOdvRecipeTest();
        odvRecipeHoldMark();
    }
}

// (after v153) AND IT KEEPS IT WRITTEN. Every two minutes, while the switch of this console is on, the recipe goes in
// again: the saved state if there is one, the 9/9 recipe if there is not. The chip relatches a good deal on its own, and
// between a loss and a mode change the sync drifts away from what was measured without anything being touched
static unsigned long odvRecipeLast = 0;

void odvRecipeHoldMark()
{
    odvRecipeLast = millis();
}

// (after v153) the mode in force, as one number: the preset in the chip, the scale of each output and the button. A change
// in any of them is a change of mode, whatever path made it, so no console and no path has to remember to call anything
static uint32_t odvModeSignature()
{
    return ((uint32_t)rto->presetID << 24) | ((uint32_t)(uopt->integer720 & 0x0f) << 20) |
           ((uint32_t)(uopt->integer1080 & 0x0f) << 16) | ((uint32_t)(rto->integer1080Centered & 0x0f) << 12) |
           ((uint32_t)(uopt->sizeStep & 0x0f) << 8) | (uint32_t)(rto->videoStandardInput & 0xff);
}

void odvRecipeTick()
{
    static uint32_t lastMode = 0;
    static unsigned long modeChangedAt = 0;

    if (!odvUseOn(settingsProfile())) {
        lastMode = odvModeSignature(); // with the switch off the mode is followed anyway, so switching it on does not
        return;                        // count every change made while it was off as one of its own
    }
    if (rto->sourceDisconnected || rto->videoStandardInput == 0 || !rto->boardHasPower)
        return; // with no picture there is nothing to tame, and writing now would only disturb the lock

    // A CHANGE OF MODE REWRITES THE RECIPE. Loading a mode carries the sync registers of its preset, so the recipe has to
    // go in again afterwards; two seconds of margin so it is written on the picture already settled and not in the middle
    // of the relock
    const uint32_t mode = odvModeSignature();
    if (mode != lastMode) {
        lastMode = mode;
        modeChangedAt = millis();
        return;
    }
    const bool afterModeChange = modeChangedAt != 0 && millis() - modeChangedAt >= 2000;
    if (!afterModeChange && millis() - odvRecipeLast < 120000UL)
        return;
    modeChangedAt = 0;
    odvRecipeLast = millis();
    if (!syncPresetReapply())
        syncPresetApplyOdvRecipeTest();
}

void syncPresetsLoad()
{
    memset(slots, 0, sizeof(slots));
    odvUseMask = 0;
    {
        File g = LittleFS.open("/odvc.bin", "r");
        if (g) {
            if (g.size() >= sizeof(odvUseMask))
                g.read((uint8_t *)&odvUseMask, sizeof(odvUseMask));
            g.close();
        }
    }
    File f = LittleFS.open("/syncv1.txt", "r");
    if (!f) {
        return;
    }
    for (uint8_t s = 0; s < SYNC_PRESET_SLOTS; s++) {
        uint8_t raw[SYNC_PRESET_FIELDS];
        memset(raw, 0, sizeof(raw));
        bool complete = true;
        for (uint8_t i = 0; i < SYNC_PRESET_FIELDS; i++) {
            const int hi = f.read();
            const int lo = f.read();
            if (hi < 0 || lo < 0) {
                complete = false;
                break;
            }
            raw[i] = (uint8_t)((nibble(hi) << 4) | nibble(lo));
        }
        if (!complete) {
            break;
        }
        memcpy(&slots[s], raw, sizeof(raw));
        while (true) {
            const int c = f.read();
            if (c < 0 || c == '\n') {
                break;
            }
        }
    }
    f.close();
    for (uint8_t s = 0; s < SYNC_PRESET_SLOTS; s++) {
        if (slots[s].valid) {
            SerialM.print(F("[3x4x-v155l] sync state saved for "));
            SerialM.println(slotName(s));
        }
    }
}

bool syncPresetAvailable()
{
    return slots[activeSlot()].valid != 0;
}

void syncPresetCaptureNow()
{
    const uint8_t s = activeSlot();
    SyncPreset &p = slots[s];
    p.valid = 1;
    p.sogLevel = rto->currentLevelSOG;
    p.sogMode = GBS::SP_SOG_MODE::read();
    const uint16_t cstSt = GBS::SP_H_CST_ST::read();
    const uint16_t cstSp = GBS::SP_H_CST_SP::read();
    p.cstStLo = cstSt & 0xff;
    p.cstStHi = (cstSt >> 8) & 0x0f;
    p.cstSpLo = cstSp & 0xff;
    p.cstSpHi = (cstSp >> 8) & 0x0f;
    p.preCoast = GBS::SP_PRE_COAST::read();
    p.postCoast = GBS::SP_POST_COAST::read();
    p.pulseIgnore = GBS::SP_H_PULSE_IGNOR::read();
    p.hProtect = GBS::SP_H_PROTECT::read();
    p.noCoast = GBS::SP_NO_COAST_REG::read();
    p.phaseSP = rto->phaseSP;
    p.phaseADC = rto->phaseADC;
    p.coastWasSet = rto->coastPositionIsSet ? 1 : 0;
    p.clampWasSet = rto->clampPositionIsSet ? 1 : 0;
    rto->syncPresetActive = true; // v70: from now on the recovery leaves these values alone
    saveToFile();
    SerialM.print(F("[3x4x-v155l] sync state captured for "));
    SerialM.print(slotName(s));
    SerialM.print(F(": SOG level "));
    SerialM.print(p.sogLevel);
    SerialM.print(F(", coast "));
    SerialM.print(cstSt);
    SerialM.print('/');
    SerialM.print(cstSp);
    SerialM.print(F(" set "));
    SerialM.print(p.coastWasSet);
    SerialM.print(F(", pulse ignore "));
    SerialM.print(p.pulseIgnore);
    SerialM.print(F(", phase SP/ADC "));
    SerialM.print(p.phaseSP);
    SerialM.print('/');
    SerialM.print(p.phaseADC);
    SerialM.println(F(". It is written back after every preset load"));
    // (after v123g) every stored field, in file order, so it can be handed over to be built in as the default
    SerialM.print(F("[3x4x-v155l] sync state, all fields: "));
    const uint8_t *b = (const uint8_t *)&p;
    for (uint8_t i = 0; i < SYNC_PRESET_FIELDS; i++) {
        if (i)
            SerialM.print(',');
        SerialM.print(b[i]);
    }
    SerialM.println();
}

static void writeState(uint8_t sogLevel, uint16_t cstSt, uint16_t cstSp, uint8_t preCoast, uint8_t postCoast,
                       uint8_t pulseIgnore, uint8_t hProtect, uint8_t noCoast, bool coastWasSet, bool clampWasSet)
{
    rto->currentLevelSOG = sogLevel;
    setAndUpdateSogLevel(sogLevel);
    GBS::SP_H_CST_ST::write(cstSt);
    GBS::SP_H_CST_SP::write(cstSp);
    GBS::SP_PRE_COAST::write(preCoast);
    GBS::SP_POST_COAST::write(postCoast);
    GBS::SP_H_PULSE_IGNOR::write(pulseIgnore);
    GBS::SP_H_PROTECT::write(hProtect);
    GBS::SP_NO_COAST_REG::write(noCoast);
    // the flags are what keeps the watcher from recomputing the coast / clamp that were captured
    rto->coastPositionIsSet = coastWasSet;
    rto->clampPositionIsSet = clampWasSet;
}

void syncPresetApply(bool quiet)
{
    const uint8_t s = activeSlot();
    const SyncPreset &p = slots[s];
    if (!p.valid) {
        if (!quiet) {
            SerialM.print(F("[3x4x-v155l] no sync state saved for "));
            SerialM.println(slotName(s));
        }
        return;
    }
    const uint16_t cstSt = (uint16_t)p.cstStLo | ((uint16_t)(p.cstStHi & 0x0f) << 8);
    const uint16_t cstSp = (uint16_t)p.cstSpLo | ((uint16_t)(p.cstSpHi & 0x0f) << 8);
    writeState(p.sogLevel, cstSt, cstSp, p.preCoast, p.postCoast, p.pulseIgnore, p.hProtect, p.noCoast,
               p.coastWasSet != 0, p.clampWasSet != 0);
    rto->phaseSP = p.phaseSP;
    rto->phaseADC = p.phaseADC;
    rto->syncPresetActive = true; // (after v148n) before the latch below: a saved sync state keeps its own ADC phase (no console default over it)
    setAndUpdateSogLevel(rto->currentLevelSOG); // re-latches SP / ADPLL with the phase above
    rto->phaseIsSet = true;                     // do not search for a phase over the captured one
    SerialM.print(F("[3x4x-v155l] sync state written for "));
    SerialM.print(slotName(s));
    SerialM.print(F(": SOG level "));
    SerialM.print(p.sogLevel);
    SerialM.print(F(", coast "));
    SerialM.print(cstSt);
    SerialM.print('/');
    SerialM.print(cstSp);
    SerialM.print(F(", pulse ignore "));
    SerialM.println(p.pulseIgnore);
    rto->syncPresetActive = true; // v70: from here on the recovery must leave the pulse ignore and the coast alone
    syncFinishSetup(); // v67: the clamp and the scanlines, which an early lock would otherwise never reach
}

void syncPresetClear()
{
    const uint8_t s = activeSlot();
    memset(&slots[s], 0, sizeof(SyncPreset));
    rto->syncPresetActive = false;
    saveToFile();
    SerialM.print(F("[3x4x-v155l] sync state removed for "));
    SerialM.println(slotName(s));
}

void syncPresetPrintSaved()
{
    const uint8_t s = activeSlot();
    const SyncPreset &p = slots[s];
    SerialM.print(F("[3x4x-v155l] saved sync state for "));
    SerialM.print(slotName(s));
    if (!p.valid) {
        SerialM.println(F(": none"));
        return;
    }
    const uint16_t cstSt = (uint16_t)p.cstStLo | ((uint16_t)(p.cstStHi & 0x0f) << 8);
    const uint16_t cstSp = (uint16_t)p.cstSpLo | ((uint16_t)(p.cstSpHi & 0x0f) << 8);
    SerialM.print(F(": SOG level "));
    SerialM.print(p.sogLevel);
    SerialM.print(F(", SOG mode "));
    SerialM.print(p.sogMode);
    SerialM.print(F(", coast "));
    SerialM.print(cstSt);
    SerialM.print('/');
    SerialM.print(cstSp);
    SerialM.print(F(" set "));
    SerialM.print(p.coastWasSet);
    SerialM.print(F(", pre/post coast "));
    SerialM.print(p.preCoast);
    SerialM.print('/');
    SerialM.print(p.postCoast);
    SerialM.print(F(", pulse ignore "));
    SerialM.print(p.pulseIgnore);
    SerialM.print(F(", protect "));
    SerialM.print(p.hProtect);
    SerialM.print(F(", no coast "));
    SerialM.print(p.noCoast);
    SerialM.print(F(", phase SP/ADC "));
    SerialM.print(p.phaseSP);
    SerialM.print('/');
    SerialM.print(p.phaseADC);
    SerialM.print(F(", clamp set "));
    SerialM.println(p.clampWasSet);
}

// (after v125) THE CAPTURE of 2026-11-23 20:04 with Bonk (60.05 Hz) through the ODV: caught in the ODV's smoothed 240p
// (a cleaner sync), went back to the plain 240p, wrote it there and it held; then captured it again. In file order:
// valid, SOG 14 (mode 1), coast 16/256 fixed, pre/post 7/3, pulse ignore 2, H PROTECT 1, no coast 0, phase SP/ADC 11/16,
// coast set, clamp set. The only difference with the capture of 22-11 for the normal games is H protect (1 there 0).
static const uint8_t PCE262_RECIPE[SYNC_PRESET_FIELDS] = {1, 14, 1, 16, 0, 0, 1, 7, 3, 2, 1, 0, 11, 16, 1, 1};

// (after v140l) which recipe button wrote the sync in force (0 none, 1 ODV, 2 ODV 60 Hz, 3 test), so that the automatic
// reloads (every 2 minutes, after a loss, in a storm of losses) can write the same one again
static uint8_t lastRecipe = 0;

// (after v125) a second recipe button of its own (no switching by the game on screen)
void syncPresetApplyOdvRecipe60()
{
    lastRecipe = 2;
    {
        const uint8_t *b = PCE262_RECIPE;
        writeState(b[1], (uint16_t)b[3] | ((uint16_t)(b[4] & 0x0f) << 8), (uint16_t)b[5] | ((uint16_t)(b[6] & 0x0f) << 8),
                   b[7], b[8], b[9], b[10], b[11], b[14] != 0, b[15] != 0);
        rto->phaseSP = b[12];
        rto->phaseADC = b[13];
        setAndUpdateSogLevel(rto->currentLevelSOG);
        rto->phaseIsSet = true;
        rto->syncPresetActive = true;
        syncFinishSetup();
        SerialM.println(F("[3x4x-v155l] ODV 60 Hz recipe written (the Bonk capture): SOG 14, coast 16/256, pulse ignore 2, H protect 1, phase 11/16"));
    }
}

// (after v126b) TEST, the 60 Hz recipe with the old recipe's pre / post coast (9 / 9 instead of 7 / 3), the
// only vertical setting that differs. the 60 Hz recipe is clean in 1080p but sits one line off in 720p (light
// scanlines); the old one is right in 720p and snows in 1080p. Temporary button, to be removed once settled.
// (after v152) THE COAST OF THE SYNC, 5_38 and 5_39, with its own control. These two are the window in which the chip stops
// looking at the sync, and together with the SOG level they are the pair every scaler uses to tame this kind of source: the
// recipe writes 9 and 9, while the settings other devices publish for the PC Engine use 4 and 4. With these the value is
// found by measuring instead of copied, and «capturar sync» keeps the one that works. 0 to 255
void syncCoastStep(bool post, int8_t dir)
{
    if (post) {
        const int v = (int)GBS::SP_POST_COAST::read() + dir;
        if (v >= 0 && v <= 255) GBS::SP_POST_COAST::write((uint8_t)v);
        SerialM.print(F("[3x4x-v152] post coast 5_39: "));
        SerialM.println(GBS::SP_POST_COAST::read());
    } else {
        const int v = (int)GBS::SP_PRE_COAST::read() + dir;
        if (v >= 0 && v <= 255) GBS::SP_PRE_COAST::write((uint8_t)v);
        SerialM.print(F("[3x4x-v152] pre coast 5_38: "));
        SerialM.println(GBS::SP_PRE_COAST::read());
    }
}

// (after v153o) THE PHASE OF THE SYNC PROCESSOR BY HAND (Developer). The automatic search picks it at every lock and it was
// only seen in the hex of the dump; a failure that comes and goes with it (the strip of garbage on the left of the Saturn
// at 60 Hz) can only be told apart by setting it. Nothing is saved: a new lock or a preset load brings the automatic one back
void syncPhaseStep(int8_t dir)
{
    rto->phaseSP = (uint8_t)((GBS::PA_SP_S::read() + dir) & 0x1f);
    setAndLatchPhaseSP();
    SerialM.print(F("[3x4x-v153] sync phase 5_19: "));
    SerialM.println(GBS::PA_SP_S::read());
}

void syncPhaseReport(char *buf, size_t n)
{
    snprintf(buf, n, " spp=%u", (unsigned)GBS::PA_SP_S::read());
}

void syncCoastReport(char *buf, size_t n)
{
    snprintf(buf, n, " cpr=%u cpo=%u", (unsigned)GBS::SP_PRE_COAST::read(), (unsigned)GBS::SP_POST_COAST::read());
}

void syncPresetApplyOdvRecipeTest()
{
    lastRecipe = 3;
    const uint8_t *b = PCE262_RECIPE;
    writeState(b[1], (uint16_t)b[3] | ((uint16_t)(b[4] & 0x0f) << 8), (uint16_t)b[5] | ((uint16_t)(b[6] & 0x0f) << 8),
               9, 9, 51, b[10], b[11], b[14] != 0, b[15] != 0); // (after v154k) TEST pulse ignore 51 (the 60 Hz capture has 2): see CLAUDE.md
    rto->phaseSP = b[12];
    rto->phaseADC = b[13];
    setAndUpdateSogLevel(rto->currentLevelSOG);
    rto->phaseIsSet = true;
    rto->syncPresetActive = true;
    syncFinishSetup();
    SerialM.println(F("[3x4x-v155l] TEST recipe written: the 60 Hz one with pre/post coast 9/9 and pulse ignore 51 (SOG 14, coast 16/256, H protect 1, phase 11/16)"));
}

void syncPresetApplyOdvRecipe()
{
    lastRecipe = 1;
    // (after v123k) of 2026-11-22: back to the v64 recipe; with the capture of today (PCE_FACTORY_SYNC
    // above, kept for reference) the PC Engine found its place much harder.
    // The state measured on v64 with the PC Engine through the ODV, in the one attempt that came out perfect:
    // SOG level 14, coast 16 / 256 left unfixed (the values of the recovery path), pulse ignore 51, clamp fixed.
    // It is not a promise: the picture also depends on what the chip latched at that moment, but it starts where it worked.
    // v69: the clamp is NOT claimed as already placed any more (that is what left the picture with a colour cast), and the
    // setup is finished afterwards, as loading a saved state does.
    writeState(14, 16, 256, 9, 9, 51, GBS::SP_H_PROTECT::read(), GBS::SP_NO_COAST_REG::read(), false, false);
    rto->syncPresetActive = true;
    syncFinishSetup();
    SerialM.println(F("[3x4x-v155l] ODV recipe written: SOG level 14, coast 16/256 unfixed, pulse ignore 51. Capture it if the picture comes out right"));
}

// (after v140l) THE SYNC IN FORCE, WRITTEN AGAIN. The profile's saved state first; if there is none, the recipe button that
// was pressed (the recipes are the same for every GBS). Returns false when there is nothing to write.
bool syncPresetInUse()
{
    return rto->syncPresetActive && (syncPresetAvailable() || lastRecipe != 0);
}

// (after v154e) ONLY THE COAST OF THE SYNC IN FORCE, written again. A change of ADC clock moves the coast window to the one the
// chip computes for that clock (5_4F: 1655 instead of 256), and with the ODV the false pulses then get in: the corrupt line
// across the picture that stayed until the recipe written two seconds after a change of mode put 16 / 256 back. The mode puts
// it back itself, right after the placement. It writes only the four coast registers: the rest of the state is not touched
// and nothing here disturbs the lock. Does nothing when there is no saved state or recipe in force
void syncCoastHold()
{
    if (!syncPresetInUse())
        return;
    uint16_t cstSt = 16, cstSp = 256;
    uint8_t pre = 9, post = 9;
    if (syncPresetAvailable()) {
        const SyncPreset &p = slots[activeSlot()];
        cstSt = (uint16_t)p.cstStLo | ((uint16_t)(p.cstStHi & 0x0f) << 8);
        cstSp = (uint16_t)p.cstSpLo | ((uint16_t)(p.cstSpHi & 0x0f) << 8);
        pre = p.preCoast;
        post = p.postCoast;
    } else if (lastRecipe == 2) {
        const uint8_t *b = PCE262_RECIPE;
        cstSt = (uint16_t)b[3] | ((uint16_t)(b[4] & 0x0f) << 8);
        cstSp = (uint16_t)b[5] | ((uint16_t)(b[6] & 0x0f) << 8);
        pre = b[7];
        post = b[8];
    } else if (lastRecipe == 0) {
        return;
    }
    GBS::SP_H_CST_ST::write(cstSt);
    GBS::SP_H_CST_SP::write(cstSp);
    GBS::SP_PRE_COAST::write(pre);
    GBS::SP_POST_COAST::write(post);
}

bool syncPresetReapply()
{
    if (syncPresetAvailable()) {
        syncPresetApply(true);
        return true;
    }
    if (!rto->syncPresetActive)
        return false;
    switch (lastRecipe) {
        case 1: syncPresetApplyOdvRecipe(); return true;
        case 2: syncPresetApplyOdvRecipe60(); return true;
        case 3: syncPresetApplyOdvRecipeTest(); return true;
        default: return false;
    }
}
