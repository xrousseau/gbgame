// CH1 shares harmony and effects. CH2 engine, CH3 melody, CH4 impacts.
#include <gb/gb.h>
#include "sfx.h"

// Pitch pairs from the supplied PAL tape, converted from SID words to
// DMG pulse and wave periods. Steps 16-31 repeat the opening bars.
typedef struct { uint16_t pulse, wave; } Chord;
static const Chord theme[] = {
    {1658,1788}, {1658,1788}, {1739,1853}, {1007,1893},
    {1829,1918}, {1816,1902}, {1788,1893}, {1739,1853},
    {1658,1788}, {1658,1788}, {1720,1842}, {1739,1853},
    {1658,1788}, {1658,1788}, {1720,1842}, {1739,1853},
    {1701,1816}, {1701,1816}, {1772,1874}, {1816,1910},
    {1853,1932}, {1701,1816}, {1842,1918}, {1803,1902},
    {1816,1910}, {1756,1864}, {1772,1874}, {1701,1816},
    {1658,1788}, {1658,1788}, {1701,1816}, {1701,1816},
    {1720,1829}, {1720,1829}, {1720,1829}, {1720,1829},
    {1739,1842}, {1739,1842}, {1739,1842}, {1739,1842},
    {1756,1853}, {1756,1853}, {1756,1853}, {1756,1853},
    {1788,1874}, {1788,1874}, {1788,1874}, {1788,1874}
};
static const uint8_t triangle[] = {
    0x01,0x23,0x45,0x67,0x89,0xab,0xcd,0xef,
    0xfe,0xdc,0xba,0x98,0x76,0x54,0x32,0x10
};
static uint8_t step, ticks, interval, muted, select_down, effect_ticks;
static uint8_t chiming;

static void chime_note(uint8_t pitch, uint8_t envelope) {
    NR10_REG = 0;
    NR11_REG = 0x40;
    NR12_REG = envelope;
    NR13_REG = pitch;
    NR14_REG = 0x87;
}

// Let the last note ring while the melody and engine keep playing.
void sfx_tick(void) {
    if (!effect_ticks) return;
    if (!--effect_ticks) {
        NR12_REG = 0;
        chiming = 0;
    } else if (chiming) {
        if (effect_ticks == 18) chime_note(0xac, 0x91); // G6
        if (effect_ticks == 14) chime_note(0xc1, 0xa2); // C7
    }
}

void music_stop(void) {
    NR32_REG = 0;
    if (!effect_ticks) NR12_REG = 0;
}

void music_start(uint8_t title) {
    interval = title ? 5 : 10;
    step = ticks = effect_ticks = chiming = 0;
    music_stop();
}

// Called at PAL speed. Keep the wave oscillator running between notes
// to avoid retriggering active wave RAM on original Game Boy hardware.
void music_tick(uint8_t keys) {
    const Chord *note;
    sfx_tick();
    if ((keys & J_SELECT) && !select_down) {
        muted ^= 1;
        music_stop();
    }
    select_down = keys & J_SELECT;
    if (muted) return;
    if (!ticks) {
        note = &theme[step < 16 ? step : step - 16];
        step = (step + 1) & 63;
        NR33_REG = (uint8_t)note->wave;
        NR34_REG = note->wave >> 8;
        NR32_REG = 0x40;
        if (!effect_ticks) {
            NR10_REG = 0;
            NR11_REG = 0x80;
            NR12_REG = 0x23;
            NR13_REG = (uint8_t)note->pulse;
            NR14_REG = 0x80 | (note->pulse >> 8);
        }
    } else if (ticks == (interval == 5 ? 3 : 5)) music_stop();
    if (++ticks == interval) ticks = 0;
}

void sfx_init(void) {
    uint8_t i;
    NR52_REG = 0x80;   // sound on
    NR50_REG = 0x77;   // max master volume
    NR51_REG = 0xFF;   // every channel to both speakers
    NR30_REG = 0;
    for (i = 0; i < 16; i++) AUD3WAVE[i] = triangle[i];
    NR32_REG = 0;
    NR30_REG = 0x80;
    NR34_REG = 0x80;
}

void sfx_warning(uint8_t high) {
    chiming = 0;
    effect_ticks = 8;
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
    chiming = 0;
    effect_ticks = 16;
    NR10_REG = 0x15;   // sweep pitch up
    NR11_REG = 0x80;   // 50% duty
    NR12_REG = 0xA2;   // volume 10, fade
    NR13_REG = 0x00;
    NR14_REG = 0x85;   // trigger

    // Air rush under the rising tone. The hardware fades it in ~0.22 s.
    NR41_REG = 0;
    NR42_REG = 0x72;
    NR43_REG = 0x32;   // 15-bit noise at 16 kHz
    NR44_REG = 0xC0;   // stop the channel after 0.25 s
}

void sfx_round(void) {
    static const uint8_t cue[] = {0x05, 0x59, 0x83};
    for (uint8_t i = 0; i < 3; i++) {
        chime_note(cue[i], i == 2 ? 0x83 : 0x71);
        for (uint8_t j = 0; j < 8; j++) vsync();
    }
}

void sfx_flag(void) {
    chiming = 1;
    effect_ticks = 22;
    chime_note(0x9d, 0x81); // E6
}

// After the pickup chime, use the remaining 98 stage-clear frames.
// Pulse answers the chime over a soft triangle accompaniment.
void sfx_victory(void) {
    static const struct {
        uint8_t pitch, frames;
        uint16_t bass;
    } notes[] = {
        {0x59,  8, 1798}, // G5 / C4
        {0x83,  8, 1849}, // C6 / E4
        {0x9d,  8, 1881}, // E6 / G4
        {0xac, 16, 1923}, // G6 / C5
        {0xb6, 12, 1860}, // A6 / F4
        {0xac,  8, 1881}, // G6 / G4
        {0xc1, 38, 1923}  // C7 / C5
    };
    uint8_t i, left;
    for (i = 0; i < sizeof(notes) / sizeof(notes[0]); i++) {
        left = notes[i].frames;
        chime_note(notes[i].pitch, left > 16 ? 0x93 : 0x82);
        NR33_REG = (uint8_t)notes[i].bass;
        NR34_REG = notes[i].bass >> 8;
        NR32_REG = 0x40;
        while (left) {
            vsync();
            if (--left == 6) NR32_REG = 0x60;
            if (left == 2) NR32_REG = 0;
        }
    }
    NR12_REG = 0;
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
    NR22_REG = 0x20;   // leave room for the melody
    NR23_REG = 0x00;
    NR24_REG = 0x85;   // trigger, no length limit
}

void sfx_engine_off(void) {
    music_stop();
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
