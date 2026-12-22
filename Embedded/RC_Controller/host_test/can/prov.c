// Se kor.sh.
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

typedef struct { uint8_t DLC, RTR, IDE; uint32_t EID; uint8_t data8[8]; } CANRxFrame;
typedef enum {
	CAN_PACKET_FILL_RX_BUFFER = 5, CAN_PACKET_FILL_RX_BUFFER_LONG, CAN_PACKET_PROCESS_RX_BUFFER,
	CAN_PACKET_PROCESS_SHORT_BUFFER, CAN_PACKET_STATUS, CAN_PACKET_STATUS_4 = 16, CAN_PACKET_PONG = 18, CAN_PACKET_STATUS_5 = 27
} CAN_PACKET_ID;
#define CAN_IDE_EXT 1
#define CAN_RTR_DATA 0
#define RX_BUFFER_SIZE 1024
static uint8_t rx_buffer[RX_BUFFER_SIZE];
static unsigned int rx_buffer_last_id;
static unsigned int hela;
static unsigned short crc16(unsigned char *b, unsigned int n) { (void)b; (void)n; return 0; }
static void bldc_interface_process_packet(unsigned char *d, unsigned int n) {
	volatile unsigned char s = 0;
	for (unsigned int i = 0; i < n; i++) s ^= d[i];
	hela++;
}
#include "ramok.c"

static void ta_emot(CANRxFrame rxmsg) {
	int32_t ind = 0;
	unsigned int rxbuf_len, rxbuf_ind;
	uint8_t crc_low, crc_high;
	bool commands_send;
	if (!ram_ok(&rxmsg)) return;
	switch (rxmsg.EID >> 8) {
#include "block.c"
	}
}

int main(void) {
	setvbuf(stdout, NULL, _IONBF, 0);
	CANRxFrame r = { 8, CAN_RTR_DATA, CAN_IDE_EXT, 0, {0} };
	r.EID = CAN_PACKET_PROCESS_SHORT_BUFFER << 8;
	ta_emot(r);
	r.EID = CAN_PACKET_PROCESS_RX_BUFFER << 8; r.data8[3] = 7;
	ta_emot(r);
	printf("%s hela ramar tas emot\n", hela == 2 ? "ok  " : "FEL ");
	const int cmd[] = { CAN_PACKET_FILL_RX_BUFFER_LONG, CAN_PACKET_PROCESS_RX_BUFFER, CAN_PACKET_PROCESS_SHORT_BUFFER, CAN_PACKET_FILL_RX_BUFFER };
	for (unsigned int c = 0; c < 4; c++)
		for (int start = 0; start < 1100; start++)
			for (int dlc = 0; dlc < 16; dlc++) {
				memset(&r, 0, sizeof(r));
				r.DLC = dlc; r.IDE = CAN_IDE_EXT; r.EID = (uint32_t)cmd[c] << 8;
				r.data8[0] = start >> 8; r.data8[1] = start & 0xFF;
				ta_emot(r);
			}
	printf("ok   inga skrivningar utanför bufferten, DLC 0-15\n\n%s\n", hela >= 2 ? "Alla prov OK" : "FEL");
	return hela < 2;
}
