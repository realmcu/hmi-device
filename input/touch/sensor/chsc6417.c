/* Copyright (c) 2026, Realtek Semiconductor Corporation. All rights reserved.
 * SPDX-License-Identifier: Apache-2.0
 */
#include <errno.h>
#include "rtk_touch_sensor.h"

static int chsc6417_read(const rtk_touch_bus_t *bus, rtk_touch_sample_t *sample)
{
    if (bus == NULL || bus->write_read == NULL || sample == NULL)
    {
        return -EINVAL;
    }
    /* Explicit wire order replaces a native-endian uint32_t address. */
    const uint8_t address[] = {0x20, 0x00, 0x00, 0x2c};
    uint8_t report[8];
    int ret = bus->write_read(bus->ctx, address, sizeof(address), report, sizeof(report));
    if (ret < 0 || report[1] == 0)
    {
        /* Preserve the existing CHSC6417 transport/no-point error contract. */
        return -ENODATA;
    }
    /* The old loop did not advance the point pointer: retain first-point
     * behavior explicitly, with bounded byte decoding and no C bitfields. */
    const rtk_touch_sample_t decoded =
    {
        .x = (uint16_t)(((uint16_t)(report[5] & 0x0f) << 8) | report[2]),
        .y = (uint16_t)(((uint16_t)(report[5] >> 4) << 8) | report[3]),
        .is_press = (report[6] >> 4) == 8,
        .has_coordinates = true,
    };
    *sample = decoded;
    return 0;
}

const rtk_touch_sensor_t rtk_touch_sensor_chsc6417 =
{
    .name = "CHSC6417",
    .reset_high_ms = 10,
    .reset_low_ms = 10,
    .reset_post_ms = 50,
    .read = chsc6417_read,
};
