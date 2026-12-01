/* Copyright (c) 2026 Realtek Semiconductor Corporation.
 * SPDX-License-Identifier: Apache-2.0
 */
#include <errno.h>
#include <stddef.h>
#include "rtk_touch_gpio_8773g.h"
#include "rtl876x_pinmux.h"
#include "rtl876x_gpio.h"
#include "rtl876x_rcc.h"
#include "hal_gpio.h"
#include "hal_gpio_int.h"
#include "os_sync.h"
#include "platform_utils.h"

static rtk_touch_gpio_8773g_t *irq_owner;

static bool valid_pad(uint32_t pin)
{
    return IS_PIN_NUMBER(pin) && pin < SPIC0_SIO2;
}
static int gpio_result(T_GPIO_STATUS status)
{
    if (status == GPIO_STATUS_OK) { return 0; }
    if (status == GPIO_STATUS_ERROR_PIN || status == GPIO_STATUS_INVALID_PARAMETER)
    {
        return -EINVAL;
    }
    return -EIO;
}

int rtk_touch_gpio_8773g_input(void *ctx, uint32_t pin, bool pull_up)
{
    (void)ctx;
    if (!valid_pad(pin)) { return -EINVAL; }
    return gpio_result(hal_gpio_init_pin((uint8_t)pin, GPIO_TYPE_CORE,
                                         GPIO_DIR_INPUT, pull_up ? GPIO_PULL_UP : GPIO_PULL_NONE));
}
int rtk_touch_gpio_8773g_output(void *ctx, uint32_t pin, bool physical_high)
{
    (void)ctx;
    if (!valid_pad(pin)) { return -EINVAL; }
    /* Software-controlled Pad output establishes the requested initial latch
     * without briefly driving a CORE GPIO's default-low state during reset. */
    Pad_Config((uint8_t)pin, PAD_SW_MODE, PAD_IS_PWRON, PAD_PULL_NONE,
               PAD_OUT_ENABLE, physical_high ? PAD_OUT_HIGH : PAD_OUT_LOW);
    return 0;
}
int rtk_touch_gpio_8773g_write(void *ctx, uint32_t pin, bool physical_high)
{
    return rtk_touch_gpio_8773g_output(ctx, pin, physical_high);
}

static void touch_pin_isr(uint32_t unused_context)
{
    (void)unused_context;
    /* Context is kept as a pointer here, not truncated into SDK's uint32 token. */
    uint32_t lock = os_lock();
    /* Acknowledge only the owned edge, regardless of whether the common device
     * is still gating notifications. Never clear another group's pending bits. */
    GPIOx_ClearINTPendingBit(GPIOA, GPIO_GetPin(ADC_2));
    if (irq_owner != NULL && irq_owner->irq_enabled && irq_owner->notify != NULL)
    {
        irq_owner->notify(irq_owner->notify_ctx);
    }
    os_unlock(lock);
}

int rtk_touch_gpio_8773g_irq(void *ctx, uint32_t pin, bool falling, bool enabled,
                             void (*notify)(void *), void *notify_ctx)
{
    rtk_touch_gpio_8773g_t *state = ctx;
    if (state == NULL || pin != ADC_2 || (enabled && notify == NULL))
    {
        return -EINVAL;
    }
    /* Do not replace another pin callback or steal an existing helper owner.
     * The SDK router routes ADC_2 through GPIOA2_VECTORn and shared NVIC group
     * GPIO_A2_7_IRQn; it remains responsible for demultiplexing other pins. */
    P_GPIO_CBACK existing = NULL;
    uint32_t existing_context = 0;
    if (irq_owner != NULL && irq_owner != state) { return -EBUSY; }
    if (!hal_gpio_get_isr_callback(ADC_2, &existing, &existing_context)) { return -EIO; }
    if (existing != NULL && existing != touch_pin_isr) { return -EBUSY; }

    RCC_PeriphClockCmd(APBPeriph_GPIOA, APBPeriph_GPIOA_CLOCK, ENABLE);
    /* Disable works before HAL pin allocation/configuration. Masking is per-pin;
     * never disable the shared NVIC group or reset the whole GPIO router. */
    uint32_t lock = os_lock();
    GPIOx_MaskINTConfig(GPIOA, GPIO_GetPin(ADC_2), ENABLE);
    GPIOx_INTConfig(GPIOA, GPIO_GetPin(ADC_2), DISABLE);
    state->irq_enabled = false;
    state->notify = NULL;
    state->notify_ctx = NULL;
    GPIOx_ClearINTPendingBit(GPIOA, GPIO_GetPin(ADC_2));
    os_unlock(lock);
    if (!enabled) { return 0; }

    int ret = gpio_result(hal_gpio_set_up_irq(ADC_2, GPIO_IRQ_EDGE,
                                              falling ? GPIO_IRQ_ACTIVE_LOW : GPIO_IRQ_ACTIVE_HIGH, false));
    if (ret != 0) { return ret; }
    ret = gpio_result(hal_gpio_irq_disable(ADC_2));
    if (ret != 0) { return ret; }
    if (!hal_gpio_register_isr_callback(ADC_2, touch_pin_isr, 0)) { return -EIO; }

    lock = os_lock();
    irq_owner = state;
    state->notify = notify;
    state->notify_ctx = notify_ctx;
    GPIOx_ClearINTPendingBit(GPIOA, GPIO_GetPin(ADC_2));
    state->irq_enabled = true;
    ret = gpio_result(hal_gpio_irq_enable(ADC_2));
    if (ret != 0)
    {
        GPIOx_MaskINTConfig(GPIOA, GPIO_GetPin(ADC_2), ENABLE);
        GPIOx_INTConfig(GPIOA, GPIO_GetPin(ADC_2), DISABLE);
        state->irq_enabled = false;
        state->notify = NULL;
        state->notify_ctx = NULL;
    }
    os_unlock(lock);
    return ret;
}
void rtk_touch_gpio_8773g_delay(void *ctx, uint32_t ms)
{
    (void)ctx;
    platform_delay_ms(ms);
}
