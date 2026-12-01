/* SPDX-License-Identifier: Apache-2.0 */
#ifndef TOUCH_I2C_FAKE_SDK_H
#define TOUCH_I2C_FAKE_SDK_H
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
typedef enum {DISABLE = 0, ENABLE = 1} FunctionalState;
typedef struct
{
    volatile uint32_t IC_RAW_INTR_STAT, IC_TX_ABRT_SOURCE, IC_STATUS, IC_ENABLE_STATUS;
    volatile uint32_t IC_DATA_CMD, IC_CON, IC_INTR_MASK;
} I2C_TypeDef;
extern I2C_TypeDef fake_i2c[3];
#define I2C0 (&fake_i2c[0])
#define I2C1 (&fake_i2c[1])
#define I2C2 (&fake_i2c[2])
#define I2C_INT_TX_ABRT (1u<<6)
#define I2C_INT_TX_OVER (1u<<3)
#define I2C_INT_RX_OVER (1u<<1)
#define I2C_INT_RX_UNDER (1u<<0)
#define I2C_INT_STOP_DET (1u<<9)
#define ABRT_7B_ADDR_NOACK (1u<<0)
#define ABRT_10ADDR1_NOACK (1u<<1)
#define ABRT_10ADDR2_NOACK (1u<<2)
#define ARB_LOST (1u<<12)
#define ABRT_TXDATA_NOACK (1u<<3)
#define I2C_FLAG_TFNF (1u<<1)
#define I2C_FLAG_TFE (1u<<2)
#define I2C_FLAG_RFNE (1u<<3)
#define I2C_0X10_CMD (1u<<8)
#define I2C_0X10_STOP (1u<<9)
#define I2C_CLOCK_DIV_1 0
#define I2C_DeviveMode_Master 1
#define I2C_AddressMode_7BIT 0
#define I2C_WRITE_CMD 0
#define I2C_READ_CMD 1
#define I2C_STOP_DISABLE 0
#define I2C_STOP_ENABLE 1
#define SPIC0_SIO2 103u
#define IS_PIN_NUMBER(p) ((p)<109u)
#define PAD_PINMUX_MODE 1
#define PAD_IS_PWRON 1
#define PAD_PULL_UP 1
#define PAD_OUT_DISABLE 0
#define PAD_OUT_HIGH 1
#define APBPeriph_I2C0 10u
#define APBPeriph_I2C1 11u
#define APBPeriph_I2C2 12u
#define APBPeriph_I2C0_CLOCK 20u
#define APBPeriph_I2C1_CLOCK 21u
#define APBPeriph_I2C2_CLOCK 22u
#define I2C0_CLK 30u
#define I2C1_CLK 31u
#define I2C2_CLK 32u
#define I2C0_DAT 40u
#define I2C1_DAT 41u
#define I2C2_DAT 42u
typedef struct {uint32_t I2C_Clock, I2C_ClockSpeed, I2C_DeviveMode, I2C_AddressMode, I2C_SlaveAddress, I2C_TxDmaEn, I2C_RxDmaEn;} I2C_InitTypeDef;
void RCC_PeriphClockCmd(uint32_t, uint32_t, FunctionalState);
void Pad_Config(uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t);
void Pinmux_Config(uint32_t, uint8_t);
void I2C_Cmd(I2C_TypeDef *, FunctionalState);
void I2C_ClearAllINT(I2C_TypeDef *);
void I2C_ClearINTPendingBit(I2C_TypeDef *, uint16_t);
void I2C_ClkDivConfig(I2C_TypeDef *, uint16_t);
void I2C_StructInit(I2C_InitTypeDef *);
void I2C_Init(I2C_TypeDef *, I2C_InitTypeDef *);
void I2C_SetSlaveAddress(I2C_TypeDef *, uint16_t);
void I2C_SendCmd(I2C_TypeDef *, uint32_t, uint8_t, uint32_t);
uint8_t I2C_ReceiveData(I2C_TypeDef *);
bool os_mutex_create(void **);
bool os_mutex_take(void *, uint32_t);
bool os_mutex_give(void *);
uint64_t os_sys_time_get(void);
void platform_delay_us(uint32_t);
#endif
