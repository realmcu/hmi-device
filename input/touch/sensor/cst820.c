/* Copyright (c) 2026, Realtek Semiconductor Corporation. All rights reserved.
 * SPDX-License-Identifier: Apache-2.0
 */
#include <errno.h>
#include "rtk_touch_sensor.h"

static int cst820_read(const rtk_touch_bus_t *bus, rtk_touch_sample_t *sample)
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

static int cst820_probe(const rtk_touch_bus_t *bus)
{
    if (bus == NULL || bus->write_read == NULL)
    {
        return -EINVAL;
    }
    const uint8_t address = 0xa7;
    uint8_t chip_id;
    /* The old driver reads/logs the ID without validating a specific value. */
    return bus->write_read(bus->ctx, &address, 1, &chip_id, 1);
}

const rtk_touch_sensor_t rtk_touch_sensor_cst820 =
{
    .name = "CST820",
    .reset_high_ms = 120,
    .reset_low_ms = 10,
    .reset_post_ms = 120,
    .read = cst820_read,
    .probe = cst820_probe,
};
