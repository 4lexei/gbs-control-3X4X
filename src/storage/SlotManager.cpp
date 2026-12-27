#include "SlotManager.h"
#include "../core/Globals.h"
#include "../web/SerialMirror.h"
#include "PreferencesManager.h"
#include "../gbs/GBSRegister.h"
#include "../video/Scanlines.h"
#include "../video/framesync.h"
#include "../../presets/ntsc_240p.h"
#include "../../presets/pal_240p.h"
#include "../gbs/tv5725.h"
#include <LittleFS.h>
#include <string.h>

void StrClear(char *str, uint16_t length)
{
    for (int i = 0; i < length; i++) {
        str[i] = 0;
    }
}

const uint8_t *loadPresetFromLittleFS(byte forVideoMode)
{
    // (after v156d) 432 bytes taken the first time a personal preset is loaded, not from the start: the caller reads them after the return
    static uint8_t *preset = nullptr;
    String s = "";
    Ascii8 slot = 0;
    File f;

    prefsFlush(); // (after v123j) the slot chosen may still be waiting for its 30 s
    f = LittleFS.open("/preferencesv2.txt", "r");
    if (f) {
        SerialM.println(F("preferencesv2.txt opened"));
        uint8_t result[3];
        result[0] = f.read(); // todo: move file cursor manually
        result[1] = f.read();
        result[2] = f.read();

        f.close();
        slot = result[2];
    } else {
        // file not found, we don't know what preset to load
        SerialM.println(F("please select a preset slot first!")); // say "slot" here to make people save usersettings
        if (forVideoMode == 2 || forVideoMode == 4)
            return pal_240p;
        else
            return ntsc_240p;
    }

    SerialM.print(F("loading from preset slot "));
    SerialM.print((char)slot);
    SerialM.print(F(": "));

    if (forVideoMode == 1) {
        f = LittleFS.open(String(F("/preset_ntsc.")) + String((char)slot), "r");
    } else if (forVideoMode == 2) {
        f = LittleFS.open(String(F("/preset_pal.")) + String((char)slot), "r");
    } else if (forVideoMode == 3) {
        f = LittleFS.open(String(F("/preset_ntsc_480p.")) + String((char)slot), "r");
    } else if (forVideoMode == 4) {
        f = LittleFS.open(String(F("/preset_pal_576p.")) + String((char)slot), "r");
    } else if (forVideoMode == 5) {
        f = LittleFS.open(String(F("/preset_ntsc_720p.")) + String((char)slot), "r");
    } else if (forVideoMode == 6) {
        f = LittleFS.open(String(F("/preset_ntsc_1080p.")) + String((char)slot), "r");
    } else if (forVideoMode == 8) {
        f = LittleFS.open(String(F("/preset_medium_res.")) + String((char)slot), "r");
    } else if (forVideoMode == 14) {
        f = LittleFS.open(String(F("/preset_vga_upscale.")) + String((char)slot), "r");
    } else if (forVideoMode == 0) {
        f = LittleFS.open(String(F("/preset_unknown.")) + String((char)slot), "r");
    }

    if (!f) {
        SerialM.println(F("no preset file for this slot and source"));
        if (forVideoMode == 2 || forVideoMode == 4)
            return pal_240p;
        else
            return ntsc_240p;
    } else {
        SerialM.println(f.name());
        s = f.readStringUntil('}');
        f.close();
    }

    if (preset == nullptr)
        preset = (uint8_t *)calloc(432, 1);
    if (preset == nullptr) {
        SerialM.println(F("no memory for the preset"));
        return (forVideoMode == 2 || forVideoMode == 4) ? pal_240p : ntsc_240p;
    }

    char *tmp;
    uint16_t i = 0;
    tmp = strtok(&s[0], ",");
    while (tmp && i < 432) { // a damaged file must not write past the end
        preset[i++] = (uint8_t)atoi(tmp);
        tmp = strtok(NULL, ",");
        yield(); // wifi stack
    }

    return preset;
}

void savePresetToLittleFS()
{
    typedef TV5725<GBS_ADDR> GBS;
    uint8_t readout = 0;
    File f;
    Ascii8 slot = 0;

    // first figure out if the user has set a preferenced slot
    prefsFlush(); // (after v123j) the slot chosen may still be waiting for its 30 s
    f = LittleFS.open("/preferencesv2.txt", "r");
    if (f) {
        uint8_t result[3];
        result[0] = f.read(); // todo: move file cursor manually
        result[1] = f.read();
        result[2] = f.read();

        f.close();
        slot = result[2]; // got the slot to save to now
    } else {
        // file not found, we don't know where to save this preset
        SerialM.println(F("please select a preset slot first!"));
        return;
    }

    SerialM.print(F("saving to preset slot "));
    SerialM.println(String((char)slot));

    if (rto->videoStandardInput == 1) {
        f = LittleFS.open(String(F("/preset_ntsc.")) + String((char)slot), "w");
    } else if (rto->videoStandardInput == 2) {
        f = LittleFS.open(String(F("/preset_pal.")) + String((char)slot), "w");
    } else if (rto->videoStandardInput == 3) {
        f = LittleFS.open(String(F("/preset_ntsc_480p.")) + String((char)slot), "w");
    } else if (rto->videoStandardInput == 4) {
        f = LittleFS.open(String(F("/preset_pal_576p.")) + String((char)slot), "w");
    } else if (rto->videoStandardInput == 5) {
        f = LittleFS.open(String(F("/preset_ntsc_720p.")) + String((char)slot), "w");
    } else if (rto->videoStandardInput == 6) {
        f = LittleFS.open(String(F("/preset_ntsc_1080p.")) + String((char)slot), "w");
    } else if (rto->videoStandardInput == 8) {
        f = LittleFS.open(String(F("/preset_medium_res.")) + String((char)slot), "w");
    } else if (rto->videoStandardInput == 14) {
        f = LittleFS.open(String(F("/preset_vga_upscale.")) + String((char)slot), "w");
    } else if (rto->videoStandardInput == 0) {
        f = LittleFS.open(String(F("/preset_unknown.")) + String((char)slot), "w");
    }

    if (!f) {
        SerialM.println(F("open save file failed!"));
    } else {
        SerialM.println(F("open save file ok"));

        GBS::GBS_PRESET_CUSTOM::write(1); // use one reserved bit to mark this as a custom preset
        // don't store scanlines
        if (GBS::GBS_OPTION_SCANLINES_ENABLED::read() == 1) {
            disableScanlines();
        }

        if (!rto->extClockGenDetected) {
            if (uopt->enableFrameTimeLock && FrameSync::getSyncLastCorrection() != 0) {
                FrameSync::reset(uopt->frameTimeLockMethod);
            }
        }

        for (int i = 0; i <= 5; i++) {
            writeOneByte(0xF0, i);
            switch (i) {
                case 0:
                    for (int x = 0x40; x <= 0x5F; x++) {
                        readFromRegister(x, 1, &readout);
                        f.print(readout);
                        f.println(",");
                    }
                    for (int x = 0x90; x <= 0x9F; x++) {
                        readFromRegister(x, 1, &readout);
                        f.print(readout);
                        f.println(",");
                    }
                    break;
                case 1:
                    for (int x = 0x0; x <= 0x2F; x++) {
                        readFromRegister(x, 1, &readout);
                        f.print(readout);
                        f.println(",");
                    }
                    break;
                case 2:
                    // not needed anymore
                    break;
                case 3:
                    for (int x = 0x0; x <= 0x7F; x++) {
                        readFromRegister(x, 1, &readout);
                        f.print(readout);
                        f.println(",");
                    }
                    break;
                case 4:
                    for (int x = 0x0; x <= 0x5F; x++) {
                        readFromRegister(x, 1, &readout);
                        f.print(readout);
                        f.println(",");
                    }
                    break;
                case 5:
                    for (int x = 0x0; x <= 0x6F; x++) {
                        readFromRegister(x, 1, &readout);
                        f.print(readout);
                        f.println(",");
                    }
                    break;
            }
        }
        f.println("};");
        SerialM.print(F("preset saved as: "));
        SerialM.println(f.name());
        f.close();
    }
}

