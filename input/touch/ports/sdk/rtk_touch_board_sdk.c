/* Copyright (c) 2026 Realtek Semiconductor Corporation.
 * SPDX-License-Identifier: Apache-2.0
 */
#include <errno.h>
#include <limits.h>
#include "rtk_touch_board_sdk.h"

static rtk_touch_board_sdk_t *default_adapter;
static rtk_touch_t default_provider;

static bool physical_level(bool logical_high, bool active_low)
{
    return logical_high != active_low;
}

static int sdk_write_read(void *ctx, const uint8_t *tx, size_t txlen,
                          uint8_t *rx, size_t rxlen)
{
    rtk_touch_board_sdk_t *adapter = ctx;
    return adapter->ops.write_read(adapter->ops.ctx, adapter->board.i2c.instance,
                                   adapter->board.i2c.address, tx, txlen, rx, rxlen);
}

static int sdk_reset(void *ctx, bool logical_high)
{
    rtk_touch_board_sdk_t *adapter = ctx;
    return adapter->ops.gpio_write(adapter->ops.ctx, adapter->board.reset_pin,
                                   physical_level(logical_high, adapter->board.reset_active_low));
}

static void sdk_delay(void *ctx, uint32_t ms)
{
    rtk_touch_board_sdk_t *adapter = ctx;
    adapter->ops.delay_ms(adapter->ops.ctx, ms);
}

static int sdk_irq_control(void *ctx, bool enabled,
                           void (*notify)(void *), void *notify_ctx)
{
    rtk_touch_board_sdk_t *adapter = ctx;
    bool falling = adapter->board.irq_edge == RTK_TOUCH_IRQ_EDGE_FALLING ||
                   (adapter->board.irq_edge == RTK_TOUCH_IRQ_EDGE_FROM_POLARITY &&
                    adapter->board.irq_active_low);
    return adapter->ops.irq_config(adapter->ops.ctx, adapter->board.irq_pin,
                                   falling, enabled, notify, notify_ctx);
}

static int sdk_power_on(rtk_touch_board_sdk_t *adapter, uint32_t pin,
                        bool active_low, uint32_t settle_ms)
{
    if (pin == RTK_TOUCH_PIN_NONE)
    {
        return 0;
    }
    int ret = adapter->ops.gpio_output_config(adapter->ops.ctx, pin,
                                              physical_level(true, active_low));
    if (ret == 0)
    {
        adapter->ops.delay_ms(adapter->ops.ctx, settle_ms);
    }
    return ret;
}

static int sdk_prepare(void *ctx)
{
    rtk_touch_board_sdk_t *adapter = ctx;
    int ret = adapter->ops.i2c_config(adapter->ops.ctx, &adapter->board.i2c);
    if (ret != 0)
    {
        return ret;
    }
    ret = adapter->ops.gpio_input_config(adapter->ops.ctx, adapter->board.irq_pin,
                                         adapter->board.irq_pull_up);
    if (ret != 0)
    {
        return ret;
    }
    ret = sdk_irq_control(adapter, false, NULL, NULL);
    if (ret != 0)
    {
        return ret;
    }
    ret = sdk_power_on(adapter, adapter->board.power_enable_pin,
                       adapter->board.power_enable_active_low, 5);
    if (ret != 0)
    {
        return ret;
    }
    ret = sdk_power_on(adapter, adapter->board.power_pin,
                       adapter->board.power_active_low, 10);
    if (ret != 0)
    {
        return ret;
    }
    return adapter->ops.gpio_output_config(adapter->ops.ctx, adapter->board.reset_pin,
                                           physical_level(true, adapter->board.reset_active_low));
}

int rtk_touch_board_sdk_setup(rtk_touch_board_sdk_t *adapter,
                              const T_RTK_TOUCH_BOARD_SDK *board,
                              const T_RTK_TOUCH_SDK_OPS *ops)
{
    if (adapter == NULL || board == NULL || ops == NULL || board->sensor == NULL ||
        board->sensor->read == NULL || board->i2c.scl_pin == RTK_TOUCH_PIN_NONE ||
        board->i2c.sda_pin == RTK_TOUCH_PIN_NONE || board->irq_pin == RTK_TOUCH_PIN_NONE ||
        board->reset_pin == RTK_TOUCH_PIN_NONE || board->i2c.address > 0x7f ||
        board->i2c.frequency_hz == 0 || board->timeout_ms == 0 ||
        board->irq_edge > RTK_TOUCH_IRQ_EDGE_RISING ||
        board->timeout_ms > INT32_MAX || board->stack_size == 0 ||
        ops->i2c_config == NULL || ops->write_read == NULL ||
        ops->gpio_input_config == NULL || ops->gpio_output_config == NULL ||
        ops->gpio_write == NULL || ops->irq_config == NULL || ops->delay_ms == NULL)
    {
        return -EINVAL;
    }
    if (adapter->configured)
    {
        return -EBUSY;
    }
    adapter->board = *board;
    adapter->ops = *ops;
    adapter->config = (rtk_touch_device_config_t)
    {
        .sensor = board->sensor,
         .bus = {.ctx = adapter, .write_read = sdk_write_read,
                 .reset = sdk_reset, .delay_ms = sdk_delay
                },
          .timeout_ms = board->timeout_ms,
           .stack_size = board->stack_size,
            .priority = board->priority,
             .board_ctx = adapter,
              .prepare = sdk_prepare,
               .irq_control = sdk_irq_control,
    };
    adapter->configured = true;
    return 0;
}

int rtk_touch_board_sdk_init(rtk_touch_board_sdk_t *adapter)
{
    if (adapter == NULL || !adapter->configured)
    {
        return -EINVAL;
    }
    return rtk_touch_device_init(&adapter->device, &adapter->config);
}

rtk_touch_data_t rtk_touch_board_sdk_snapshot(rtk_touch_board_sdk_t *adapter)
{
    if (adapter == NULL || !adapter->configured)
    {
        return (rtk_touch_data_t) {0};
    }
    return rtk_touch_device_get_data(&adapter->device);
}

static rtk_touch_data_t sdk_default_get_data(void)
{
    return rtk_touch_board_sdk_snapshot(default_adapter);
}

static int sdk_default_init(void *ctx)
{
    rtk_touch_board_sdk_t *adapter = ctx;
    int ret = rtk_touch_board_sdk_init(adapter);
    if (ret == 0)
    {
        default_provider.get_data = sdk_default_get_data;
        default_provider.timeout_ms = adapter->board.timeout_ms;
        rtk_touch_register(&default_provider);
    }
    return ret;
}

int rtk_touch_board_sdk_bind_default(rtk_touch_board_sdk_t *adapter)
{
    if (adapter == NULL || !adapter->configured)
    {
        return -EINVAL;
    }
    if (default_adapter != NULL && default_adapter != adapter)
    {
        return -EBUSY;
    }
    /* Public registration and lifecycle are serialized by application startup. */
    default_adapter = adapter;
    rtk_touch_register_initializer(sdk_default_init, adapter);
    return 0;
}
