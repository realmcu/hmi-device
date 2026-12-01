/* SPDX-License-Identifier: Apache-2.0 */
#include <assert.h>
#include <errno.h>
#include <stdio.h>
#include <string.h>
#include "fake_sdk.h"
#include "rtk_touch_i2c_8773g.h"
I2C_TypeDef fake_i2c[3];
static int mode;
static unsigned create_calls, take_calls, give_calls, hal_calls, init_calls, disable_calls,
       clear_calls;
static bool create_ok = true, take_ok = true;
static uint64_t now;
static bool frozen_clock;
static unsigned delays, write_count, read_count, received_count;
static uint32_t commands[130];
static uint8_t writes[64];
static unsigned target_instance, expected_rx;
static uint32_t expected_frequency = 400000;
static unsigned pad_base = 10;
static bool enable_stuck, disable_stuck;
static unsigned error_after_reads = 1;
static uint16_t target_address;
static bool first_read_seen;
static T_RTK_TOUCH_I2C_BUS bus(unsigned instance) {return (T_RTK_TOUCH_I2C_BUS) {.instance = instance, .scl_pin = pad_base + instance * 2, .sda_pin = pad_base + 1 + instance * 2, .address = 0x2e, .frequency_hz = expected_frequency};}
static unsigned index_of(I2C_TypeDef *p) {assert(p >= fake_i2c && p < fake_i2c + 3); return (unsigned)(p - fake_i2c);}
static void record_read(I2C_TypeDef *p, uint32_t cmd)
{
    assert(read_count < 64); commands[write_count + read_count++] = cmd;
    if (mode == 1 && read_count >= error_after_reads) {p->IC_RAW_INTR_STAT |= I2C_INT_TX_ABRT; p->IC_TX_ABRT_SOURCE = ABRT_7B_ADDR_NOACK;}
    else if (mode == 2 && read_count >= error_after_reads) {p->IC_RAW_INTR_STAT |= I2C_INT_TX_ABRT; p->IC_TX_ABRT_SOURCE = ABRT_TXDATA_NOACK;}
    else if (mode == 3 && read_count >= error_after_reads) {p->IC_RAW_INTR_STAT |= I2C_INT_TX_ABRT; p->IC_TX_ABRT_SOURCE = ARB_LOST;}
    else if (mode == 4 && read_count >= error_after_reads) {p->IC_RAW_INTR_STAT |= I2C_INT_RX_OVER;}
    else if (mode != 6) {p->IC_STATUS |= I2C_FLAG_RFNE;}
    if (cmd & I2C_0X10_STOP) {if (mode != 7)p->IC_RAW_INTR_STAT |= I2C_INT_STOP_DET; if (mode == 8)p->IC_STATUS |= 1u;}
}
bool os_mutex_create(void **handle) {++create_calls; if (!create_ok) {*handle = (void *)0xdead; return false;}*handle = (void *)(uintptr_t)(create_calls + 1); return true;}
bool os_mutex_take(void *h, uint32_t wait) {assert(h != NULL); assert(wait == CONFIG_REALTEK_TOUCH_I2C_TIMEOUT_MS); ++take_calls; return take_ok;}
bool os_mutex_give(void *h) {assert(h); ++give_calls; return true;}
uint64_t os_sys_time_get(void) {return now;}
void platform_delay_us(uint32_t us)
{
    assert(us == 1); ++delays;
    if (!frozen_clock && delays % 10 == 0) { ++now; }
    I2C_TypeDef *p = &fake_i2c[target_instance];
    if (!first_read_seen && (p->IC_DATA_CMD & (1u << 10))) {first_read_seen = true; record_read(p, p->IC_DATA_CMD);}
}
void RCC_PeriphClockCmd(uint32_t p, uint32_t c, FunctionalState state) {assert(p == 10 + target_instance && c == 20 + target_instance && state == ENABLE); ++hal_calls;}
void Pad_Config(uint32_t pin, uint32_t m, uint32_t power, uint32_t pull, uint32_t out,
                uint32_t high) {assert(pin == bus(target_instance).scl_pin || pin == bus(target_instance).sda_pin); assert(m == PAD_PINMUX_MODE && power == PAD_IS_PWRON && pull == PAD_PULL_UP && out == PAD_OUT_DISABLE && high == PAD_OUT_HIGH); ++hal_calls;}
void Pinmux_Config(uint32_t pin, uint8_t f) {assert((pin == bus(target_instance).scl_pin && f == 30 + target_instance) || (pin == bus(target_instance).sda_pin && f == 40 + target_instance)); ++hal_calls;}
void I2C_Cmd(I2C_TypeDef *p, FunctionalState s) {++hal_calls; if ((s == ENABLE && enable_stuck) || (s == DISABLE && disable_stuck))return; if (s == DISABLE) {++disable_calls; p->IC_STATUS = I2C_FLAG_TFNF | I2C_FLAG_TFE; p->IC_DATA_CMD = 0;} p->IC_ENABLE_STATUS = s;}
void I2C_ClearAllINT(I2C_TypeDef *p) {++clear_calls; p->IC_RAW_INTR_STAT = 0; p->IC_TX_ABRT_SOURCE = 0;}
void I2C_ClearINTPendingBit(I2C_TypeDef *p, uint16_t bits) {assert(bits == I2C_INT_STOP_DET); p->IC_RAW_INTR_STAT &= ~bits;}
void I2C_ClkDivConfig(I2C_TypeDef *p, uint16_t div) {assert(index_of(p) == target_instance && div == I2C_CLOCK_DIV_1); ++hal_calls;}
void I2C_StructInit(I2C_InitTypeDef *init) {memset(init, 0, sizeof(*init));}
void I2C_Init(I2C_TypeDef *p, I2C_InitTypeDef *init) {assert(index_of(p) == target_instance); assert(init->I2C_Clock == 40000000 && init->I2C_ClockSpeed == expected_frequency && init->I2C_DeviveMode == I2C_DeviveMode_Master && init->I2C_AddressMode == I2C_AddressMode_7BIT && init->I2C_SlaveAddress == 0x2e && init->I2C_TxDmaEn == DISABLE && init->I2C_RxDmaEn == DISABLE); ++init_calls; ++hal_calls;}
void I2C_SetSlaveAddress(I2C_TypeDef *p, uint16_t addr) {assert(index_of(p) == target_instance); target_address = addr;}
void I2C_SendCmd(I2C_TypeDef *p, uint32_t cmd, uint8_t data, uint32_t stop)
{
    assert(index_of(p) == target_instance);
    if (cmd == I2C_WRITE_CMD) {assert(stop == I2C_STOP_DISABLE); writes[write_count] = data; commands[write_count++] = data; if (mode == 5)p->IC_STATUS &= ~I2C_FLAG_TFNF;}
    else {assert(cmd == I2C_READ_CMD); record_read(p, I2C_0X10_CMD | (stop ? I2C_0X10_STOP : 0));}
}
uint8_t I2C_ReceiveData(I2C_TypeDef *p) {assert(p->IC_STATUS & I2C_FLAG_RFNE); p->IC_STATUS &= ~I2C_FLAG_RFNE; return (uint8_t)(0x30 + received_count++);}
static void transfer_reset(int new_mode, unsigned rx_count)
{
    mode = new_mode; now = 0; delays = 0; write_count = 0; read_count = 0; received_count = 0;
    first_read_seen = false; expected_rx = rx_count;
    fake_i2c[target_instance].IC_DATA_CMD = 0;
    fake_i2c[target_instance].IC_STATUS = I2C_FLAG_TFNF | I2C_FLAG_TFE;
    fake_i2c[target_instance].IC_RAW_INTR_STAT = 0;
}
static void success(unsigned rxlen)
{
    uint8_t tx[4] = {0x20, 0, 0, 0x2c}, rx[64]; memset(rx, 0xa5, sizeof(rx)); transfer_reset(0, rxlen);
    size_t txlen = rxlen == 24 ? 1 : 4;
    assert(rtk_touch_i2c_8773g_write_read(NULL, target_instance, 0x2e, tx, txlen, rx, rxlen) == 0);
    assert(target_address == 0x2e && write_count == txlen && read_count == expected_rx &&
           received_count == rxlen);
    assert(!memcmp(writes, tx, txlen));
    assert((commands[txlen] & (I2C_0X10_CMD | (1u << 10))) == (I2C_0X10_CMD | (1u << 10)));
    for (unsigned i = 0; i < rxlen; ++i) {assert(rx[i] == (uint8_t)(0x30 + i)); assert((commands[txlen + i]&I2C_0X10_STOP) == (i + 1 == rxlen ? I2C_0X10_STOP : 0)); if (i)assert(!(commands[txlen + i] & (1u << 10)));}
    assert(rx[rxlen] == 0xa5); assert(give_calls == take_calls);
}
static void configured(void) {T_RTK_TOUCH_I2C_BUS b = bus(target_instance); assert(rtk_touch_i2c_8773g_config(NULL, &b) == 0); assert(init_calls >= 1); assert(fake_i2c[target_instance].IC_CON & (1u << 5)); assert(fake_i2c[target_instance].IC_INTR_MASK == 0);}
int main(int argc, char **argv)
{
    assert(argc == 2); target_instance = 0;
    uint8_t tx[4] = {1, 2, 3, 4}, rx[64]; memset(rx, 0xa5, sizeof(rx));
    if (!strcmp(argv[1], "instance-1") || !strcmp(argv[1], "instance-2") || !strcmp(argv[1], "100khz"))
    {
        target_instance = !strcmp(argv[1], "instance-1") ? 1 : (!strcmp(argv[1], "instance-2") ? 2 : 0);
        if (!strcmp(argv[1], "100khz")) { expected_frequency = 100000; }
        configured(); success(8);
    }
    else if (!strcmp(argv[1], "pads-75-76"))
    {
        pad_base = 75; configured(); success(8);
    }
    else if (!strcmp(argv[1], "pin-conflict"))
    {
        configured(); T_RTK_TOUCH_I2C_BUS b = bus(1); b.scl_pin = bus(0).sda_pin;
        unsigned count = hal_calls, creates = create_calls;
        assert(rtk_touch_i2c_8773g_config(NULL, &b) == -EBUSY); assert(hal_calls == count &&
                                                                       create_calls == creates);
        b = bus(1); b.sda_pin = bus(0).scl_pin; assert(rtk_touch_i2c_8773g_config(NULL, &b) == -EBUSY);
        assert(hal_calls == count && create_calls == creates);
        target_instance = 1; b = bus(1); assert(rtk_touch_i2c_8773g_config(NULL, &b) == 0); success(8);
    }
    else if (!strcmp(argv[1], "enable-stuck") || !strcmp(argv[1], "disable-stuck"))
    {
        T_RTK_TOUCH_I2C_BUS b = bus(0); enable_stuck = !strcmp(argv[1], "enable-stuck");
        disable_stuck = !strcmp(argv[1], "disable-stuck");
        if (disable_stuck) { fake_i2c[0].IC_ENABLE_STATUS = 1; }
        frozen_clock = true; assert(rtk_touch_i2c_8773g_config(NULL, &b) == -ETIMEDOUT);
        assert(give_calls == 1); assert(delays <= CONFIG_REALTEK_TOUCH_I2C_TIMEOUT_MS * 2000u + 10u);
        assert(rtk_touch_i2c_8773g_write_read(NULL, 0, 0x2e, tx, 4, rx, 8) == -ENODEV);
        enable_stuck = disable_stuck = false; frozen_clock = false; now = 0; delays = 0;
        assert(rtk_touch_i2c_8773g_config(NULL, &b) == 0); success(8);
    }
    else if (!strcmp(argv[1], "initial-bus-stuck"))
    {
        configured(); transfer_reset(0, 8); fake_i2c[0].IC_STATUS |= 1u; unsigned d = disable_calls;
        assert(rtk_touch_i2c_8773g_write_read(NULL, 0, 0x2e, tx, 4, rx, 8) == -ETIMEDOUT);
        assert(disable_calls > d);
        for (unsigned i = 0; i < 64; ++i) { assert(rx[i] == 0xa5); } success(8);
    }
    else if (!strcmp(argv[1], "partial-error"))
    {
        configured(); transfer_reset(2, 8); error_after_reads = 3;
        assert(rtk_touch_i2c_8773g_write_read(NULL, 0, 0x2e, tx, 4, rx, 8) == -EIO);
        assert(received_count == 2);
        for (unsigned i = 0; i < 64; ++i) { assert(rx[i] == 0xa5); } success(8);
    }
    else if (!strcmp(argv[1], "one-byte"))
    {
        configured(); success(1);
    }
    else if (!strcmp(argv[1], "64-byte"))
    {
        configured(); uint8_t t64[64], r64[65]; memset(t64, 0x17, sizeof(t64));
        memset(r64, 0xa5, sizeof(r64)); transfer_reset(0, 64);
        assert(rtk_touch_i2c_8773g_write_read(NULL, 0, 0x2e, t64, 64, r64, 64) == 0);
        assert(write_count == 64 && read_count == 64 && r64[64] == 0xa5);
    }
    else if (!strcmp(argv[1], "config"))
    {
        T_RTK_TOUCH_I2C_BUS b = bus(0), bad = b;
        assert(rtk_touch_i2c_8773g_config(NULL, NULL) == -EINVAL);
        bad.instance = 3; assert(rtk_touch_i2c_8773g_config(NULL, &bad) == -EINVAL);
        bad = b; bad.address = 128; assert(rtk_touch_i2c_8773g_config(NULL, &bad) == -EINVAL);
        bad = b; bad.frequency_hz = 123; assert(rtk_touch_i2c_8773g_config(NULL, &bad) == -EINVAL);
        for (unsigned pin = 0; pin < 3; ++pin) {bad = b; bad.sda_pin = (unsigned[]) {103, 109, UINT32_MAX}[pin]; assert(rtk_touch_i2c_8773g_config(NULL, &bad) == -EINVAL);}
        bad = b; bad.sda_pin = bad.scl_pin; assert(rtk_touch_i2c_8773g_config(NULL, &bad) == -EINVAL);
        assert(hal_calls == 0 && create_calls == 0);
        assert(rtk_touch_i2c_8773g_write_read(NULL, 0, 0x2e, tx, 4, rx, 8) == -ENODEV); configured();
        unsigned count = hal_calls;
        assert(rtk_touch_i2c_8773g_config(NULL, &b) == 0 && hal_calls == count && init_calls == 1);
        bad = b; bad.frequency_hz = 100000; assert(rtk_touch_i2c_8773g_config(NULL, &bad) == -EBUSY);
        bad = b; bad.sda_pin = 30; assert(rtk_touch_i2c_8773g_config(NULL, &bad) == -EBUSY);
        assert(rtk_touch_i2c_8773g_write_read(NULL, 3, 0x2e, tx, 4, rx, 8) == -EINVAL);
        assert(rtk_touch_i2c_8773g_write_read(NULL, 0, 128, tx, 4, rx, 8) == -EINVAL);
        assert(rtk_touch_i2c_8773g_write_read(NULL, 0, 0x2e, NULL, 4, rx, 8) == -EINVAL);
        assert(rtk_touch_i2c_8773g_write_read(NULL, 0, 0x2e, tx, 0, rx, 8) == -EINVAL);
        assert(rtk_touch_i2c_8773g_write_read(NULL, 0, 0x2e, tx, 65, rx, 8) == -EINVAL);
        assert(rtk_touch_i2c_8773g_write_read(NULL, 0, 0x2e, tx, 4, rx, 65) == -EINVAL);
    }
    else if (!strcmp(argv[1], "mutex-create")) {create_ok = false; T_RTK_TOUCH_I2C_BUS b = bus(0); assert(rtk_touch_i2c_8773g_config(NULL, &b) == -ENOMEM); assert(hal_calls == 0 && take_calls == 0 && give_calls == 0); create_ok = true; configured();}
    else
    {
        configured();
        if (!strcmp(argv[1], "success-8")) { success(8); }
        else if (!strcmp(argv[1], "success-24")) { success(24); }
        else if (!strcmp(argv[1], "mutex-take")) {take_ok = false; unsigned h = hal_calls, g = give_calls; assert(rtk_touch_i2c_8773g_write_read(NULL, 0, 0x2e, tx, 4, rx, 8) == -ETIMEDOUT); assert(hal_calls == h && give_calls == g);}
        else
        {
            int error = -EIO; int m = 0;
            if (!strcmp(argv[1], "address-nack")) {m = 1; error = -ENXIO;}
            else if (!strcmp(argv[1], "data-nack")) { m = 2; }
            else if (!strcmp(argv[1], "arbitration")) {m = 3; error = -EAGAIN;}
            else if (!strcmp(argv[1], "abort")) { m = 4; }
            else if (!strcmp(argv[1], "tx-stuck")) {m = 5; error = -ETIMEDOUT;}
            else if (!strcmp(argv[1], "rx-stuck")) {m = 6; error = -ETIMEDOUT;}
            else if (!strcmp(argv[1], "stop-stuck")) {m = 7; error = -ETIMEDOUT;}
            else if (!strcmp(argv[1], "bus-stuck")) {m = 8; error = -ETIMEDOUT;}
            else { assert(false); }
            transfer_reset(m, 8);
            if (m == 6) { frozen_clock = true; } unsigned d = disable_calls, g = give_calls;
            assert(rtk_touch_i2c_8773g_write_read(NULL, 0, 0x2e, tx, 4, rx, 8) == error);
            for (unsigned i = 0; i < 64; ++i) { assert(rx[i] == 0xa5); }
            assert(disable_calls > d && fake_i2c[0].IC_ENABLE_STATUS == 0 &&
                   give_calls == g + 1); assert(delays <= CONFIG_REALTEK_TOUCH_I2C_TIMEOUT_MS * 1000u + 10u);
            frozen_clock = false; success(8);
        }
    }
    printf("PASS I2C fake-SDK %s\n", argv[1]); return 0;
}
