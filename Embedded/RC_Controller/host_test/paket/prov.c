// Se kor.sh.
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "packet.h"

void state_control_update(void) {}

static int mottagna, fel;
static unsigned int langd;
static unsigned char ut[PACKET_MAX_PL_LEN + 6], in[PACKET_MAX_PL_LEN], data[PACKET_MAX_PL_LEN];
static unsigned int ut_len;
static void skicka(unsigned char *d, unsigned int len) { memcpy(ut, d, len); ut_len = len; }
static void ta_emot(unsigned char *d, unsigned int len) { mottagna++; langd = len; memcpy(in, d, len); }

int main(void) {
	packet_init(skicka, ta_emot, 0);
	for (unsigned int i = 0; i < sizeof(data); i++) data[i] = (unsigned char)(i * 7 + 3);
	int borta = 0;
	for (unsigned int len = 1; len <= PACKET_MAX_PL_LEN; len++) {
		mottagna = 0;
		packet_send_packet(data, len, 0);
		for (unsigned int i = 0; i < ut_len; i++) packet_process_byte(ut[i], 0);
		if (mottagna != 1 || langd != len || memcmp(in, data, len)) {
			printf("FEL  paket med %u byte kom inte fram\n", len);
			borta++;
			for (int i = 0; i < 5; i++) packet_timerfunc();	// mottagaren börjar om
		}
	}
	if (borta) fel++; else printf("ok   alla längder 1-%d kommer fram hela\n", PACKET_MAX_PL_LEN);
	printf(fel ? "\n%d FEL\n" : "\nAlla prov OK\n", fel);
	return fel != 0;
}
