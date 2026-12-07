#include "FreeRTOS.h"
#include "adc.h"
#include "button.h"
#include "clock.h"
#include "controller.h"
#include "dma.h"
#include "game_config.h"
#include "game_logic.h"
#include "gpio.h"
#include "helper.h"
#include "i2c.h"
#include "rng.h"
#include "ssd1306.h"
#include "task.h"
#include "usart.h"
#include <stdint.h>

static TaskHandle_t game_handle;

void vApplicationStackOverflowHook(TaskHandle_t xTask, char *pcTaskName) {
  (void)xTask;
  (void)pcTaskName;
  taskDISABLE_INTERRUPTS();
  for (;;) {
  }
}

static void serial_task(void *arg) {
  (void)arg;
  for (;;) {
    // serial_print("pot", player_position());
    // serial_print("button", buttons_read());
    // serial_print("falling", object_falling(1));
    // serial_print("rng", random(0xABCDABCD));

    vTaskDelay(pdMS_TO_TICKS(200));
  }
}

static void game_task(void *arg) {
  (void)arg;
  for (;;) {
    uint32_t clicks = ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
    (void)clicks;
  }
}

static void player_move_task(void *arg) {
  (void)arg;

  vTaskDelay(pdMS_TO_TICKS(100));
  while (ssd1306_init() != 0) {
    vTaskDelay(pdMS_TO_TICKS(100));
  }

  for (;;) {
    int pos = (int)player_position();
    ssd1306_clear();
    ssd1306_fill_rect(pos - PLAYER_WIDTH / 2, SCREEN_H - PLAYER_HEIGHT,
                      PLAYER_WIDTH, PLAYER_HEIGHT, 1);
    ssd1306_swap();
    vTaskDelay(1);
  }
}

static void pixel_fall_task(void *arg) {
  (void)arg;

  vTaskDelay(pdMS_TO_TICKS(100));
  while (ssd1306_init() != 0) {
    vTaskDelay(pdMS_TO_TICKS(100));
  }

  const int columns = 10;
  uint8_t x = 0;
  uint8_t prev_y = 0;

  for (;;) {
    uint8_t y = object_falling(1000);

    if (y > prev_y) {
      int64_t r;
      do {
        r = random(0xABCDABCD);
      } while (r <= 0);

      uint8_t col = spawn_pos((char *)spawn(DROP_SPEED, (uint32_t)r));
      x = (uint8_t)(col * (SSD1306_W - 1) / (columns - 1));
    }
    prev_y = y;

    ssd1306_clear();
    ssd1306_fill_rect(x, SSD1306_H - y, 2, 2, 1);
    ssd1306_swap();
    vTaskDelay(1);
  }
}

int main(void) {
  clock_init();

  gpio_clock_init();
  buttons_init();
  pot_init();
  oled_init();

  dma_init();
  adc_init();
  usart_init();
  i2c_init();

  xTaskCreate(game_task, "game", 256, NULL, tskIDLE_PRIORITY + 1, &game_handle);
  xTaskCreate(button_task, "btn", 128, (void *)game_handle,
              tskIDLE_PRIORITY + 2, NULL);
  xTaskCreate(serial_task, "serial", 128, NULL, tskIDLE_PRIORITY + 1, NULL);
  xTaskCreate(player_move_task, "player", 256, NULL, tskIDLE_PRIORITY + 1,
              NULL);
  xTaskCreate(pixel_fall_task, "pixel_fall", 256, NULL, tskIDLE_PRIORITY + 1,
              NULL);

  vTaskStartScheduler();
}
