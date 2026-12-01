/* Copyright (c) 2026 Realtek Semiconductor Corporation.
 * SPDX-License-Identifier: Apache-2.0
 */
#include <errno.h>
#include <string.h>
#include "rtk_touch_i2c_8773g.h"
#include "rtl876x_i2c.h"
#include "rtl876x_pinmux.h"
#include "rtl876x_rcc.h"
#include "os_sched.h"
#include "os_sync.h"
#include "platform_utils.h"

#ifndef CONFIG_REALTEK_TOUCH_I2C_TIMEOUT_MS
#define CONFIG_REALTEK_TOUCH_I2C_TIMEOUT_MS 50U
#endif
#define TOUCH_I2C_MAX_BYTES 64U
#define TOUCH_I2C_RESTART (1UL << 10)
#define TOUCH_I2C_BUSY ((1UL << 0) | (1UL << 5))

/* Board initialization is serialized by the application. Ownership never moves
 * to another backend; mutex creation must not race with another configure call. */
typedef struct
{
    void *mutex;
    bool configured;
    T_RTK_TOUCH_I2C_BUS bus;
} touch_i2c_owner_t;
static touch_i2c_owner_t owners[3];

typedef struct
{
    uint64_t started_ms;
    uint32_t polls_left;
} touch_i2c_deadline_t;

static I2C_TypeDef *controller(uint32_t instance)
{
    switch (instance)
    {
    case 0: return I2C0;
    case 1: return I2C1;
    case 2: return I2C2;
    default: return NULL;
    }
}
static touch_i2c_deadline_t deadline_begin(void)
{
    return (touch_i2c_deadline_t)
    {
        .started_ms = os_sys_time_get(),
         .polls_left = CONFIG_REALTEK_TOUCH_I2C_TIMEOUT_MS * 1000U,
    };
}
static int deadline_check(const touch_i2c_deadline_t *deadline)
{
    uint64_t now = os_sys_time_get();
    if (now < deadline->started_ms ||
        now - deadline->started_ms >= CONFIG_REALTEK_TOUCH_I2C_TIMEOUT_MS ||
        deadline->polls_left == 0U)
    {
        return -ETIMEDOUT;
    }
    return 0;
}
static int pause_poll(touch_i2c_deadline_t *deadline)
{
    int ret = deadline_check(deadline);
    if (ret != 0) { return ret; }
    deadline->polls_left--;
    /* Also bounds wait duration if the OS tick stops advancing. */
    platform_delay_us(1);
    return 0;
}
static int transfer_error(I2C_TypeDef *i2c)
{
    uint32_t raw = i2c->IC_RAW_INTR_STAT;
    if ((raw & I2C_INT_TX_ABRT) != 0U)
    {
        uint32_t source = i2c->IC_TX_ABRT_SOURCE;
        if ((source & (ABRT_7B_ADDR_NOACK | ABRT_10ADDR1_NOACK | ABRT_10ADDR2_NOACK)) != 0U)
        {
            return -ENXIO;
        }
        if ((source & ARB_LOST) != 0U)
        {
            return -EAGAIN;
        }
        return -EIO;
    }
    if ((raw & (I2C_INT_TX_OVER | I2C_INT_RX_OVER | I2C_INT_RX_UNDER)) != 0U)
    {
        return -EIO;
    }
    return 0;
}
static int wait_status(I2C_TypeDef *i2c, uint32_t mask, bool set,
                       touch_i2c_deadline_t *deadline)
{
    for (;;)
    {
        int ret = transfer_error(i2c);
        if (ret != 0) { return ret; }
        ret = deadline_check(deadline);
        if (ret != 0) { return ret; }
        if (((i2c->IC_STATUS & mask) != 0U) == set) { return 0; }
        ret = pause_poll(deadline);
        if (ret != 0) { return ret; }
    }
}
static int set_enabled(I2C_TypeDef *i2c, bool enabled,
                       touch_i2c_deadline_t *deadline)
{
    I2C_Cmd(i2c, enabled ? ENABLE : DISABLE);
    /* Do not reject a stale TX_ABRT while disabling to recover a failed transfer. */
    while (((i2c->IC_ENABLE_STATUS & 1U) != 0U) != enabled)
    {
        int ret = pause_poll(deadline);
        if (ret != 0) { return ret; }
    }
    return deadline_check(deadline);
}
static void recover_controller(I2C_TypeDef *i2c)
{
    touch_i2c_deadline_t cleanup = deadline_begin();
    /* A bounded disable flushes the hardware command/RX FIFOs. Leave disabled;
     * the next transaction performs a checked disable/clear/enable sequence. */
    (void)set_enabled(i2c, false, &cleanup);
    I2C_ClearAllINT(i2c);
}
static bool valid_pad(uint32_t pin)
{
    /* SPIC0 dedicated pins 103..108 explicitly have no pinmux functions. */
    return IS_PIN_NUMBER(pin) && pin < SPIC0_SIO2;
}

int rtk_touch_i2c_8773g_config(void *ctx, const T_RTK_TOUCH_I2C_BUS *bus)
{
    (void)ctx;
    if (bus == NULL || controller(bus->instance) == NULL ||
        !valid_pad(bus->scl_pin) || !valid_pad(bus->sda_pin) ||
        bus->scl_pin == bus->sda_pin || bus->address > 0x7fU ||
        (bus->frequency_hz != 100000U && bus->frequency_hz != 400000U))
    {
        return -EINVAL;
    }
    for (uint32_t i = 0; i < 3U; ++i)
    {
        if (i != bus->instance && owners[i].configured &&
            (owners[i].bus.scl_pin == bus->scl_pin || owners[i].bus.scl_pin == bus->sda_pin ||
             owners[i].bus.sda_pin == bus->scl_pin || owners[i].bus.sda_pin == bus->sda_pin))
        {
            return -EBUSY;
        }
    }
    touch_i2c_owner_t *owner = &owners[bus->instance];
    if (owner->mutex == NULL && !os_mutex_create(&owner->mutex))
    {
        owner->mutex = NULL;
        return -ENOMEM;
    }
    if (!os_mutex_take(owner->mutex, CONFIG_REALTEK_TOUCH_I2C_TIMEOUT_MS))
    {
        return -ETIMEDOUT;
    }
    int ret = 0;
    if (owner->configured)
    {
        ret = owner->bus.scl_pin == bus->scl_pin && owner->bus.sda_pin == bus->sda_pin &&
              owner->bus.frequency_hz == bus->frequency_hz ? 0 : -EBUSY;
        (void)os_mutex_give(owner->mutex);
        return ret;
    }
    static const uint32_t peripherals[] = {APBPeriph_I2C0, APBPeriph_I2C1, APBPeriph_I2C2};
    static const uint32_t clocks[] = {APBPeriph_I2C0_CLOCK, APBPeriph_I2C1_CLOCK, APBPeriph_I2C2_CLOCK};
    static const uint8_t scl_functions[] = {I2C0_CLK, I2C1_CLK, I2C2_CLK};
    static const uint8_t sda_functions[] = {I2C0_DAT, I2C1_DAT, I2C2_DAT};
    RCC_PeriphClockCmd(peripherals[bus->instance], clocks[bus->instance], ENABLE);
    I2C_TypeDef *i2c = controller(bus->instance);
    touch_i2c_deadline_t deadline = deadline_begin();
    ret = set_enabled(i2c, false, &deadline);
    if (ret == 0)
    {
        Pad_Config(bus->scl_pin, PAD_PINMUX_MODE, PAD_IS_PWRON, PAD_PULL_UP,
                   PAD_OUT_DISABLE, PAD_OUT_HIGH);
        Pad_Config(bus->sda_pin, PAD_PINMUX_MODE, PAD_IS_PWRON, PAD_PULL_UP,
                   PAD_OUT_DISABLE, PAD_OUT_HIGH);
        Pinmux_Config(bus->scl_pin, scl_functions[bus->instance]);
        Pinmux_Config(bus->sda_pin, sda_functions[bus->instance]);
        I2C_ClkDivConfig(i2c, I2C_CLOCK_DIV_1);
        I2C_InitTypeDef init;
        I2C_StructInit(&init);
        init.I2C_Clock = 40000000U;
        init.I2C_ClockSpeed = bus->frequency_hz;
        init.I2C_DeviveMode = I2C_DeviveMode_Master;
        init.I2C_AddressMode = I2C_AddressMode_7BIT;
        init.I2C_SlaveAddress = bus->address;
        init.I2C_TxDmaEn = DISABLE;
        init.I2C_RxDmaEn = DISABLE;
        I2C_Init(i2c, &init);
        /* Explicit repeated-start support and raw polling, with IRQs masked. */
        i2c->IC_CON |= (1UL << 5);
        i2c->IC_INTR_MASK = 0U;
        I2C_ClearAllINT(i2c);
        ret = set_enabled(i2c, true, &deadline);
        if (ret == 0)
        {
            owner->bus = *bus;
            owner->configured = true;
        }
    }
    if (ret != 0) { recover_controller(i2c); }
    (void)os_mutex_give(owner->mutex);
    return ret;
}

int rtk_touch_i2c_8773g_write_read(void *ctx, uint32_t instance, uint16_t address,
                                   const uint8_t *tx, size_t txlen,
                                   uint8_t *rx, size_t rxlen)
{
    (void)ctx;
    I2C_TypeDef *i2c = controller(instance);
    if (i2c == NULL || address > 0x7fU || tx == NULL || rx == NULL ||
        txlen == 0U || rxlen == 0U || txlen > TOUCH_I2C_MAX_BYTES || rxlen > TOUCH_I2C_MAX_BYTES)
    {
        return -EINVAL;
    }
    touch_i2c_owner_t *owner = &owners[instance];
    if (!owner->configured || owner->mutex == NULL) { return -ENODEV; }
    if (!os_mutex_take(owner->mutex, CONFIG_REALTEK_TOUCH_I2C_TIMEOUT_MS))
    {
        return -ETIMEDOUT;
    }
    uint8_t received[TOUCH_I2C_MAX_BYTES];
    touch_i2c_deadline_t deadline = deadline_begin();
    int ret = wait_status(i2c, TOUCH_I2C_BUSY, false, &deadline);
    if (ret == 0) { ret = set_enabled(i2c, false, &deadline); }
    if (ret == 0)
    {
        I2C_ClearAllINT(i2c);
        I2C_SetSlaveAddress(i2c, address);
        ret = set_enabled(i2c, true, &deadline);
    }
    for (size_t i = 0; ret == 0 && i < txlen; ++i)
    {
        ret = wait_status(i2c, I2C_FLAG_TFNF, true, &deadline);
        if (ret == 0) { I2C_SendCmd(i2c, I2C_WRITE_CMD, tx[i], I2C_STOP_DISABLE); }
    }
    for (size_t i = 0; ret == 0 && i < rxlen; ++i)
    {
        ret = wait_status(i2c, I2C_FLAG_TFNF, true, &deadline);
        if (ret != 0) { break; }
        if (i == 0U)
        {
            /* DATA_CMD is not RMW-safe: reading it pops RX data. Write the entire
             * READ/RESTART/optional STOP command explicitly for the first read. */
            i2c->IC_DATA_CMD = I2C_0X10_CMD | TOUCH_I2C_RESTART |
                               (rxlen == 1U ? I2C_0X10_STOP : 0U);
        }
        else
        {
            I2C_SendCmd(i2c, I2C_READ_CMD, 0, i + 1U == rxlen ? I2C_STOP_ENABLE : I2C_STOP_DISABLE);
        }
        /* Only one outstanding read avoids overflowing the 24-byte RX FIFO. */
        ret = wait_status(i2c, I2C_FLAG_RFNE, true, &deadline);
        if (ret == 0) { received[i] = I2C_ReceiveData(i2c); }
    }
    while (ret == 0)
    {
        ret = transfer_error(i2c);
        if (ret != 0) { break; }
        ret = deadline_check(&deadline);
        if (ret != 0) { break; }
        if ((i2c->IC_RAW_INTR_STAT & I2C_INT_STOP_DET) != 0U &&
            (i2c->IC_STATUS & TOUCH_I2C_BUSY) == 0U &&
            (i2c->IC_STATUS & I2C_FLAG_TFE) != 0U)
        {
            I2C_ClearINTPendingBit(i2c, I2C_INT_STOP_DET);
            memcpy(rx, received, rxlen);
            break;
        }
        ret = pause_poll(&deadline);
    }
    if (ret != 0) { recover_controller(i2c); }
    (void)os_mutex_give(owner->mutex);
    return ret;
}
