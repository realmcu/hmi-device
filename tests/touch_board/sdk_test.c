/* SPDX-License-Identifier: Apache-2.0 */
#include <assert.h>
#include <errno.h>
#include <stdio.h>
#include <string.h>
#include "fake_osif.h"
#include "rtk_touch_board_sdk.h"
static unsigned lock_depth, hw_calls, power_outputs, writes, delays, enables, sends;
static uint32_t output_pin[4]; static bool output_level[4]; static uint32_t delay_values[8];
static bool write_levels[8], expected_falling;
static int queue_marker, task_marker, prepare_error;
uint32_t os_lock(void) { return lock_depth++; }
void os_unlock(uint32_t key) { assert(lock_depth == key + 1); --lock_depth; }
uint64_t os_sys_time_get(void) { return 100; }
bool os_msg_queue_create(void **h, const char *n, uint32_t count, uint32_t size) { assert(n && count == 1 && size == 1); *h = &queue_marker; return true; }
bool os_msg_queue_delete(void *h) { assert(h == &queue_marker); return true; }
bool os_msg_send(void *h, void *msg, uint32_t wait) { assert(h == &queue_marker && msg && wait == 0); ++sends; return true; }
bool os_msg_recv(void *h, void *msg, uint32_t wait) { (void)h; (void)msg; (void)wait; assert(0); return false; }
bool os_task_create(void **h, const char *n, void (*fn)(void *), void *ctx, uint16_t stack,
                    uint16_t prio) { assert(n && fn && ctx && stack == 2048 && prio == 1); *h = &task_marker; return true; }
bool os_task_delete(void *h) { assert(h == &task_marker); return true; }
static int ctx_marker;
static int i2c_config(void *ctx, const T_RTK_TOUCH_I2C_BUS *b) { assert(ctx == &ctx_marker && b->instance == 2 && b->scl_pin == 11 && b->sda_pin == 12 && b->address == 0x2e && b->frequency_hz == 400000); ++hw_calls; return prepare_error; }
static int transaction(void *ctx, uint32_t instance, uint16_t addr, const uint8_t *tx, size_t txlen,
                       uint8_t *rx, size_t rxlen) { assert(ctx == &ctx_marker && instance == 2 && addr == 0x2e && txlen == 1 && tx[0] == 0xa7 && rxlen == 1); rx[0] = 0x42; return 0; }
static int input(void *ctx, uint32_t pin, bool pull) { assert(ctx == &ctx_marker && pin == 13 && pull); ++hw_calls; return 0; }
static int output(void *ctx, uint32_t pin, bool high) { assert(ctx == &ctx_marker); assert(power_outputs < 4); output_pin[power_outputs] = pin; output_level[power_outputs++] = high; ++hw_calls; return 0; }
static int write(void *ctx, uint32_t pin, bool high) { assert(ctx == &ctx_marker && pin == 14); write_levels[writes++] = high; ++hw_calls; return 0; }
static void delay(void *ctx, uint32_t ms) { assert(ctx == &ctx_marker); delay_values[delays++] = ms; }
static int irq(void *ctx, uint32_t pin, bool falling, bool enable, void (*notify)(void *),
               void *notify_ctx) { assert(ctx == &ctx_marker && pin == 13 && falling == expected_falling); ++hw_calls; if (enable) {++enables; assert(notify); unsigned old = sends; notify(notify_ctx); assert(sends == old);} return 0; }
static int read_sample(const rtk_touch_bus_t *bus, rtk_touch_sample_t *sample) { (void)bus; (void)sample; assert(0); return -EIO; }
static int probe(const rtk_touch_bus_t *bus) { uint8_t tx = 0xa7, rx = 0; int ret = bus->write_read(bus->ctx, &tx, 1, &rx, 1); assert(ret == 0 && rx == 0x42); return 0; }
static const rtk_touch_sensor_t sensor = {.name = "SDK-test", .reset_high_ms = 10, .reset_low_ms = 10, .reset_post_ms = 50, .read = read_sample, .probe = probe};
static T_RTK_TOUCH_BOARD_SDK board(void) { return (T_RTK_TOUCH_BOARD_SDK) {.sensor = &sensor, .i2c = {.instance = 2, .scl_pin = 11, .sda_pin = 12, .address = 0x2e, .frequency_hz = 400000}, .irq_pin = 13, .reset_pin = 14, .power_enable_pin = 15, .power_pin = 16, .irq_active_low = true, .reset_active_low = true, .power_enable_active_low = true, .power_active_low = false, .irq_pull_up = true, .timeout_ms = 30, .stack_size = 2048, .priority = 1}; }
int main(void)
{
    rtk_touch_board_sdk_t a = {0}; T_RTK_TOUCH_BOARD_SDK b = board(); T_RTK_TOUCH_SDK_OPS ops = {.ctx = &ctx_marker, .i2c_config = i2c_config, .write_read = transaction, .gpio_input_config = input, .gpio_output_config = output, .gpio_write = write, .irq_config = irq, .delay_ms = delay};
    expected_falling = true;
    assert(rtk_touch_board_sdk_setup(&a, &b, &ops) == 0 && hw_calls == 0);
    assert(rtk_touch_board_sdk_setup(&a, &b, &ops) == -EBUSY);
    assert(rtk_touch_board_sdk_bind_default(&a) == 0 && hw_calls == 0 &&
           rtk_touch_get_default() == NULL);
    assert(rtk_touch_init() == 0);
    assert(enables == 1 && sends == 1);
    assert(power_outputs == 3 && output_pin[0] == 15 && !output_level[0] && output_pin[1] == 16 &&
           output_level[1] && output_pin[2] == 14 && !output_level[2]);
    assert(writes == 3 && !write_levels[0] && write_levels[1] && !write_levels[2]);
    assert(delays == 5 && delay_values[0] == 5 && delay_values[1] == 10 && delay_values[2] == 10 &&
           delay_values[3] == 10 && delay_values[4] == 50);
    assert(rtk_touch_get_timeout_ms() == 30 && !rtk_touch_get_data().is_press);
    unsigned old = hw_calls; assert(rtk_touch_init() == 0 && hw_calls == old);
    rtk_touch_board_sdk_t other = {0}; b = board();
    b.power_enable_pin = b.power_pin = RTK_TOUCH_PIN_NONE; b.reset_active_low = false;
    b.irq_active_low = false; expected_falling = false;
    assert(rtk_touch_board_sdk_setup(&other, &b, &ops) == 0); old = power_outputs; writes = delays = 0;
    assert(rtk_touch_board_sdk_init(&other) == 0); assert(power_outputs == old + 1 &&
                                                          output_level[old]);
    assert(write_levels[0] && !write_levels[1] && write_levels[2]); assert(delays == 3);
    assert(rtk_touch_board_sdk_bind_default(&other) == -EBUSY);
    rtk_touch_board_sdk_t invalid = {0}; b = board(); b.i2c.address = 0x80;
    assert(rtk_touch_board_sdk_setup(&invalid, &b, &ops) == -EINVAL);
    b = board(); b.irq_pin = RTK_TOUCH_PIN_NONE;
    assert(rtk_touch_board_sdk_setup(&invalid, &b, &ops) == -EINVAL);
    b = board(); ops.irq_config = NULL;
    assert(rtk_touch_board_sdk_setup(&invalid, &b, &ops) == -EINVAL);
    assert(rtk_touch_board_sdk_init(NULL) == -EINVAL && !rtk_touch_board_sdk_snapshot(NULL).is_press);
    assert(lock_depth == 0);
    puts("PASS C board pin/address/polarity/rail/reset dispatch and passive explicit default initialization");
}
