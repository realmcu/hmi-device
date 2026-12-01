/* Copyright (c) 2026 Realtek Semiconductor Corporation.
 * SPDX-License-Identifier: Apache-2.0
 */
#include <errno.h>
#include "pin_def.h"
#include "board_touch.h"
#include "rtk_touch_i2c_8773g.h"
#include "rtk_touch_gpio_8773g.h"

/* Same physical wiring as HoneyGUI rtl87x3g_sample's DTS touch configuration.
 * GPIOA2/3 map to SDK ADC_2/ADC_3. Keep actual IRQ edge separate from polarity. */
const T_RTK_TOUCH_BOARD_SDK board_touch_chsc6417 =
{
    .sensor = &rtk_touch_sensor_chsc6417,
    .i2c = {
        .instance = 1, .scl_pin = ADC_0, .sda_pin = ADC_1,
        .address = 0x2e, .frequency_hz = 400000
    },
    .irq_pin = ADC_2,
    .reset_pin = ADC_3,
    .power_enable_pin = RTK_TOUCH_PIN_NONE,
    .power_pin = RTK_TOUCH_PIN_NONE,
    .irq_active_low = false,
    .irq_edge = RTK_TOUCH_IRQ_EDGE_FALLING,
    .reset_active_low = false,
    .irq_pull_up = true,
    .timeout_ms = 30,
    .stack_size = CONFIG_REALTEK_TOUCH_TASK_STACK_SIZE,
    .priority = CONFIG_REALTEK_TOUCH_TASK_PRIORITY,
};
static rtk_touch_board_sdk_t board_adapter;
static rtk_touch_gpio_8773g_t gpio_context;

/* Zephyr defines __ZEPHYR__ (not ZEPHYR) for C translation units. In a Zephyr
 * build the GPIO group dispatcher may be shared with keys, so IRQ delivery goes
 * through Zephyr's per-pin callback instead of the SDK router. */
#if defined(__ZEPHYR__)
#include <zephyr/device.h>
#include <zephyr/drivers/gpio.h>
#include <zephyr/init.h>

/* Zephyr owns the physical GPIO group dispatcher (also used by keys). Reuse
 * its callback path instead of replacing that dispatcher with the SDK router.
 * Only controller identity comes from DT; actual touch pin/edge comes from C. */
static const struct device *gpio_port = DEVICE_DT_GET(DT_NODELABEL(gpioa));
static struct gpio_callback irq_callback;
static bool irq_callback_added;
static void (*board_notify)(void *);
static void *board_notify_ctx;
static void board_irq(const struct device *port, struct gpio_callback *cb, uint32_t mask)
{
    (void)port;
    (void)cb;
    (void)mask;
    if (board_notify != NULL)
    {
        board_notify(board_notify_ctx);
    }
}
static int board_irq_config(void *ctx, uint32_t pin, bool falling, bool enable,
                            void (*notify)(void *), void *notify_ctx)
{
    (void)ctx;
    if (pin != ADC_2 || !device_is_ready(gpio_port))
    {
        return -ENODEV;
    }
    const gpio_pin_t gpio_pin = 2;
    if (!enable)
    {
        int ret = gpio_pin_interrupt_configure(gpio_port, gpio_pin, GPIO_INT_DISABLE);
        if (ret != 0) { return ret; }
        if (irq_callback_added)
        {
            ret = gpio_remove_callback(gpio_port, &irq_callback);
            if (ret != 0) { return ret; }
            irq_callback_added = false;
        }
        board_notify = NULL;
        board_notify_ctx = NULL;
        return 0;
    }
    int ret = gpio_pin_configure(gpio_port, gpio_pin, GPIO_INPUT | GPIO_PULL_UP);
    if (ret != 0) { return ret; }
    board_notify = notify;
    board_notify_ctx = notify_ctx;
    gpio_init_callback(&irq_callback, board_irq, BIT(gpio_pin));
    ret = gpio_add_callback(gpio_port, &irq_callback);
    if (ret != 0) { return ret; }
    irq_callback_added = true;
    return gpio_pin_interrupt_configure(gpio_port, gpio_pin,
                                        falling ? GPIO_INT_EDGE_FALLING : GPIO_INT_EDGE_RISING);
}
#else
#define board_irq_config rtk_touch_gpio_8773g_irq
#endif

int board_touch_bind_default(void)
{
    if (!board_adapter.configured)
    {
        const T_RTK_TOUCH_SDK_OPS ops =
        {
            .ctx = &gpio_context,
            .i2c_config = rtk_touch_i2c_8773g_config,
            .write_read = rtk_touch_i2c_8773g_write_read,
            .gpio_input_config = rtk_touch_gpio_8773g_input,
            .gpio_output_config = rtk_touch_gpio_8773g_output,
            .gpio_write = rtk_touch_gpio_8773g_write,
            .irq_config = board_irq_config,
            .delay_ms = rtk_touch_gpio_8773g_delay,
        };
        int ret = rtk_touch_board_sdk_setup(&board_adapter, &board_touch_chsc6417, &ops);
        if (ret != 0) { return ret; }
    }
    return rtk_touch_board_sdk_bind_default(&board_adapter);
}
#if defined(__ZEPHYR__)
static int board_touch_register(void)
{
    /* Passive binding only; GUI/application performs reset and startup later. */
    return board_touch_bind_default();
}
SYS_INIT(board_touch_register, APPLICATION, 2);
#endif
