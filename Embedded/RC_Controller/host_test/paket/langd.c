// Se kor.sh. Kör början av commands_process_packet (fram till tolkningen) med för korta paket.
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

typedef enum {
	CMD_AP_SET_ACTIVE = 59, CMD_KB_SET_ACTIVE = 101, CMD_IO_BOARD_SET_PWM_DUTY = 86, CMD_IO_BOARD_SET_VALVE = 87,
	CMD_HYDRAULIC_MOVE = 88, CMD_RC_CONTROL = 121, CMD_SET_SERVO_DIRECT = 122, CMD_RC_CONTROL_ADV = 125,
	CMD_SET_POS = 1000, CMD_SET_POS_ACK, CMD_SET_ENU_REF, CMD_ANNAT
} CMD_PACKET;
#define RTCM3PREAMB 0xD3
#define ID_ALL 255
#define ID_VEHICLE_CLIENT 254
typedef int rtcm3_state;
static rtcm3_state m_rtcm_state;
static int main_id = 4;
static void rtcm3_input_data(uint8_t d, rtcm3_state *s) { (void)d; (void)s; }
static bool tolkad;
static unsigned int kvar;
#include "klipp.c"
#include "borjan.c"
		tolkad = true;
		kvar = len;
		(void)packet_id;
	}
}

int main(void) {
	int fel = 0;
#define PROV(namn, v) do { if (v) printf("ok   %s\n", namn); else { printf("FEL  %s\n", namn); fel++; } } while (0)
	unsigned char *d = (unsigned char[]){4, 120};
	tolkad = false; commands_process_packet(d, 1, 0);
	PROV("paket med bara [id] kastas", !tolkad);
	tolkad = false; commands_process_packet(d, 2, 0);
	PROV("[id][120] tolkas, 0 databyte", tolkad && kvar == 0);
	PROV("gas och styrning kräver alla byte", kortaste_data(CMD_RC_CONTROL) == 9 && kortaste_data(CMD_RC_CONTROL_ADV) == 5);
	PROV("autopilot av räcker med en byte", kortaste_data(CMD_AP_SET_ACTIVE) == 1);
	PROV("övriga kommandon oförändrade", kortaste_data(CMD_ANNAT) == 0);
	printf(fel ? "\n%d FEL\n" : "\nAlla prov OK\n", fel);
	return fel != 0;
}
