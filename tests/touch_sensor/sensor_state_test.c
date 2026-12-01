/* SPDX-License-Identifier: Apache-2.0 */
#include <assert.h>
#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <string.h>
#include "rtk_touch_sensor.h"
#include "rtk_touch_state.h"

static const rtk_touch_sensor_t *sensors[] =
{
    &rtk_touch_sensor_chsc6417, &rtk_touch_sensor_chsc6413,
    &rtk_touch_sensor_cst816d, &rtk_touch_sensor_cst820
};
struct fake_bus
{
    uint8_t report[24]; int error; unsigned reads, resets, delays, fail_reset;
    size_t expected_rx; bool probe; uint32_t delay[3]; bool level[3];
};
static int write_read(void *ctx, const uint8_t *tx, size_t txlen, uint8_t *rx, size_t rxlen)
{
    struct fake_bus *f = ctx; ++f->reads;
    assert(tx != NULL && rx != NULL);
    if (f->probe) { assert(txlen == 1 && tx[0] == 0xa7 && rxlen == 1); }
    else if (f->expected_rx < 24)
    {
        const uint8_t expected[] = {0x20, 0, 0, 0x2c};
        assert(txlen == sizeof(expected) && memcmp(tx, expected, sizeof(expected)) == 0);
        assert(rxlen == f->expected_rx);
    }
    else { assert(txlen == 1 && tx[0] == 0 && rxlen == 24); }
    if (f->error) { return f->error; }
    memcpy(rx, f->report, rxlen); return 0;
}
static int reset(void *ctx, bool high)
{
    struct fake_bus *f = ctx; assert(f->resets < 3);
    f->level[f->resets++] = high;
    return f->resets == f->fail_reset ? -EIO : 0;
}
static void delay(void *ctx, uint32_t ms)
{
    struct fake_bus *f = ctx; assert(f->delays < 3); f->delay[f->delays++] = ms;
}
static rtk_touch_bus_t bus_for(struct fake_bus *f)
{
    return (rtk_touch_bus_t) {.ctx = f, .write_read = write_read, .reset = reset, .delay_ms = delay};
}
static void assert_sample_equal(rtk_touch_sample_t a, rtk_touch_sample_t b)
{
    assert(a.x == b.x && a.y == b.y && a.is_press == b.is_press &&
           a.has_coordinates == b.has_coordinates);
}
static void protocols(void)
{
    for (unsigned i = 0; i < 4; ++i)
    {
        struct fake_bus f = {.expected_rx = i == 0 ? 8 : i == 1 ? 3 : 24};
        rtk_touch_bus_t bus = bus_for(&f);
        rtk_touch_sample_t sample = {.x = 99, .y = 77, .is_press = true, .has_coordinates = false};
        rtk_touch_sample_t sentinel = sample;
        assert(sensors[i]->read(NULL, &sample) == -EINVAL);
        assert(sensors[i]->read(&bus, NULL) == -EINVAL);
        rtk_touch_bus_t bad = bus; bad.write_read = NULL;
        assert(sensors[i]->read(&bad, &sample) == -EINVAL);
        assert_sample_equal(sample, sentinel);
        f.error = -EIO;
        assert(sensors[i]->read(&bus, &sample) == (i < 2 ? -ENODATA : -EIO));
        assert_sample_equal(sample, sentinel); f.error = 0;
        if (i == 0)
        {
            assert(sensors[i]->read(&bus, &sample) == -ENODATA); assert_sample_equal(sample, sentinel);
            f.report[1] = 2; f.report[2] = 0x34; f.report[3] = 0x56; f.report[5] = 0xba; f.report[6] = 0x8f;
            assert(sensors[i]->read(&bus, &sample) == 0);
            assert(sample.x == 0xa34 && sample.y == 0xb56 && sample.is_press && sample.has_coordinates);
            f.report[6] = 0x90;
        }
        else if (i == 1)
        {
            f.report[0] = 0xe0; f.report[1] = 0x34; f.report[2] = 0x56;
            assert(sensors[i]->read(&bus, &sample) == 0);
            assert(sample.x == 0x134 && sample.y == 0x156 && sample.is_press && sample.has_coordinates);
            f.report[0] = 0xc0;
        }
        else
        {
            f.report[3] = 0x8a; f.report[4] = 0x34; f.report[5] = 0xfb; f.report[6] = 0x56;
            assert(sensors[i]->read(&bus, &sample) == 0);
            assert(sample.x == 0xa34 && sample.y == 0xb56 && sample.is_press && sample.has_coordinates);
            f.report[3] = 0x4a;
        }
        assert(sensors[i]->read(&bus, &sample) == 0 && !sample.is_press && sample.has_coordinates);
        if (i == 1)
        {
            f.report[0] = 0x10; assert(sensors[i]->read(&bus, &sample) == 0);
            assert(!sample.is_press && !sample.has_coordinates);
            f.report[0] = 0x30; assert(sensors[i]->read(&bus, &sample) == 0);
            assert(!sample.is_press && !sample.has_coordinates);
        }
    }
    puts("PASS four sensor wire contracts, coordinate decoding, release, no-point and error immutability");
}
static void initialization(void)
{
    const uint32_t expected[4][3] = {{10, 10, 50}, {10, 10, 50}, {10, 10, 100}, {120, 10, 120}};
    for (unsigned i = 0; i < 4; ++i)
    {
        struct fake_bus f = {.probe = i == 3, .error = -EIO}; rtk_touch_bus_t bus = bus_for(&f);
        assert(rtk_touch_sensor_init(sensors[i], &bus) == 0);
        assert(f.resets == 3 && f.delays == 3 && f.level[0] && !f.level[1] && f.level[2]);
        assert(memcmp(f.delay, expected[i], sizeof(f.delay)) == 0);
        assert(f.reads == (i == 3 ? 1u : 0u)); /* diagnostic probe error ignored */
        for (unsigned j = 1; j <= 3; ++j)
        {
            f = (struct fake_bus) {.fail_reset = j}; bus = bus_for(&f);
            assert(rtk_touch_sensor_init(sensors[i], &bus) == -EIO);
            assert(f.resets == j && f.delays == j - 1 && f.reads == 0);
        }
        f = (struct fake_bus) {0}; bus = bus_for(&f);
        assert(rtk_touch_sensor_init(NULL, &bus) == -EINVAL);
        assert(rtk_touch_sensor_init(sensors[i], NULL) == -EINVAL);
        rtk_touch_sensor_t bad_sensor = *sensors[i]; bad_sensor.read = NULL;
        assert(rtk_touch_sensor_init(&bad_sensor, &bus) == -EINVAL);
        rtk_touch_bus_t bad = bus; bad.write_read = NULL;
        assert(rtk_touch_sensor_init(sensors[i], &bad) == -EINVAL);
        bad = bus; bad.reset = NULL; assert(rtk_touch_sensor_init(sensors[i], &bad) == -EINVAL);
        bad = bus; bad.delay_ms = NULL; assert(rtk_touch_sensor_init(sensors[i], &bad) == -EINVAL);
        assert(f.reads == 0 && f.resets == 0 && f.delays == 0);
    }
    assert(rtk_touch_sensor_cst820.probe(NULL) == -EINVAL);
    puts("PASS reset timings/levels, reset failures, probe policy and NULL contracts");
}
static void state_logic(void)
{
    rtk_touch_state_t s;
    rtk_touch_state_init(NULL, 30);
    assert(!rtk_touch_state_release_if_expired(NULL, 0));
    assert(rtk_touch_state_remaining(NULL, 0) == 0);
    rtk_touch_sample_t sample = {.x = 10, .y = 20, .is_press = true, .has_coordinates = true};
    rtk_touch_state_init(&s, 30);
    assert(!s.active && s.data.count_pressing == 0 && !s.data.is_press);
    rtk_touch_state_update(NULL, &sample, 100); rtk_touch_state_update(&s, NULL, 100);
    assert(!s.active);
    rtk_touch_state_update(&s, &sample, 100);
    assert(s.active && s.data.is_press && s.data.count_pressing == 1);
    assert(s.data.x_start == 10 && s.data.y_start == 20 && s.data.x == 10 && s.data.y == 20);
    assert(s.data.timestamp_ms_start == 100 && s.data.timestamp_ms_pressing == 100);
    assert(rtk_touch_state_remaining(&s, 100) == 30 && rtk_touch_state_remaining(&s, 129) == 1);
    sample.x = 30; sample.y = 40; rtk_touch_state_update(&s, &sample, 110);
    assert(s.data.count_pressing == 2 && s.data.x == 30 && s.data.y == 40 && s.data.x_start == 10);
    assert(s.data.timestamp_ms_start == 100 && s.data.timestamp_ms_pressing == 110);
    sample.is_press = false; sample.has_coordinates = false;
    rtk_touch_state_update(&s, &sample, 115);
    assert(!s.data.is_press && s.data.count_pressing == 3 && s.data.x == 30 && s.data.y == 40);
    assert(s.active && rtk_touch_state_remaining(&s, 144) == 1);
    assert(!rtk_touch_state_release_if_expired(&s, 144));
    assert(rtk_touch_state_release_if_expired(&s, 145));
    assert(!s.active && s.data.count_pressing == 0 && !s.data.is_press && s.data.x == 30);
    assert(!rtk_touch_state_release_if_expired(&s, 146));
    /* CHSC6413 invalid/no-coordinate release after expiry must preserve both
     * the last current point and the old start point, not rewind current. */
    rtk_touch_state_update(&s, &sample, 150);
    assert(!s.data.is_press && s.data.count_pressing == 1 && s.data.timestamp_ms_start == 150);
    assert(s.data.timestamp_ms_pressing == 150 && s.data.x == 30 && s.data.y == 40);
    assert(s.data.x_start == 10 && s.data.y_start == 20);
    sample = (rtk_touch_sample_t) {.x = 50, .y = 60, .is_press = true, .has_coordinates = true};
    rtk_touch_state_update(&s, &sample, 200);
    assert(s.data.count_pressing == 1 && s.data.x_start == 50 && s.data.timestamp_ms_start == 200);
    s.data.count_pressing = UINT16_MAX;
    rtk_touch_state_update(&s, &sample, 201); assert(s.data.count_pressing == UINT16_MAX);
    /* A failed sensor read is not committed by the caller. */
    rtk_touch_state_t saved = s; struct fake_bus f = {.expected_rx = 24, .error = -EIO}; rtk_touch_bus_t
    bus = bus_for(&f);
    if (rtk_touch_sensor_cst820.read(&bus, &sample) == 0) { rtk_touch_state_update(&s, &sample, 202); }
    assert(memcmp(&saved, &s, sizeof(s)) == 0);
    rtk_touch_state_init(&s, 30); sample.is_press = true;
    uint64_t epoch = (uint64_t)UINT32_MAX + 1u;
    rtk_touch_state_update(&s, &sample, epoch - 10u);
    assert(rtk_touch_state_remaining(&s, epoch) == 20 &&
           rtk_touch_state_remaining(&s, epoch + 19) == 1);
    assert(rtk_touch_state_release_if_expired(&s, epoch + 20));
    rtk_touch_state_update(&s, &sample, epoch + 21); assert(s.data.timestamp_ms_start == 21 &&
                                                            s.data.count_pressing == 1);
    /* update itself expires an old gesture before accepting a new event */
    sample.x = 70; rtk_touch_state_update(&s, &sample, epoch + 51);
    assert(s.data.count_pressing == 1 && s.data.x_start == 70 && s.data.timestamp_ms_start == 51);
    assert(rtk_touch_state_remaining(&s, 10) == 0); /* source tick wrap/backwards */
    assert(rtk_touch_state_release_if_expired(&s, 10));
    puts("PASS pure touch state start/move/release/deadline/wrap/error/saturation semantics");
}
int main(void) { protocols(); initialization(); state_logic(); return 0; }
