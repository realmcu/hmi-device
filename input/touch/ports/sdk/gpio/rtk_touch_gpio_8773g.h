/* Copyright (c) 2026 Realtek Semiconductor Corporation.
 * SPDX-License-Identifier: Apache-2.0
 */
#ifndef RTK_TOUCH_GPIO_8773G_H
#define RTK_TOUCH_GPIO_8773G_H
#include <stdbool.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif

/* Persistent, zero-initialized SDK GPIO callback context. Assign its address to
 * SDK_OPS.ctx. I2C callbacks ignore ctx, so this context can be shared there.
 * Lifecycle calls are serialized in thread context after platform/OSIF readiness.
 * SDK IRQ router must own GPIO_A2_7_IRQn; do not use this IRQ helper when a
 * Zephyr GPIO dispatcher owns that group. In that case board integration must
 * supply a Zephyr GPIO callback bridge instead. Outputs remain SDK Pad helpers.
 */
typedef struct
{
    void (*notify)(void *);
    void *notify_ctx;
    bool irq_enabled;
} rtk_touch_gpio_8773g_t;

int rtk_touch_gpio_8773g_input(void *ctx, uint32_t pin, bool pull_up);
int rtk_touch_gpio_8773g_output(void *ctx, uint32_t pin, bool physical_high);
int rtk_touch_gpio_8773g_write(void *ctx, uint32_t pin, bool physical_high);
/* IRQ supports ADC_2 only. falling is explicit edge selection, not GPIO polarity.
 * Reuses SDK per-pin ISR routing; never replaces the physical group vector.
 * Successful disable masks/disables this pin and gates delivery on this unicore
 * platform. No I2C, allocation or waiting occurs in the ISR shim.
 */
int rtk_touch_gpio_8773g_irq(void *ctx, uint32_t pin, bool falling, bool enabled,
                             void (*notify)(void *), void *notify_ctx);
void rtk_touch_gpio_8773g_delay(void *ctx, uint32_t ms);
#ifdef __cplusplus
}
#endif
#endif
