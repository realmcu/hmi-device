/* SPDX-License-Identifier: Apache-2.0 */
#ifndef BOARD_TOUCH_RTL8773G_H
#define BOARD_TOUCH_RTL8773G_H
#include "rtk_touch_board_sdk.h"
#ifdef __cplusplus
extern "C" {
#endif
/* CHSC6417 sample-board wiring. Selecting this board does not imply the
 * dashboard's Power-key pad is available; that board keeps touch disabled. */
extern const T_RTK_TOUCH_BOARD_SDK board_touch_chsc6417;
/* Passive default registration only; rtk_touch_init performs actual startup. */
int board_touch_bind_default(void);
#ifdef __cplusplus
}
#endif
#endif
