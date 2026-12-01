/*
 * Copyright (c) 2026, Realtek Semiconductor Corporation. All rights reserved.
 * SPDX-License-Identifier: Apache-2.0
 */
#ifndef RTK_TOUCH_SENSOR_H
#define RTK_TOUCH_SENSOR_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct
{
    uint16_t x;
    uint16_t y;
    bool is_press;
    /* False means preserve the runtime's previous coordinates. */
    bool has_coordinates;
} rtk_touch_sample_t;

typedef struct
{
    void *ctx;
    /* Transport/reset return 0 on success, a negative errno on failure. */
    int (*write_read)(void *ctx, const uint8_t *tx, size_t txlen,
                      uint8_t *rx, size_t rxlen);
    /* Logical reset level; board polarity and GPIO configuration belong to port. */
    int (*reset)(void *ctx, bool high);
    void (*delay_ms)(void *ctx, uint32_t ms);
} rtk_touch_bus_t;

typedef struct
{
    const char *name;
    uint32_t reset_high_ms;
    uint32_t reset_low_ms;
    uint32_t reset_post_ms;
    /* On failure read must not modify sample. No runtime state is stored here. */
    int (*read)(const rtk_touch_bus_t *bus, rtk_touch_sample_t *sample);
    /* Optional diagnostic probe; initialization deliberately ignores its result. */
    int (*probe)(const rtk_touch_bus_t *bus);
} rtk_touch_sensor_t;

extern const rtk_touch_sensor_t rtk_touch_sensor_chsc6417;
extern const rtk_touch_sensor_t rtk_touch_sensor_chsc6413;
extern const rtk_touch_sensor_t rtk_touch_sensor_cst816d;
extern const rtk_touch_sensor_t rtk_touch_sensor_cst820;

/* Port configures/powers hardware before calling this reset-only initialization. */
int rtk_touch_sensor_init(const rtk_touch_sensor_t *sensor, const rtk_touch_bus_t *bus);

#ifdef __cplusplus
}
#endif
#endif /* RTK_TOUCH_SENSOR_H */
