// Prov för comm_usb.c (se kor.sh). Kön är 256 byte som SERIAL_USB_BUFFERS_SIZE; Pi:n läser bara när `laser`.
#include <stdio.h>
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include <setjmp.h>

#define RTCM3PREAMB 0xD3
#define CMD_PI_LIV 153
#define MS2ST(ms) ((ms) * 10)
#define chSysLock()
#define chSysUnlock()
typedef struct { int fyllt; } ko_t;
static struct { ko_t oqueue; } SDU1;
#define chOQIsFullI(q) ((q)->fyllt >= 256)
static bool laser = true;
static int vantat_ms = 0;
static size_t chnWriteTimeout(void *ip, const uint8_t *b, size_t n, int tick) {
	(void)ip; (void)b;
	for (size_t w = 0; w < n; w++) {
		if (SDU1.oqueue.fyllt >= 256) {
			if (!laser) { vantat_ms += tick / 10; return w; }
			SDU1.oqueue.fyllt = 0;
		}
		SDU1.oqueue.fyllt++;
	}
	return n;
}
static volatile bool usb_star = false;
static int hord = 0, liv = 0, tolkat = 0;
static void generator_pi_hord(bool l) { hord++; liv += l; }
static void comm_usb_send_packet(unsigned char *d, unsigned int l) { (void)d; (void)l; }
static void commands_process_packet(unsigned char *d, unsigned int l, void (*f)(unsigned char *, unsigned int)) { (void)d; (void)l; (void)f; tolkat++; }
// Lästråden: tre byte från Pi:n, sedan hoppar provet ut
#define SERIAL_RX_BUFFER_SIZE 2048
#define THD_FUNCTION(n, a) void n(void *a)
#define chRegSetThreadName(n)
typedef uint32_t eventmask_t;
static uint8_t serial_rx_buffer[SERIAL_RX_BUFFER_SIZE];
static volatile int serial_rx_write_pos = 0;
static int process_tp = 0;
static jmp_buf ut;
static int kvar = 0;
#define chEvtSignal(tp, m) do { (void)(tp); } while (0)
static int chSequentialStreamRead(void *ip, uint8_t *b, int n) { (void)ip; (void)n; if (kvar-- <= 0) longjmp(ut, 1); *b = 2; return 1; }
#include "klipp.c"

static int fel = 0;
#define PROV(namn, villkor) do { if (villkor) printf("ok   %s\n", namn); else { printf("FEL  %s\n", namn); fel++; } } while (0)

int main(void) {
	unsigned char b[1024] = {0};
	send_packet(b, 1000);
	PROV("Pi:n läser: långt paket går ut utan väntan", vantat_ms == 0 && !usb_star);
	laser = false;
	for (int i = 0; i < 50; i++) send_packet(b, 100);
	PROV("Pi:n läser inte: 50 paket väntar sammanlagt högst 0,1 s", vantat_ms == 100 && usb_star);
	laser = true; SDU1.oqueue.fyllt = 0; vantat_ms = 0;
	send_packet(b, 100);
	PROV("Pi:n läser igen: nästa paket går ut", !usb_star && SDU1.oqueue.fyllt == 100 && vantat_ms == 0);

	unsigned char p[2] = {255, 153}; process_packet(p, 2);
	PROV("livssignalen slår på Pi-vakten", hord == 1 && liv == 1 && tolkat == 1);
	kvar = 3; if (!setjmp(ut)) serial_read_thread(0);
	PROV("byte från Pi:n räknas som kontakt redan i lästråden (tolkningen upptagen)", hord == 4 && liv == 1 && tolkat == 1);
	unsigned char q[2] = {255, 120}; process_packet(q, 2);
	unsigned char r[3] = {RTCM3PREAMB, 153, 0}; process_packet(r, 3);
	unsigned char k[1] = {255}; process_packet(k, 1);
	PROV("annan trafik (tillståndsfråga, RTCM, kort paket) är inte livssignal", hord == 4 && liv == 1);
	printf(fel ? "\n%d FEL\n" : "\nAlla prov OK\n", fel);
	return fel ? 1 : 0;
}
