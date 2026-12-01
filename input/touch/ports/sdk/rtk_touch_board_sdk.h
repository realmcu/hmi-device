/* Copyright (c) 2026 Realtek Semiconductor Corporation.
 * SPDX-License-Identifier: Apache-2.0
 */
#ifndef RTK_TOUCH_BOARD_SDK_H
#define RTK_TOUCH_BOARD_SDK_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "rtk_touch_device.h"

#ifdef __cplusplus
extern "C" {
#endif

#ifndef RTK_TOUCH_PIN_NONE
#define RTK_TOUCH_PIN_NONE UINT32_MAX
#endif

typedef struct
{
    uint32_t instance;
    uint32_t scl_pin;
    uint32_t sda_pin;
    uint16_t address; /* 7-bit, unshifted */
    uint32_t frequency_hz;
} T_RTK_TOUCH_I2C_BUS;

typedef enum
{
    RTK_TOUCH_IRQ_EDGE_FROM_POLARITY = 0,
    RTK_TOUCH_IRQ_EDGE_FALLING,
    RTK_TOUCH_IRQ_EDGE_RISING,
} T_RTK_TOUCH_IRQ_EDGE;

typedef struct
{
    const rtk_touch_sensor_t *sensor;
    T_RTK_TOUCH_I2C_BUS i2c;
    uint32_t irq_pin;
    uint32_t reset_pin;
    uint32_t power_enable_pin; /* RTK_TOUCH_PIN_NONE when absent */
    uint32_t power_pin;        /* RTK_TOUCH_PIN_NONE when absent */
    bool irq_active_low;
    /* Explicit edge is independent of logical polarity. Zero preserves the
     * historical SDK default of falling when active-low, rising otherwise. */
    T_RTK_TOUCH_IRQ_EDGE irq_edge;
    bool reset_active_low;
    bool power_enable_active_low;
    bool power_active_low;
    bool irq_pull_up;
    uint32_t timeout_ms;
    uint16_t stack_size;
    uint16_t priority; /* SDK OSIF priority, not Zephyr device init priority */
} T_RTK_TOUCH_BOARD_SDK;

typedef struct
{
    void *ctx;
    int (*i2c_config)(void *ctx, const T_RTK_TOUCH_I2C_BUS *bus);
    int (*write_read)(void *ctx, uint32_t instance, uint16_t address,
                      const uint8_t *tx, size_t txlen, uint8_t *rx, size_t rxlen);
    int (*gpio_input_config)(void *ctx, uint32_t pin, bool pull_up);
    int (*gpio_output_config)(void *ctx, uint32_t pin, bool physical_high);
    int (*gpio_write)(void *ctx, uint32_t pin, bool physical_high);
    /* Disable must mask/quiesce callback delivery before returning success.
     * Enable must install callback/context before unmasking the requested edge.
     * All functions return 0 or negative errno; IRQ callback does no I2C.
     */
    int (*irq_config)(void *ctx, uint32_t pin, bool falling, bool enabled,
                      void (*notify)(void *), void *notify_ctx);
    void (*delay_ms)(void *ctx, uint32_t ms);
} T_RTK_TOUCH_SDK_OPS;

typedef struct
{
    T_RTK_TOUCH_BOARD_SDK board;
    T_RTK_TOUCH_SDK_OPS ops;
    rtk_touch_device_config_t config;
    rtk_touch_device_t device;
    bool configured;
} rtk_touch_board_sdk_t;

/* Zero-initialize once; setup copies descriptors and touches no hardware.
 * Do not overwrite a configured adapter: it may own running OSIF resources.
 * Adapter/ops.ctx must outlive all initialized tasks and default registration.
 */
int rtk_touch_board_sdk_setup(rtk_touch_board_sdk_t *adapter,
                              const T_RTK_TOUCH_BOARD_SDK *board,
                              const T_RTK_TOUCH_SDK_OPS *ops);
int rtk_touch_board_sdk_init(rtk_touch_board_sdk_t *adapter);
rtk_touch_data_t rtk_touch_board_sdk_snapshot(rtk_touch_board_sdk_t *adapter);
/* Bind lazy default initialization; hardware starts when public rtk_touch_init
 * invokes the registered initializer. Binding alone never touches hardware.
 */
int rtk_touch_board_sdk_bind_default(rtk_touch_board_sdk_t *adapter);

#ifdef __cplusplus
}
#endif
#endif /* RTK_TOUCH_BOARD_SDK_H */
