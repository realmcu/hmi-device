/* Copyright (c) 2026 Realtek Semiconductor Corporation.
 * SPDX-License-Identifier: Apache-2.0
 */
#include <errno.h>
#include <limits.h>
#include <stddef.h>
#include "os_sync.h"
#include "rtk_touch_device.h"

static void touch_device_notify(void *context)
{
    rtk_touch_device_t *device = context;
    uint32_t lock = os_lock();
    if (device->initialized)
    {
        /* Keep readiness check and ISR-safe queue submission in one critical
         * section. No bus access, allocation or waiting occurs here. */
        rtk_touch_osif_notify(&device->runtime);
    }
    else if (device->initializing)
    {
        device->pending = true;
    }
    os_unlock(lock);
}

static bool runtime_has_resources(const rtk_touch_device_t *device)
{
    return device->runtime.running || device->runtime.task_handle != NULL ||
           device->runtime.queue_handle != NULL;
}

static int disable_notifications(rtk_touch_device_t *device)
{
    uint32_t lock = os_lock();
    device->initialized = false;
    device->initializing = false;
    device->pending = false;
    os_unlock(lock);
    return device->config->irq_control(device->config->board_ctx, false,
                                       touch_device_notify, device);
}

static int rollback_startup(rtk_touch_device_t *device, int error)
{
    int disabled = disable_notifications(device);
    /* If disable cannot quiesce the callback, retain every runtime resource.
     * The gate prevents new bus reads, but freeing callback context/queue would
     * still be unsafe. Retry using the same live device/configuration. */
    if (disabled != 0)
    {
        return disabled;
    }
    if (runtime_has_resources(device) && rtk_touch_osif_stop(&device->runtime) != 0)
    {
        return -EIO;
    }
    device->prepared = false;
    return error;
}

int rtk_touch_device_init(rtk_touch_device_t *device,
                          const rtk_touch_device_config_t *config)
{
    if (device == NULL || config == NULL || config->sensor == NULL ||
        config->sensor->read == NULL || config->bus.write_read == NULL ||
        config->bus.reset == NULL || config->bus.delay_ms == NULL ||
        config->prepare == NULL || config->irq_control == NULL ||
        config->timeout_ms == 0U || config->timeout_ms > INT32_MAX ||
        config->stack_size == 0U)
    {
        return -EINVAL;
    }
    if (device->config != NULL && device->config != config)
    {
        return -EINVAL;
    }
    if (device->initialized)
    {
        return 0;
    }
    if (device->initializing)
    {
        return -EBUSY;
    }
    device->config = config;

    int ret = disable_notifications(device);
    if (ret != 0)
    {
        return ret;
    }
    /* A previous failed startup may have retained resources. No notification
     * has ever reached the worker before initialized is published, so stopping
     * this startup-only runtime cannot abort an in-flight sensor transaction. */
    if (runtime_has_resources(device) && rtk_touch_osif_stop(&device->runtime) != 0)
    {
        return -EIO;
    }
    device->prepared = false;
    ret = config->prepare(config->board_ctx);
    if (ret != 0)
    {
        return rollback_startup(device, ret);
    }
    device->prepared = true;
    ret = rtk_touch_sensor_init(config->sensor, &config->bus);
    if (ret != 0)
    {
        return rollback_startup(device, ret);
    }
    ret = rtk_touch_osif_start(&device->runtime, config->sensor, &config->bus,
                               config->timeout_ms, config->stack_size, config->priority);
    if (ret != 0)
    {
        return rollback_startup(device, ret);
    }
    uint32_t lock = os_lock();
    device->initializing = true;
    device->pending = false;
    os_unlock(lock);
    ret = config->irq_control(config->board_ctx, true, touch_device_notify, device);
    if (ret != 0)
    {
        return rollback_startup(device, ret);
    }
    lock = os_lock();
    device->initialized = true;
    device->initializing = false;
    if (device->pending)
    {
        device->pending = false;
        rtk_touch_osif_notify(&device->runtime);
    }
    os_unlock(lock);
    return 0;
}

rtk_touch_data_t rtk_touch_device_get_data(rtk_touch_device_t *device)
{
    if (device == NULL)
    {
        return (rtk_touch_data_t) {0};
    }
    uint32_t lock = os_lock();
    rtk_touch_data_t data = {0};
    if (device->initialized)
    {
        data = rtk_touch_osif_snapshot(&device->runtime);
    }
    os_unlock(lock);
    return data;
}

uint32_t rtk_touch_device_get_timeout_ms(const rtk_touch_device_t *device)
{
    if (device == NULL)
    {
        return 0U;
    }
    uint32_t lock = os_lock();
    uint32_t timeout = device->initialized ? device->config->timeout_ms : 0U;
    os_unlock(lock);
    return timeout;
}
