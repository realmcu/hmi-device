/* SPDX-License-Identifier: Apache-2.0 */
#include <assert.h>
#include <errno.h>
#include <stdio.h>
#include <string.h>
#include "fake_osif.h"
#include "board_touch.h"
#include "rtk_touch_gpio_8773g.h"

static unsigned depth, hardware_calls, i2c_configs, output_calls, reset_writes, delay_count;
static unsigned enables, disables, queues, tasks, wakes;
static int queue_marker, task_marker;
static void *gpio_context;
static bool reset_levels[4];
static uint32_t delays[4];

uint32_t os_lock(void) { return depth++; }
void os_unlock(uint32_t key) { assert(depth == key + 1); --depth; }
uint64_t os_sys_time_get(void) { return 100; }
bool os_msg_queue_create(void **h, const char *name, uint32_t count, uint32_t size)
{ assert(name && count == 1 && size == 1); *h = &queue_marker; ++queues; return true; }
bool os_msg_queue_delete(void *h) { assert(h == &queue_marker); return true; }
bool os_msg_send(void *h, void *message, uint32_t wait)
{ assert(h == &queue_marker && message && wait == 0); ++wakes; return true; }
bool os_msg_recv(void *h, void *message, uint32_t wait)
{ (void)h; (void)message; (void)wait; assert(0); return false; }
bool os_task_create(void **h, const char *name, void (*fn)(void *), void *ctx, uint16_t stack,
                    uint16_t priority)
{ assert(name && fn && ctx && stack == 2048 && priority == 1); *h = &task_marker; ++tasks; return true; }
bool os_task_delete(void *h) { assert(h == &task_marker); return true; }

int rtk_touch_i2c_8773g_config(void *ctx, const T_RTK_TOUCH_I2C_BUS *bus)
{
    (void)ctx; assert(bus && bus->instance == 1 && bus->scl_pin == 0 && bus->sda_pin == 1);
    assert(bus->address == 0x2e &&
           bus->frequency_hz == 400000); ++hardware_calls; ++i2c_configs; return 0;
}
int rtk_touch_i2c_8773g_write_read(void *ctx, uint32_t instance, uint16_t address,
                                   const uint8_t *tx, size_t txlen, uint8_t *rx, size_t rxlen)
{
    (void)ctx; (void)instance; (void)address; (void)tx; (void)txlen; (void)rx; (void)rxlen;
    /* CHSC6417 reset has no probe; the worker is deliberately not run. */ assert(0); return -EIO;
}
static void check_ctx(void *ctx)
{ assert(ctx != NULL); if (!gpio_context) gpio_context = ctx; assert(ctx == gpio_context); }
int rtk_touch_gpio_8773g_input(void *ctx, uint32_t pin, bool pull_up)
{ check_ctx(ctx); assert(pin == 2 && pull_up); ++hardware_calls; return 0; }
int rtk_touch_gpio_8773g_output(void *ctx, uint32_t pin, bool high)
{ check_ctx(ctx); assert(pin == 3 && high); ++hardware_calls; ++output_calls; return 0; }
int rtk_touch_gpio_8773g_write(void *ctx, uint32_t pin, bool high)
{ check_ctx(ctx); assert(pin == 3 && reset_writes < 4); reset_levels[reset_writes++] = high; ++hardware_calls; return 0; }
void rtk_touch_gpio_8773g_delay(void *ctx, uint32_t ms)
{ check_ctx(ctx); assert(delay_count < 4); delays[delay_count++] = ms; }
int rtk_touch_gpio_8773g_irq(void *ctx, uint32_t pin, bool falling, bool enabled,
                             void (*notify)(void *), void *notify_ctx)
{
    check_ctx(ctx); assert(pin == 2 && falling); ++hardware_calls;
    if (enabled)
    {
        ++enables; assert(notify && notify_ctx); unsigned old = wakes;
        notify(notify_ctx); assert(wakes == old); /* common lifecycle gates early IRQ */
    }
    else { ++disables; }
    return 0;
}

int main(void)
{
    const T_RTK_TOUCH_BOARD_SDK *b = &board_touch_chsc6417;
    assert(b->sensor == &rtk_touch_sensor_chsc6417);
    assert(b->i2c.instance == 1 && b->i2c.scl_pin == 0 && b->i2c.sda_pin == 1);
    assert(b->i2c.address == 0x2e && b->i2c.frequency_hz == 400000);
    assert(b->irq_pin == 2 && b->reset_pin == 3);
    assert(b->power_enable_pin == RTK_TOUCH_PIN_NONE && b->power_pin == RTK_TOUCH_PIN_NONE);
    assert(!b->irq_active_low && !b->reset_active_low && b->irq_pull_up);
    assert(b->irq_edge == RTK_TOUCH_IRQ_EDGE_FALLING);
    assert(b->timeout_ms == 30 && b->stack_size == 2048 && b->priority == 1);
    assert(rtk_touch_get_default() == NULL);
    assert(board_touch_bind_default() == 0 && hardware_calls == 0 && queues == 0 && tasks == 0);
    assert(board_touch_bind_default() == 0 && hardware_calls == 0);
    assert(rtk_touch_init() == 0);
    assert(i2c_configs == 1 && output_calls == 1 && queues == 1 && tasks == 1 && enables == 1);
    assert(disables >= 2 && reset_writes == 3 && reset_levels[0] && !reset_levels[1] &&
           reset_levels[2]);
    assert(delay_count == 3 && delays[0] == 10 && delays[1] == 10 && delays[2] == 50);
    assert(wakes == 1); /* pending IRQ released only after device startup success */
    assert(rtk_touch_get_timeout_ms() == 30 && !rtk_touch_get_data().is_press);
    unsigned old = hardware_calls;
    assert(rtk_touch_init() == 0 && hardware_calls == old && queues == 1 && tasks == 1);
    assert(depth == 0);
    puts("PASS actual C board pins/I2C clock/address/explicit IRQ edge and passive-idempotent initialization");
    return 0;
}
