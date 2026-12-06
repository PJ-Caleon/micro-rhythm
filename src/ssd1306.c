#include "ssd1306.h"
#include "font.h"
#include "i2c.h"

#define HDR 13u
static const uint8_t frame_hdr[HDR] = {0x80, 0x21, 0x80, 0x00, 0x80, 0x7F, 0x80,
                                       0x22, 0x80, 0x00, 0x80, 0x07, 0x40};

static uint8_t fb[2][HDR + SSD1306_BYTES];
static uint8_t back = 0;

static const uint8_t init_cmds[] = {
    0x00,       // control byte: everything after this is a command
    0xAE,       // display off
    0xD5, 0x80, // clock divide
    0xA8, 0x3F, // 64 rows
    0xD3, 0x00, // display offset
    0x40,       // start line 0
    0x8D, 0x14, // charge pump on
    0x20, 0x00, // HORIZONTAL addressing mode
    0xA1,       // flip horizontally   (use 0xA0 if the picture is mirrored)
    0xC8,       // flip vertically     (use 0xC0 if the picture is upside down)
    0xDA, 0x12, // COM pins for 128x64
    0x81, 0xCF, // contrast
    0xD9, 0xF1, // pre-charge
    0xDB, 0x40, // VCOMH
    0xA4,       // show RAM contents
    0xA6,       // normal (not inverted)
    0xAF        // display on
};

int ssd1306_init(void) {
  for (uint32_t b = 0; b < 2u; b++) {
    for (uint32_t i = 0; i < HDR; i++) {
      fb[b][i] = frame_hdr[i];
    }
  }
  ssd1306_clear();
  if (i2c_write_dma(SSD1306_ADDR, init_cmds, sizeof init_cmds) != 0) {
    return -1;
  }
  return ssd1306_swap();
}

void ssd1306_clear(void) {
  uint8_t *p = &fb[back][HDR];
  for (uint32_t i = 0; i < SSD1306_BYTES; i++) {
    p[i] = 0u;
  }
}

void ssd1306_pixel(int x, int y, int on) {
  if ((unsigned)x >= SSD1306_W || (unsigned)y >= SSD1306_H) {
    return;
  }
  uint8_t *p = &fb[back][HDR + x + (y >> 3) * SSD1306_W];
  if (on) {
    *p |= (uint8_t)(1u << (y & 7));
  } else {
    *p &= (uint8_t)~(1u << (y & 7));
  }
}

void ssd1306_fill_rect(int x, int y, int w, int h, int on) {
  for (int j = 0; j < h; j++) {
    for (int i = 0; i < w; i++) {
      ssd1306_pixel(x + i, y + j, on);
    }
  }
}

void ssd1306_blit(int x, int y, int w, int h, const uint8_t *bitmap) {
  int row_bytes = (w + 7) / 8;
  for (int j = 0; j < h; j++) {
    for (int i = 0; i < w; i++) {
      uint8_t byte = bitmap[j * row_bytes + (i >> 3)];
      if (byte & (0x80u >> (i & 7))) {
        ssd1306_pixel(x + i, y + j, 1);
      }
    }
  }
}

void ssd1306_text(int x, int y, const char *s) {
  while (*s) {
    const uint8_t *g = font_glyph(*s++);
    for (int col = 0; col < 5; col++) {
      for (int row = 0; row < 7; row++) {
        if ((g[col] >> row) & 1u) {
          ssd1306_pixel(x + col, y + row, 1);
        }
      }
    }
    x += 6;
  }
}

int ssd1306_swap(void) {
  uint8_t front = back;
  back ^= 1u;
  return i2c_write_dma(SSD1306_ADDR, fb[front], sizeof fb[front]);
}
