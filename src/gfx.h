#ifndef GFX_H
#define GFX_H

#include <stdint.h>

// Background tiles
#define T_BLANK 0
#define T_WATER 1

#define T_GRASS 2
#define T_TREE 166
#define T_FONT 128  // 0-9, A-Z, '/', '!'
#define T_PENNANT 253  // outline, filled, clock
#define T_CLOCK 255

// Sprite tiles (16x16 images use 4 tiles: TL, TR, BL, BR)
#define SPR_PLAYER 0
#define SPR_ENEMY  4
#define SPR_BOOM   8
#define SPR_SHADOW 12  // 16x8: 2 tiles
#define SPR_FLAG   14  // 8x16: 2 tiles

#define SPR_DIGIT 16
#define SPR_BUGGY_DIAG 26
#define SPR_TRUCK_DIAG 30

#define SPR_PURSUER 34
#define SPR_PURSUER_DIAG 38
#define SPR_ALERT 42
#define SPR_PULSE 44
#define SPR_TRUCK_FRONT 46
#define SPR_TRUCK_FRONT_DIAG 50
#define ROLL_OFFSET 54

void gfx_load(void);
void gfx_title(void);
uint8_t char_tile(char c);

#endif
