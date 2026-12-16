/*
 * Copyright (c) 2026, Realtek Semiconductor Corporation. All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "rtk_display_irq.h"

#include "os_sync.h"
#include "rtl_lcdc.h"
#include "rtl_lcdc_edpi.h"
#include "rtk_display_soc.h"

static void *display_sync_sem;
static bool irq_initialized;
/* RGB scans continuously. Only one completion token belongs to a submit. */
static volatile bool completion_armed;

typedef struct
{
    rtk_display_irq_cb_t cb;
    void *ctx;
} display_irq_cb_t;

static display_irq_cb_t display_irq_cb[RTK_DISPLAY_IRQ_SRC_COUNT];

static void display_irq_dispatch(rtk_display_irq_src_t src)
{
    rtk_display_irq_cb_t cb = display_irq_cb[src].cb;

    if (cb != NULL)
    {
        cb(src, display_irq_cb[src].ctx);
    }
}

static void rtk_display_irq_handler(void)
{
    if (LCDC_GetINTStatus(LCDC_STATUS_TX_AUTO_DONE_INT) == SET)
    {
        LCDC_ClearINTPendingBit(LCDC_CLR_TX_AUTO_DONE);

        if (completion_armed && display_sync_sem != NULL)
        {
            completion_armed = false;
            (void)os_sem_give(display_sync_sem);
        }

        display_irq_dispatch(RTK_DISPLAY_IRQ_SRC_LCDC_FRAME_DONE);
    }
    if (EDPI_GetLineINTStatus() == SET)
    {
        EDPI_ClearLineINTPendingBit();
        display_irq_dispatch(RTK_DISPLAY_IRQ_SRC_EDPI_LINE);
    }
}

int rtk_display_irq_init(void)
{
    if (irq_initialized)
    {
        LCDC_ClearINTPendingBit(LCDC_CLR_TX_AUTO_DONE);
        LCDC_MaskINTConfig(LCDC_INT_MASK_TX_AUTO_DONE, DISABLE);
        return 0;
    }

    if (display_sync_sem == NULL &&
        !os_sem_create(&display_sync_sem, "lcd_sync", 0, 1))
    {
        display_sync_sem = NULL;
        return -1;
    }

    LCDC_ClearINTPendingBit(LCDC_CLR_TX_AUTO_DONE);
    LCDC_MaskINTConfig(LCDC_INT_MASK_TX_AUTO_DONE, DISABLE);

    if (rtk_display_soc_irq_install(rtk_display_irq_handler) != 0)
    {
        return -1;
    }

    irq_initialized = true;
    return 0;
}

int rtk_display_irq_prepare(void)
{
    if (!irq_initialized || display_sync_sem == NULL)
    {
        return -1;
    }

    /* Atomic with respect to the ISR: discard old completion, then arm once.
     * Nonblocking take only; no sleeping while interrupts are locked. */
    uint32_t flags = os_lock();
    completion_armed = false;
    while (os_sem_take(display_sync_sem, 0))
    {
    }
    LCDC_ClearINTPendingBit(LCDC_CLR_TX_AUTO_DONE);
    completion_armed = true;
    os_unlock(flags);
    return 0;
}

int rtk_display_irq_wait(uint32_t timeout_ms)
{
    if (!irq_initialized || display_sync_sem == NULL)
    {
        return -1;
    }

    return os_sem_take(display_sync_sem, timeout_ms) ? 0 : -1;
}

int rtk_display_irq_cb_register(rtk_display_irq_src_t src,
                                rtk_display_irq_cb_t cb, void *ctx)
{
    if ((uint32_t)src >= (uint32_t)RTK_DISPLAY_IRQ_SRC_COUNT)
    {
        return -1;
    }

    uint32_t flags = os_lock();

    display_irq_cb[src].ctx = ctx;
    display_irq_cb[src].cb = cb;     /* NULL clears the slot */
    os_unlock(flags);
    return 0;
}
