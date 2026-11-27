/*
	Prov på datorn av firmware 30.33-rättningarna (granskningen 2026-11-24):
	  1. tid.h: förfluten tid utan ST2MS-överslag (K1, L1)
	  2. hjartslag.h: bara förarens kommandon nollställer heartbeat (K4), Car_Client
	     respektive robotd som enda trafik
	  3. styr_logik.h: vinkelstyrningens dödband under autopilot (H1)
	  4. ap_geometri.c: målpunkten genar inte till grannraden (K3)
	  5. ap_geometri.c: ruttens slut (M1)
	  6. ap_geometri.c: skärning med nästan lodrätt segment (L5)
	Kör: ./kor.sh
 */

#include <stdio.h>
#include <math.h>
#include <string.h>
#include "ch.h"
#include "tid.h"
#include "datatypes.h"
#include "hjartslag.h"
#include "styr_logik.h"
#include "ap_geometri.h"

systime_t sim_now = 0;
static int m_fel = 0;

#define KOLLA(villkor, ...) do { \
	if (!(villkor)) { m_fel++; printf("  FEL: "); printf(__VA_ARGS__); printf("\n"); } \
	else { printf("  ok: "); printf(__VA_ARGS__); printf("\n"); } } while (0)

static ROUTE_POINT rp(float x, float y) {
	ROUTE_POINT p;
	memset(&p, 0, sizeof(p));
	p.px = x;
	p.py = y;
	return p;
}

/* ---------- 1. tid ---------- */
static void prov_tid(void) {
	printf("TEST 1: tid utan ST2MS-överslag\n");
	// Gasrampens timeout: målet satt vid t0, ska räknas som gammalt (> 500 ms) hela tiden
	// efteråt. Räkna sekunder under en timme där det INTE gör det.
	const systime_t t0 = 123456;
	int fel_gammal = 0, fel_ny = 0;
	for (uint32_t s = 1;s <= 3600;s++) {
		for (uint32_t ms = 0;ms < 1000;ms += 100) {
			sim_now = t0 + (s * 1000 + ms) * 10;
			if (!(ST2MS(chVTTimeElapsedSinceX(t0)) > 500)) {
				fel_gammal++;
			}
			if (!(tid_ms_sedan(t0) > 500)) {
				fel_ny++;
			}
		}
	}
	printf("  ST2MS: %d av 36000 prov såg ett gammalt fartmål som färskt (rampar upp)\n", fel_gammal);
	KOLLA(fel_gammal > 0, "det gamla sättet visar felet (granskningen K1)");
	KOLLA(fel_ny == 0, "tid_ms_sedan: aldrig färskt efter 0,5 s (%d)", fel_ny);

	sim_now = t0 + 600u * 10000u;
	KOLLA(tid_ms_sedan(t0) == 600000u, "600 s = %u ms", (unsigned)tid_ms_sedan(t0));
	KOLLA(fabsf(tid_s_sedan(t0) - 600.0f) < 0.01f, "600 s = %.3f s", (double)tid_s_sedan(t0));

	// systickens eget omslag (32 bitar)
	const systime_t t1 = 0xFFFFFF00u;
	sim_now = t1 + 10000u;	// slår runt
	KOLLA(tid_ms_sedan(t1) == 1000u, "över systickens omslag: %u ms", (unsigned)tid_ms_sedan(t1));
	KOLLA(tid_st_till_ms(4300000u) == 430000u, "loggens tidsstämpel efter 430 s: %u ms (ST2MS gav %u)",
			(unsigned)tid_st_till_ms(4300000u), (unsigned)ST2MS(4300000u));
}

/* ---------- 2. heartbeat ---------- */
// Heartbeat-tråden: löser ut när inget nollställande kommando kommit på hb_ms.
static int simulera_hb(const uint8_t *cmd, const int *period_ms, int n, int hb_ms, int tid_ms) {
	int senast = 0, utlost = 0;
	bool ute = false;
	for (int t = 0;t <= tid_ms;t += 10) {
		for (int i = 0;i < n;i++) {
			if (t % period_ms[i] == 0 && hjartslag_nollstaller(cmd[i])) {
				senast = t;
			}
		}
		bool nu = (t - senast) > hb_ms;
		if (nu && !ute) {
			utlost++;
		}
		ute = nu;
	}
	return utlost;
}

static void prov_hjartslag(void) {
	printf("TEST 2: vilka kommandon som nollställer heartbeat\n");
	const uint8_t ja[] = {CMD_HEARTBEAT, CMD_RC_CONTROL, CMD_RC_CONTROL_ADV, CMD_AP_SET_ACTIVE,
			CMD_SET_SERVO_DIRECT, CMD_HYDRAULIC_MOVE, CMD_STATE_CONTROL_ENABLE, CMD_STATE_CONTROL_TARGET};
	const uint8_t nej[] = {CMD_TERMINAL_CMD, CMD_GET_STATE, CMD_GET_VINKEL, CMD_SET_MS_TODAY,
			CMD_VESC_FWD, CMD_GENERATOR, CMD_AP_ADD_POINTS, CMD_AP_REPLACE_ROUTE, CMD_SET_ENU_REF,
			CMD_GET_ENU_REF, CMD_SEND_RTCM_USB, CMD_GET_VESC_STATUS, CMD_SET_MAIN_CONFIG,
			CMD_GET_MAIN_CONFIG, CMD_EMERGENCY_STOP, CMD_SET_EXT_YAW, CMD_SET_AUTOCENTRERING};
	int fel = 0;
	for (unsigned i = 0;i < sizeof(ja);i++) {
		fel += !hjartslag_nollstaller(ja[i]);
	}
	for (unsigned i = 0;i < sizeof(nej);i++) {
		fel += hjartslag_nollstaller(nej[i]);
	}
	KOLLA(fel == 0, "%u förarkommandon nollställer, %u andra gör det inte", (unsigned)sizeof(ja), (unsigned)sizeof(nej));

	// Länken RCS-Car_Client död: bara Car_Clients egen trafik (set_id_quiet var 2 s,
	// statusskärmens CMD_GET_VINKEL, kursen var 200 ms). Heartbeat 3 s ska slå till.
	{
		const uint8_t c[] = {CMD_TERMINAL_CMD, CMD_GET_VINKEL, CMD_SET_EXT_YAW, CMD_GET_STATE};
		const int p[] = {2000, 500, 200, 100};
		KOLLA(simulera_hb(c, p, 4, 3000, 20000) == 1, "bara Car_Client pratar: heartbeat 3 s löser ut");
	}
	// RCS ansluten: CMD_HEARTBEAT var 300:e ms, inget annat. 1 s räcker.
	{
		const uint8_t c[] = {CMD_HEARTBEAT, CMD_GET_STATE};
		const int p[] = {300, 100};
		KOLLA(simulera_hb(c, p, 2, 1000, 20000) == 0, "RCS ansluten (heartbeat var 300 ms): heartbeat 1 s löser inte ut");
	}
	// robotd (SentinAnt) under körning: RC_CONTROL_ADV var 100:e ms, CMD_GET_STATE 20 Hz.
	{
		const uint8_t c[] = {CMD_RC_CONTROL_ADV, CMD_GET_STATE};
		const int p[] = {100, 50};
		KOLLA(simulera_hb(c, p, 2, 1000, 20000) == 0, "robotd kör: ADV var 100 ms håller heartbeat 1 s vid liv");
	}
	// robotd i vila: nollan en gång per sekund. Med 1,0 s heartbeat slår den till ibland
	// (ofarligt: inget körde; utskriften görs bara när något körde) men med 1,5 s aldrig.
	{
		const uint8_t c[] = {CMD_RC_CONTROL_ADV, CMD_GET_STATE};
		const int p[] = {1000, 50};
		int n15 = simulera_hb(c, p, 2, 1500, 20000);
		KOLLA(n15 == 0, "robotd i vila, heartbeat 1,5 s: löser inte ut (%d)", n15);
	}
}

/* ---------- 3. dödband ---------- */
// Styrningen som en enkel modell: 7°/s när den kör, stilla annars. Målet glider från 0
// till 3° på 3 s i steg om 0,01° (autopiloten, 100 Hz). Största felet under glidningen.
static float simulera_styr(bool ny, float db, float rs, float slapp) {
	float vinkel = 0.0f, mal = 0.0f, forra_mal = 0.0f, settle_mal = 0.0f, max_fel = 0.0f;
	bool settled = true;
	for (int i = 0;i < 600;i++) {
		mal = i < 300 ? i * 0.01f : 3.0f;
		if (ny) {
			if (styr_slapp(mal, settle_mal, slapp)) {
				settled = false;
			}
		} else if (fabsf(mal - forra_mal) > slapp) {	// 30.32: mot föregående mål
			settled = false;
		}
		forra_mal = mal;
		int s = styr_steg(&settled, &settle_mal, mal, vinkel, db, rs);
		if (s == STYR_KOR) {
			float steg = 0.07f;	// 7°/s, 10 ms
			float err = mal - vinkel;
			vinkel += fabsf(err) < steg ? err : (err > 0 ? steg : -steg);
		}
		if (fabsf(mal - vinkel) > max_fel) {
			max_fel = fabsf(mal - vinkel);
		}
	}
	return max_fel;
}

static void prov_dodband(void) {
	printf("TEST 3: vinkelstyrningens dödband under autopilot (H1)\n");
	float gammal = simulera_styr(false, 1.2f, 3.0f, 0.5f);
	float spak = simulera_styr(true, 1.2f, 3.0f, 0.5f);
	float ap = simulera_styr(true, 0.6f, 1.2f, 0.3f);
	printf("  största fel när målet glider 0->3 grader: 30.32 %.2f, spaken nu %.2f, autopiloten nu %.2f grader\n",
			(double)gammal, (double)spak, (double)ap);
	KOLLA(gammal > 2.5f, "30.32 lät målet glida nästan 3 grader (%.2f)", (double)gammal);
	KOLLA(spak < 1.8f, "spaken: settled släpps mot insättningsmålet (%.2f < 1,8)", (double)spak);
	KOLLA(ap < 1.0f, "autopiloten: under 1 grad (%.2f)", (double)ap);
}

/* ---------- 4. målpunkt ---------- */
// 30.32: sista skärningen inom fönstret (som autopilot.c förut).
static bool gammalt_mal(const ROUTE_POINT *const *p, int nseg, float cx, float cy, float rad, ROUTE_POINT *mal) {
	bool hittad = false;
	for (int s = 0;s < nseg;s++) {
		ROUTE_POINT i1, i2;
		if (apg_cirkel_segment(cx, cy, rad, p[s], p[s + 1], &i1, &i2) > 0) {
			*mal = i1;
			hittad = true;
		}
	}
	return hittad;
}

static void prov_malpunkt(void) {
	printf("TEST 4: målpunkten genar inte till grannraden (K3)\n");
	// Helfältsbana: rad 1 (0,0)->(50,0), vändning med radie 0,75 m (4 punkter),
	// rad 2 (50,1,5)->(0,1,5), rad 3 tillbaka. Radavstånd 1,5 m, tittavstånd 2,5 m.
	ROUTE_POINT r[10];
	int n = 0;
	r[n++] = rp(0, 0);
	r[n++] = rp(50, 0);
	for (int k = 1;k <= 3;k++) {
		float a = -M_PI / 2.0f + k * M_PI / 4.0f;
		r[n++] = rp(50 + 0.75f * cosf(a), 0.75f + 0.75f * sinf(a));
	}
	r[n++] = rp(50, 1.5f);
	r[n++] = rp(0, 1.5f);
	r[n++] = rp(0, 3.0f);
	r[n++] = rp(50, 3.0f);
	const ROUTE_POINT *p[10];
	for (int i = 0;i < n;i++) {
		p[i] = &r[i];
	}
	const int nseg = 8;	// m_route_look_ahead = 8

	ROUTE_POINT gm;
	APG_MAL m;
	gammalt_mal(p, nseg, 20.0f, 0.1f, 2.5f, &gm);
	apg_valj_mal(p, nseg, 20.0f, 0.1f, 2.5f, false, &m);
	printf("  mitt på rad 1 (20; 0,1): 30.32 mål (%.2f; %.2f), nu (%.2f; %.2f)\n",
			(double)gm.px, (double)gm.py, (double)m.mal.px, (double)m.mal.py);
	KOLLA(fabsf(gm.py - 1.5f) < 0.01f, "30.32 siktade på grannraden (y = %.2f)", (double)gm.py);
	KOLLA(m.hittad && m.seg == 0 && fabsf(m.mal.py) < 0.01f && m.mal.px > 22.0f,
			"nu på samma rad, framför fordonet (x = %.2f)", (double)m.mal.px);

	// Nära radens slut (radens slut inne i cirkeln): målet går vidare till vändningen/
	// nästa rad, aldrig till rad 3. (Vändningen här är snävare än tittavståndet, så pure
	// pursuit genar genom den; ZigZag i RCS väljer nu vändradie efter maskinen, H8.)
	apg_valj_mal(p, nseg, 49.0f, 0.0f, 2.5f, false, &m);
	KOLLA(m.hittad && m.seg >= 1 && m.mal.py < 2.0f, "vid radens slut ligger målet efter rad 1, inte på rad 3 (seg %d, %.2f; %.2f)",
			m.seg, (double)m.mal.px, (double)m.mal.py);
	// 1 m före radens slut (slutet utanför cirkeln): fortfarande på rad 1.
	apg_valj_mal(p, nseg, 47.0f, 0.0f, 2.5f, false, &m);
	KOLLA(m.hittad && m.seg == 0 && fabsf(m.mal.py) < 0.01f, "3 m före radens slut: målet på rad 1 (%.2f; %.2f)",
			(double)m.mal.px, (double)m.mal.py);

	// Långt från banan: ingen skärning (autopiloten tar då närmaste punkt).
	apg_valj_mal(p, nseg, 20.0f, 10.0f, 2.5f, false, &m);
	KOLLA(!m.hittad, "10 m från banan: ingen skärning");
}

/* ---------- 5. ruttslut ---------- */
static void prov_slut(void) {
	printf("TEST 5: ruttens slut (M1)\n");
	ROUTE_POINT a = rp(0, 0), b = rp(10, 0), mal;
	KOLLA(!apg_slutet_passerat(&a, &b, 8.0f, 0.0f, 0.3f), "2 m före slutet: inte slut (förut slut med tittavstånd 2,5 m)");
	KOLLA(apg_slutet_passerat(&a, &b, 9.8f, 0.0f, 0.3f), "0,2 m före: slut");
	KOLLA(apg_slutet_passerat(&a, &b, 10.1f, 0.4f, 0.3f), "passerat (bredvid linjen): slut");
	apg_mal_efter_slutet(&a, &b, 9.0f, 0.0f, 2.5f, &mal);
	KOLLA(fabsf(mal.px - 11.5f) < 0.01f && fabsf(mal.py) < 0.01f, "målet på förlängningen: (%.2f; %.2f)",
			(double)mal.px, (double)mal.py);
	// Hela fönstret inne i cirkeln och sista punkten = banans slut
	const ROUTE_POINT *p[2] = {&a, &b};
	APG_MAL m;
	apg_valj_mal(p, 1, 9.0f, 0.0f, 2.5f, true, &m);
	KOLLA(m.slutet_inne, "slutet inne i cirkeln upptäcks");
}

/* ---------- 6. skärning ---------- */
static void prov_skarning(void) {
	printf("TEST 6: skärning med nästan lodrätt segment (L5)\n");
	ROUTE_POINT a = rp(5.0f, -10.0f), b = rp(5.0000005f, 10.0f), i1, i2;
	int n = apg_cirkel_segment(5.0f, 0.0f, 2.0f, &a, &b, &i1, &i2);
	KOLLA(n == 2 && i1.py > i2.py && fabsf(i1.py - 2.0f) < 1e-3f, "två skärningar, den främre först (%d, y %.3f)", n, (double)i1.py);
	ROUTE_POINT c = rp(0, 0), d = rp(1, 0);
	KOLLA(apg_cirkel_segment(5.0f, 0.0f, 2.0f, &c, &d, &i1, &i2) == 0, "segment helt utanför: ingen skärning");
}

int main(void) {
	prov_tid();
	prov_hjartslag();
	prov_dodband();
	prov_malpunkt();
	prov_slut();
	prov_skarning();
	if (m_fel == 0) {
		printf("ALLA TESTER OK\n");
		return 0;
	}
	printf("%d FEL\n", m_fel);
	return 1;
}
