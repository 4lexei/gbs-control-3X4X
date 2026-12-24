#include "GBSRegister.h"
#include "../core/Globals.h"
#include "../web/SerialMirror.h"
#include "tv5725.h"

// Global variable for current segment
uint8_t lastSegment = 0xFF; // GBS segment for direct access

void writeOneByte(uint8_t slaveRegister, uint8_t value)
{
    writeBytes(slaveRegister, &value, 1);
}

void writeBytes(uint8_t slaveRegister, uint8_t *values, uint8_t numValues)
{
    typedef TV5725<GBS_ADDR> GBS;
    if (slaveRegister == 0xF0 && numValues == 1) {
        lastSegment = *values;
    } else
        GBS::write(lastSegment, slaveRegister, values, numValues);
}

void readFromRegister(uint8_t reg, int bytesToRead, uint8_t *output)
{
    typedef TV5725<GBS_ADDR> GBS;
    return GBS::read(lastSegment, reg, output, bytesToRead);
}

void printReg(uint8_t seg, uint8_t reg)
{
    uint8_t readout;
    readFromRegister(reg, 1, &readout);
    // didn't think this HEX trick would work, but it does! (?)
    SerialM.print(F("0x"));
    SerialM.print(readout, HEX);
    SerialM.print(F(", // s"));
    SerialM.print(seg);
    SerialM.print(F("_"));
    SerialM.println(reg, HEX);
}

// (after v148s) the video registers of the chip as they are now, 16 a line ("s3_10: xx xx ..."), for the diagnostics of the web:
// two modes can be compared register by register (segment 1 = input / ADC decimation, 3 = VDS output, 4 = memory, 5 = ADC / sync)
void printRegisterBlock()
{
    // (after v150d) segment 2 as well, the whole deinterlacer: the tests on Bob and on the motion adaptive mode were being
    // made without being able to see its registers, which are the ones that decide the flicker and where the scanlines land
    // (after v154i) segment 4 as well, the memory controller (SDRAM, write and read FIFOs): two dumps of the same mode, one clean and one
    // with a line, came out identical in every other segment, and the paths that rewrite the FIFOs (the deinterlacer on / off) were not visible
    static const uint8_t segs[5] = {1, 2, 3, 4, 5};
    static const uint8_t ends[5] = {0x2F, 0x3F, 0x7F, 0x5F, 0x6F};
    for (uint8_t k = 0; k < 5; k++) {
        writeOneByte(0xF0, segs[k]);
        for (uint16_t base = 0; base <= ends[k]; base += 16) {
            SerialM.print(F("s"));
            SerialM.print(segs[k]);
            SerialM.print(F("_"));
            if (base < 0x10)
                SerialM.print(F("0"));
            SerialM.print(base, HEX);
            SerialM.print(F(":"));
            for (uint16_t x = base; x < base + 16 && x <= ends[k]; x++) {
                uint8_t readout;
                readFromRegister((uint8_t)x, 1, &readout);
                SerialM.print(F(" "));
                if (readout < 0x10)
                    SerialM.print(F("0"));
                SerialM.print(readout, HEX);
            }
            SerialM.println(F(""));
        }
    }
    writeOneByte(0xF0, 0);
    SerialM.println(F("REGS END"));
}

// dumps the current chip configuration in a format that's ready to use as new preset :)
void dumpRegisters(byte segment)
{
    if (segment > 5)
        return;
    writeOneByte(0xF0, segment);

    switch (segment) {
        case 0:
            for (int x = 0x40; x <= 0x5F; x++) {
                printReg(0, x);
            }
            for (int x = 0x90; x <= 0x9F; x++) {
                printReg(0, x);
            }
            break;
        case 1:
            for (int x = 0x0; x <= 0x2F; x++) {
                printReg(1, x);
            }
            break;
        case 2:
            for (int x = 0x0; x <= 0x3F; x++) {
                printReg(2, x);
            }
            break;
        case 3:
            for (int x = 0x0; x <= 0x7F; x++) {
                printReg(3, x);
            }
            break;
        case 4:
            for (int x = 0x0; x <= 0x5F; x++) {
                printReg(4, x);
            }
            break;
        case 5:
            for (int x = 0x0; x <= 0x6F; x++) {
                printReg(5, x);
            }
            break;
    }
}
