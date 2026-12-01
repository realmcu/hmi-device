/* Copyright (c) 2026 Realtek Semiconductor Corporation.
 * SPDX-License-Identifier: Apache-2.0
 */
#ifndef RTK_TOUCH_STATE_H
#define RTK_TOUCH_STATE_H
#include <stdbool.h>
#include <stdint.h>
#include "rtk_touch.h"
#include "rtk_touch_sensor.h"

typedef struct
{
    rtk_touch_data_t data;
    uint32_t timeout_ms;
    uint64_t last_update_ms;
    bool active;
} rtk_touch_state_t;

/* Pure state logic; callers serialize access and supply OSIF millisecond time.
 * A backwards clock jump expires the old gesture (OSIF can wrap source ticks).
 * Public timestamps retain uint32_t truncation; deadlines use uint64_t time.
 * timeout must be in 1..INT32_MAX milliseconds. No OS calls occur here.
 */
void rtk_touch_state_init(rtk_touch_state_t *state, uint32_t timeout_ms);
void rtk_touch_state_update(rtk_touch_state_t *state,
                            const rtk_touch_sample_t *sample, uint64_t now_ms);
bool rtk_touch_state_release_if_expired(rtk_touch_state_t *state, uint64_t now_ms);
uint32_t rtk_touch_state_remaining(const rtk_touch_state_t *state, uint64_t now_ms);
#endif
