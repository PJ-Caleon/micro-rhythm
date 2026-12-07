#ifndef GPIO_H
#define GPIO_H

void gpio_clock_init(void);
void buttons_init(void);
void pot_init(void);
void oled_init(void);
void i2c_bus_recover(void);
void usart1_init(void);

#endif
