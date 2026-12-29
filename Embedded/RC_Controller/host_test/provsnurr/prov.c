// Se kor.sh.
#include <setjmp.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#define THD_FUNCTION(n, a) void n(void *a)
#define TEST_SPIN_DUTY 0.3
#define TEST_SPIN_MS 1000
#define MS2ST(x) (x)
#define MOTOR_CONTROL_DUTY 0
typedef uint32_t systime_t;
static uint32_t nu, nodstopp_vid, sista_gas;
static jmp_buf klar;
static int m_test_spin_sem, varv, nollor;
void motor_test_spin_avbryt(void);
static void chRegSetThreadName(const char *n) { (void)n; }
static void chBSemWait(int *s) { (void)s; if (varv++) longjmp(klar, 1); }
static void chBSemSignal(int *s) { (void)s; }
static systime_t chVTGetSystemTime(void) { return nu; }
static systime_t chVTTimeElapsedSinceX(systime_t t) { return nu - t; }
static void chThdSleepMilliseconds(int ms) {
	nu += ms;
	if (nodstopp_vid && nu >= nodstopp_vid) motor_test_spin_avbryt();
}
static void motor_set_vesc_value(int id, float v, int m) { (void)id; (void)m; if (v > 0) sista_gas = nu; else nollor++; }
#include "klipp.c"
static void kor(uint32_t stopp) {
	nu = 0; sista_gas = 0; varv = 0; nollor = 0; nodstopp_vid = stopp;
	motor_test_spin(5);
	if (!setjmp(klar)) test_spin_thread(0);
}
int main(void) {
	int fel = 0;
	kor(0);
	printf("%s provsnurret går 1 s och nollas\n", sista_gas == 950 && nollor == 3 ? "ok  " : (fel++, "FEL "));
	kor(200);
	printf("%s nödstopp efter 200 ms: ingen mer gas (senast %u ms), nollat\n", sista_gas < 200 && nollor == 3 ? "ok  " : (fel++, "FEL "), sista_gas);
	kor(0);
	printf("%s nästa provsnurr går som vanligt\n", sista_gas == 950 ? "ok  " : (fel++, "FEL "));
	printf(fel ? "\n%d FEL\n" : "\nAlla prov OK\n", fel);
	return fel != 0;
}
