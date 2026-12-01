/* Copyright (c) 2026 Realtek Semiconductor Corporation.
 * SPDX-License-Identifier: Apache-2.0
 */
#ifndef RTK_TOUCH_I2C_8773G_H
#define RTK_TOUCH_I2C_8773G_H

#include "rtk_touch_board_sdk.h"

#ifdef __cplusplus
extern "C" {
#endif

/* SDK-native I2C0/1/2 polling backend. Assign these directly to SDK_OPS:
 * .i2c_config = rtk_touch_i2c_8773g_config
 * .write_read = rtk_touch_i2c_8773g_write_read
 * ctx is intentionally ignored, so the other GPIO callbacks keep their context.
 *
 * Call configuration only during serialized board startup, after OSIF/heap and
 * scheduler/platform readiness. Transfers use a per-instance OSIF mutex; never
 * invoke either callback from ISR. Each instance is exclusively owned by this
 * backend: do not also enable its Zephyr I2C driver or another SDK HAL owner.
 * The same pins/frequency can be configured repeatedly; rebinding is rejected.
 * Pins must be SDK Pad identifiers, not Zephyr GPIO indices. Only 100/400 kHz,
 * 7-bit unshifted addresses, and TX/RX buffers of at most 64 bytes are supported.
 * Received bytes are committed only on complete success.
 */
int rtk_touch_i2c_8773g_config(void *ctx, const T_RTK_TOUCH_I2C_BUS *bus);
int rtk_touch_i2c_8773g_write_read(void *ctx, uint32_t instance, uint16_t address,
                                   const uint8_t *tx, size_t txlen,
                                   uint8_t *rx, size_t rxlen);

#ifdef __cplusplus
}
#endif
#endif /* RTK_TOUCH_I2C_8773G_H */
