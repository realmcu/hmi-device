# RTL8773G sample touch board (`board_touch.c`)

This is the concrete board wiring file, equivalent in role to the LCD
`boards/rtl87x3g/board_display.c`. It exists so a non-DTS application (FreeRTOS
or bare SDK) can supply real pin data in C.

| Setting | Value | Notes |
|---|---|---|
| Sensor | CHSC6417 | `rtk_touch_sensor_chsc6417` |
| I2C instance | 1 | `rtk_touch_i2c_8773g_*` backend |
| SCL / SDA | `ADC_0` / `ADC_1` | SDK Pad IDs (GPIOA0 / GPIOA1) |
| Address | `0x2e` | unshifted 7-bit |
| Bus frequency | 400 kHz | from 40 MHz I2C source |
| IRQ | `ADC_2` (GPIOA2) | explicit **falling** edge |
| Reset | `ADC_3` (GPIOA3) | active-high logical, reset timings from sensor |
| Power rails | none | `RTK_TOUCH_PIN_NONE` |
| Timeout | 30 ms | release timeout |

`irq_active_low` is the logical polarity flag and is kept `false` to match the DTS
`GPIO_ACTIVE_HIGH` binding, while `irq_edge` explicitly selects falling. The two
are intentionally independent: an active-high IRQ can still be edge-triggered on
the falling transition.

## API

- `const T_RTK_TOUCH_BOARD_SDK board_touch_chsc6417` — the wiring descriptor.
- `int board_touch_bind_default(void)` — passive registration only (setup + lazy
  initializer). It performs **no** reset, task creation or IRQ enable.

Actual startup still happens through the common public entry:

```c
board_touch_bind_default();
/* after OSIF/scheduler/platform readiness, in thread context */
rtk_touch_init();
```

## IRQ delivery differs by OS

- **Non-Zephyr (FreeRTOS/SDK)**: `rtk_touch_gpio_8773g_irq` is used. It reuses the
  SDK per-pin ISR router (`hal_gpio_register_isr_callback`) and requires the SDK
  GPIO router to own `GPIO_A2_7_IRQn`. Do not combine it with a Zephyr GPIO
  dispatcher on the same group.
- **Zephyr (`__ZEPHYR__`)**: the file installs a Zephyr GPIO callback on `gpioa`
  instead, because the Zephyr GPIO driver owns the physical group dispatcher that
  is also used by keys. Only the controller identity comes from DT; the pin
  number, edge and all other wiring come from this C descriptor.
- After passive registration in Zephyr C mode, `SYS_INIT(..., APPLICATION, 2)`
  registers the initializer; the application still calls `rtk_touch_init()`.

## Constraints

- Selecting `CONFIG_REALTEK_TOUCH_BOARD_RTL8773G` excludes the DTS sensor choice
  in Kconfig, and CMake fails if both are enabled.
- The Zephyr C mode must disable the DT `touch_device` node and `i2c1` so the
  SDK I2C backend is the only owner of that bus.
- Dashboard must not enable this board while its Power key occupies `ADC_0`.
- This descriptor matches the HoneyGUI sample wiring; it is not a new hardware
  validation of that wiring.
