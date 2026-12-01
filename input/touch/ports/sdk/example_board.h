/* Copyright (c) 2026 Realtek Semiconductor Corporation.
 * SPDX-License-Identifier: Apache-2.0
 * Integration template only: replace all TOUCH_BOARD_* macros with validated
 * SDK-native values. This header is not built and defines no invented wiring.
 */
#ifndef RTK_TOUCH_SDK_EXAMPLE_BOARD_H
#define RTK_TOUCH_SDK_EXAMPLE_BOARD_H
#include "rtk_touch_board_sdk.h"

#if defined(TOUCH_BOARD_I2C_INSTANCE) && defined(TOUCH_BOARD_SCL_PIN) && \
    defined(TOUCH_BOARD_SDA_PIN) && defined(TOUCH_BOARD_IRQ_PIN) && \
    defined(TOUCH_BOARD_RESET_PIN) && defined(TOUCH_BOARD_I2C_ADDRESS) && \
    defined(TOUCH_BOARD_I2C_FREQUENCY_HZ) && defined(TOUCH_BOARD_IRQ_ACTIVE_LOW) && \
    defined(TOUCH_BOARD_RESET_ACTIVE_LOW)
static const T_RTK_TOUCH_BOARD_SDK example_touch_board =
{
    .sensor = &rtk_touch_sensor_chsc6417,
    .i2c =
    {
        .instance = TOUCH_BOARD_I2C_INSTANCE,
        .scl_pin = TOUCH_BOARD_SCL_PIN,
        .sda_pin = TOUCH_BOARD_SDA_PIN,
        .address = TOUCH_BOARD_I2C_ADDRESS,
        .frequency_hz = TOUCH_BOARD_I2C_FREQUENCY_HZ,
    },
    .irq_pin = TOUCH_BOARD_IRQ_PIN,
    .reset_pin = TOUCH_BOARD_RESET_PIN,
    .power_enable_pin = RTK_TOUCH_PIN_NONE,
    .power_pin = RTK_TOUCH_PIN_NONE,
    .irq_active_low = TOUCH_BOARD_IRQ_ACTIVE_LOW,
    .reset_active_low = TOUCH_BOARD_RESET_ACTIVE_LOW,
    .irq_pull_up = true,
    .timeout_ms = 30,
    .stack_size = 2048,
    .priority = 1,
};
#endif
#endif
