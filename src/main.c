// HOP RACER - a top-down jump-and-smash racer for the original Game Boy.
//
// The road scrolls upward forever. It winds, splits around grass islands, climbs and
// drops over hills and has water gaps you must jump. The car follows its lane on its
// own; Up/Down set the throttle, hills slow you down or speed you up. Jump (A) onto
// other cars to smash them. Hill jumps follow the lane. On flat roads you can
// jump straight across a bend to a road beyond it (land on grass and you crash).
// Touching a car on the ground or landing in water costs a life.
// Collect ten different flags to clear a stage; each stage gets busier.
//
// Coordinates: "world y" (wy) grows upward, in pixels. `cam` is the world y of the
// bottom screen line, so a point at world y `wy` appears at screen y 143 - (wy - cam).
// World row w (8 px tall) is stored in rows[w & 31] and drawn to VRAM row (17 - w) & 31.
#include <gb/gb.h>
#include <stdint.h>
#include <rand.h>
#include "gfx.h"
#include "sfx.h"
#include "drive.h"

#define PLAYER_SY       104                 // player's fixed screen y (center)
#define PLAYER_DY       (143 - PLAYER_SY)   // player world y = cam + PLAYER_DY
// PAL C64 ~50.125 Hz, DMG ~59.728 Hz. Keep the fractional frame.
#define PAL_RATE 5012u
#define DMG_RATE 5973u
#define CRASH_FRAMES    60
#define INVULN_FRAMES   120
#define FLAGS_PER_STAGE 10
#define BONUS_SECONDS   90
#define FLAG_RETENTION  64  // keep nearby missed flags available in reverse
#define MAX_ENEMIES     4
#define MAX_FLAGS       2
#define START_LIVES     3

// OAM slots
#define OAM_PLAYER 0   // 4
#define OAM_SHADOW 4   // 2
#define OAM_PULSE  6
#define OAM_ALERT  7
#define OAM_ENEMY  8   // 4 per enemy
#define OAM_FLAG   24  // 2 per flag

#define ABS16(v) ((v) < 0 ? -(v) : (v))

typedef struct { uint8_t code[4]; int8_t slope; uint8_t water; uint16_t art; } Strip;
#include "course.h"

typedef struct {
    uint8_t p[4], count, water;
    uint16_t art;
    int8_t d[4], slope;
} Row;
typedef struct { uint8_t active, x, lane, boom; uint16_t wy; int8_t sub, vel; } Enemy;
typedef struct { uint8_t active, x, id, carrier; uint16_t wy; } Flag;

static Row rows[32];
static Enemy enemies[MAX_ENEMIES];
static Flag flags[MAX_FLAGS];

// scrolling + road generator
static uint16_t cam, backtrack, lap_rows, lap_row;
static uint8_t cam_frac, dist_acc, route_id;
static volatile uint8_t racing;

// player + game
static uint8_t px, p_lane, crash_t, invuln_t;
static Drive drive;
static uint16_t pal_phase, last_frame;
static int8_t speed, jump_dir, last_slope;
static uint8_t lives, stage, flags_got;
static uint16_t score, hiscore, clock_tick;
static uint8_t collected[FLAGS_PER_STAGE], next_flag, seconds_left;
static uint8_t enemy_timer, flag_timer, frame, hud_dirty;

static uint8_t tbuf[20];

#define WARN_TIME 42
static uint8_t trail[32]; // last lane ridden through each cached road strip
static uint8_t pursuer, chase_timer, rear_gap, shots_left, warn_t;
static uint8_t pulse_t, pulse_speed, pulse_lane;
static uint16_t pulse_y;
static uint8_t pulse_passed;
static uint8_t hill_jump;
static uint8_t flash_id, flash_time;
static uint16_t until_life;

// ---------------------------------------------------------------- text

static void print_at(uint8_t x, uint8_t y, const char *s, uint8_t win) {
    uint8_t n = 0;
    while (s[n] && n < 20) { tbuf[n] = char_tile(s[n]); n++; }
    if (win) set_win_tiles(x, y, n, 1, tbuf);
    else     set_bkg_tiles(x, y, n, 1, tbuf);
}

static void print_num(uint8_t x, uint8_t y, uint16_t v, uint8_t digits, uint8_t win) {
    uint8_t i = digits;
    while (i) { i--; tbuf[i] = T_FONT + (uint8_t)(v % 10); v /= 10; }
    if (win) set_win_tiles(x, y, digits, 1, tbuf);
    else     set_bkg_tiles(x, y, digits, 1, tbuf);
}

static void draw_hud(void) {
    uint8_t i;
    for (i = 0; i < FLAGS_PER_STAGE; i++)
        tbuf[i] = T_PENNANT + collected[i];
    tbuf[10] = flags_got == 10 ? T_FONT + 1 : T_BLANK;
    tbuf[11] = T_FONT + (flags_got == 10 ? 0 : flags_got);
    set_win_tiles(0, 0, 12, 1, tbuf);
    print_num(17, 0, seconds_left, 2, 1);
    print_at(0, 1, "SC", 1); print_num(2, 1, score, 5, 1); print_at(7, 1, "0", 1);
    print_at(10, 1, "L", 1); print_num(11, 1, lives, 2, 1);
    print_at(15, 1, "S", 1); print_num(16, 1, stage, 2, 1);
}

static void reset_flags(void) {
    uint8_t i;
    for (i = 0; i < FLAGS_PER_STAGE; i++) collected[i] = 0;
    for (i = 0; i < MAX_FLAGS; i++) flags[i].active = 0;
    flash_time = flags_got = next_flag = 0;
    seconds_left = BONUS_SECONDS;
    flag_timer = 60;
    hud_dirty = 1;
}

static void add_score(uint16_t pts) {
    // Score units are tens. A single award is at most 900 units.
    if (pts > 65535u - score) pts = 65535u - score;
    score += pts;
    if (pts >= until_life) {
        lives++;
        until_life += 1000;
    }
    until_life -= pts;
    hud_dirty = 1;
}

// ---------------------------------------------------------------- road


// Resolve a strip in either direction, including across the lap seam.
static void gen_row_data(uint16_t w, uint16_t pos) {
    Row *r = &rows[(uint8_t)w & 31];
    const Strip *strip;
    uint8_t part, index = 0;
    uint16_t len;
    while (1) {
        part = routes[route_id][index++];
        len = boundaries[part + 1] - boundaries[part];
        if (pos < len) break;
        pos -= len;
    }
    strip = &circuit[boundaries[part] + pos];
    uint8_t i;
    trail[(uint8_t)w & 31] = 255;
    r->count = strip->code[3] ? 4 : strip->code[2] ? 3 : strip->code[1] ? 2 : 1;
    for (i = 0; i < r->count; i++) {
        uint8_t code = strip->code[i];
        r->p[i] = code / 5;
        r->d[i] = (int8_t)(code % 5) - 2;
    }
    r->slope = strip->slope;
    r->art = strip->art;
    r->water = strip->water;
}

static void draw_row(uint16_t w) {
    Row *r = &rows[(uint8_t)w & 31];
    const uint8_t *src = scenery + r->art;
    uint8_t x = 0, tile = T_GRASS;
    while (x < 20) {
        uint8_t v = *src++;
        if (v >= 128 && v < 148) {
            v -= 128;
            while (v--) tbuf[x++] = tile;
        } else {
            tile = v;
            tbuf[x++] = v;
        }
    }
    set_bkg_tiles(0, (uint8_t)(17 - w) & 31, 20, 1, tbuf);
}

// Cache six rows below the camera and 26 above. Replace one offscreen
// row whenever the camera crosses a tile boundary in either direction.
static void cache_row(int8_t offset) {
    uint16_t w = (cam >> 3) + offset;
    int16_t pos = (int16_t)lap_row + offset;
    if (pos < 0) pos += lap_rows;
    if (pos >= (int16_t)lap_rows) pos -= lap_rows;
    gen_row_data(w, pos);
    draw_row(w);
}

static void load_course(void) {
    uint8_t i, part;
    int8_t offset;
    lap_rows = 0;
    for (i = 0; (part = routes[route_id][i]) != 255; i++)
        lap_rows += boundaries[part + 1] - boundaries[part];
    lap_row = (cam & 255) >> 3;
    for (offset = -6; offset < 26; offset++) cache_row(offset);
}

#define ROW_AT(y) (&rows[(uint8_t)((y) >> 3) & 31])

static uint8_t lane_x(uint16_t wy, uint8_t lane) {
    Row *r = ROW_AT(wy);
    int8_t offset = 8 - ((uint8_t)wy & 7);
    return (r->p[lane] << 2) - ((offset * r->d[lane]) >> 1);
}

static uint8_t random_lane(uint16_t wy) {
    uint8_t count = ROW_AT(wy)->count;
    return count == 3 ? rand() % 3 : rand() & (count - 1);
}

// Lane indices are local to a strip. At a tile boundary find the exit
// sharing our endpoint. Continue straight through an X unless steering.
static uint8_t follow(uint16_t from, uint16_t to, uint8_t lane, uint8_t keys) {
    Row *a = ROW_AT(from), *b = ROW_AT(to);
    uint8_t i, best = 0, x, end, error = 5;
    int8_t want;
    if (a == b) return lane;
    if (to > from) {
        x = a->p[lane];
        want = keys & J_LEFT ? -2 : keys & J_RIGHT ? 2 : a->d[lane];
    } else {
        x = a->p[lane] - a->d[lane];
        want = keys & J_LEFT ? 2 : keys & J_RIGHT ? -2 : a->d[lane];
    }
    for (i = 0; i < b->count; i++) {
        end = b->p[i];
        if (to > from) end -= b->d[i];
        if (end != x) continue;
        if (b->d[i] == want) return i;
        if (ABS16(b->d[i] - want) < error) {
            error = ABS16(b->d[i] - want);
            best = i;
        }
    }
    return best;
}

static int8_t slope_at(uint16_t wy) {
    return rows[(uint8_t)(wy >> 3) & 31].slope;
}

static int16_t screen_y(uint16_t wy) {
    return 143 - (int16_t)(wy - cam);
}

// ---------------------------------------------------------------- sprites

static void hide_sprites(uint8_t first, uint8_t n) {
    while (n--) move_sprite(first++, 0, 0);
}

// Draw a 16x16 image centered at screen (cx, cy).
static void put16(uint8_t n, uint8_t tile, int16_t cx, int16_t cy, uint8_t prop) {
    int16_t hy = cy + 8;     // hardware coords of the top-left tile: (cx - 8 + 8, cy - 8 + 16)
    uint8_t top = tile, bot = tile + 2, x, y;
    if ((racing && cy < 24) || hy <= 0 || hy >= 168 || cx <= 0 || cx >= 168) { hide_sprites(n, 4); return; }
    if (prop & S_FLIPY) { top = tile + 2; bot = tile; }
    if (prop & S_FLIPX) { top++; bot++; }
    x = (uint8_t)cx; y = (uint8_t)hy;
    set_sprite_tile(n, top);     set_sprite_prop(n, prop);     move_sprite(n, x, y);
    set_sprite_tile(n + 1, top ^ 1); set_sprite_prop(n + 1, prop); move_sprite(n + 1, x + 8, y);
    set_sprite_tile(n + 2, bot);     set_sprite_prop(n + 2, prop); move_sprite(n + 2, x, y + 8);
    set_sprite_tile(n + 3, bot ^ 1); set_sprite_prop(n + 3, prop); move_sprite(n + 3, x + 8, y + 8);
}

static void draw_player(void) {
    int16_t h;
    if (crash_t) {
        put16(OAM_PLAYER, SPR_BOOM, px, PLAYER_SY, 0);
        hide_sprites(OAM_SHADOW, 2);
        return;
    }
    if (invuln_t && (frame & 4)) {
        hide_sprites(OAM_PLAYER, 6);
        return;
    }
    h = drive.air ? (jump_height[drive.air - 1] + 1) >> 1 : 0;
    {
        int8_t d = drive.air && !hill_jump ? jump_dir : ROW_AT(cam + PLAYER_DY)->d[p_lane];
        uint8_t tile = d ? SPR_BUGGY_DIAG : SPR_PLAYER;
        if (cam & 2) tile += ROLL_OFFSET;
        put16(OAM_PLAYER, tile, px, PLAYER_SY - h, d < 0 ? S_FLIPX : 0);
    }
    if (drive.air) {
        set_sprite_tile(OAM_SHADOW, SPR_SHADOW);
        set_sprite_tile(OAM_SHADOW + 1, SPR_SHADOW + 1);
        set_sprite_prop(OAM_SHADOW, 0);
        set_sprite_prop(OAM_SHADOW + 1, 0);
        move_sprite(OAM_SHADOW, px, (uint8_t)(PLAYER_SY + 16));
        move_sprite(OAM_SHADOW + 1, px + 8, (uint8_t)(PLAYER_SY + 16));
    } else {
        hide_sprites(OAM_SHADOW, 2);
    }
}

// ---------------------------------------------------------------- gameplay

static void crash_player(void) {
    crash_t = CRASH_FRAMES;
    music_stop();
    drive.air = 0;
    speed = 0;
    sfx_crash();
}

static uint8_t spawn_enemy(uint8_t carrier) {
    uint8_t i, j, lane;
    uint16_t wy = cam + 143 + 16;
    Enemy *e;
    if (rows[(uint8_t)(wy >> 3) & 31].water) return 0;
    for (i = 0; i < MAX_ENEMIES; i++) if (!enemies[i].active) break;
    if (i == MAX_ENEMIES) return 0;
    lane = random_lane(wy);
    for (j = 0; j < MAX_ENEMIES; j++) {
        if (enemies[j].active && ABS16((int16_t)enemies[j].x - (int16_t)lane_x(wy, lane)) < 16 &&
            ABS16((int16_t)(enemies[j].wy - wy)) < 40) return 0;
    }
    e = &enemies[i];
    e->active = 1; e->boom = 0; e->lane = lane; e->wy = wy; e->sub = 0;
    e->x = lane_x(wy, lane);
    e->vel = (int8_t)(4 + (rand() & 7));
    if (carrier) e->vel = 5;
    else if (stage >= 2 && !(rand() & 3)) e->vel = -8;
    return i + 1;
}

// Cycle through missing digits. A missed pickup re-enters the queue.
static void spawn_flag(void) {
    uint8_t i, tries, j;
    uint16_t wy = cam + 152;
    if (rows[(uint8_t)(wy >> 3) & 31].water) return;
    for (i = 0; i < MAX_FLAGS; i++) if (!flags[i].active) break;
    if (i == MAX_FLAGS) return;
    for (tries = 0; tries < FLAGS_PER_STAGE; tries++) {
        uint8_t id = next_flag;
        if (++next_flag == FLAGS_PER_STAGE) next_flag = 0;
        if (collected[id]) continue;
        for (j = 0; j < MAX_FLAGS; j++)
            if (flags[j].active && flags[j].id == id) break;
        if (j < MAX_FLAGS) continue;
        flags[i].carrier = 0;
        if (stage >= 3 && id == 9) {
            flags[i].carrier = spawn_enemy(1);
            if (!flags[i].carrier) return;
        }
        flags[i].active = 1;
        flags[i].id = id;
        flags[i].wy = wy;
        flags[i].x = lane_x(wy, random_lane(wy));
        flag_timer = 112 + (rand() & 31);
        return;
    }
}

static void collect_flag(Flag *flag) {
    flag->active = 0;
    collected[flag->id] = 1;
    flash_id = flag->id;
    flash_time = 30;
    flags_got++;
    add_score(10);
    sfx_flag();
}

// Called when a jump ends: smash any car underneath, else check the ground.
static void land(uint16_t py) {
    uint8_t i, j;
    Enemy *e;
    for (i = 0; i < MAX_ENEMIES; i++) {
        e = &enemies[i];
        if (!e->active || e->boom) continue;
        if (ABS16((int16_t)e->x - (int16_t)px) < 14 && ABS16((int16_t)(e->wy - py)) < 16) {
            e->boom = 24; e->vel = 0;
            for (j = 0; j < MAX_FLAGS; j++) {
                if (flags[j].active && flags[j].carrier == i + 1) {
                    collect_flag(&flags[j]);
                }
            }
            add_score(50);
            sfx_smash();
        }
    }

    // Keep the selected exit even when two lanes meet at touchdown.
    if (hill_jump) {
        if (!invuln_t && (ROW_AT(py)->water & (1u << p_lane))) crash_player();
        return;
    }
    // Snap to the closest of up to four road centres after a free jump.
    {
        uint8_t distance = 255;
        for (i = 0; i < ROW_AT(py)->count; i++) {
            int16_t dx = (int16_t)lane_x(py, i) - px;
            if (ABS16(dx) < distance) {
                distance = (uint8_t)ABS16(dx);
                p_lane = i;
            }
        }
        if (!invuln_t && (distance > 9 || (ROW_AT(py)->water & (1u << p_lane)))) crash_player();
    }
}

// A pursuer occupies an ordinary enemy slot, so it can be smashed and
// never increases the four-car limit. Behind the player the visible road
// is only 39 pixels long. Pace at 31 pixels until the last shot.
static void begin_pursuit(uint16_t py) {
    uint8_t i, slot = MAX_ENEMIES;
    uint16_t wy = py - 46;
    for (i = 0; i < MAX_ENEMIES; i++) {
        if (!enemies[i].active) slot = i;
        else if ((int16_t)(py - enemies[i].wy) > 10) return;
    }
    if (slot == MAX_ENEMIES || trail[(wy >> 3) & 31] == 255) return;
    pursuer = slot + 1;
    enemies[slot].active = 1;
    enemies[slot].boom = 0;
    enemies[slot].vel = 5;
    enemies[slot].sub = 0;
    enemies[slot].wy = wy;
    enemies[slot].lane = trail[(wy >> 3) & 31];
    enemies[slot].x = lane_x(wy, enemies[slot].lane);
    rear_gap = 46;
    shots_left = stage >= 7 ? 2 : 1;
    warn_t = WARN_TIME;
}

// Return to ordinary traffic if the driver reverses or the chase ends.
static void end_pursuit(void) {
    pursuer = shots_left = warn_t = 0;
    chase_timer = stage < 7 ? 245 : stage < 10 ? 210 : 170;
}

static void pace_player(Enemy *e, uint16_t py) {
    uint8_t lane;
    if (!shots_left && !warn_t) rear_gap++;
    else if (rear_gap > 31) rear_gap--;
    lane = trail[((py - rear_gap) >> 3) & 31];
    if (speed < 0 || lane == 255 || crash_t || invuln_t) {
        end_pursuit();
        return;
    }
    e->wy = py - rear_gap;
    e->lane = lane;
    e->x = lane_x(e->wy, lane);
    if (!shots_left) {
        if (warn_t) warn_t--;
        if (rear_gap > 48) end_pursuit();
        return;
    }
    if (rear_gap > 31) return;
    if (warn_t <= WARN_TIME) {
        if (warn_t == WARN_TIME || warn_t == 8) sfx_warning(warn_t == 8);
        set_sprite_tile(OAM_ALERT, SPR_ALERT + ((warn_t >> 2) & 1));
        move_sprite(OAM_ALERT, e->x + 4, (uint8_t)(PLAYER_SY + 31u));
    }
    if (--warn_t) return;

    // Each pulse commits to the road at launch and goes straight through
    // junctions. Its speed stays fixed even if the player brakes.
    pulse_y = e->wy;
    pulse_passed = 0;
    pulse_lane = e->lane;
    pulse_speed = 2 + ((speed + 8) >> 4);
    pulse_t = 55;
    sfx_pulse();
    shots_left--;
    warn_t = shots_left ? WARN_TIME + 72 : 24;
}

static void update_pulse(uint16_t py) {
    uint16_t old_y;
    uint8_t x;
    int16_t sy;
    move_sprite(OAM_PULSE, 0, 0);
    if (!pulse_t) return;
    old_y = pulse_y;
    pulse_y += pulse_speed;
    sy = screen_y(pulse_y);
    if (crash_t || invuln_t || sy < 20 || sy > 147 || !--pulse_t) {
        pulse_t = 0;
        return;
    }
    pulse_lane = follow(old_y, pulse_y, pulse_lane, 0);
    x = lane_x(pulse_y, pulse_lane);
    if (drive.air && pulse_y >= py) pulse_passed = 1;
    if (!drive.air && !pulse_passed && ABS16((int16_t)x - px) < 9 && ABS16((int16_t)(pulse_y - py)) < 9) {
        pulse_t = 0;
        crash_player();
        return;
    }
    set_sprite_tile(OAM_PULSE, SPR_PULSE + ((pulse_t >> 1) & 1));
    move_sprite(OAM_PULSE, x + 4, (uint8_t)sy + 12);
}

static void update_enemies(uint16_t py, uint8_t advanced) {
    uint8_t i, tx;
    int8_t v, sl;
    int16_t sy, cy;
    Enemy *e;
    move_sprite(OAM_ALERT, 0, 0);
    if (advanced && stage >= 4 && !pursuer && !crash_t && !invuln_t && speed > 0) {
        if (!--chase_timer) {
            chase_timer = 15; // retry when traffic has freed a slot
            if (!drive.air) begin_pursuit(py);
        }
    }
    for (i = 0; i < MAX_ENEMIES; i++) {
        e = &enemies[i];
        if (!e->active) { hide_sprites(OAM_ENEMY + i * 4, 4); continue; }

        if (e->boom) {
            if (pursuer == i + 1) end_pursuit();
            if (--e->boom == 0) { e->active = 0; hide_sprites(OAM_ENEMY + i * 4, 4); continue; }
        } else if (pursuer == i + 1) {
            pace_player(e, py);
        } else {
            // hills: everyone slows climbing and speeds up descending
            uint16_t old_y = e->wy;
            sl = slope_at(e->wy);
            v = sl > 0 ? (e->vel >> sl) : e->vel - sl * 3;   // the trucks labour uphill too
            if (e->vel < 0) v = e->vel - sl * 2;
            else if (v < 1) v = 1;
            e->sub += v;
            while (e->sub >= 64) { e->sub -= 64; e->wy++; }
            while (e->sub < 0)   { e->sub += 64; e->wy--; }
            e->lane = follow(old_y, e->wy, e->lane, 0);
            tx = lane_x(e->wy, e->lane);
            if (e->x + 2 < tx)      e->x += 2;     // keep up with 45-degree diagonals
            else if (e->x > tx + 2) e->x -= 2;
            else                    e->x = tx;
        }

        sy = screen_y(e->wy);
        if (sy > 152 || sy < -23) { e->active = 0; hide_sprites(OAM_ENEMY + i * 4, 4); continue; }

        // bump into the player on the ground
        if (!e->boom && !crash_t && !drive.air && !invuln_t &&
            ABS16((int16_t)e->x - (int16_t)px) < 12 && ABS16((int16_t)(e->wy - py)) < 14) {
            e->boom = 24; e->vel = 0;
            crash_player();
        }

        cy = sy;
        if (!e->boom && (ROW_AT(e->wy)->water & (1u << e->lane))) cy -= 6;   // cars hop the gaps too
        if (e->boom) put16(OAM_ENEMY + i * 4, SPR_BOOM, e->x, cy, 0);
        else {
            int8_t d = ROW_AT(e->wy)->d[e->lane];
            uint8_t prop = S_PALETTE;
            uint8_t tile;
            // Front and rear views are drawn on the same road diagonal.
            if (d < 0) prop |= S_FLIPX;
            if (pursuer == i + 1)
                tile = d ? SPR_PURSUER_DIAG : SPR_PURSUER;
            else if (e->vel < 0)
                tile = d ? SPR_TRUCK_FRONT_DIAG : SPR_TRUCK_FRONT;
            else
                tile = d ? SPR_TRUCK_DIAG : SPR_ENEMY;
            if (e->wy & 2) tile += ROLL_OFFSET;
            put16(OAM_ENEMY + i * 4, tile, e->x, cy, prop);
        }
    }
}

static void update_flags(uint16_t py) {
    uint8_t i, n;
    int16_t sy, hy;
    Flag *f;
    for (i = 0; i < MAX_FLAGS; i++) {
        f = &flags[i];
        n = OAM_FLAG + i * 2;
        if (!f->active) { hide_sprites(n, 2); continue; }
        if (f->carrier) {
            Enemy *e = &enemies[f->carrier - 1];
            if (!e->active || e->boom) {
                f->active = 0;
                hide_sprites(n, 2);
                continue;
            }
            f->x = e->x;
            f->wy = e->wy + 16;
        }
        sy = screen_y(f->wy);
        if (sy > 143 + FLAG_RETENTION - PLAYER_DY + 16) { f->active = 0; hide_sprites(n, 2); continue; }
        if (!f->carrier && !crash_t && !drive.air &&
            ABS16((int16_t)f->x - (int16_t)px) < 10 && ABS16((int16_t)(f->wy - py)) < 14) {
            hide_sprites(n, 2);
            collect_flag(f);
            continue;
        }
        hy = sy + 8;
        if (sy < 24 || hy >= 168) { hide_sprites(n, 2); continue; }
        set_sprite_tile(n, SPR_FLAG);     set_sprite_prop(n, 0);
        set_sprite_tile(n + 1, SPR_DIGIT + f->id); set_sprite_prop(n + 1, 0);
        move_sprite(n, f->x + 4, (uint8_t)hy);
        move_sprite(n + 1, f->x + 4, (uint8_t)hy + 8);
    }
}

// Blank 14x3 tiles in the middle of the screen and print a message on the middle line.
static uint8_t msg_row(uint8_t k) {
    return (uint8_t)((SCY_REG >> 3) + k) & 31;
}

static void show_message(const char *s, uint8_t x) {
    uint8_t k;
    for (k = 6; k <= 8; k++) fill_bkg_rect(3, msg_row(k), 14, 1, T_BLANK);
    print_at(x, msg_row(7), s, 0);
}

static void hide_message(void) {
    uint8_t k, v;
    uint16_t base = cam >> 3, w;
    for (k = 6; k <= 8; k++) {
        v = msg_row(k);
        w = base + ((uint8_t)(17 - v - (uint8_t)base) & 31);   // world row shown in VRAM row v
        draw_row(w);
    }
}

static void flash_flag(void) {
    if (!flash_time) return;
    --flash_time;
    set_win_tile_xy(flash_id, 0, (flash_time & 8) ? T_BLANK : T_PENNANT + 1);
}

static void wait_frames(uint8_t n) {
    // Finish the last pickup even while stage-clear suspends music.
    while (n--) { vsync(); sfx_tick(); flash_flag(); }
}

static void start_round(void);

static void stage_clear(void) {
    sfx_engine_off();
    HIDE_SPRITES;
    show_message("STAGE CLEAR!", 4);
    print_at(4, msg_row(8), "BONUS", 0);
    print_num(10, msg_row(8), (uint16_t)seconds_left * 100, 4, 0);
    add_score((uint16_t)seconds_left * 10);
    draw_hud();
    wait_frames(22); // let the tenth flag's chime finish
    flash_time = 1;
    flash_flag();
    sfx_victory();
    if (stage < 99) stage++;
    if (++route_id == ROUND_COUNT) route_id = 4;  // C64 loops rounds 5 through 12
    start_round();
    SHOW_SPRITES;
    clock_tick = sys_time;
}

static void game_over(void) {
    sfx_engine_off();
    show_message("GAME OVER", 5);
    if (score > hiscore) {
        hiscore = score;
        fill_bkg_rect(3, msg_row(9), 14, 1, T_BLANK);
        print_at(4, msg_row(9), "NEW HI SCORE", 0);
    }
    wait_frames(90);
    waitpadup();
    while (!(joypad() & (J_START | J_A))) vsync();
    waitpadup();
}

static void pause_game(void) {
    uint16_t paused = sys_time;
    sfx_engine_off();
    HIDE_SPRITES;
    show_message("PAUSED", 7);
    while (joypad() & J_START) vsync();
    while (!(joypad() & J_START)) vsync();
    while (joypad() & J_START) vsync();
    hide_message();
    SHOW_SPRITES;
    clock_tick += sys_time - paused;
    sfx_engine_on();
}

static void title(void) {
    uint16_t seed = 0;
    uint16_t phase = 0;
    uint8_t keys;
    DISPLAY_OFF;
    racing = 0;
    HIDE_WIN;
    hide_sprites(0, 40);
    SCX_REG = 0; SCY_REG = 0;
    fill_bkg_rect(0, 0, 32, 32, T_BLANK);
    gfx_title();
    print_at(5, 12, "PUSH START", 0);
    print_at(1, 14, "UP GAS      A JUMP", 0);
    print_at(1, 15, "DOWN BRAKE L/R FORK", 0);
    print_at(5, 17, "HI", 0);
    print_num(8, 17, hiscore, 5, 0);
    print_at(13, 17, "0", 0);
    SHOW_BKG; SHOW_SPRITES;
    DISPLAY_ON;
    sfx_engine_off();
    music_start(1);
    while (!((keys = joypad()) & J_START)) {
        seed++;
        vsync();
        phase += PAL_RATE;
        if (phase >= DMG_RATE) {
            phase -= DMG_RATE;
            music_tick(keys);
        }
    }
    music_stop();
    initrand(seed ^ ((uint16_t)DIV_REG << 8));
    waitpadup();
}

// Refill the entire scrolling ring at a round boundary. Lives and score carry over.
static void start_round(void) {
    uint8_t i;
    DISPLAY_OFF;
    hide_sprites(0, 40);
    if (stage == 1) gfx_load();
    cam_frac = dist_acc = backtrack = 0;
    cam = 32768u + 57 - PLAYER_DY;
    // Round 10 opens immediately before the broken left spur.
    p_lane = routes[route_id][0] == 6 ? 2 : 0;
    reset_drive(&drive);
    speed = 3;
    pal_phase = crash_t = invuln_t = last_slope = 0;
    enemy_timer = 90; reset_flags();
    pursuer = pulse_t = shots_left = warn_t = 0;
    chase_timer = 135;
    for (i = 0; i < MAX_ENEMIES; i++) enemies[i].active = 0;

    fill_bkg_rect(0, 0, 32, 32, T_GRASS);
    SCY_REG = (uint8_t)(0 - cam);
    load_course();
    px = lane_x(cam + PLAYER_DY, p_lane);
    draw_player();
    fill_win_rect(0, 0, 20, 2, T_BLANK);
    print_at(12, 0, "/10", 1);
    set_win_tile_xy(16, 0, T_CLOCK);
    draw_hud();
    move_win(7, 0);
    racing = 1;
    SHOW_WIN;
    DISPLAY_ON;
    show_message("ROUND", 6);
    print_num(12, msg_row(7), stage, 2, 0);
    if (stage <= 2) print_at(4, msg_row(8), stage == 1 ? "GET 10 FLAGS" : "ONCOMING CARS", 0);
    else if (stage == 4 || stage == 7 || stage == 10)
        print_at(4, msg_row(8), stage == 4 ? "A TO DODGE" :
            stage == 7 ? "TWO SHOTS!" : "FASTER CHASE", 0);
    else if (stage >= 3) print_at(4, msg_row(8), "SMASH TRUCK 9", 0);
    sfx_round();
    wait_frames(stage >= 3 ? 66 : 36);
    hide_message();
    music_start(0);
    sfx_engine_on();

    clock_tick = sys_time;
}

// Predict travel on a flat approach assuming the current throttle is held.
// Skip the remaining ticks once the car reaches full speed.
static uint8_t jump_distance(int8_t gas) {
    Drive probe = drive;
    uint8_t ticks = sizeof(jump_height), units = cam_frac;
    while (ticks >= probe.countdown) {
        if (probe.countdown == 1 && probe.delay < 32 && gas >= 0) {
            units += ticks;
            break;
        }
        ticks -= probe.countdown;
        units++;
        change_speed(&probe, gas, 0);
        if (probe.reverse) break;
    }
    return units >> 1;
}

// A hill ahead must not block a corner cut onto another road. Only
// guide an approach if the projected straight flight would miss the road.
static uint8_t guide_jump(uint16_t py, int8_t gas) {
    uint16_t y, end;
    uint8_t i, distance;
    int16_t x;
    if (last_slope || slope_at(py)) return 1;
    distance = jump_distance(gas);
    end = py + distance;
    for (y = (py & 0xfff8u) + 8u; y <= end; y += 8u) {
        if (!slope_at(y)) continue;
        x = (int16_t)px + jump_dir * distance;
        for (i = 0; i < ROW_AT(end)->count; i++) {
            if (ABS16((int16_t)lane_x(end, i) - x) <= 9) return 0;
        }
        return 1;
    }
    return 0;
}

// One C64 tick. Hill jumps track the road through the crest and landing.
static void tick_player(uint8_t keys) {
    uint16_t from = cam + PLAYER_DY;
    uint8_t was_air = drive.air;
    int8_t gas = (keys & J_UP) ? 1 : (keys & J_DOWN) ? -1 : 0;
    int8_t step;
    if (!was_air) last_slope = slope_at(from);
    step = drive_tick(&drive, gas, last_slope, keys & J_A);
    if (step) {
        uint8_t period = drive.delay >> 4;
        speed = 32 / period;  // engine pitch and traffic cue only
        if (drive.reverse) speed = -speed;
        cam_frac ^= 1;
        if ((step > 0 && !cam_frac) || (step < 0 && cam_frac)) {
            cam += step;
            if (step > 0 && !(cam & 7)) {
                if (++lap_row == lap_rows) lap_row = 0;
                cache_row(25);
            } else if (step < 0 && (cam & 7) == 7) {
                if (!lap_row) lap_row = lap_rows;
                lap_row--;
                cache_row(-6);
            }
            p_lane = follow(from, cam + PLAYER_DY, p_lane, was_air && !hill_jump ? 0 : keys);
            if (was_air && !hill_jump) {
                int16_t x = (int16_t)px + jump_dir * step;
                px = x < 2 ? 2 : x > 158 ? 158 : (uint8_t)x;
            } else px = lane_x(cam + PLAYER_DY, p_lane);
        }
    }
    if (!was_air && drive.air) {
        int8_t d = ROW_AT(cam + PLAYER_DY)->d[p_lane];
        jump_dir = d > 0 ? 1 : d < 0 ? -1 : 0;
        hill_jump = guide_jump(cam + PLAYER_DY, gas);
        sfx_jump();
    } else if (was_air && !drive.air) {
        land(cam + PLAYER_DY);
        if (!crash_t) px = lane_x(cam + PLAYER_DY, p_lane);
    } else if (!drive.air && !invuln_t && (ROW_AT(cam + PLAYER_DY)->water & (1u << p_lane))) {
        crash_player();
    }
}

static void play(void) {
    uint8_t i, keys, prev = 0, moved, elapsed;
    uint16_t py, now;
    lives = START_LIVES;
    until_life = 1000;
    stage = 1;
    score = route_id = 0;
    start_round();
    last_frame = sys_time;
    while (1) {
        vsync();
        SCY_REG = (uint8_t)(0 - (uint8_t)cam);
        frame++;
        keys = joypad();

        if ((keys & J_START) && !(prev & J_START) && !crash_t) {
            pause_game();
            last_frame = sys_time;
            keys = joypad();
        }

        if (seconds_left && (uint16_t)(sys_time - clock_tick) >= 60) {
            clock_tick += 60;
            seconds_left--;
            hud_dirty = 1;
        }
        // Rebase by a multiple of the VRAM map, in either direction.
        if (cam >= 60000u || cam < 4096u) {
            cam ^= 32768u;
            if (pulse_t) pulse_y ^= 32768u;
            for (i = 0; i < MAX_FLAGS; i++) flags[i].wy ^= 32768u;
            for (i = 0; i < MAX_ENEMIES; i++) enemies[i].wy ^= 32768u;
        }
        now = sys_time;
        elapsed = (uint8_t)(now - last_frame);
        last_frame = now;
        py = cam + PLAYER_DY;
        if (crash_t) {
            sfx_tick();
            if (--crash_t == 0) {
                lives--;
                hud_dirty = 1;
                draw_hud();
                if (lives == 0) { game_over(); return; }
                px = lane_x(py, p_lane);
                reset_drive(&drive);
                speed = 3;
                invuln_t = INVULN_FRAMES;
                last_slope = slope_at(py);
            }
        } else {
            if (invuln_t) invuln_t--;
            while (elapsed-- && !crash_t) {
                pal_phase += PAL_RATE;
                if (pal_phase >= DMG_RATE) {
                    pal_phase -= DMG_RATE;
                    music_tick(keys);
                    tick_player(keys);
                }
            }
        }

        // Reversing and retracing a stretch cannot farm distance points.
        moved = 0;
        if (cam + PLAYER_DY < py) {
            if (backtrack != 65535u) backtrack++;
        } else if (cam + PLAYER_DY > py) {
            moved = (uint8_t)(cam + PLAYER_DY - py);
            if (backtrack >= moved) { backtrack -= moved; moved = 0; }
            else { moved -= backtrack; backtrack = 0; }
        }
        if (moved) {
            dist_acc += moved;
            if (dist_acc >= 64) { dist_acc -= 64; add_score(1); }
            if (flag_timer > moved) flag_timer -= moved;
            else { flag_timer = 8; spawn_flag(); }
        }
        if (moved && !crash_t && speed > 0 && --enemy_timer == 0) {
            spawn_enemy(0);
            enemy_timer = (stage < 6 ? 84 - stage * 8 : 36) + (rand() & 31);
        }

        py = cam + PLAYER_DY;
        trail[(py >> 3) & 31] = p_lane;
        update_enemies(py, moved);
        update_pulse(py);
        update_flags(py);
        draw_player();

        if (flags_got >= FLAGS_PER_STAGE) { draw_hud(); stage_clear(); last_frame = sys_time; }
        if (hud_dirty) { draw_hud(); hud_dirty = 0; }
        flash_flag();
        sfx_engine((uint8_t)ABS16(speed), crash_t || drive.air || last_slope < 0 ? 0 : (uint8_t)last_slope, frame);
        prev = keys;
    }
}

// The window covers just the first two tile rows.
static void hud_on(void) {
    if (racing) { SHOW_WIN; }
}

static void hud_off(void) {
    HIDE_WIN;
}

void main(void) {
    DISPLAY_OFF;
    BGP_REG = 0xE4;    // bg: 0 white, 1 light, 2 dark, 3 black
    OBP0_REG = 0xE0;   // player/flag: color 1 = white
    OBP1_REG = 0xE0;   // white trim separates the dark cab from the rock face
    SPRITES_8x8;
    gfx_load();
    sfx_init();
    CRITICAL {
        add_VBL(hud_on);
        add_LCD(hud_off);
        LYC_REG = 16;
        STAT_REG = STATF_LYC;
        set_interrupts(VBL_IFLAG | LCD_IFLAG);
    }
    while (1) {
        title();
        play();
    }
}
