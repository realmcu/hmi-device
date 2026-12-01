/* SPDX-License-Identifier: Apache-2.0 */
#include <assert.h>
#include <errno.h>
#include <stdio.h>
#include "fake_gpio_sdk.h"
#include "rtk_touch_gpio_8773g.h"
static unsigned depth, peripheral_calls, masks, clears, notifications, input_calls, pad_calls,
       irq_setups;
static bool enabled;
static int last_polarity;
static P_GPIO_CBACK registered;
static void foreign_callback(uint32_t x) { (void)x; }
uint32_t os_lock(void) { return depth++; }
void os_unlock(uint32_t k) { assert(depth == k + 1); --depth; }
T_GPIO_STATUS hal_gpio_init_pin(uint8_t pin, int type, int dir, int pull)
{ assert(pin == 2 && type == GPIO_TYPE_CORE && dir == GPIO_DIR_INPUT && pull == GPIO_PULL_UP); ++input_calls; return GPIO_STATUS_OK; }
void Pad_Config(uint8_t pin, int mode, int power, int pull, int output, int high)
{ assert(pin == 3 && mode == PAD_SW_MODE && power == PAD_IS_PWRON && pull == PAD_PULL_NONE && output == PAD_OUT_ENABLE); assert(high == 0 || high == 1); ++pad_calls; }
bool hal_gpio_get_isr_callback(uint8_t pin, P_GPIO_CBACK *cb, uint32_t *ctx)
{ assert(pin == 2); *cb = registered; *ctx = 0; return true; }
void RCC_PeriphClockCmd(uint32_t p, uint32_t c, int on)
{ assert(p == APBPeriph_GPIOA && c == APBPeriph_GPIOA_CLOCK && on == ENABLE); ++peripheral_calls; }
void GPIOx_MaskINTConfig(void *port, uint32_t pin, int mask)
{ assert(port == GPIOA && pin == (1U << 2) && mask == ENABLE); ++masks; }
void GPIOx_INTConfig(void *port, uint32_t pin, int on)
{ assert(port == GPIOA && pin == (1U << 2) && on == DISABLE); enabled = false; }
void GPIOx_ClearINTPendingBit(void *port, uint32_t pin)
{ assert(port == GPIOA && pin == (1U << 2)); ++clears; }
T_GPIO_STATUS hal_gpio_set_up_irq(uint8_t pin, int trigger, int polarity, bool debounce)
{ assert(pin == 2 && trigger == GPIO_IRQ_EDGE && !debounce); last_polarity = polarity; ++irq_setups; return GPIO_STATUS_OK; }
T_GPIO_STATUS hal_gpio_irq_disable(uint8_t pin) { assert(pin == 2); enabled = false; return GPIO_STATUS_OK; }
bool hal_gpio_register_isr_callback(uint8_t pin, P_GPIO_CBACK cb, uint32_t ctx)
{ assert(pin == 2 && cb && ctx == 0); registered = cb; return true; }
T_GPIO_STATUS hal_gpio_irq_enable(uint8_t pin) { assert(pin == 2 && registered); enabled = true; return GPIO_STATUS_OK; }
void platform_delay_ms(uint32_t ms) { assert(ms == 17); }
static void notify(void *ctx) { assert(ctx == &notifications); ++notifications; }
int main(void)
{
    rtk_touch_gpio_8773g_t state = {0}, other = {0};
    assert(rtk_touch_gpio_8773g_input(NULL, 103, true) == -EINVAL);
    assert(rtk_touch_gpio_8773g_input(NULL, 2, true) == 0 && input_calls == 1);
    assert(rtk_touch_gpio_8773g_output(NULL, 3, true) == 0);
    assert(rtk_touch_gpio_8773g_write(NULL, 3, false) == 0 && pad_calls == 2);
    assert(rtk_touch_gpio_8773g_output(NULL, UINT32_MAX, true) == -EINVAL);
    assert(rtk_touch_gpio_8773g_irq(NULL, 2, true, false, NULL, NULL) == -EINVAL);
    assert(rtk_touch_gpio_8773g_irq(&state, 3, true, false, NULL, NULL) == -EINVAL);
    assert(rtk_touch_gpio_8773g_irq(&state, 2, true, true, NULL, NULL) == -EINVAL);
    registered = foreign_callback;
    assert(rtk_touch_gpio_8773g_irq(&state, 2, true, true, notify, &notifications) == -EBUSY);
    assert(peripheral_calls == 0); /* never steal an existing GPIO callback */
    registered = NULL;
    assert(rtk_touch_gpio_8773g_irq(&state, 2, true, false, NULL, NULL) == 0 && !enabled);
    assert(rtk_touch_gpio_8773g_irq(&state, 2, true, true, notify, &notifications) == 0 && enabled);
    assert(last_polarity == GPIO_IRQ_ACTIVE_LOW && irq_setups == 1);
    unsigned before = clears; registered(0); assert(notifications == 1 && clears == before + 1);
    assert(rtk_touch_gpio_8773g_irq(&other, 2, true, true, notify, &notifications) == -EBUSY);
    assert(rtk_touch_gpio_8773g_irq(&state, 2, true, false, NULL, NULL) == 0 && !enabled);
    before = clears; registered(0); assert(notifications == 1 &&
                                           clears == before + 1); /* acknowledge but don't deliver */
    assert(rtk_touch_gpio_8773g_irq(&state, 2, false, true, notify, &notifications) == 0);
    assert(last_polarity == GPIO_IRQ_ACTIVE_HIGH);
    rtk_touch_gpio_8773g_delay(NULL, 17);
    assert(depth == 0 && masks > 0);
    puts("PASS GPIO HAL per-pin routing, explicit edge, foreign owner refusal, disable gating and Pad output");
    return 0;
}
