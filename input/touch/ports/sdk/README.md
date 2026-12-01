# SDK board-description touch adapter

This directory contains a portable C board-description adapter, not a native
FreeRTOS or chip-specific HAL implementation. The application supplies verified
I2C/GPIO/IRQ/delay callbacks from its SDK; sensor/core/OSIF code remains shared.

A board description binds an external sensor protocol to an I2C instance,
address, SCL/SDA pads, reset/IRQ/optional power pins, electrical polarity and
runtime timeout/task parameters. Pin values are SDK-native identifiers, not
assumed Zephyr GPIO indices. No board wiring is invented here.

Setup validates and builds callback configuration without accessing hardware.
Initialization must run in task context after SDK HAL, OSIF, heap, scheduler and
platform idle/PM services are ready. IRQ remains disabled until sensor reset and
OSIF runtime startup succeed. The supplied delay must be appropriate for its
initialization context; a busy-wait callback is the conservative reset choice.

All GPIO callbacks take **physical levels**. Reset sequencing uses logical high,
low, high from the sensor descriptor. The adapter maps logical high to physical
`!reset_active_low`, matching Zephyr `gpio_pin_set_dt()` polarity translation.
This is deliberately a logical-level contract, not an assertion that high means
"reset deasserted" for every sensor. Set polarity from the verified board/sensor
combination. Optional supply enable is mapped from logical on through each
rail's active-low flag. The board rail comes on first, settles 5 ms, then the
sensor rail settles 10 ms. `RTK_TOUCH_PIN_NONE` skips an optional power rail.

IRQ configuration accepts the desired active edge (falling for active-low,
rising for active-high), enable state and a notification callback/context. On
disable success, the SDK must mask and quiesce in-flight callbacks before
runtime rollback can destroy task/queue resources. Notification invokes only
the shared runtime wake path; I2C must not execute in IRQ context.

The application's I2C write/read callback must provide one complete transaction
and return 0 on success or a negative errno. Bus address is a 7-bit unshifted I2C
address. The SDK owns pin muxing, clock selection, DMA/cache policy and bus/GPIO
resource sharing; the adapter never guesses these details.

## RTL8773G I2C HAL implementation

For an SDK/FreeRTOS integration on RTL8773G, enable
CONFIG_REALTEK_TOUCH_I2C_HAL_8773G alongside CONFIG_REALTEK_TOUCH_SDK. The real
backend in i2c/ provides the I2C half of the board operations:

```c
#include "rtk_touch_i2c_8773g.h"

static const T_RTK_TOUCH_SDK_OPS ops = {
    .ctx = &board_gpio_context,
    .i2c_config = rtk_touch_i2c_8773g_config,
    .write_read = rtk_touch_i2c_8773g_write_read,
    /* gpio_input_config/output_config/write, irq_config and delay_ms:
     * use the application's verified SDK board implementation. */
};
```

The I2C callbacks deliberately ignore ctx; GPIO/IRQ operations can keep their own
board context. board.i2c supplies instance, SCL/SDA Pad IDs, 7-bit address and bus
frequency. Configuration applies RCC, Pad/Pinmux and the 40 MHz I2C source/divider,
then 100/400 kHz master mode. Write/read uses explicit repeated START/final STOP,
per-instance OSIF mutexes and bounded controller waits, with RX publication only
on success. See i2c/README.md for error codes and exclusive-ownership constraints.
Do not combine this direct HAL owner with a Zephyr I2C driver on the same instance.
Zephyr's modern DT touch path continues using its own I2C API, unchanged.

This completes the real I2C configuration/transfer callbacks, not the remaining
GPIO/IRQ board implementation or physical FreeRTOS validation.

## Application entry

Enable `CONFIG_REALTEK_TOUCH_SDK` and the desired
`CONFIG_REALTEK_TOUCH_SENSOR_<CHIP>` protocol. Zero-initialize a persistent
`rtk_touch_board_sdk_t`, then supply a `T_RTK_TOUCH_BOARD_SDK` and
`T_RTK_TOUCH_SDK_OPS`:

```c
static rtk_touch_board_sdk_t adapter;

/* board/ops are application-defined, using validated SDK pin identifiers. */
int configure_touch(void)
{
    int ret = rtk_touch_board_sdk_setup(&adapter, &board, &ops);
    return ret == 0 ? rtk_touch_board_sdk_bind_default(&adapter) : ret;
}

/* In application/GUI initialization after platform readiness: */
int initialize_touch(void)
{
    return rtk_touch_init();
}
```

`setup` copies board/ops and constructs the generic device configuration; it
performs no SDK calls. `bind_default` installs only the lazy initializer.
`rtk_touch_init` then invokes generic device initialization: disable IRQ before
prepare, configure I2C/input/power/reset, reset sensor, start OSIF runtime, enable
IRQ and finally register the data provider. The getter takes a synchronized
snapshot through `rtk_touch_device_get_data`. Generic successful initialization
with the same config is idempotent; setup refuses to overwrite configured state.
A second default adapter is rejected to avoid replacing a running provider.

`example_board.h` is a non-built template requiring application-defined macros
for all actual bus/pin/address/polarity values. It deliberately does not guess
physical wiring. Optional power pins must explicitly use `RTK_TOUCH_PIN_NONE`;
zero-initialized pin fields are real pin 0, not an absent pin.

On initial generic disable, `irq_config` must support an unconfigured IRQ input.
For an SDK where this needs initialization, the callback must safely establish
that disabled state itself, rather than enabling interrupts during prepare.

This does not certify a FreeRTOS board as ready: provide the actual SDK callbacks,
correct pad identifiers/address/polarity and validate reset/power, IRQ delivery,
coordinates and release timing on hardware.
