/*
	Nödstopp på MP101:s DI1 (J18/J27), läst direkt av styrkortet.

	Byggs bara med NODSTOPP_DI1 (make ... BOARD=mp101 NODSTOPP=di1). Utan flaggan
	blir filen tom och firmwaren exakt som förut, också på MP101: utan knapp och
	pull-up flyter ingången.

	Koppling: NC-knapp mellan DI1 stift 2 (signal) och stift 3 (GND), och en pull-up
	till stift 1 (+5 V): R130 (1 kΩ, ej monterad från Upwis) eller ett motstånd i
	knappens plintar. Sluten knapp = låg = OK. Intryckt eller kabelbrott = hög = STOPP.
	DI1 är annars PWM-utgång (SERV_0, PB0); med flaggan vänds U34 (DIR låg) till ingång.

	Samma beteende som Car_Clients GPIO-nödstopp (nodstopp.cpp), men oberoende av Pi:n:
	- två höga läsningar i rad (40 ms) stoppar: autopiloten av, fart 0, hydraulik stopp,
	  och körkommandon släpps inte igenom;
	- utdragen knapp (låg i 0,5 s) ger "spärrad": körningen släpps först när föraren
	  återställer med ÅTERSTÄLL, CMD_EMERGENCY_STOP med flaggan 1 ([id][76][1]): knappen
	  ÅTERSTÄLL i RControlStation, AKTIVERA av i SentinAnt Lite/SentinAnt. Sedan 31.5
	  (riskanalysen F2, åtgärd A1 2026-12-05) släpper inget annat spärren: inte fart 0,
	  spaken i mitten eller autopilot av (skickas hela tiden i vila), och inte ett vanligt
	  [id][76] (skickas automatiskt av Car_Client, SentinAnt och stoppkanalen);
	- 31.9: VESC-kommandon (CMD_VESC_FWD, terminalen `vesc`) spärras också, utom ren läsning;
	- läget skickas som [id][143][läge] varje sekund och vid ändring (0 ok, 1 intryckt,
	  2 spärrad), samma paket som Car_Client, så RControlStation visar det.
 */

#include "nodstopp_di.h"

#ifdef NODSTOPP_DI1

#ifndef IS_ROVMCU
#error "NODSTOPP_DI1 finns bara på MP101 (BOARD=mp101)"
#endif

#include "ch.h"
#include "hal.h"
#include "conf_general.h"
#include "datatypes.h"
#include "commands.h"
#include "autopilot.h"
#include "motor_control.h"
#include "buffer.h"
#include "generator.h"
#include <string.h>

#if SERVO_VESC_ID < 0
#error "NODSTOPP_DI1: maskinen styr med PWM-servo på PB0 (DI1), välj en maskin med VESC-styrning"
#endif

#define NS_DI1_GPIO			GPIOB	// DI1 = SERV_0 = PB0 via U34
#define NS_DI1_PIN			0
#define NS_CMD_STATUS		143		// samma som Car_Clients nödstoppsstatus
#define NS_AKTIVITET_FART	10
#define NS_ATERSTALL_FLAGGA	1		// [id][76][1] = ÅTERSTÄLL, [id][76] = bara stopp
#define NS_PERIOD_MS		20
#define NS_UTDRAGEN_MS		500

typedef enum {
	NS_OK = 0,
	NS_INTRYCKT = 1,
	NS_SPARRAD = 2,
} NS_LAGE;

static volatile NS_LAGE m_lage = NS_SPARRAD;	// börja spärrat, som Car_Client
static THD_WORKING_AREA(nodstopp_thread_wa, 512);
static THD_FUNCTION(nodstopp_thread, arg);
static THD_WORKING_AREA(meddela_thread_wa, 512);
static THD_FUNCTION(meddela_thread, arg);

static void skicka_lage(void) {
	unsigned char buf[3];
	buf[0] = main_id;
	buf[1] = NS_CMD_STATUS;
	buf[2] = (unsigned char)m_lage;
	commands_send_packet(buf, 3);
}

// Bara läget: texterna och paketet skickas av meddela_thread. USB-sändningen väntar utan
// tidsgräns om Pi:n inte läser, och låg förut i nödstoppstråden: då lästes inte ens knappen
// (granskningen 2026-12-22).
static void satt_lage(NS_LAGE lage) {
	m_lage = lage;
}

static void stoppa(void) {
	// 30.33 (granskningen H2): allt direkt, även en pågående bandvagnsvändning och
	// styrmotorn (förut motor_rc_adv(fart 0), som ignoreras under vändningen).
	motor_test_spin_avbryt();
	motor_nodstopp();
	generator_nodstopp();
}

void nodstopp_di_init(void) {
	palClearPad(GPIOE, 4);	// DIR_U34 låg: DI1-kontakten -> STM32
	palSetPadMode(NS_DI1_GPIO, NS_DI1_PIN, PAL_MODE_INPUT);
	chThdCreateStatic(nodstopp_thread_wa, sizeof(nodstopp_thread_wa), NORMALPRIO + 1, nodstopp_thread, NULL);
	chThdCreateStatic(meddela_thread_wa, sizeof(meddela_thread_wa), NORMALPRIO, meddela_thread, NULL);
}

static THD_FUNCTION(meddela_thread, arg) {
	(void)arg;
	chRegSetThreadName("Nodstopp medd");

	NS_LAGE visat = m_lage;
	systime_t senast_skickat = chVTGetSystemTimeX();

	commands_printf("Nödstopp DI1: styrkortet startat, tryck ÅTERSTÄLL (eller AKTIVERA av) innan körning tillåts");
	skicka_lage();

	for (;;) {
		const NS_LAGE lage = m_lage;
		if (lage != visat) {
			visat = lage;
			commands_printf("%s", lage == NS_INTRYCKT ? "NÖDSTOPP INTRYCKT (DI1) — körningen stoppad" :
					lage == NS_SPARRAD ? "Nödstopp utdraget. Tryck ÅTERSTÄLL (eller AKTIVERA av) innan du kör igen" :
					"Nödstopp: ÅTERSTÄLLT, körning tillåten");
			skicka_lage();
			senast_skickat = chVTGetSystemTimeX();
		} else if (chVTTimeElapsedSinceX(senast_skickat) >= MS2ST(1000)) {
			skicka_lage();
			senast_skickat = chVTGetSystemTimeX();
		}
		chThdSleepMilliseconds(NS_PERIOD_MS);
	}
}

static THD_FUNCTION(nodstopp_thread, arg) {
	(void)arg;
	chRegSetThreadName("Nodstopp DI1");

	int bruten_i_rad = 0;
	systime_t sluten_sedan = chVTGetSystemTimeX();
	systime_t senast_stoppat = 0;

	for (;;) {
		const bool bruten = palReadPad(NS_DI1_GPIO, NS_DI1_PIN) != 0;

		if (bruten) {
			sluten_sedan = chVTGetSystemTimeX();
			if (++bruten_i_rad >= 2 && m_lage != NS_INTRYCKT) {
				satt_lage(NS_INTRYCKT);
				stoppa();
				senast_stoppat = chVTGetSystemTimeX();
			}
		} else {
			bruten_i_rad = 0;
			if (m_lage == NS_INTRYCKT && chVTTimeElapsedSinceX(sluten_sedan) > MS2ST(NS_UTDRAGEN_MS)) {
				satt_lage(NS_SPARRAD);
			}
		}

		if (m_lage == NS_INTRYCKT && chVTTimeElapsedSinceX(senast_stoppat) >= MS2ST(200)) {
			stoppa();
			senast_stoppat = chVTGetSystemTimeX();
		}

		chThdSleepMilliseconds(NS_PERIOD_MS);
	}
}

/*
 * 31.9: får VESC-kommandot (CMD_VESC_FWD, VESC Tools protokoll) gå igenom under nödstopp? Bara
 * ren läsning, även inuti COMM_FORWARD_CAN. Allt annat spärras: duty, ström, varv, provsnurr och
 * motormätning, inställningar, terminal, och COMM_ALIVE (håller en motor igång).
 */
static bool vesc_ar_lasning(const unsigned char *d, unsigned int len) {
	while (len >= 3 && d[0] == COMM_FORWARD_CAN) {
		d += 2;		// [34][CAN-ID][kommandot]
		len -= 2;
	}
	if (len < 1) {
		return false;
	}
	switch (d[0]) {
	case COMM_FW_VERSION:
	case COMM_GET_VALUES:
	case COMM_GET_MCCONF:
	case COMM_GET_MCCONF_DEFAULT:
	case COMM_GET_APPCONF:
	case COMM_GET_APPCONF_DEFAULT:
	case COMM_GET_DECODED_PPM:
	case COMM_GET_DECODED_ADC:
	case COMM_GET_DECODED_CHUK:
	case COMM_GET_VALUES_SETUP:
	case COMM_GET_VALUES_SELECTIVE:
	case COMM_GET_VALUES_SETUP_SELECTIVE:
	case COMM_PING_CAN:
	case COMM_GET_IMU_DATA:
		return true;
	default:
		return false;
	}
}

/** 31.9: nästa ord i terminalraden (skilda av blanksteg, som strtok i terminal.c). */
static unsigned int nasta_ord(const unsigned char *d, unsigned int len, unsigned int *pos, unsigned int *start) {
	while (*pos < len && d[*pos] == ' ') {
		(*pos)++;
	}
	*start = *pos;
	while (*pos < len && d[*pos] != ' ' && d[*pos] != '\0') {
		(*pos)++;
	}
	return *pos - *start;
}

/** 31.9: är terminalraden `vesc ...` något annat än ett av de kommandon som bara läser? */
static bool terminal_vesc_sparras(const unsigned char *d, unsigned int len) {
	static const char *las[] = {"fault", "faults", "hw_status", "ping", "help"};
	unsigned int pos = 0, s;
	if (nasta_ord(d, len, &pos, &s) != 4 || memcmp(d + s, "vesc", 4) != 0) {
		return false;
	}
	const unsigned int n = nasta_ord(d, len, &pos, &s);
	const unsigned int ord = s;
	if (nasta_ord(d, len, &pos, &s) != 0) {
		return true;	// argument: inget av läskommandona har det
	}
	for (unsigned int i = 0;i < sizeof(las) / sizeof(las[0]);i++) {
		if (n == strlen(las[i]) && memcmp(d + ord, las[i], n) == 0) {
			return false;
		}
	}
	return true;
}

/** 31.9: säg till varför VESC-kommandot inte gick fram (högst en gång per sekund, VESC Tool frågar ofta). */
static void meddela_vesc_sparrad(void) {
	static systime_t senast = 0;
	static bool sagt = false;
	if (!sagt || chVTTimeElapsedSinceX(senast) >= MS2ST(1000)) {
		sagt = true;
		senast = chVTGetSystemTimeX();
		commands_printf("Nödstopp: VESC-kommandot SPÄRRAT (bara läsning går). %s",
				m_lage == NS_INTRYCKT ? "Dra ut knappen och tryck ÅTERSTÄLL" : "Tryck ÅTERSTÄLL först");
	}
}

bool nodstopp_di_sparrar(uint8_t packet_id, const unsigned char *data, unsigned int len) {
	if (m_lage == NS_OK) {
		return false;
	}

	bool stopp = false;		// kommandot betyder "stå still"
	bool korning = false;	// kommandot kan få roboten att röra sig
	int32_t ind = 1;

	switch (packet_id) {
	case CMD_AP_SET_ACTIVE:
		stopp = len >= 1 && data[0] == 0;
		korning = !stopp;
		break;
	case CMD_RC_CONTROL_ADV:
		// Bara "fart = 0" släpps igenom.
		stopp = len >= 5 && data[0] == NS_AKTIVITET_FART && buffer_get_int32(data, &ind) == 0;
		korning = !stopp;
		break;
	case CMD_RC_CONTROL:
		// RControlStations Stopp: broms eller gas 0. Spärras medan knappen är intryckt
		// (kommandot styr även), men räknas som stoppkommando efteråt.
		stopp = len >= 5 && (data[0] == RC_MODE_CURRENT_BRAKE || buffer_get_int32(data, &ind) == 0);
		korning = true;
		break;
	case CMD_EMERGENCY_STOP:
		// Stoppar allt (commands.c). Med flaggan 1 är det ÅTERSTÄLL, som släpper spärren nedan.
		stopp = true;
		break;
	case CMD_IO_BOARD_SET_PWM_DUTY:
	case CMD_IO_BOARD_SET_VALVE:
	case CMD_HYDRAULIC_MOVE:
	case CMD_SET_SERVO_DIRECT:
	case CMD_STATE_CONTROL_ENABLE:
	case CMD_STATE_CONTROL_TARGET:
	case CMD_TEST_SPIN_VESC:
		korning = true;
		break;
	case CMD_GENERATOR:
		// Elverket: start och automatik spärras, status/stopp går igenom.
		korning = len >= 1 && (data[0] == 1 || data[0] == 3);
		break;
	case CMD_VESC_FWD:
		// 31.9: VESC Tool gick förbi spärren och kunde köra motorerna.
		korning = !vesc_ar_lasning(data, len);
		if (korning) {
			meddela_vesc_sparrad();
		}
		break;
	case CMD_TERMINAL_CMD:
		korning = terminal_vesc_sparras(data, len);
		if (korning) {
			meddela_vesc_sparrad();
		}
		break;
	default:
		break;
	}

	(void)stopp;	// stoppkommandon går igenom (korning är falskt för dem) men släpper inget

	// Bara en uttrycklig återställning släpper spärren (A1): [id][76][1] skickas av ÅTERSTÄLL
	// i RControlStation och av SentinAnt Lite/SentinAnt när föraren slår av AKTIVERA.
	if (m_lage == NS_SPARRAD && packet_id == CMD_EMERGENCY_STOP && len >= 1 && data[0] == NS_ATERSTALL_FLAGGA) {
		satt_lage(NS_OK);
		return false;
	}

	return korning;
}

#endif	// NODSTOPP_DI1

bool nodstopp_di_tillater_start(void) {
#ifdef NODSTOPP_DI1
	return m_lage == NS_OK;
#else
	return true;
#endif
}
