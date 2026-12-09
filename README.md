## Micro Rhythm

A small falling-object catch game for a **Black Pill (STM32F401CCU6)** and a **0.96" SSD1306 128x64 I2C OLED**. A pixel drops from a random column. You slide a paddle left and right with a potentiometer and press a button while the paddle is under the pixel to score.

> **Status: v1, playable, not feature-complete.** The core loop (input, game logic, display) works. Several items from the original spec were deliberately left out. See [Spec vs. implementation](#spec-vs-implementation).

---

## How to play

- Turn the **potentiometer** to move the paddle along the bottom of the screen.
- Press **either button** while the falling pixel is over the paddle to hit it: **+1 score, +1 health** (capped at 5).
- If the pixel reaches the bottom without being hit, you lose **1 health**.
- You start with **5 HP**. At 0 HP the screen shows **GAME OVER** and your final score.
- Each time a new pixel spawns, the fall speed increases.

Pressing with nothing in range has no penalty and there is no cooldown (intentional, same as the spec).

---

## Hardware

| Item | Part |
|---|---|
| MCU board | Black Pill, STM32F401CCU6 (Cortex-M4F, 84 MHz) |
| Display | 0.96" SSD1306 128x64 OLED, I2C (address `0x3C`) |
| Input | 1x potentiometer, 2x push buttons |
| Programmer | ST-Link V2 over SWD |

### Pin map

| Signal | Pin | Notes |
|---|---|---|
| Button 1 / 2 | PB12 / PB13 | To GND, internal pull-up |
| Potentiometer wiper | PA1 (ADC1_IN1) | Outer pins to 3V3 and GND |
| OLED SCL / SDA | PB6 / PB7 (I2C1, AF4) | Open-drain; OLED modules usually have pull-ups on board |
| Debug UART TX / RX | PA9 / PA10 (USART1, AF7) | 115200 baud, optional |
| SWD | PA13 / PA14 | ST-Link |

---

## How it works

### Architecture

```
 Pot ──► TIM2 (1 kHz TRGO) ──► ADC1 ──► DMA2 S0 (circular) ──► adc_buf[]
                                                                   │
 Buttons (PB12/13) ──► button_task (5 ms poll + debounce)          │
                              │ task notification                  ▼
                              ▼                          player_position()
                         game_task                                 │
                                                                   ▼
 object_task ──► object_falling() / spawn() / random() ──► display_task
                                                                   │
                                      framebuffer (double-buffered)▼
                                           I2C1 + DMA1 S6 ──► SSD1306
```

### Source layout

| File | Responsibility |
|---|---|
| `startup.c` | Vector table, reset handler, `.data` / `.bss` init (FreeRTOS handlers wired in) |
| `clock.c` | HSE 25 MHz → PLL → **84 MHz**, flash latency 2 WS, APB1 /2, APB2 /1; `millis()` from the RTOS tick |
| `gpio.c` | Pin setup for buttons, pot, I2C, USART; I2C bus recovery (toggle SCL 9x) |
| `adc.c`, `dma.c` | ADC1 triggered by TIM2 at 1 kHz, results moved to RAM by DMA2 Stream 0 in circular mode |
| `i2c.c` | I2C1 at 400 kHz, frame sent with DMA1 Stream 6, error recovery |
| `ssd1306.c`, `font.c` | Init sequence, double-buffered framebuffer, pixels, rectangles, 5x7 text |
| `button.c` | Debounce state machine and the button polling task |
| `controller.c` | Converts raw ADC reading to paddle x position; reads button state |
| `game_logic.c` | Falling motion, spawn column selection, collision, score and health |
| `rng.c` | 32-bit LFSR pseudo-random generator |
| `helper.c` | Small utilities: `field_set` (register bit-field writes), `wait_flag`, `set_threshold` (clamp), `numsize`, `u32_to_str` |
| `usart.c` | Debug prints over USART1 |
| `game_config.h` | All tuning values in one place |

### The game logic (`game_logic.c`)

This is the part written from scratch and it uses integer math only.

**Falling.** `object_falling(speed)` decrements the object's `y` every `100000 / speed` ms. A higher `speed` means a shorter interval, so a faster fall. When `y` reaches 0 it wraps back to the top (64). The wrap is also what the game uses to detect "the pixel reached the bottom".

**Spawning.** `random()` returns a 32-bit number. `spawn()` splits it into its decimal digits, finds the **position of the largest digit**, and builds a string of `0`s with a single `1` at that position. `spawn_pos()` returns the index of the `1`, and `new_object()` scales that column index (0 to `SPAWN_COLUMNS - 1`) across the 128-pixel screen width.

Why this approach: the game only ever needs one pixel on screen, so one `1` in a string of `0`s maps directly onto "which column". The pattern was checked by eye over 10 runs in a separate test program and no obvious pattern showed up early on.

**Random numbers.** `rng.c` is a linear-feedback shift register: each step XORs two bits of the state and feeds the result back in as the new top bit. 32 steps produce one 32-bit output.

**Collision.** `is_collision()` builds a horizontal range for the paddle (`ply_x ± PLAYER_WIDTH/2`) and for the object (`obj_x ± HIT_RADIUS_X/2`) and checks that they overlap. A hit also needs a button press and `obj_y <= HIT_RADIUS_Y`. The hit size is split evenly left and right of the object, so `HIT_RADIUS_X 2` means 1 pixel each side. The same approach is used for the paddle.

**Score and health.** `scored()` adds to the score. `health(hit)` removes 1 HP on a miss and adds 1 on a hit, clamped to 0 to 5 with `set_threshold`.

### Input

- **Potentiometer:** TIM2 (84 MHz, PSC 83, ARR 999) fires a trigger every 1 ms. ADC1 converts on each trigger and DMA writes into a circular buffer. `adc_get()` reads the newest sample from the buffer using the DMA's remaining-transfer counter, so the CPU never waits on the ADC. `player_position()` converts the reading to a percentage first, then to a 0 to 128 pixel position, which gives about 100 distinct paddle steps. This also hides ADC noise, so there is no separate dead-band.
- **Buttons:** `button_task` polls both pins every 5 ms. Each press passes a debounce check (`DEBOUNCE_MS`, 20 ms) and then notifies `game_task`.

### Display

The SSD1306 runs in horizontal addressing mode. Each frame is a single I2C transaction: a 13-byte header (column and page range plus data control byte) followed by 1024 bytes of pixel data. Two framebuffers are used so one can be drawn while the other is being sent. The I2C address phase is polled, then the frame bytes are moved by DMA1 Stream 6. On any error the bus is recovered and I2C is re-initialised.

### Tuning (`game_config.h`)

| Constant | Value | Meaning |
|---|---|---|
| `HIT_RADIUS_X` / `HIT_RADIUS_Y` | 2 / 2 | Hit box size |
| `PLAYER_WIDTH` / `PLAYER_HEIGHT` | 18 / 2 | Paddle size in pixels |
| `FALL_SPEED` | 5000 | Starting fall speed (started at 1000, which felt too slow) |
| `SPAWN_COLUMNS` | 10 | Number of possible spawn columns |
| `DEBOUNCE_MS` | 20 | Button debounce time |

All values were tuned by playing.

---

## Build, flash, test

Requirements: `arm-none-eabi-gcc`, `openocd`, an ST-Link V2, and optionally `picocom` and `arm-none-eabi-gdb`. The FreeRTOS kernel is expected under `rtos/FreeRTOS-Kernel` with its config in `rtos/config`. The Makefile uses `heap_4.c`.

```sh
make firmware      # build build/firmware.elf and build/firmware.bin
make size          # print flash / RAM usage
make flash         # program the board with OpenOCD and reset
make gdb           # open GDB against OpenOCD (run openocd in another terminal)
make usart         # serial monitor on /dev/ttyUSB0 at 115200
make clean
```

### Host unit tests

Logic that doesn't touch hardware (`field_set`, debounce, clock register words and so on) builds on the host with `-DUNIT_TEST` and the Unity test framework.

```sh
make build/test_<name>   # build one test from test/test_<name>.c
make test-active         # run every test listed in tests.active
```

---

## Spec vs. implementation

The original design is in `spec.md`. This is how far v1 got.

| Spec item                                                            | Status                                                                                              |
| -------------------------------------------------------------------- | --------------------------------------------------------------------------------------------------- |
| Bare-metal C, no HAL, own startup and linker script                  | Done                                                                                                |
| FreeRTOS tasks (input, game, display)                                | Partial. See notes below                                                                            |
| ADC1 triggered by timer at 1 kHz, DMA circular                       | Done                                                                                                |
| Double-buffered framebuffer, one I2C DMA transfer per frame          | Done                                                                                                |
| 84 MHz clock from HSE, 2 flash wait states                           | Done                                                                                                |
| Pot maps 1:1 to paddle x position                                    | Done                                                                                                |
| Hit gives +1 score and +1 HP; miss gives -1 HP; 5 HP; game over at 0 | Done                                                                                                |
| No floating point in the game loop                                   | Integer math only                                                                                   |
| Tuning values in `game_config.h`                                     | Done                                                                                                |
| Button handling                                                      | Polled every 5 ms (20 ms debounce) with a task notification, instead of EXTI interrupts and a queue |
| RNG                                                                  | 32-bit LFSR with a fixed seed, instead of a 16-bit RNG seeded from a timer and ADC                  |
| Pot noise filtering                                                  | Handled by the coarse percentage mapping, not a threshold dead-band                                 |
| Pot pin                                                              | PA1 (ADC channel 1) instead of PA2                                                                  |
| Debug output                                                         | USART1 is used for debug prints, although the spec said no UART                                     |
| Difficulty ramp                                                      | Speeds up per spawned object, not by elapsed time. Single object, not a pool of 8                   |
| Score / health layout                                                | Both drawn top-left                                                                                 |
| Object consumed on hit                                               | The object keeps falling until it reaches y = 0, so a large hit box could score more than once      |
| START screen, restart from GAME OVER                                 | Not implemented                                                                                     |
| High score in flash (append-only log with CRC)                       | Not implemented                                                                                     |
| 10 s hold to reset high score                                        | Not implemented                                                                                     |
| I2C bus recovery at init                                             | Only runs after an I2C error                                                                        |
| Non-blocking I2C                                                     | Flag waits are bounded polling loops, and DMA completion is polled, not interrupt-driven            |

Notes:

- `game_task` is currently an empty placeholder that receives button notifications. Collision, scoring and health run inside `display_task`, so game state is not owned by a single task as the spec intended.
- The startup comment in `game_config.h` says "OLED is 128x32", but the display and screen constants are 128x64.

---

## Memory usage

```
   text    data     bss     dec     hex filename
  10380      16    8096   18492    483c build/firmware.elf
   
```

---

## Lessons learned

- **Check the RTOS heap size.** At one point the potentiometer-controlled paddle displayed fine, but adding the falling object froze the OLED. The game logic was fine (the object values kept changing over UART), but the system was running out of FreeRTOS heap for the tasks being created. Commenting out tasks that weren't needed, such as the serial print task, fixed it. If tasks stop running, check heap and stack sizes first.
- **Make tuning values easy to change.** Putting values like `FALL_SPEED` in one header made trial-and-error tuning fast.
- **Test logic off the hardware.** Keeping pure logic separate from register access made it possible to unit test on a PC.
- **Reading the reference manual.** Register bit positions and field widths come directly from the STM32F401 reference manual, through the `field_set` helper.

## Roadmap

1. Move game state and logic into `game_task`, leaving `display_task` to draw only.
2. START screen and restart from GAME OVER.
3. Persist the high score in flash.
4. Make the object disappear on a hit so it can't score twice.
5. Seed the RNG from a timer and ADC reading.
6. Replace button polling with EXTI interrupts.

## Credits

- Game logic (`game_logic.c`, `controller.c`, `button.c`, and most of the register-level drivers) was written by me from the STM32F401 reference manual and earlier projects.
- The LFSR approach in `rng.c` follows a YouTube explanation of shift-register random number generators.
- The OLED pixel-drawing layer (`ssd1306.c`, `font.c`) and the I2C driver (`i2c.c`, bus recovery) were written with AI assistance.
- [FreeRTOS Kernel](https://github.com/FreeRTOS/FreeRTOS-Kernel) and [Unity](https://github.com/ThrowTheSwitch/Unity) are used under their own licenses. micro-rhythm
