#pragma once
// Som ChibiOS 3.0.5 på styrkortet: 10 kHz systick, 32-bitars systime_t och samma
// ST2MS (med överslaget efter 429,5 s). sim_now räknas i tick.
#include <stdint.h>
#include <stdbool.h>
typedef uint32_t systime_t;
extern systime_t sim_now;
#define CH_CFG_ST_FREQUENCY 10000
// 32 bitar som på styrkortet (UL är 64 bitar på datorn och skulle dölja överslaget)
#define ST2MS(n) ((uint32_t)((uint32_t)((uint32_t)(n) * 1000u + CH_CFG_ST_FREQUENCY - 1u) / CH_CFG_ST_FREQUENCY))
#define MS2ST(msec) ((systime_t)(((((uint32_t)(msec)) * ((uint32_t)CH_CFG_ST_FREQUENCY) - 1UL) / 1000UL) + 1UL))
static inline systime_t chVTGetSystemTimeX(void){return sim_now;}
static inline systime_t chVTTimeElapsedSinceX(systime_t t){return sim_now-t;}
