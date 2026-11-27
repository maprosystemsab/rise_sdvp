#pragma once
#include <stdint.h>
#include <stdbool.h>
typedef uint32_t systime_t;
extern systime_t sim_now;
// Som ChibiOS 3.0.5 på styrkortet (30.32): 10 kHz systick, 32-bitars systime_t och samma
// makron, inklusive ST2MS-överslaget efter 429,5 s. sim_now räknas i tick.
#define CH_CFG_ST_FREQUENCY 10000
#define ST2MS(n) ((uint32_t)(((uint32_t)(n) * 1000UL + CH_CFG_ST_FREQUENCY - 1UL) / CH_CFG_ST_FREQUENCY))
#define MS2ST(msec) ((systime_t)(((((uint32_t)(msec)) * ((uint32_t)CH_CFG_ST_FREQUENCY) - 1UL) / 1000UL) + 1UL))
#define SIM_TICK_PER_MS (CH_CFG_ST_FREQUENCY / 1000)
#define THD_WORKING_AREA(n,s) int n[1]
#define THD_FUNCTION(n,a) void n(void *a)
#define NORMALPRIO 0
static inline systime_t chVTGetSystemTimeX(void){return sim_now;}
static inline systime_t chVTGetSystemTime(void){return sim_now;}
static inline systime_t chVTTimeElapsedSinceX(systime_t t){return sim_now-t;}
void chThdSleepMilliseconds(int ms);
static inline void chRegSetThreadName(const char*n){(void)n;}
static inline void *chThdCreateStatic(void*w,int s,int p,void(*f)(void*),void*a){(void)w;(void)s;(void)p;(void)f;(void)a;return 0;}
