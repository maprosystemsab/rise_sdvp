// Provar att nödstoppet på DI1 stoppar inom 60 ms även när USB är blockerat (Pi:n läser inte): då väntar
// varje utskrift i 10 s här. Tråden klipps ur nodstopp_di.c, se kor.sh.
#include <setjmp.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#define THD_FUNCTION(n, a) void n(void *a)
#define MS2ST(x) (x)
#define NS_DI1_GPIO 0
#define NS_DI1_PIN 0
#define NS_PERIOD_MS 20
#define NS_UTDRAGEN_MS 500
#define NS_CMD_STATUS 143
typedef uint32_t systime_t;
typedef enum { NS_OK = 0, NS_INTRYCKT = 1, NS_SPARRAD = 2 } NS_LAGE;
static volatile NS_LAGE m_lage = NS_OK;
static int main_id = 4;
static uint32_t nu = 1000, stopp_vid;
static jmp_buf klar;
static void commands_printf(const char *f, ...) { (void)f; nu += 10000; }
static void commands_send_packet(unsigned char *d, unsigned int n) { (void)d; (void)n; nu += 10000; }
static void motor_test_spin_avbryt(void) {}
static void motor_nodstopp(void) { stopp_vid = nu; longjmp(klar, 1); }
static void generator_nodstopp(void) {}
static void chRegSetThreadName(const char *n) { (void)n; }
static systime_t chVTGetSystemTimeX(void) { return nu; }
static systime_t chVTTimeElapsedSinceX(systime_t t) { return nu - t; }
static void chThdSleepMilliseconds(int ms) { nu += ms; if (nu > 1000000) longjmp(klar, 2); }
static int palReadPad(int g, int p) { (void)g; (void)p; return 1; }
#include "trad_klipp.c"

int main(void) {
	uint32_t start = nu;
	if (setjmp(klar) == 0) nodstopp_thread(0);
	bool ok = stopp_vid && stopp_vid - start <= 60;
	printf("%s knappen intryckt med blockerad USB: stopp efter %u ms\n", ok ? "ok  " : "FEL ", stopp_vid - start);
	return !ok;
}
