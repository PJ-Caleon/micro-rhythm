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

static volatile uint8_t obj_x = 0;
static volatile uint8_t obj_y = 64;
static volatile uint32_t swap_fail = 0;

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
    serial_print("obj_x", obj_x);
    serial_print("obj_y", obj_y);
    serial_print("swap_fail", swap_fail);

    // serial_print("pot",    player_position());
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

void new_object(void) {
  int64_t r;
  do {
    r = random(0xABCDABCD);
  } while (r <= 0);

  uint8_t col = spawn_pos((char *)spawn(DROP_SPEED, (uint32_t)r));
  obj_x = (uint8_t)(col * (SCREEN_W - 1) / (SPAWN_COLUMNS - 1));
}

static void object_task(void *arg) {
  (void)arg;
  uint8_t prev_y = 0;

  // millis check to increase fall speed
  uint32_t fall_speed = FALL_SPEED;

  for (;;) {
    uint8_t y = object_falling(fall_speed);
    if (y > prev_y) {
      new_object();
      fall_speed += 500;
    }
    prev_y = y;
    obj_y = y;
    vTaskDelay(pdMS_TO_TICKS(10));
  }
}

static void display_task(void *arg) {
  (void)arg;
  vTaskDelay(pdMS_TO_TICKS(100));
  while (ssd1306_init() != 0) {
    vTaskDelay(pdMS_TO_TICKS(100));
  }

  for (;;) {
    ssd1306_clear();

    // game over
    if (player_health == 0) {
      char final_line[16] = "SCORE:";
      u32_to_str(score, &final_line[6]);

      ssd1306_text(30, 20, "GAME OVER");
      ssd1306_text(30, 34, final_line);
      if (ssd1306_swap() != 0)
        swap_fail++;

      vTaskDelay(pdMS_TO_TICKS(50));
      continue;
    }

    int pos = (int)player_position();
    uint8_t btn = buttons_read();

    char health_line[16] = "HP:";
    u32_to_str(player_health, &health_line[3]);
    ssd1306_text(0, 0, health_line);

    static uint8_t counted = 0;
    static uint8_t prev_oy = 64;
    uint8_t oy = obj_y;

    if (is_collision(obj_x, oy, pos, btn) && !counted) {
      scored(1);
      health(1);
      counted = 1;
    }
    if (oy > prev_oy) {
      if (!counted) {
        health(0);
      }
      counted = 0;
    }
    prev_oy = oy;

    char score_line[16] = "SCORE:";
    u32_to_str(score, &score_line[6]);
    ssd1306_text(0, 9, score_line);

    ssd1306_fill_rect(pos - PLAYER_WIDTH / 2, SCREEN_H - PLAYER_HEIGHT,
                      PLAYER_WIDTH, PLAYER_HEIGHT, 1);
    ssd1306_fill_rect(obj_x, SCREEN_H - oy, 2, 2, 1);
    if (ssd1306_swap() != 0)
      swap_fail++;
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
  // xTaskCreate(serial_task, "serial", 128, NULL, tskIDLE_PRIORITY + 1, NULL);
  // Need to fix this function, this is causing blocker
  xTaskCreate(object_task, "object", 128, NULL, tskIDLE_PRIORITY + 1, NULL);
  xTaskCreate(display_task, "display", 256, NULL, tskIDLE_PRIORITY + 1, NULL);

  vTaskStartScheduler();
}
