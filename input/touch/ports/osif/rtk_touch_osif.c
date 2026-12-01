/* Copyright (c) 2026 Realtek Semiconductor Corporation.
 * SPDX-License-Identifier: Apache-2.0
 */
#include <stddef.h>
#include <limits.h>

#include "rtk_touch_osif.h"
#include "os_msg.h"
#include "os_sched.h"
#include "os_sync.h"
#include "os_task.h"

#define RTK_TOUCH_WAIT_FOREVER UINT32_MAX

static void touch_worker(void *parameter)
{
    rtk_touch_osif_t *runtime = parameter;

    /* OSIF tasks must never return. stop aborts this task from another thread. */
    for (;;)
    {
        uint32_t lock = os_lock();
        uint64_t now_ms = os_sys_time_get();
        bool running = runtime->running;
        uint32_t wait_ms = RTK_TOUCH_WAIT_FOREVER;
        if (running)
        {
            (void)rtk_touch_state_release_if_expired(&runtime->state, now_ms);
            if (runtime->state.active)
            {
                wait_ms = rtk_touch_state_remaining(&runtime->state, now_ms);
            }
        }
        os_unlock(lock);

        uint8_t wake;
        bool received = os_msg_recv(runtime->queue_handle, &wake, wait_ms);
        /* A false receive is not necessarily an expired deadline. The next
         * iteration checks the current OSIF time before releasing state. */
        if (!received || !running)
        {
            continue;
        }

        rtk_touch_sample_t sample = {0};
        int result = runtime->sensor->read(&runtime->bus, &sample);
        lock = os_lock();
        now_ms = os_sys_time_get();
        if (runtime->running)
        {
            /* Successful samples use the current gesture state, including an
             * expiry that occurred while the bus operation was in progress. */
            (void)rtk_touch_state_release_if_expired(&runtime->state, now_ms);
            if (result == 0)
            {
                rtk_touch_state_update(&runtime->state, &sample, now_ms);
            }
            /* Failed reads cannot mutate coordinates/count or extend timeout. */
        }
        os_unlock(lock);
    }
}

int rtk_touch_osif_start(rtk_touch_osif_t *runtime,
                         const rtk_touch_sensor_t *sensor,
                         const rtk_touch_bus_t *bus, uint32_t timeout_ms,
                         uint16_t stack_size, uint16_t priority)
{
    if (runtime == NULL || sensor == NULL || sensor->read == NULL || bus == NULL ||
        bus->write_read == NULL || timeout_ms == 0 || timeout_ms > INT32_MAX ||
        stack_size == 0 || runtime->running || runtime->queue_handle != NULL ||
        runtime->task_handle != NULL)
    {
        return -1;
    }

    runtime->sensor = sensor;
    runtime->bus = *bus;
    rtk_touch_state_init(&runtime->state, timeout_ms);
    if (!os_msg_queue_create(&runtime->queue_handle, "touch_wake", 1, sizeof(uint8_t)))
    {
        /* Some SDKs leave a freed output handle on failed queue creation.
         * Never delete that failed allocation's output as if it were valid. */
        runtime->queue_handle = NULL;
        return -1;
    }

    /* os_task_create may start its routine before returning. Queue, descriptor,
     * state and running flag must all be ready before that call. */
    runtime->running = true;
    if (!os_task_create(&runtime->task_handle, "touch", touch_worker, runtime,
                        stack_size, priority))
    {
        runtime->running = false;
        runtime->task_handle = NULL;
        if (os_msg_queue_delete(runtime->queue_handle))
        {
            runtime->queue_handle = NULL;
        }
        return -1;
    }
    return 0;
}

void rtk_touch_osif_notify(rtk_touch_osif_t *runtime)
{
    if (runtime == NULL)
    {
        return;
    }
    uint8_t wake = 1;
    uint32_t lock = os_lock();
    if (runtime->running && runtime->queue_handle != NULL)
    {
        /* wait=0 is valid in interrupt context. A full queue already guarantees
         * another worker read; intentionally coalesce instead of allocating. */
        (void)os_msg_send(runtime->queue_handle, &wake, 0);
    }
    os_unlock(lock);
}

rtk_touch_data_t rtk_touch_osif_snapshot(rtk_touch_osif_t *runtime)
{
    if (runtime == NULL)
    {
        return (rtk_touch_data_t) {0};
    }
    uint32_t lock = os_lock();
    uint64_t now_ms = os_sys_time_get();
    rtk_touch_data_t data = {0};
    if (runtime->running)
    {
        (void)rtk_touch_state_release_if_expired(&runtime->state, now_ms);
        data = runtime->state.data;
    }
    os_unlock(lock);
    return data;
}

int rtk_touch_osif_stop(rtk_touch_osif_t *runtime)
{
    if (runtime == NULL)
    {
        return -1;
    }
    uint32_t lock = os_lock();
    runtime->running = false;
    os_unlock(lock);

    /* No lifecycle lock is held across OSIF calls. The port must serialize
     * start/stop and quiesce IRQ; deleting one's own worker is not permitted. */
    if (runtime->task_handle != NULL)
    {
        if (!os_task_delete(runtime->task_handle))
        {
            return -1;
        }
        runtime->task_handle = NULL;
    }
    if (runtime->queue_handle != NULL)
    {
        if (!os_msg_queue_delete(runtime->queue_handle))
        {
            return -1;
        }
        runtime->queue_handle = NULL;
    }
    return 0;
}
