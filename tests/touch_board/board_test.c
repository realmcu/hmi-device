/* SPDX-License-Identifier: Apache-2.0 */
#include <assert.h>
#include <errno.h>
#include <stdio.h>
#include <string.h>
#include "fake_osif.h"
#include "rtk_touch_device.h"

static char events[256];
static unsigned pos, sends, deletes, lock_depth;
static bool fail_queue, fail_task, fail_delete_queue, fail_delete_task;
static int queue_marker, task_marker;
static void event(char c) { assert(pos + 1 < sizeof(events)); events[pos++] = c; events[pos] = 0; }
static void clear_events(void) { pos = sends = deletes = 0; events[0] = 0; }
uint32_t os_lock(void) { return lock_depth++; }
void os_unlock(uint32_t key) { assert(lock_depth == key + 1); --lock_depth; }
uint64_t os_sys_time_get(void) { return 100; }
bool os_msg_queue_create(void **h, const char *name, uint32_t count, uint32_t size)
{ assert(name && count == 1 && size == 1); event('Q'); *h = &queue_marker; return !fail_queue; }
bool os_msg_queue_delete(void *h)
{ assert(h == &queue_marker); event('q'); ++deletes; return !fail_delete_queue; }
bool os_msg_send(void *h, void *msg, uint32_t wait)
{ assert(h == &queue_marker && msg && wait == 0); event('W'); ++sends; return true; }
bool os_msg_recv(void *h, void *msg, uint32_t wait)
{ (void)h; (void)msg; (void)wait; assert(!"worker must not be scheduled in board-order test"); return false; }
bool os_task_create(void **h, const char *name, void (*fn)(void *), void *ctx, uint16_t stack,
                    uint16_t priority)
{ assert(name && fn && ctx && stack == 2048 && priority == 1); event('T'); *h = &task_marker; return !fail_task; }
bool os_task_delete(void *h)
{ assert(h == &task_marker); event('t'); return !fail_delete_task; }

struct board
{
    rtk_touch_device_t *device; int prepare_error, enable_error, disable_error, reset_error;
    bool fire_during_enable, inspect_gate; unsigned resets; void (*notify)(void *); void *notify_ctx;
};
static int prepare(void *ctx) { struct board *b = ctx; event('P'); return b->prepare_error; }
static int irq(void *ctx, bool enable, void (*notify)(void *), void *notify_ctx)
{
    struct board *b = ctx; event(enable ? 'E' : 'D');
    if (!enable) { b->notify = NULL; b->notify_ctx = NULL; return b->disable_error; }
    b->notify = notify; b->notify_ctx = notify_ctx;
    if (b->fire_during_enable)
    {
        assert(notify); unsigned before = sends; notify(notify_ctx);
        if (b->inspect_gate) { assert(sends == before); assert(!b->device->initialized); }
    }
    return b->enable_error;
}
static int write_read(void *ctx, const uint8_t *tx, size_t txlen, uint8_t *rx, size_t rxlen)
{ (void)ctx; (void)tx; (void)txlen; (void)rx; (void)rxlen; assert(!"no packet read during board startup"); return -EIO; }
static int reset(void *ctx, bool high)
{ struct board *b = ctx; event(high ? 'H' : 'L'); ++b->resets; return b->reset_error; }
static void delay(void *ctx, uint32_t ms) { (void)ctx; assert(ms == 10 || ms == 50); event('d'); }
static int read_sample(const rtk_touch_bus_t *bus, rtk_touch_sample_t *sample)
{ (void)bus; (void)sample; assert(!"no sampling before init success"); return -EIO; }
static const rtk_touch_sensor_t sensor = {.name = "test", .reset_high_ms = 10, .reset_low_ms = 10, .reset_post_ms = 50, .read = read_sample};
static rtk_touch_device_config_t config(struct board *b)
{
    return (rtk_touch_device_config_t)
    {
        .sensor = &sensor, .bus = {.ctx = b, .write_read = write_read, .reset = reset, .delay_ms = delay},
         .timeout_ms = 30, .stack_size = 2048, .priority = 1, .board_ctx = b, .prepare = prepare,
          .irq_control = irq
    };
}
static void fresh(rtk_touch_device_t *d, struct board *b)
{ memset(d, 0, sizeof(*d)); memset(b, 0, sizeof(*b)); b->device = d; clear_events(); fail_queue = fail_task = fail_delete_queue = fail_delete_task = false; }
static void success(void)
{
    rtk_touch_device_t d; struct board b; fresh(&d, &b); rtk_touch_device_config_t c = config(&b);
    b.fire_during_enable = true; b.inspect_gate = true;
    assert(rtk_touch_device_init(&d, &c) == 0); assert(d.initialized && d.runtime.running);
    assert(strstr(events, "DPHdLdHdQTE") == events);
    assert(sends == 1); /* pending wake released only after success */
    assert(rtk_touch_device_get_timeout_ms(&d) == 30); assert(!rtk_touch_device_get_data(&d).is_press);
    clear_events(); assert(rtk_touch_device_init(&d, &c) == 0); assert(pos == 0);
    rtk_touch_device_config_t other = c; assert(rtk_touch_device_init(&d, &other) != 0);
    assert(pos == 0);
    b.notify(b.notify_ctx); assert(sends == 1 && strcmp(events, "W") == 0);
}
static void failures(void)
{
    rtk_touch_device_t d; struct board b; rtk_touch_device_config_t c;
    fresh(&d, &b); c = config(&b); b.prepare_error = -EIO;
    assert(rtk_touch_device_init(&d, &c) != 0); assert(!d.initialized &&
                                                       !d.runtime.running); assert(sends == 0);
    b.prepare_error = 0; clear_events(); assert(rtk_touch_device_init(&d, &c) == 0);
    fresh(&d, &b); c = config(&b); fail_queue = true;
    assert(rtk_touch_device_init(&d, &c) != 0); assert(!d.initialized &&
                                                       !d.runtime.running); assert(deletes == 0); assert(d.runtime.queue_handle == NULL);
    fail_queue = false; clear_events(); assert(rtk_touch_device_init(&d, &c) == 0);
    fresh(&d, &b); c = config(&b); fail_task = true;
    assert(rtk_touch_device_init(&d, &c) != 0); assert(!d.initialized &&
                                                       !d.runtime.running); assert(deletes == 1); assert(d.runtime.queue_handle == NULL);
    fresh(&d, &b); c = config(&b); b.enable_error = -EIO; b.fire_during_enable = true;
    b.inspect_gate = true;
    assert(rtk_touch_device_init(&d, &c) != 0); assert(sends == 0 && !d.initialized &&
                                                       !d.runtime.running);
    assert(strstr(events, "QTEDtq") != NULL); assert(b.notify == NULL);
    assert(d.runtime.queue_handle == NULL && d.runtime.task_handle == NULL);
    b.enable_error = 0; clear_events(); assert(rtk_touch_device_init(&d, &c) == 0); assert(sends == 1);
    fresh(&d, &b); c = config(&b); b.enable_error = -EIO; b.fire_during_enable = true;
    fail_delete_task = true;
    assert(rtk_touch_device_init(&d, &c) != 0); assert(sends == 0 && !d.initialized);
    assert(d.runtime.task_handle != NULL &&
           d.runtime.queue_handle != NULL); /* cannot free queue under live task */
    fail_delete_task = false; b.enable_error = 0; clear_events();
    assert(rtk_touch_device_init(&d, &c) == 0); assert(strstr(events, "DtqP") == events);
    assert(sends == 1);
    fresh(&d, &b); c = config(&b); b.enable_error = -EIO; fail_delete_queue = true;
    assert(rtk_touch_device_init(&d, &c) != 0); assert(d.runtime.task_handle == NULL &&
                                                       d.runtime.queue_handle != NULL);
    fail_delete_queue = false; b.enable_error = 0; clear_events();
    assert(rtk_touch_device_init(&d, &c) == 0); assert(strstr(events, "DqP") == events);
    fresh(&d, &b); c = config(&b); b.reset_error = -EIO;
    assert(rtk_touch_device_init(&d, &c) != 0); assert(strchr(events, 'Q') == NULL &&
                                                       strchr(events, 'E') == NULL);
    fresh(&d, &b); c = config(&b); b.disable_error = -EIO;
    assert(rtk_touch_device_init(&d, &c) != 0); assert(strchr(events, 'P') == NULL &&
                                                       strchr(events, 'Q') == NULL);
    fresh(&d, &b); c = config(&b); c.timeout_ms = 0;
    assert(rtk_touch_device_init(&d, &c) != 0); assert(pos == 0);
    assert(rtk_touch_device_init(NULL, &c) != 0); assert(rtk_touch_device_init(&d, NULL) != 0);
    assert(!rtk_touch_device_get_data(NULL).is_press && rtk_touch_device_get_timeout_ms(NULL) == 0);
}
int main(void) { success(); failures(); assert(lock_depth == 0); puts("PASS board init ordering, pointer idempotence, rollback, pending IRQ gate and OSIF failures"); }
