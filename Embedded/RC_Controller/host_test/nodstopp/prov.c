// Prov för nodstopp_di_sparrar (se kor.sh). Värdena nedan är desamma som i datatypes.h.
#include <stdio.h>
#include <stdint.h>
#include <stdbool.h>
#include <string.h>

typedef enum { NS_OK = 0, NS_INTRYCKT = 1, NS_SPARRAD = 2 } NS_LAGE;
#define NS_AKTIVITET_FART 10
#define NS_ATERSTALL_FLAGGA 1
enum { RC_MODE_CURRENT = 0, RC_MODE_DUTY, RC_MODE_PID, RC_MODE_CURRENT_BRAKE };
enum {
	CMD_TERMINAL_CMD = 1, CMD_VESC_FWD = 50, CMD_AP_SET_ACTIVE = 59, CMD_EMERGENCY_STOP = 76, CMD_IO_BOARD_SET_PWM_DUTY = 86,
	CMD_IO_BOARD_SET_VALVE = 87, CMD_HYDRAULIC_MOVE = 88, CMD_HEARTBEAT = 89, CMD_RC_CONTROL = 121,
	CMD_SET_SERVO_DIRECT = 122, CMD_RC_CONTROL_ADV = 125, CMD_STATE_CONTROL_ENABLE = 132,
	CMD_STATE_CONTROL_TARGET = 133, CMD_TEST_SPIN_VESC = 142, CMD_GENERATOR = 152
};

enum {	// VESC (COMM_PACKET_ID)
	COMM_FW_VERSION = 0, COMM_GET_VALUES = 4, COMM_GET_MCCONF = 14, COMM_GET_MCCONF_DEFAULT = 15,
	COMM_GET_APPCONF = 17, COMM_GET_APPCONF_DEFAULT = 18, COMM_GET_DECODED_PPM = 31, COMM_GET_DECODED_ADC = 32,
	COMM_GET_DECODED_CHUK = 33, COMM_FORWARD_CAN = 34, COMM_GET_VALUES_SETUP = 47,
	COMM_GET_VALUES_SELECTIVE = 50, COMM_GET_VALUES_SETUP_SELECTIVE = 51, COMM_PING_CAN = 62, COMM_GET_IMU_DATA = 65
};
static int meddelat = 0;
static void meddela_vesc_sparrad(void) { meddelat++; }

static NS_LAGE m_lage;
static void satt_lage(NS_LAGE lage) { m_lage = lage; }
static int32_t buffer_get_int32(const unsigned char *b, int32_t *ind) {
	int32_t v = ((uint32_t)b[*ind] << 24) | ((uint32_t)b[*ind + 1] << 16) | ((uint32_t)b[*ind + 2] << 8) | b[*ind + 3];
	*ind += 4;
	return v;
}

#include "klipp.c"

static int fel = 0;
#define PROV(namn, villkor) do { if (villkor) printf("ok   %s\n", namn); else { printf("FEL  %s\n", namn); fel++; } } while (0)

// [aktivitet][int32 värde*1e?] som CMD_RC_CONTROL_ADV, data utan [id][cmd]
static bool adv(int aktivitet, int32_t v) {
	unsigned char d[5] = { (unsigned char)aktivitet, (unsigned char)(v >> 24), (unsigned char)(v >> 16), (unsigned char)(v >> 8), (unsigned char)v };
	return nodstopp_di_sparrar(CMD_RC_CONTROL_ADV, d, 5);
}
static bool rc(int mode, int32_t v) {
	unsigned char d[9] = { (unsigned char)mode, (unsigned char)(v >> 24), (unsigned char)(v >> 16), (unsigned char)(v >> 8), (unsigned char)v, 0, 0, 0, 0 };
	return nodstopp_di_sparrar(CMD_RC_CONTROL, d, 9);
}
static bool ap(int pa) { unsigned char d[2] = { (unsigned char)pa, 0 }; return nodstopp_di_sparrar(CMD_AP_SET_ACTIVE, d, 2); }
static bool nod(void) { return nodstopp_di_sparrar(CMD_EMERGENCY_STOP, 0, 0); }
static bool aterstall(void) { unsigned char d[1] = { 1 }; return nodstopp_di_sparrar(CMD_EMERGENCY_STOP, d, 1); }

static bool fwd(const char *b, unsigned int n) { return nodstopp_di_sparrar(CMD_VESC_FWD, (const unsigned char *)b, n); }
static bool term(const char *t) { return nodstopp_di_sparrar(CMD_TERMINAL_CMD, (const unsigned char *)t, strlen(t)); }

// 31.9: VESC Tool och `vesc` i terminalen under nödstopp
static void vesc_prov(const char *namn) {
	printf("-- VESC, %s\n", namn);
	int slapp = 0, las = 0;
	for (int k = 0; k < 256; k++) {
		const char b[6] = { (char)k, 0, 0, 1, 0, 0 };
		if (k != 34 && !fwd(b, 6)) {
			slapp++;
			las += k == 0 || k == 4 || k == 14 || k == 15 || k == 17 || k == 18 || (k >= 31 && k <= 33) || k == 47 || k == 50 || k == 51 || k == 62 || k == 65;
		}
	}
	PROV("av alla 256 kommandon går bara de 14 läsande igenom", slapp == 14 && las == 14);
	PROV("duty via CAN (34) spärras", fwd("\x22\x7d\x05\0\1\0\0", 7));
	PROV("duty i dubbel CAN-vidarebefordran spärras", fwd("\x22\x7d\x22\x5e\x05\0\1", 7));
	PROV("läsning via CAN går igenom", !fwd("\x22\x7d\x04", 3));
	PROV("tomt och avklippt spärras", fwd("", 0) && fwd("\x22\x7d", 2));
	PROV("terminal: vesc foc_openloop spärras", term("vesc foc_openloop 10 1000"));
	PROV("terminal: extra blanksteg spärras", term("  vesc   openloop 5"));
	PROV("terminal: bara vesc spärras", term("vesc") && term("vesc "));
	PROV("terminal: läsord med argument spärras", term("vesc faults 1"));
	PROV("terminal: vesc faults/hw_status går igenom", !term("vesc faults") && !term(" vesc  hw_status "));
	PROV("terminal: annat går igenom", !term("gen") && !term("vescx") && !term("") && !term("vinkel"));
}

int main(void) {
	// OK: inget spärras.
	m_lage = NS_OK;
	PROV("OK: körning går igenom", !adv(10, 300000) && !ap(1));

	PROV("OK: VESC-kommandon går igenom utan besked", !fwd("\x05\0\1\0\0", 5) && !term("vesc foc_openloop 10 1000") && meddelat == 0);
	m_lage = NS_INTRYCKT; vesc_prov("intryckt");
	m_lage = NS_SPARRAD; vesc_prov("spärrad");
	PROV("besked skickas", meddelat > 0);

	// Intryckt: körning spärras, stopp går igenom, spärren står kvar även efter 76.
	m_lage = NS_INTRYCKT;
	PROV("intryckt: fart spärras", adv(10, 300000));
	PROV("intryckt: styrning spärras", adv(11, 0));
	PROV("intryckt: autopilot på spärras", ap(1));
	PROV("intryckt: fart 0 går igenom", !adv(10, 0));
	PROV("intryckt: autopilot av går igenom", !ap(0));
	PROV("intryckt: 76 går igenom", !nod());
	PROV("intryckt: 76 släpper inte medan knappen är intryckt", m_lage == NS_INTRYCKT);
	PROV("intryckt: ÅTERSTÄLL [76][1] släpper inte heller", !aterstall() && m_lage == NS_INTRYCKT);

	// Spärrad (knappen ute): stoppkommandon går igenom men släpper INTE spärren (A1).
	m_lage = NS_SPARRAD;
	PROV("spärrad: fart 0 går igenom", !adv(10, 0));
	PROV("spärrad: fart 0 släpper inte spärren", m_lage == NS_SPARRAD);
	PROV("spärrad: autopilot av går igenom", !ap(0));
	PROV("spärrad: autopilot av släpper inte spärren", m_lage == NS_SPARRAD);
	PROV("spärrad: RCS broms spärras och släpper inte", rc(RC_MODE_CURRENT_BRAKE, 0) && m_lage == NS_SPARRAD);
	PROV("spärrad: RCS gas 0 spärras och släpper inte", rc(RC_MODE_CURRENT, 0) && m_lage == NS_SPARRAD);
	PROV("spärrad: fart spärras fortfarande", adv(10, 300000));
	PROV("spärrad: autopilot på spärras fortfarande", ap(1));

	// Ett vanligt stopp (76 utan flagga) skickas också automatiskt (Car_Client, SentinAnt,
	// stoppkanalen) och får aldrig släppa spärren (säkerhetsgranskningen 2026-12-05).
	PROV("spärrad: 76 går igenom", !nod());
	PROV("spärrad: 76 utan flagga släpper INTE", m_lage == NS_SPARRAD);
	// ÅTERSTÄLL [76][1]: spärren släpps, kommandot självt går igenom (stoppar allt), sedan går körning.
	PROV("spärrad: ÅTERSTÄLL går igenom", !aterstall());
	PROV("spärrad: ÅTERSTÄLL släpper spärren", m_lage == NS_OK);
	PROV("efter ÅTERSTÄLL: körning går igenom", !adv(10, 300000));

	printf(fel ? "\n%d FEL\n" : "\nAlla prov OK\n", fel);
	return fel ? 1 : 0;
}
