/* SPDX-License-Identifier: Apache-2.0 */
#ifndef TOUCH_MODES_FAKE_GPIO_SDK_H
#define TOUCH_MODES_FAKE_GPIO_SDK_H
#include <stdbool.h>
#include <stdint.h>
#define ADC_2 2
#define SPIC0_SIO2 103
#define IS_PIN_NUMBER(n) ((n)<109U)
#define ENABLE 1
#define DISABLE 0
#define PAD_SW_MODE 3
#define PAD_IS_PWRON 1
#define PAD_PULL_NONE 0
#define PAD_OUT_ENABLE 1
#define PAD_OUT_HIGH 1
#define PAD_OUT_LOW 0
#define APBPeriph_GPIOA 10
#define APBPeriph_GPIOA_CLOCK 20
#define GPIOA ((void*)1)
#define GPIO_GetPin(pin) (1U << (pin))
typedef enum {GPIO_STATUS_OK, GPIO_STATUS_ERROR_PIN, GPIO_STATUS_INVALID_PARAMETER, GPIO_STATUS_ERROR} T_GPIO_STATUS;
typedef void (*P_GPIO_CBACK)(uint32_t);
#define GPIO_TYPE_CORE 1
#define GPIO_DIR_INPUT 0
#define GPIO_PULL_UP 1
#define GPIO_PULL_NONE 0
#define GPIO_IRQ_EDGE 1
#define GPIO_IRQ_ACTIVE_LOW 0
#define GPIO_IRQ_ACTIVE_HIGH 1
T_GPIO_STATUS hal_gpio_init_pin(uint8_t, int, int, int);
void Pad_Config(uint8_t, int, int, int, int, int);
bool hal_gpio_get_isr_callback(uint8_t, P_GPIO_CBACK *, uint32_t *);
void RCC_PeriphClockCmd(uint32_t, uint32_t, int);
uint32_t os_lock(void);
void os_unlock(uint32_t);
void GPIOx_MaskINTConfig(void *, uint32_t, int);
void GPIOx_INTConfig(void *, uint32_t, int);
void GPIOx_ClearINTPendingBit(void *, uint32_t);
T_GPIO_STATUS hal_gpio_set_up_irq(uint8_t, int, int, bool);
T_GPIO_STATUS hal_gpio_irq_disable(uint8_t);
bool hal_gpio_register_isr_callback(uint8_t, P_GPIO_CBACK, uint32_t);
T_GPIO_STATUS hal_gpio_irq_enable(uint8_t);
void platform_delay_ms(uint32_t);
#endif
