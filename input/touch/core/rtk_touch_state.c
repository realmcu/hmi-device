/* Copyright (c) 2026 Realtek Semiconductor Corporation.
 * SPDX-License-Identifier: Apache-2.0
 */
#include <stddef.h>
#include <limits.h>
#include "rtk_touch_state.h"

void rtk_touch_state_init(rtk_touch_state_t *state, uint32_t timeout_ms)
{
    if (state != NULL)
    {
        *state = (rtk_touch_state_t) {.timeout_ms = timeout_ms};
    }
}

uint32_t rtk_touch_state_remaining(const rtk_touch_state_t *state, uint64_t now_ms)
{
    if (state == NULL || !state->active)
    {
        return 0;
    }
    if (now_ms < state->last_update_ms)
    {
        return 0U;
    }
    uint64_t elapsed = now_ms - state->last_update_ms;
    return elapsed >= state->timeout_ms ? 0U : state->timeout_ms - (uint32_t)elapsed;
}

bool rtk_touch_state_release_if_expired(rtk_touch_state_t *state, uint64_t now_ms)
{
    if (state == NULL || !state->active || rtk_touch_state_remaining(state, now_ms) != 0U)
    {
        return false;
    }
    state->data.count_pressing = 0;
    state->data.is_press = false;
    state->active = false;
    return true;
}

void rtk_touch_state_update(rtk_touch_state_t *state,
                            const rtk_touch_sample_t *sample, uint64_t now_ms)
{
    if (state == NULL || sample == NULL)
    {
        return;
    }
    (void)rtk_touch_state_release_if_expired(state, now_ms);
    /* Preserve the old count/start semantics: count is reset by inactivity,
     * not by a chip's explicit release packet. Saturate instead of wrapping.
     */
    bool first = state->data.count_pressing == 0U;
    if (state->data.count_pressing < UINT16_MAX)
    {
        state->data.count_pressing++;
    }
    if (first)
    {
        state->data.timestamp_ms_start = now_ms;
        if (sample->has_coordinates)
        {
            state->data.x_start = sample->x;
            state->data.y_start = sample->y;
            state->data.x = sample->x;
            state->data.y = sample->y;
        }
    }
    else if (sample->has_coordinates)
    {
        state->data.x = sample->x;
        state->data.y = sample->y;
    }
    state->data.timestamp_ms_pressing = now_ms;
    state->data.is_press = sample->is_press;
    state->last_update_ms = now_ms;
    state->active = true;
}
