/* Copyright (c) 2026 Realtek Semiconductor Corporation.
 * SPDX-License-Identifier: Apache-2.0
 * DT/device registration is passive. The application calls rtk_touch_init()
 * after platform/OSIF readiness to initialize the common board device lifecycle.
 */
#if defined(CONFIG_REALTEK_TOUCH_DEVICE_CHSC6417_ZEPHYR)
#define DT_DRV_COMPAT realtek_device_touch_chsc6417
#define TOUCH_SENSOR rtk_touch_sensor_chsc6417
#elif defined(CONFIG_REALTEK_TOUCH_DEVICE_CHSC6413_ZEPHYR)
#define DT_DRV_COMPAT realtek_device_touch_chsc6413
#define TOUCH_SENSOR rtk_touch_sensor_chsc6413
#elif defined(CONFIG_REALTEK_TOUCH_DEVICE_CST816D_ZEPHYR)
#define DT_DRV_COMPAT realtek_device_touch_cst816d
#define TOUCH_SENSOR rtk_touch_sensor_cst816d
#elif defined(CONFIG_REALTEK_TOUCH_DEVICE_CST820_ZEPHYR)
#define DT_DRV_COMPAT realtek_device_touch_cst820
#define TOUCH_SENSOR rtk_touch_sensor_cst820
#else
#error "Select one Zephyr touch sensor"
#endif

#include <errno.h>
#include <zephyr/drivers/i2c.h>
#include <zephyr/drivers/gpio.h>
#include <zephyr/logging/log.h>
#include "platform_utils.h"
#include <zephyr/device.h>
#include <zephyr/init.h>
#include "rtk_touch.h"
#include "rtk_touch_device.h"

LOG_MODULE_REGISTER(rtk_touch, CONFIG_LOG_DEFAULT_LEVEL);

struct touch_config
{
    struct i2c_dt_spec i2c;
    struct gpio_dt_spec irq;
    struct gpio_dt_spec reset;
    struct gpio_dt_spec power_enable;
    struct gpio_dt_spec power;
    uint32_t timeout_ms;
};
struct touch_data
{
    const struct device *dev;
    struct gpio_callback callback;
    bool callback_added;
    void (*notify)(void *);
    void *notify_ctx;
    rtk_touch_device_config_t descriptor;
    rtk_touch_device_t device;
};

static int touch_write_read(void *ctx, const uint8_t *tx, size_t txlen,
                            uint8_t *rx, size_t rxlen)
{
    const struct device *dev = ctx;
    const struct touch_config *cfg = dev->config;
    return i2c_write_read_dt(&cfg->i2c, tx, txlen, rx, rxlen);
}
static int touch_reset(void *ctx, bool high)
{
    const struct device *dev = ctx;
    const struct touch_config *cfg = dev->config;
    return gpio_pin_set_dt(&cfg->reset, high);
}
static void touch_delay_ms(void *ctx, uint32_t ms)
{
    (void)ctx;
    /* Reset timing remains a busy delay, independent of OS scheduler/idle. */
    platform_delay_ms(ms);
}
static void touch_irq(const struct device *port, struct gpio_callback *cb, uint32_t mask)
{
    (void)port;
    (void)mask;
    struct touch_data *data = CONTAINER_OF(cb, struct touch_data, callback);
    if (data->notify != NULL)
    {
        data->notify(data->notify_ctx);
    }
}
static int touch_power_on(const struct gpio_dt_spec *pin, uint32_t settle_ms)
{
    if (pin->port == NULL)
    {
        return 0;
    }
    if (!gpio_is_ready_dt(pin))
    {
        return -ENODEV;
    }
    int ret = gpio_pin_configure_dt(pin, GPIO_OUTPUT_ACTIVE);
    if (ret == 0)
    {
        platform_delay_ms(settle_ms);
    }
    return ret;
}
static int touch_board_prepare(void *ctx)
{
    const struct device *dev = ctx;
    const struct touch_config *cfg = dev->config;
    if (!device_is_ready(dev) || !i2c_is_ready_dt(&cfg->i2c) ||
        !gpio_is_ready_dt(&cfg->irq) || !gpio_is_ready_dt(&cfg->reset))
    {
        return -ENODEV;
    }
    int ret = touch_power_on(&cfg->power_enable, 5);
    if (ret != 0)
    {
        return ret;
    }
    ret = touch_power_on(&cfg->power, 10);
    if (ret != 0)
    {
        return ret;
    }
    ret = gpio_pin_configure_dt(&cfg->irq, GPIO_INPUT | GPIO_PULL_UP);
    if (ret != 0)
    {
        return ret;
    }
    return gpio_pin_configure_dt(&cfg->reset, GPIO_OUTPUT_ACTIVE);
}
static int touch_board_irq_control(void *ctx, bool enable,
                                   void (*notify)(void *), void *notify_ctx)
{
    const struct device *dev = ctx;
    const struct touch_config *cfg = dev->config;
    struct touch_data *data = dev->data;
    if (!gpio_is_ready_dt(&cfg->irq))
    {
        return -ENODEV;
    }
    if (!enable)
    {
        int ret = gpio_pin_interrupt_configure_dt(&cfg->irq, GPIO_INT_DISABLE);
        if (ret != 0)
        {
            return ret;
        }
        if (data->callback_added)
        {
            ret = gpio_remove_callback(cfg->irq.port, &data->callback);
            if (ret != 0)
            {
                return ret;
            }
            data->callback_added = false;
        }
        data->notify = NULL;
        data->notify_ctx = NULL;
        return 0;
    }
    data->notify = notify;
    data->notify_ctx = notify_ctx;
    gpio_init_callback(&data->callback, touch_irq, BIT(cfg->irq.pin));
    int ret = gpio_add_callback(cfg->irq.port, &data->callback);
    if (ret != 0)
    {
        return ret;
    }
    data->callback_added = true;
    return gpio_pin_interrupt_configure_dt(&cfg->irq, GPIO_INT_EDGE_FALLING);
}

static int touch_device_bind(const struct device *dev)
{
    /* POST_KERNEL only validates dependencies and assembles stable descriptors.
     * No power/reset, I2C read, OS wait, queue/task creation or IRQ enable here. */
    const struct touch_config *cfg = dev->config;
    struct touch_data *data = dev->data;
    if (!i2c_is_ready_dt(&cfg->i2c) || !gpio_is_ready_dt(&cfg->irq) ||
        !gpio_is_ready_dt(&cfg->reset))
    {
        return -ENODEV;
    }
    data->dev = dev;
    data->descriptor = (rtk_touch_device_config_t)
    {
        .sensor = &TOUCH_SENSOR,
         .bus = {.ctx = (void *)dev, .write_read = touch_write_read,
                 .reset = touch_reset, .delay_ms = touch_delay_ms
                },
          .timeout_ms = cfg->timeout_ms,
           .stack_size = CONFIG_REALTEK_TOUCH_TASK_STACK_SIZE,
            .priority = CONFIG_REALTEK_TOUCH_TASK_PRIORITY,
             .board_ctx = (void *)dev,
              .prepare = touch_board_prepare,
               .irq_control = touch_board_irq_control,
    };
    return 0;
}

static rtk_touch_data_t touch_device_snapshot(const struct device *dev)
{
    if (dev == NULL || !device_is_ready(dev))
    {
        return (rtk_touch_data_t) {0};
    }
    struct touch_data *data = dev->data;
    return rtk_touch_device_get_data(&data->device);
}
#define TOUCH_DEFINE(index) \
    static const struct touch_config touch_config_##index = { \
        .i2c = I2C_DT_SPEC_INST_GET(index), \
               .irq = GPIO_DT_SPEC_INST_GET(index, irq_gpios), \
                      .reset = GPIO_DT_SPEC_INST_GET(index, rst_gpios), \
                               .power_enable = GPIO_DT_SPEC_INST_GET_OR(index, pwr_en_gpios, {0}), \
                                               .power = GPIO_DT_SPEC_INST_GET_OR(index, pwr_gpios, {0}), \
                                                        .timeout_ms = DT_INST_PROP_OR(index, gesture_release_timeout_ms, 30), \
    }; \
    static struct touch_data touch_data_##index; \
    DEVICE_DT_INST_DEFINE(index, touch_device_bind, NULL, &touch_data_##index, \
                          &touch_config_##index, POST_KERNEL, \
                          CONFIG_REALTEK_INPUT_INIT_PRIORITY, NULL);
/* cppcheck-suppress unknownMacro ; Zephyr devicetree macro */
DT_INST_FOREACH_STATUS_OKAY(TOUCH_DEFINE)

#define TOUCH_DEFAULT_NODE DT_NODELABEL(touch_device)
static rtk_touch_data_t touch_default_get_data(void)
{
    return touch_device_snapshot(DEVICE_DT_GET(TOUCH_DEFAULT_NODE));
}
static const rtk_touch_t default_provider =
{
    .get_data = touch_default_get_data,
    .timeout_ms = DT_PROP(TOUCH_DEFAULT_NODE, gesture_release_timeout_ms),
};
static int touch_default_initialize(void *ctx)
{
    const struct device *dev = ctx;
    if (!device_is_ready(dev))
    {
        return -ENODEV;
    }
    struct touch_data *data = dev->data;
    int ret = rtk_touch_device_init(&data->device, &data->descriptor);
    if (ret == 0)
    {
        rtk_touch_register(&default_provider);
    }
    return ret;
}
static int touch_bind_default(void)
{
    const struct device *dev = DEVICE_DT_GET(TOUCH_DEFAULT_NODE);
    if (!device_is_ready(dev))
    {
        LOG_ERR("Default touch device binding unavailable");
        return -ENODEV;
    }
    /* Passive registration only: the application chooses when hardware starts. */
    rtk_touch_register_initializer(touch_default_initialize, (void *)dev);
    return 0;
}
SYS_INIT(touch_bind_default, APPLICATION, 2);
