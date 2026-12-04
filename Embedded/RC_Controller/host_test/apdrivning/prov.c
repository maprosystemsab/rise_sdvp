// Prov av autopilotens väg till drivmotorerna (ap_fart, motor_ap_stoppad, motor_nodstopp). Se kor.sh.
#include <stdio.h>
#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include <math.h>

#define ANGLE_SENSOR 1
#define VESC_LEFT 28
#define VESC_RIGHT 36
#define ACT_NR_FART 10
#define ACT_NR_STYRNING 11
#define ACT_NR_FART_VANSTER 20
#define ACT_NR_FART_HOGER 21
#define AT_VESCMOTOR 0
#define AT_HYDRAULIC 1
typedef enum { MOTOR_CONTROL_DUTY = 0, MOTOR_CONTROL_CURRENT, MOTOR_CONTROL_CURRENT_BRAKE, MOTOR_CONTROL_RPM } motor_control_mode;
typedef struct { uint16_t type, motorid, activity, mode; } ACTUATOR;
static struct { struct { int actuators; ACTUATOR actuator[4]; } vehicle; } main_config;
typedef uint32_t systime_t;

// Låtsasmotorer: senaste värdet per VESC-nummer, och om något alls skickats dit.
static float varde[256]; static bool skickat[256]; static int lage[256];
static void motor_set_vesc_value(int id, float v, motor_control_mode m) { varde[id & 255] = v; skickat[id & 255] = true; lage[id & 255] = m; }
static float sidfart = -99.0f;                       // skicka_fart: gasrampens mål när sidorna är inställda
static void skicka_fart(float f) { sidfart = f; }
static void skicka_sidor(float v, float h) { (void)v; (void)h; }

static volatile bool m_ap_kan_styra = true;
static bool m_diff_pa = true, m_init_klar = true, m_nodstopp_beg = false;
static float frontangle = 0.0f, m_ap_ms_per_duty = 0.60f, m_ap_ki = 0.15f, m_ap_i = 0.0f;
static systime_t m_ap_t = 0;
static float fart_matt = 0.0f, effekt = 1.0f;
static float tid_s_sedan(systime_t t) { (void)t; return 0.02f; }
static systime_t chVTGetSystemTimeX(void) { return 0; }
static float pos_get_speed(void) { return fart_matt; }
static void utils_truncate_number_abs(float *x, float m) { if (*x > m) *x = m; if (*x < -m) *x = -m; }
static void utils_truncate_number(float *x, float a, float b) { if (*x < a) *x = a; if (*x > b) *x = b; }
static bool styrpos_vinkel_giltig(void) { return true; }
static float diff_innerandel(float v) { return v == 0.0f ? 1.0f : 0.8f; }
static float generator_effekt_faktor(void) { return effekt; }
static void autopilot_set_active(bool a) { (void)a; }
static void nollstall_korning(void) {}
static void styrpos_nodstopp(void) {}
static void motor_stop(void) {}

#include "klipp.c"

static void stall_in(int n, const ACTUATOR *a) {
	memset(&main_config, 0, sizeof(main_config)); main_config.vehicle.actuators = n;
	for (int i = 0; i < n; i++) main_config.vehicle.actuator[i] = a[i];
	memset(varde, 0, sizeof(varde)); memset(skickat, 0, sizeof(skickat)); memset(lage, 0, sizeof(lage));
	sidfart = -99.0f; m_ap_i = 0.0f; frontangle = 0.0f; effekt = 1.0f; fart_matt = 0.0f; m_ap_kan_styra = true;
}

int main(void) {
	int fel = 0;
	// FMV 1 som den stod 3/12: 125 och 94 driver på aktivitet 10, 113 styr.
	const ACTUATOR fmv1[] = {{AT_VESCMOTOR, 125, ACT_NR_FART, MOTOR_CONTROL_DUTY}, {AT_VESCMOTOR, 94, ACT_NR_FART, MOTOR_CONTROL_DUTY}, {AT_VESCMOTOR, 113, ACT_NR_STYRNING, MOTOR_CONTROL_DUTY}};
	const ACTUATOR sidor[] = {{AT_VESCMOTOR, 125, ACT_NR_FART_VANSTER, MOTOR_CONTROL_DUTY}, {AT_VESCMOTOR, 94, ACT_NR_FART_HOGER, MOTOR_CONTROL_DUTY}, {AT_VESCMOTOR, 113, ACT_NR_STYRNING, MOTOR_CONTROL_DUTY}};

	printf("PROV 1: drivmotorerna 125/94 på aktivitet 10 -> autopilotens gas går till 125 och 94, inget till 28/36\n");
	stall_in(3, fmv1); ap_fart(0.3f);
	if (fabsf(varde[125] - 0.5f) > 0.02f || fabsf(varde[94] - 0.5f) > 0.02f || lage[125] != MOTOR_CONTROL_DUTY || skickat[28] || skickat[36] || skickat[113]) {
		printf("    FEL: 125 %.2f, 94 %.2f, 28 %s, 36 %s, 113 %s\n", varde[125], varde[94], skickat[28] ? "fick gas" : "-", skickat[36] ? "fick gas" : "-", skickat[113] ? "fick gas" : "-"); fel++; }

	printf("PROV 2: samma maskin, elverket igång (effekt 0,75) -> gasen till 125/94 sänks lika mycket\n");
	stall_in(3, fmv1); effekt = 0.75f; ap_fart(0.3f);
	if (fabsf(varde[125] - 0.375f) > 0.02f || fabsf(varde[94] - 0.375f) > 0.02f) { printf("    FEL: 125 %.3f, 94 %.3f\n", varde[125], varde[94]); fel++; }

	printf("PROV 3: autopiloten slutar -> duty 0 till 125 och 94, inget till 28/36\n");
	stall_in(3, fmv1); ap_fart(0.3f); memset(skickat, 0, sizeof(skickat)); motor_ap_stoppad();
	if (!skickat[125] || !skickat[94] || varde[125] != 0.0f || varde[94] != 0.0f || skickat[28] || skickat[36]) {
		printf("    FEL: 125 %s %.2f, 94 %s %.2f, 28 %s, 36 %s\n", skickat[125] ? "nollad" : "EJ nollad", varde[125], skickat[94] ? "nollad" : "EJ nollad", varde[94], skickat[28] ? "fick" : "-", skickat[36] ? "fick" : "-"); fel++; }

	printf("PROV 4: nödstopp/heartbeat -> duty 0 till 125, 94 och styrmotorn 113, inget till 28/36\n");
	stall_in(3, fmv1); ap_fart(0.3f); memset(skickat, 0, sizeof(skickat)); motor_nodstopp();
	if (!skickat[125] || !skickat[94] || !skickat[113] || varde[125] != 0.0f || varde[94] != 0.0f || skickat[28] || skickat[36]) {
		printf("    FEL: 125 %s, 94 %s, 113 %s, 28 %s, 36 %s\n", skickat[125] ? "nollad" : "EJ nollad", skickat[94] ? "nollad" : "EJ nollad", skickat[113] ? "nollad" : "EJ nollad", skickat[28] ? "fick" : "-", skickat[36] ? "fick" : "-"); fel++; }

	printf("PROV 5: sidorna inställda (20/21) -> gasen går via gasrampen som förut, inget direkt till någon VESC\n");
	stall_in(3, sidor); ap_fart(0.3f);
	if (fabsf(sidfart - 0.5f) > 0.02f || skickat[125] || skickat[94] || skickat[28] || skickat[36]) { printf("    FEL: sidfart %.2f\n", sidfart); fel++; }

	printf("PROV 6: kort helt utan inställda drivmotorer -> som förut, de inbyggda numren 28/36\n");
	stall_in(0, NULL); ap_fart(0.3f);
	if (fabsf(varde[28] - 0.5f) > 0.02f || fabsf(varde[36] - 0.5f) > 0.02f) { printf("    FEL: 28 %.2f, 36 %.2f\n", varde[28], varde[36]); fel++; }
	memset(skickat, 0, sizeof(skickat)); motor_ap_stoppad();
	if (!skickat[28] || !skickat[36] || varde[28] != 0.0f || varde[36] != 0.0f) { printf("    FEL: 28/36 nollas inte när autopiloten slutar\n"); fel++; }

	printf("PROV 7: hydraulisk drivning på aktivitet 10 räknas inte som VESC-drivmotor (ingen duty dit)\n");
	{ const ACTUATOR hyd[] = {{AT_HYDRAULIC, 5, ACT_NR_FART, MOTOR_CONTROL_DUTY}};
	  stall_in(1, hyd); ap_fart(0.3f);
	  if (skickat[5]) { printf("    FEL: duty skickad till hydraulaktuatorn\n"); fel++; } }

	printf("PROV 8: kan inte styra (givaren ej OK) -> duty 0 till 125/94, aldrig gas\n");
	stall_in(3, fmv1); m_ap_kan_styra = false; ap_fart(0.3f);
	if (!skickat[125] || !skickat[94] || varde[125] != 0.0f || varde[94] != 0.0f) { printf("    FEL: 125 %.2f, 94 %.2f\n", varde[125], varde[94]); fel++; }

	printf("\n%s (%d fel)\n", fel ? "MISSLYCKADES" : "ALLA PROV OK", fel);
	return fel;
}
