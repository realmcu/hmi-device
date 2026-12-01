/* Copyright (c) 2026 Realtek Semiconductor Corporation.
 * SPDX-License-Identifier: Apache-2.0
 */
#ifndef RTK_TOUCH_OSIF_H
#define RTK_TOUCH_OSIF_H

#include <stdbool.h>
#include <stdint.h>
#include "rtk_touch_state.h"
#include "rtk_touch_sensor.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Zero-initialize before first start. Runtime and bus.ctx must outlive the task.
 * Fields are implementation-owned; start/stop must be serialized by the port.
 */
typedef struct
{
    const rtk_touch_sensor_t *sensor;
    rtk_touch_bus_t bus;
    rtk_touch_state_t state;
    void *queue_handle;
    void *task_handle;
    bool running;
} rtk_touch_osif_t;

/* Thread context only, after OSIF/heap and sensor hardware initialization.
 * timeout_ms must be 1..INT32_MAX. Stack size is bytes; OSIF owns its allocation.
 * On success IRQ notifications may be enabled by the hardware port.
 */
int rtk_touch_osif_start(rtk_touch_osif_t *runtime,
                         const rtk_touch_sensor_t *sensor,
                         const rtk_touch_bus_t *bus, uint32_t timeout_ms,
                         uint16_t stack_size, uint16_t priority);

/* ISR-safe: enqueue one byte without waiting. A full queue coalesces wakeups.
 * No sensor access or allocation occurs here. IRQ must be disabled/quiesced
 * before stop, so this function cannot race with resource destruction.
 */
void rtk_touch_osif_notify(rtk_touch_osif_t *runtime);
rtk_touch_data_t rtk_touch_osif_snapshot(rtk_touch_osif_t *runtime);

/* Thread context only, never from the worker/sensor callback or an ISR.
 * Caller first disables/quiesces IRQ, ensures no sensor bus operation is in
 * flight, and serializes lifecycle operations. Primarily startup rollback;
 * aborting a worker holding an external I2C driver lock is not safe cancellation.
 * Abort the worker synchronously before deleting its queue. On delete failure,
 * retained handles permit a later stop retry and must not be reused by start.
 */
int rtk_touch_osif_stop(rtk_touch_osif_t *runtime);

#ifdef __cplusplus
}
#endif
#endif /* RTK_TOUCH_OSIF_H */
