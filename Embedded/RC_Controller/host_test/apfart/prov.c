// Prov av conf_general_diff_apfart / conf_general_store_diff_apfart mot ett låtsas-EEPROM. Se kor.sh.
#include <stdio.h>
#include <stdint.h>
#include <stdbool.h>
#include <math.h>

#define FLASH_COMPLETE 9
#define FLASH_FLAG_OPERR 0
#define FLASH_FLAG_WRPERR 0
#define FLASH_FLAG_PGAERR 0
#define FLASH_FLAG_PGPERR 0
#define FLASH_FLAG_PGSERR 0
static void FLASH_ClearFlag(int f) { (void)f; }
static void utils_sys_lock_cnt(void) {}
static void utils_sys_unlock_cnt(void) {}

static bool finns = false;          // har variabeln någonsin skrivits?
static uint16_t varde = 0;
static uint16_t senaste_adress = 0;
static int antal_skrivningar = 0;
static uint16_t EE_ReadVariable(uint16_t adr, uint16_t *ut) { senaste_adress = adr; if (!finns) return 1; *ut = varde; return 0; }
static uint16_t EE_WriteVariable(uint16_t adr, uint16_t v) { senaste_adress = adr; finns = true; varde = v; antal_skrivningar++; return FLASH_COMPLETE; }

#include "klipp.c"

int main(void) {
	int fel = 0; float x = -1.0f;

	printf("PROV 1: aldrig sparat -> false, värdet rörs inte\n");
	if (conf_general_diff_apfart(&x) || x != -1.0f) { printf("    FEL\n"); fel++; }

	printf("PROV 2: 0,60 m/s per duty (FMV 1, uppmätt 2/12) sparas på adress 2003 och läses tillbaka\n");
	if (!conf_general_store_diff_apfart(0.60f) || senaste_adress != 2003 || !conf_general_diff_apfart(&x) || fabsf(x - 0.60f) > 0.0006f) { printf("    FEL: %.4f adress %d\n", x, senaste_adress); fel++; }

	printf("PROV 3: 1,27 (mk1) och gränserna 0,101 och 19,99 går runt utan att tappa mer än 1 mm/s\n");
	{ const float v[] = {1.27f, 0.101f, 19.99f};
	  for (int i = 0; i < 3; i++) { x = -1; if (!conf_general_store_diff_apfart(v[i]) || !conf_general_diff_apfart(&x) || fabsf(x - v[i]) > 0.0011f) { printf("    FEL: %.4f -> %.4f\n", v[i], x); fel++; } } }

	printf("PROV 4: orimliga värden sparas inte (0, negativt, 0,1, 20, 100, NaN)\n");
	{ conf_general_store_diff_apfart(0.60f); int n = antal_skrivningar;
	  const float v[] = {0.0f, -1.0f, 0.1f, 20.0f, 100.0f, NAN};
	  for (int i = 0; i < 6; i++) { if (conf_general_store_diff_apfart(v[i])) { printf("    FEL: %.2f togs emot\n", v[i]); fel++; } }
	  x = -1; if (antal_skrivningar != n || !conf_general_diff_apfart(&x) || fabsf(x - 0.60f) > 0.0006f) { printf("    FEL: minnet ändrat (%.4f)\n", x); fel++; } }

	printf("PROV 5: skräp i minnet (0, 100, 20000, 65535) -> false, värdet rörs inte\n");
	{ const uint16_t v[] = {0, 100, 20000, 65535};
	  for (int i = 0; i < 4; i++) { varde = v[i]; x = -1.0f; if (conf_general_diff_apfart(&x) || x != -1.0f) { printf("    FEL: %u godtogs\n", v[i]); fel++; } } }

	printf("\n%s (%d fel)\n", fel ? "MISSLYCKADES" : "ALLA PROV OK", fel);
	return fel;
}
