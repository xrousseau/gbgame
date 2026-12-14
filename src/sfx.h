#ifndef SFX_H
#define SFX_H

#include <stdint.h>

void sfx_init(void);
void music_start(uint8_t title);
void music_tick(uint8_t keys);
void music_stop(void);
void sfx_warning(uint8_t high);
void sfx_pulse(void);
void sfx_jump(void);
void sfx_crash(void);
void sfx_smash(void);
void sfx_flag(void);
void sfx_round(void);
void sfx_victory(void);
void sfx_tick(void);
void sfx_engine_on(void);
void sfx_engine_off(void);
void sfx_engine(uint8_t speed, uint8_t strain, uint8_t frame);

#endif
