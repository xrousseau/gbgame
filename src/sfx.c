// Sound: channel 1 = jump/flag blips, channel 2 = engine hum, channel 4 = noise (crash/smash).
#include <gb/gb.h>
#include "sfx.h"

void sfx_init(void) {
    NR52_REG = 0x80;   // sound on
    NR50_REG = 0x77;   // max master volume
    NR51_REG = 0xFF;   // every channel to both speakers
}

void sfx_warning(uint8_t high) {
    NR10_REG = 0;
    NR11_REG = 0x80;
    NR12_REG = 0x91;
    NR13_REG = high ? 0x90 : 0x40;
    NR14_REG = 0x87;
}

void sfx_pulse(void) {
    NR41_REG = 0;
    NR42_REG = 0x92;
    NR43_REG = 0x26;
    NR44_REG = 0x80;
}

void sfx_jump(void) {
    NR10_REG = 0x15;   // sweep pitch up
    NR11_REG = 0x80;   // 50% duty
    NR12_REG = 0xA2;   // volume 10, fade
    NR13_REG = 0x00;
    NR14_REG = 0x85;   // trigger
}

void sfx_flag(void) {
    NR10_REG = 0x14;
    NR11_REG = 0x40;
    NR12_REG = 0xC3;
    NR13_REG = 0x80;
    NR14_REG = 0x87;
}

void sfx_crash(void) {
    NR41_REG = 0x00;
    NR42_REG = 0xF5;   // loud, slow fade
    NR43_REG = 0x63;   // rumbly noise
    NR44_REG = 0x80;
}

void sfx_smash(void) {
    NR41_REG = 0x00;
    NR42_REG = 0xC2;   // short crunch
    NR43_REG = 0x45;
    NR44_REG = 0x80;
}

void sfx_engine_on(void) {
    NR21_REG = 0x00;   // 12.5% duty: buzzy
    NR22_REG = 0x30;   // quiet, constant volume
    NR23_REG = 0x00;
    NR24_REG = 0x85;   // trigger, no length limit
}

void sfx_engine_off(void) {
    NR22_REG = 0x00;   // DAC off silences the channel
    NR24_REG = 0x80;
}

// Pitch follows speed (speed is in 1/16 px per frame). strain 1-2 = climbing: the
// note drops, turns rougher and chugs as the weak engine labours.
void sfx_engine(uint8_t speed, uint8_t strain, uint8_t frame) {
    uint16_t f = 1200 + (uint16_t)speed * 8;
    if (strain) {
        NR21_REG = 0x40;                               // 25% duty: harsher
        f -= (uint16_t)strain * 60;                    // deeper
        if (frame & (strain == 2 ? 4 : 8)) f -= 40;    // chug, faster when steeper
    } else {
        NR21_REG = 0x00;                               // 12.5% duty: light buzz
    }
    NR23_REG = (uint8_t)f;
    NR24_REG = (uint8_t)(f >> 8) & 0x07;
}
