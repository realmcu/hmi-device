/* Copyright (c) 2026, Realtek Semiconductor Corporation. All rights reserved.
 * SPDX-License-Identifier: Apache-2.0
 */
#include <errno.h>
#include "rtk_touch_sensor.h"

static int chsc6413_read(const rtk_touch_bus_t *bus, rtk_touch_sample_t *sample)
{
    if (bus == NULL || bus->write_read == NULL || sample == NULL)
    {
        return -EINVAL;
    }
    const uint8_t address[] = {0x20, 0x00, 0x00, 0x2c};
    uint8_t report[3];
    int ret = bus->write_read(bus->ctx, address, sizeof(address), report, sizeof(report));
    if (ret < 0)
    {
        return -ENODATA;
    }
    uint8_t state = report[0] & 0x30;
    rtk_touch_sample_t decoded = {0};
    if (state == 0x20 || state == 0x00)
    {
        decoded.x = (uint16_t)(((uint16_t)(report[0] & 0x40) << 2) | report[1]);
        decoded.y = (uint16_t)(((uint16_t)(report[0] & 0x80) << 1) | report[2]);
        decoded.is_press = state == 0x20;
        decoded.has_coordinates = true;
    }
    /* Other hand states release the touch without replacing old coordinates. */
    *sample = decoded;
    return 0;
}

const rtk_touch_sensor_t rtk_touch_sensor_chsc6413 =
{
    .name = "CHSC6413",
    .reset_high_ms = 10,
    .reset_low_ms = 10,
    .reset_post_ms = 50,
    .read = chsc6413_read,
};
