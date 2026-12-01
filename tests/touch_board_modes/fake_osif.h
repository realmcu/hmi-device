/* SPDX-License-Identifier: Apache-2.0 */
#ifndef TOUCH_BOARD_MODES_FAKE_OSIF_H
#define TOUCH_BOARD_MODES_FAKE_OSIF_H
#include <stdbool.h>
#include <stdint.h>
bool os_msg_queue_create(void **handle, const char *name, uint32_t count, uint32_t size);
bool os_msg_queue_delete(void *handle);
bool os_msg_send(void *handle, void *message, uint32_t wait);
bool os_msg_recv(void *handle, void *message, uint32_t wait);
bool os_task_create(void **handle, const char *name, void (*routine)(void *), void *ctx,
                    uint16_t stack, uint16_t priority);
bool os_task_delete(void *handle);
uint64_t os_sys_time_get(void);
uint32_t os_lock(void);
void os_unlock(uint32_t flags);
#endif
