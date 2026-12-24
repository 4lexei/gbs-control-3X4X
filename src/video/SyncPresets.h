#ifndef SYNC_PRESETS_H
#define SYNC_PRESETS_H

#include <Arduino.h>
#include "../core/State.h"

// v66: one sync state per console profile. On a source whose sync is only just good enough (a PC Engine through
// an ODV composite-to-component transcoder) the picture only locks in a particular state, which the watcher reaches by
// chance while it recovers: a SOG slicing level it walked up to, the coast of the recovery path left unfixed, a halved
// pulse-ignore. Finding it again was a lottery of manual retries, so it can now be captured the moment it looks right and
// written back with one press (and after every preset load).
// Same slot numbering as the colour presets: the active console profile (1 = Mega Drive, 2 = SNES / NES, 3 = PC Engine).
// (after v107v) 18, one per console profile (see COLOR_PRESET_SLOTS)
#define SYNC_PRESET_SLOTS 19 // (after v108e) 18 = «Otras»

// Called once at boot, after LittleFS is up.
void syncPresetsLoad();
// Capture the current sync state into the slot of the active console profile and save it.
void syncPresetCaptureNow();
// Write the slot of the active console profile to the chip and stop the watcher there (does nothing when the slot is empty).
void syncPresetApply(bool quiet);
// Forget the slot of the active console profile.
void syncPresetClear();
// True when the active console profile has a sync state saved.
bool syncPresetAvailable();
// Write the known-good PC Engine state (measured on v64) without having to win the lottery first.
void syncPresetApplyOdvRecipe();
bool syncPresetInUse();   // (after v140l) a saved state or a recipe in force
bool syncPresetReapply(); // (after v140l) writes it again; false when there is nothing
void syncCoastHold();     // (after v154e) only the coast of the sync in force, written again (after a change of ADC clock moved it)
// (after v125) the Bonk capture, for the PC Engine's 60.05 Hz games (web code 90)
void syncPresetApplyOdvRecipe60();
// (after v126b) temporary test: the 60 Hz recipe with pre / post coast 9 / 9 (web code 92)
void syncPresetApplyOdvRecipeTest();
void syncPhaseStep(int8_t dir); // (after v153o) the phase of the sync processor, 5_19, one step at a time
void syncPhaseReport(char *buf, size_t n);
void syncCoastStep(bool post, int8_t dir); // (after v152) the coast of the sync, 5_38 / 5_39
void syncCoastReport(char *buf, size_t n);
// (after v148u) «¿Usas un ODV-II con esta consola?», per console profile, off for all of them from the factory. It is the
// only thing that lets the sync-storm rule write a recipe or the saved state (SyncWatcher.cpp). Kept in /odvc.bin.
bool odvUseOn(uint8_t profile);
void odvUseToggle(); // flips it for the profile in use (settingsProfile())
// (after v153) with the switch on, the recipe is imposed and kept: written when it is switched on, after every change of
// mode and again every two minutes, the saved state of the console if it has one and the 9/9 recipe if it has none
void odvRecipeTick();
void odvRecipeHoldMark(); // restarts the two minutes (called after writing the recipe from anywhere else)
// v68: print the saved state of the active profile, so it can be copied somewhere outside the board.
void syncPresetPrintSaved();

#endif // SYNC_PRESETS_H
