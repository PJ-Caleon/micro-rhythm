#include "i2c.h"
#include "gpio.h"
#include "helper.h"
#include "stm32f401.h"

#define TRIES 3000000u
#define BUSY_TRIES 100000u
#define DMA_S6_FLAGS (BIT(16) | BIT(18) | BIT(19) | BIT(20) | BIT(21))

void i2c_init(void) {
  RCC->APB1ENR |= RCC_APB1ENR_I2C1EN;
  RCC->AHB1ENR |= RCC_AHB1ENR_DMA1EN;
  (void)RCC->AHB1ENR;

  I2C1->CR1 = I2C_CR1_SWRST;
  I2C1->CR1 = 0u;
  I2C1->CR2 = (42u << I2C_CR2_FREQ_Pos) | I2C_CR2_DMAEN;
  I2C1->CCR = I2C_CCR_FS | 35u;
  I2C1->TRISE = 13u;
  I2C1->CR1 = I2C_CR1_PE;

  DMA1->S[6].CR &= ~DMA_SxCR_EN;
  wait_flag(&DMA1->S[6].CR, DMA_SxCR_EN, 0, TRIES);
  DMA1->S[6].PAR = (uint32_t)&I2C1->DR;
  DMA1->S[6].FCR = 0u;
  DMA1->S[6].CR =
      (1u << DMA_SxCR_CHSEL_Pos) | (1u << DMA_SxCR_DIR_Pos) | DMA_SxCR_MINC;
}

int i2c_write_dma(uint8_t addr7, const uint8_t *buf, uint16_t len) {
  if (wait_flag(&I2C1->SR2, I2C_SR2_BUSY, 0, BUSY_TRIES))
    goto fail;

  I2C1->CR1 |= I2C_CR1_START;
  if (wait_flag(&I2C1->SR1, I2C_SR1_SB, 1, TRIES))
    goto fail;
  I2C1->DR = (uint32_t)(addr7 << 1);
  if (wait_flag(&I2C1->SR1, I2C_SR1_ADDR, 1, TRIES))
    goto fail;
  (void)I2C1->SR1;
  (void)I2C1->SR2;

  DMA1->HIFCR = DMA_S6_FLAGS;
  DMA1->S[6].M0AR = (uint32_t)buf;
  DMA1->S[6].NDTR = len;
  DMA1->S[6].CR |= DMA_SxCR_EN;
  if (wait_flag(&DMA1->HISR, DMA_HISR_TCIF6, 1, TRIES))
    goto fail;

  if (wait_flag(&I2C1->SR1, I2C_SR1_BTF, 1, TRIES))
    goto fail;
  I2C1->CR1 |= I2C_CR1_STOP;
  return 0;

fail:
  I2C1->CR1 |= I2C_CR1_STOP;
  i2c_bus_recover();
  i2c_init();
  return -1;
}
