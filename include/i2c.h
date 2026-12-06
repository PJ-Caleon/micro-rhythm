#ifndef I2C_H
#define I2C_H

#include <stdint.h>

void i2c_init(void);
int i2c_write_dma(uint8_t addr7, const uint8_t *buf, uint16_t len);

#endif
