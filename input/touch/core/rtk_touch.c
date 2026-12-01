/*
 * Copyright (c) 2026, Realtek Semiconductor Corporation. All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include <stddef.h>
#include <errno.h>

#include "rtk_touch.h"

static const rtk_touch_t *default_touch;
static int (*default_initialize)(void *ctx);
static void *default_initialize_ctx;
static bool initialization_in_progress;

void rtk_touch_register(const rtk_touch_t *touch)
{
    default_touch = touch;
}

const rtk_touch_t *rtk_touch_get_default(void)
{
    return default_touch;
}

rtk_touch_data_t rtk_touch_get_data(void)
{
    if (default_touch == NULL || default_touch->get_data == NULL)
    {
        return (rtk_touch_data_t) {0};
    }

    return default_touch->get_data();
}

uint32_t rtk_touch_get_timeout_ms(void)
{
    return default_touch == NULL ? 0U : default_touch->timeout_ms;
}

void rtk_touch_register_initializer(int (*initialize)(void *ctx), void *ctx)
{
    default_initialize = initialize;
    default_initialize_ctx = ctx;
}

int rtk_touch_init(void)
{
    if (initialization_in_progress)
    {
        return -EBUSY;
    }
    if (default_initialize == NULL)
    {
        return default_touch == NULL || default_touch->get_data == NULL ? -ENODEV : 0;
    }
    initialization_in_progress = true;
    int ret = default_initialize(default_initialize_ctx);
    initialization_in_progress = false;
    if (ret == 0 && (default_touch == NULL || default_touch->get_data == NULL))
    {
        return -ENODEV;
    }
    return ret;
}
