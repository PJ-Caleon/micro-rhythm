#ifndef SSD1306_DRIVER_H
#define SSD1306_DRIVER_H

#include <stdint.h>

#define SSD1306_ADDR 0x3Cu
#define SSD1306_W 128
#define SSD1306_H 64
#define SSD1306_BYTES (SSD1306_W * SSD1306_H / 8)

int ssd1306_init(void);

void ssd1306_clear(void);
void ssd1306_pixel(int x, int y, int on);
void ssd1306_fill_rect(int x, int y, int w, int h, int on);
void ssd1306_blit(int x, int y, int w, int h, const uint8_t *bitmap);
void ssd1306_text(int x, int y, const char *s);
int ssd1306_swap(void);

#endif
