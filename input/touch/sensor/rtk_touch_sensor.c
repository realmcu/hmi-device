/* Copyright (c) 2026, Realtek Semiconductor Corporation. All rights reserved.
 * SPDX-License-Identifier: Apache-2.0
 */
#include <errno.h>
#include "rtk_touch_sensor.h"

int rtk_touch_sensor_init(const rtk_touch_sensor_t *sensor, const rtk_touch_bus_t *bus)
{
    if (sensor == NULL || bus == NULL || sensor->read == NULL ||
        bus->write_read == NULL || bus->reset == NULL || bus->delay_ms == NULL)
    {
        return -EINVAL;
    }

    int ret = bus->reset(bus->ctx, true);
    if (ret < 0)
    {
        return ret;
    }
    bus->delay_ms(bus->ctx, sensor->reset_high_ms);
    ret = bus->reset(bus->ctx, false);
    if (ret < 0)
    {
        return ret;
    }
    bus->delay_ms(bus->ctx, sensor->reset_low_ms);
    ret = bus->reset(bus->ctx, true);
    if (ret < 0)
    {
        return ret;
    }
    bus->delay_ms(bus->ctx, sensor->reset_post_ms);
    if (sensor->probe != NULL)
    {
        /* The existing CST820 chip-ID read is diagnostic, not an init gate. */
        (void)sensor->probe(bus);
    }
    return 0;
}
