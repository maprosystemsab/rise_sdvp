// Se kor.sh.
#include <setjmp.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#define THD_FUNCTION(n, a) void n(void *a)
#define SERIAL_RX_BUFFER_SIZE 20000
typedef uint32_t eventmask_t;
typedef int rtcm3_state;
static uint8_t m_serial_rx_buffer[SERIAL_RX_BUFFER_SIZE];
static int m_serial_rx_read_pos, m_serial_rx_write_pos, iDebug, avkodade, sista_len, vantat;
static rtcm3_state m_rtcm_state;
static void *process_tp;
static jmp_buf klar;
static void chRegSetThreadName(const char *n) { (void)n; }
static void *chThdGetSelfX(void) { return 0; }
static void chEvtWaitAny(eventmask_t m) { (void)m; if (vantat++) longjmp(klar, 1); }
static void commands_printf(const char *f, ...) { (void)f; }
static int rtcm3_input_data(uint8_t d, rtcm3_state *s) { (void)d; (void)s; return -1; }
static bool pos_input_nmea(const char *d) { (void)d; return false; }
static void commands_send_nmea(unsigned char *d, unsigned int n) { (void)d; (void)n; }
static void ubx_decode(uint8_t c, uint8_t i, uint8_t *m, int len) { (void)c; (void)i; (void)m; avkodade++; sista_len = len; }
static void reset_decoder_state(void) {}
#include "klipp.c"
static void lagg(uint8_t c) { m_serial_rx_buffer[m_serial_rx_write_pos++] = c; }
static void ram(int len, bool tappa_klassen) {
	uint8_t a = 0, b = 0, h[4] = { 0x01, 0x07, (uint8_t)len, (uint8_t)(len >> 8) };
	lagg(0xB5); lagg(0x62);
	for (int i = 0; i < 4 + len; i++) {
		uint8_t c = i < 4 ? h[i] : 0xFF;
		a += c; b += a;
		if (!(tappa_klassen && i == 0)) lagg(c);
	}
	lagg(a); lagg(b);
}
int main(void) {
	setvbuf(stdout, NULL, _IONBF, 0);
	int fel = 0;
	ram(92, false);
	ram(92, true);					// klassbyten tappad: längden blir 0xFF00
	for (int i = 0; i < 10000; i++) lagg(0x55);
	lagg('\n');
	ram(100, false);				// mottagaren hittar tillbaka
	if (!setjmp(klar)) process_thread(0);
	bool ok = avkodade == 2 && sista_len == 100;
	printf("%s hel ram, trasig längd (65280), hel ram: %d avkodade\n", ok ? "ok  " : (fel++, "FEL "), avkodade);
	(void)process_tp;
	printf(fel ? "\n%d FEL\n" : "\nAlla prov OK\n", fel);
	return fel;
}
