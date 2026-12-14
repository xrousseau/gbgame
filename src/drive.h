// PAL C64 driving model. One tick is one raster frame. The drive unit
// is a C64 pixel (half a Game Boy pixel). High nibble = ticks per unit.
#ifndef DRIVER_H
#define DRIVER_H
#include <stdint.h>

typedef struct {
    uint8_t forward, backward, delay, countdown, increment;
    uint8_t reverse, slope_phase, rollback, air, fire_lock;
} Drive;

static const uint8_t jump_height[] = {
    0,1,1,2,2,2,3,4,5,7,9,10,11,12,13,14,15,16,17,17,18,18,19,19,20,
    20,21,21,21,22,22,22,23,23,23,24,24,24,24,24,24,23,23,23,22,22,
    21,21,20,20,20,19,19,18,18,17,17,16,15,14,13,12,11,10,9,7,5,4,
    3,2,2,2,1,1,0
};

static void reset_drive(Drive *d) {
    d->forward = d->delay = 160;
    d->backward = 192;
    d->countdown = 10;
    d->increment = d->reverse = d->slope_phase = d->rollback = 0;
    d->air = d->fire_lock = 0;
}

// Update after each unit of travel, not on every video frame.
// Up and Down build resistance in the opposite direction before
// changing gear. Neutral on flat ground preserves the current period.
static void change_speed(Drive *d, int8_t gas, int8_t slope) {
    uint8_t delta = d->increment * 2;
    uint8_t crossed = 0;
    uint8_t *period;
    // Low gear for uphill restarts. Brake a backward roll before engaging
    // forward drive, then build speed to half pace. Faster climbs retain
    // the PAL response. Larger periods mean slower travel.
    if (slope > 0 && gas > 0 && (d->reverse || d->forward >= 32)) {
        if (d->reverse && d->backward < 112) {
            d->backward += delta;
            d->delay = d->backward;
        } else {
            if (d->reverse || d->forward > 96) d->forward = 96;
            else if (d->forward > 32) {
                d->forward -= d->increment;
                if (d->forward < 32) d->forward = 32;
            }
            d->reverse = d->rollback = 0;
            d->backward = 176;
            d->delay = d->forward;
        }
        goto set_countdown;
    }
    if (gas) {
        uint8_t *against = gas > 0 ? &d->backward : &d->forward;
        uint8_t *with = gas > 0 ? &d->forward : &d->backward;
        if (*against < 176) {
            *against += delta;
            crossed = *against >= 176;
        }
        if (*against >= 176 && *with >= 18) *with -= delta;
        if (!slope) {
            d->reverse = gas > 0 ? d->backward < 176 : d->forward >= 176;
            d->delay = d->reverse ? d->backward : d->forward;
        }
    }
    if (slope) {
        d->slope_phase = (d->slope_phase + 1) & 15;
        if (!d->slope_phase) delta += d->increment;
        period = d->reverse ? &d->backward : &d->forward;
        if ((slope > 0) != d->reverse) {
            *period += delta;
            if (*period >= 112) {
                if (d->rollback) d->rollback--;
                else {
                    d->reverse ^= 1;
                    d->forward = d->backward = 176;
                    if (!crossed) d->rollback = 1;
                }
            }
        } else if (*period >= 32) *period -= delta;
        d->delay = *period;
    }
set_countdown:
    if (d->delay < 16) d->delay = 18;
    d->countdown = d->delay >> 4;
    d->increment = d->countdown * 2;
}

static int8_t drive_tick(Drive *d, int8_t gas, int8_t slope, uint8_t fire) {
    int8_t motion = 0;
    if (!--d->countdown) {
        motion = d->reverse ? -1 : 1;
        change_speed(d, gas, slope);
    }
    if (d->air) {
        if (d->air == sizeof(jump_height)) {
            d->air = 0;
            d->fire_lock = 1;
        } else d->air++;
    } else if (!d->reverse) {
        if (!fire) d->fire_lock = 0;
        else if (!d->fire_lock) d->air = 1;
    }
    return motion;
}
#endif
