/* Copyright (c) 2026 Realtek Semiconductor Corporation.
 * SPDX-License-Identifier: Apache-2.0
 */
#ifndef RTK_TOUCH_DEVICE_H
#define RTK_TOUCH_DEVICE_H

#include <stdbool.h>
#include <stdint.h>
#include "rtk_touch_osif.h"
#include "rtk_touch_sensor.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct
{
    const rtk_touch_sensor_t *sensor;
    rtk_touch_bus_t bus;
    uint32_t timeout_ms;
    uint16_t stack_size;
    uint16_t priority;
    void *board_ctx;
    /* Configure bus/pins/supplies with sensor IRQ disabled. No packet reads.
     * Return 0 on success, negative errno on failure. May be called on retry.
     */
    int (*prepare)(void *board_ctx);
    /* Attach/enable notification last, or disable and quiesce callbacks.
     * board_ctx must support disable before prepare (no GPIO configuration or
     * OS resource creation is assumed yet). A successful disable guarantees no
     * callback remains in flight. The callback may fire synchronously while
     * enable is executing: the device gates it until enable succeeds.
     * Return 0 on success, negative errno on failure.
     */
    int (*irq_control)(void *board_ctx, bool enable,
                       void (*notify)(void *), void *notify_ctx);
} rtk_touch_device_config_t;

typedef struct
{
    rtk_touch_osif_t runtime;
    const rtk_touch_device_config_t *config;
    bool prepared;
    bool initialized;
    bool initializing;
    bool pending;
} rtk_touch_device_t;

/* Zero-initialize the device. Configuration, contexts and device must outlive
 * runtime. Board/bus callbacks must not recursively invoke device initialization.
 * Invoke only after OSIF/heap, scheduler and platform idle/PM services
 * are ready, in thread context. Caller serializes init and lifecycle access.
 * Successful repeated initialization with the SAME config pointer is a no-op.
 * Once bound, a different config pointer is rejected even after failure: retry
 * the original descriptor or create another zero-initialized device.
 * Failed startup retains cleanup resources if the SDK/board cannot release them;
 * a subsequent init with the same descriptor retries cleanup before preparing.
 * There is deliberately no arbitrary running deinit: aborting a thread holding
 * an external bus-driver lock is not safe cancellation.
 */
int rtk_touch_device_init(rtk_touch_device_t *device,
                          const rtk_touch_device_config_t *config);
rtk_touch_data_t rtk_touch_device_get_data(rtk_touch_device_t *device);
uint32_t rtk_touch_device_get_timeout_ms(const rtk_touch_device_t *device);

#ifdef __cplusplus
}
#endif
#endif /* RTK_TOUCH_DEVICE_H */
