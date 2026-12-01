/* Copyright (c) 2026, Realtek Semiconductor Corporation. All rights reserved.
 * SPDX-License-Identifier: Apache-2.0
 */
#include <errno.h>
#include "rtk_touch_sensor.h"

static int cst816d_read(const rtk_touch_bus_t *bus, rtk_touch_sample_t *sample)
{
    if (bus == NULL || bus->write_read == NULL || sample == NULL)
    {
        return -EINVAL;
    }
    const uint8_t address = 0x00;
    uint8_t report[24];
    int ret = bus->write_read(bus->ctx, &address, 1, report, sizeof(report));
    if (ret < 0)
    {
        return ret;
    }
    const rtk_touch_sample_t decoded =
    {
        .x = (uint16_t)(((uint16_t)(report[3] & 0x0f) << 8) | report[4]),
        .y = (uint16_t)(((uint16_t)(report[5] & 0x0f) << 8) | report[6]),
        .is_press = (report[3] >> 6) == 2,
        .has_coordinates = true,
    };
    *sample = decoded;
    return 0;
}

const rtk_touch_sensor_t rtk_touch_sensor_cst816d =
{
    .name = "CST816D",
    .reset_high_ms = 10,
    .reset_low_ms = 10,
    .reset_post_ms = 100,
    .read = cst816d_read,
};
