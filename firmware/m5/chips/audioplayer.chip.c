// Wokwi custom chip: minimal N9301 (M5 Unit AudioPlayer) behaviour over UART, 9600 8N1.
// Logs every frame, acknowledges play-by-path with a "track started" frame, answers play-state queries,
// and "finishes" a track 8 s after it started. No audio: OUT is just a pin so the diagram can show the cable.
#include "wokwi-api.h"
#include <stdio.h>
#include <string.h>

typedef struct { uart_dev_t uart; uint8_t buf[40]; uint8_t len; int playing; uint16_t track; timer_t end_timer; } chip_t;

static void send(chip_t* c, uint8_t cmd, const uint8_t* data, uint8_t n) {
  uint8_t f[40]; uint8_t k = 0; uint16_t sum = 0;
  f[k++] = cmd; f[k++] = (uint8_t)~cmd; f[k++] = n;
  for (uint8_t i = 0; i < n; i++) f[k++] = data[i];
  for (uint8_t i = 0; i < k; i++) sum += f[i];
  f[k++] = sum & 0xFF;
  uart_write(c->uart, f, k);
}

static void track_end(void* user) {
  chip_t* c = (chip_t*)user; c->playing = 0; printf("[audioplayer] track %u finished\n", c->track);
}

static void on_frame(chip_t* c) {
  uint8_t cmd = c->buf[0], n = c->buf[2]; const uint8_t* d = c->buf + 3;
  if (cmd == 0x04 && d[0] == 0x07) {               // play path
    char path[32]; uint8_t m = n - 1; if (m > 31) m = 31; memcpy(path, d + 1, m); path[m] = 0;
    c->playing = 1; c->track++;
    printf("[audioplayer] play %s (track %u)\n", path, c->track);
    uint8_t r[] = { 0x0E, (uint8_t)(c->track >> 8), (uint8_t)c->track }; send(c, 0x04, r, 3);
    timer_start(c->end_timer, 8000000, false);
  } else if (cmd == 0x04 && d[0] == 0x00) {        // query state
    uint8_t r[] = { 0x00, (uint8_t)(c->playing ? 1 : 0) }; send(c, 0x04, r, 2);
  } else if (cmd == 0x04 && d[0] == 0x14) { c->playing = 0; printf("[audioplayer] stop\n"); timer_stop(c->end_timer); }
  else if (cmd == 0x06 && d[0] == 0x01) printf("[audioplayer] volume %u\n", d[1]);
  else if (cmd == 0x0B && d[0] == 0x01) printf("[audioplayer] loop mode %u\n", d[1]);
  else printf("[audioplayer] cmd %02X len %u\n", cmd, n);
}

static void on_rx(void* user, uint8_t byte) {
  chip_t* c = (chip_t*)user;
  if (c->len < sizeof c->buf) c->buf[c->len++] = byte;
  if (c->len >= 3) {
    uint8_t total = 3 + c->buf[2] + 1;
    if (c->len == total) { on_frame(c); c->len = 0; }
    else if (c->len > total || total > sizeof c->buf) c->len = 0;
  }
}

void chip_init(void) {
  static chip_t chip; memset(&chip, 0, sizeof chip);
  uart_config_t cfg = { .user_data = &chip, .rx = pin_init("RX", INPUT), .tx = pin_init("TX", OUTPUT), .baud_rate = 9600, .rx_data = on_rx, .write_done = NULL };
  chip.uart = uart_init(&cfg);
  timer_config_t tc = { .callback = track_end, .user_data = &chip };
  chip.end_timer = timer_init(&tc);
  printf("[audioplayer] ready\n");
}
