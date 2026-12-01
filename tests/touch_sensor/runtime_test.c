/* SPDX-License-Identifier: Apache-2.0 */
#include <assert.h>
#include <limits.h>
#include <setjmp.h>
#include <stdio.h>
#include <string.h>
#include "fake_osif.h"
#include "rtk_touch_osif.h"

static unsigned queue_create, queue_delete, task_create, task_delete, send_count, read_count,
       lock_depth;
static bool fail_queue, fail_task, fail_delete_queue, fail_delete_task, queued;
static uint64_t now_ms;
static void (*worker)(void *); static void *worker_ctx;
static int queue_token, task_token;
static jmp_buf escape;
static unsigned recv_count, recv_limit; static bool timed_advance, read_advance, stop_during_read;
static uint32_t last_wait;
static int read_error;
static rtk_touch_sample_t next_sample;
static rtk_touch_osif_t *current;

bool os_msg_queue_create(void **handle, const char *name, uint32_t count, uint32_t size)
{
    assert(!strcmp(name, "touch_wake") && count == 1 && size == 1); ++queue_create;
    *handle = &queue_token; queued = false; return !fail_queue;
}
bool os_msg_queue_delete(void *handle)
{
    assert(handle == &queue_token && lock_depth == 0); ++queue_delete;
    if (fail_delete_queue) { return false; }
    queued = false; return true;
}
bool os_task_create(void **handle, const char *name, void (*routine)(void *), void *ctx,
                    uint16_t stack, uint16_t priority)
{
    assert(!strcmp(name, "touch") && stack == 1024 && priority == 5 && lock_depth == 0); ++task_create;
    assert(((rtk_touch_osif_t *)ctx)->running &&
           ((rtk_touch_osif_t *)ctx)->queue_handle == &queue_token);
    worker = routine; worker_ctx = ctx; *handle = &task_token; return !fail_task;
}
bool os_task_delete(void *handle)
{
    assert(handle == &task_token && lock_depth == 0); ++task_delete; return !fail_delete_task;
}
bool os_msg_send(void *handle, void *message, uint32_t wait)
{
    assert(handle == &queue_token && wait == 0 && *(uint8_t *)message == 1 && lock_depth == 1);
    ++send_count;
    if (queued) { return false; } queued = true; return true;
}
bool os_msg_recv(void *handle, void *message, uint32_t wait)
{
    assert(handle == &queue_token && lock_depth == 0);
    if (recv_count++ >= recv_limit) { longjmp(escape, 1); }
    last_wait = wait;
    if (queued) { queued = false; *(uint8_t *)message = 1; return true; }
    if (timed_advance && wait != UINT32_MAX) { now_ms += wait; }
    return false;
}
uint64_t os_sys_time_get(void) { return now_ms; }
uint32_t os_lock(void) { assert(lock_depth == 0); ++lock_depth; return 19; }
void os_unlock(uint32_t flags) { assert(flags == 19 && lock_depth == 1); --lock_depth; }
static int read_sensor(const rtk_touch_bus_t *bus, rtk_touch_sample_t *sample)
{
    assert(bus->ctx == current && lock_depth == 0); ++read_count;
    if (read_advance) { now_ms += 31; }
    if (stop_during_read) { current->running = false; }
    if (read_error) { return read_error; }
    *sample = next_sample; return 0;
}
static int transport(void *ctx, const uint8_t *tx, size_t txlen, uint8_t *rx, size_t rxlen)
{ (void)ctx; (void)tx; (void)txlen; (void)rx; (void)rxlen; return 0; }
static const rtk_touch_sensor_t descriptor = {.name = "fake", .read = read_sensor};
static void reset_fake(void)
{
    queue_create = queue_delete = task_create = task_delete = send_count = read_count = lock_depth = 0;
    fail_queue = fail_task = fail_delete_queue = fail_delete_task = queued = false;
    now_ms = 100; worker = NULL; worker_ctx = NULL; recv_count = recv_limit = 0;
    timed_advance = read_advance = stop_during_read = false; read_error = 0;
    next_sample = (rtk_touch_sample_t) {.x = 10, .y = 20, .is_press = true, .has_coordinates = true};
}
static rtk_touch_bus_t bus_for(rtk_touch_osif_t *rt) { return (rtk_touch_bus_t) {.ctx = rt, .write_read = transport}; }
static int start(rtk_touch_osif_t *rt) { current = rt; rtk_touch_bus_t bus = bus_for(rt); return rtk_touch_osif_start(rt, &descriptor, &bus, 30, 1024, 5); }
static void pump(unsigned receives)
{
    assert(worker != NULL); recv_count = 0; recv_limit = receives;
    if (setjmp(escape) == 0) { worker(worker_ctx); }
    assert(lock_depth == 0);
}
static void resources(void)
{
    reset_fake(); rtk_touch_osif_t rt = {0}; rtk_touch_bus_t bus = bus_for(&rt);
    assert(rtk_touch_osif_start(NULL, &descriptor, &bus, 30, 1024, 5) == -1);
    assert(rtk_touch_osif_start(&rt, NULL, &bus, 30, 1024, 5) == -1);
    assert(rtk_touch_osif_start(&rt, &descriptor, NULL, 30, 1024, 5) == -1);
    assert(rtk_touch_osif_start(&rt, &descriptor, &bus, 0, 1024, 5) == -1);
    assert(rtk_touch_osif_start(&rt, &descriptor, &bus, (uint32_t)INT32_MAX + 1u, 1024, 5) == -1);
    assert(rtk_touch_osif_start(&rt, &descriptor, &bus, 30, 0, 5) == -1);
    rtk_touch_bus_t bad = bus; bad.write_read = NULL;
    assert(rtk_touch_osif_start(&rt, &descriptor, &bad, 30, 1024, 5) == -1);
    rtk_touch_sensor_t bad_sensor = descriptor; bad_sensor.read = NULL;
    assert(rtk_touch_osif_start(&rt, &bad_sensor, &bus, 30, 1024, 5) == -1);
    assert(queue_create == 0 && task_create == 0);
    fail_queue = true; int rc = start(&rt); assert(rc == -1 && !rt.running && !rt.queue_handle &&
                                                   !rt.task_handle);
    assert(queue_delete == 0 && task_create == 0);
    fail_queue = false; fail_task = true; rc = start(&rt); assert(rc == -1 && !rt.running &&
                                                                  !rt.queue_handle && !rt.task_handle);
    assert(queue_delete == 1);
    fail_delete_queue = true; rc = start(&rt); assert(rc == -1 && rt.queue_handle && !rt.task_handle);
    unsigned allocations = queue_create; rc = start(&rt); assert(rc == -1 &&
                                                                 allocations == queue_create);
    fail_delete_queue = false; assert(rtk_touch_osif_stop(&rt) == 0 && !rt.queue_handle);
    fail_task = false; rc = start(&rt); assert(rc == 0 && rt.running);
    rc = start(&rt); assert(rc == -1);
    fail_delete_task = true; assert(rtk_touch_osif_stop(&rt) == -1 && !rt.running && rt.task_handle &&
                                    rt.queue_handle);
    unsigned deleted = queue_delete; rc = start(&rt); assert(rc == -1); assert(queue_delete == deleted);
    fail_delete_task = false; fail_delete_queue = true;
    assert(rtk_touch_osif_stop(&rt) == -1 && !rt.task_handle && rt.queue_handle);
    fail_delete_queue = false; assert(rtk_touch_osif_stop(&rt) == 0 && !rt.queue_handle);
    assert(rtk_touch_osif_stop(&rt) == 0); assert(rtk_touch_osif_stop(NULL) == -1);
    puts("PASS OSIF startup contracts, allocation failures, cleanup order and stop retry");
}
static void behavior(void)
{
    reset_fake(); rtk_touch_osif_t rt = {0}; int rc = start(&rt); assert(rc == 0);
    rtk_touch_osif_notify(NULL); rtk_touch_osif_notify(&rt); rtk_touch_osif_notify(&rt);
    assert(send_count == 2 && queued && read_count == 0); pump(1);
    assert(read_count == 1 && !queued && rt.state.data.count_pressing == 1);
    rtk_touch_data_t data = rtk_touch_osif_snapshot(&rt);
    assert(data.is_press && data.x == 10 && data.y == 20 && data.timestamp_ms_start == 100);
    now_ms = 105; next_sample.x = 30; rtk_touch_osif_notify(&rt); pump(1);
    assert(rt.state.data.count_pressing == 2 && rt.state.data.x == 30 && rt.state.data.x_start == 10);
    now_ms = 106; read_error = -7; rtk_touch_state_t before = rt.state;
    rtk_touch_osif_notify(&rt); pump(1); assert(memcmp(&before, &rt.state, sizeof(before)) == 0);
    read_error = 0; now_ms = 110; next_sample.is_press = false; next_sample.has_coordinates = false;
    rtk_touch_osif_notify(&rt); pump(1);
    assert(!rt.state.data.is_press && rt.state.data.x == 30 && rt.state.data.count_pressing == 3);
    now_ms = 139; data = rtk_touch_osif_snapshot(&rt); assert(data.count_pressing == 3);
    now_ms = 140; data = rtk_touch_osif_snapshot(&rt); assert(data.count_pressing == 0 &&
                                                              !data.is_press);
    next_sample = (rtk_touch_sample_t) {.x = 50, .y = 60, .is_press = true, .has_coordinates = true};
    rtk_touch_osif_notify(&rt); pump(1); assert(rt.state.data.count_pressing == 1 &&
                                                rt.state.data.timestamp_ms_start == 140);
    timed_advance = true; pump(1); assert(last_wait == 30 && !rt.state.active &&
                                          !rt.state.data.is_press);
    timed_advance = false; read_advance = true; now_ms = 200;
    rtk_touch_osif_notify(&rt); pump(1); assert(rt.state.data.timestamp_ms_start == 231);
    now_ms = 240; rtk_touch_osif_notify(&rt); pump(1);
    assert(rt.state.data.count_pressing == 1 &&
           rt.state.data.timestamp_ms_start == 271); /* expired during read */
    read_advance = false; stop_during_read = true; now_ms = 275; before = rt.state;
    rtk_touch_osif_notify(&rt); pump(1); assert(!rt.running &&
                                                memcmp(&before, &rt.state, sizeof(before)) == 0);
    data = rtk_touch_osif_snapshot(&rt); assert(!data.is_press && data.count_pressing == 0);
    unsigned sends = send_count; rtk_touch_osif_notify(&rt); assert(send_count == sends);
    assert(rtk_touch_osif_stop(&rt) == 0);
    data = rtk_touch_osif_snapshot(NULL); assert(!data.is_press && data.x == 0);
    puts("PASS OSIF queue coalescing, worker updates, read errors, timed expiry, snapshots and stop race guard");
}
int main(void) { resources(); behavior(); return 0; }
