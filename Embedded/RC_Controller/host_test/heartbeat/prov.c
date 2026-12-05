#include <stdio.h>
#include <stdint.h>
#include <math.h>
typedef uint32_t systime_t;
#include "klipp.c"
static int fel = 0;
static void prov(float s, systime_t vantat) {
	systime_t f = timeout_heartbeat_ms(s);
	printf("%s %g s -> %u ms (väntat %u)\n", f == vantat ? "ok  " : "FEL ", s, (unsigned)f, (unsigned)vantat);
	if (f != vantat) fel++;
}
int main(void) {
	prov(1.0f, 1000);
	prov(0.5f, 500);
	prov(3.0f, 3000);
	prov(0.2f, 500);	// under golvet: RCS och robotd skickar heartbeat var 300:e ms
	prov(10.0f, 3000);	// över taket
	prov(0.0f, 1000);	// 0 stängde förut av vakten: nu grundvärdet
	prov(-1.0f, 1000);
	prov(NAN, 1000);
	prov(INFINITY, 3000);
	printf(fel ? "\n%d FEL\n" : "\nAlla prov OK\n", fel);
	return fel != 0;
}
