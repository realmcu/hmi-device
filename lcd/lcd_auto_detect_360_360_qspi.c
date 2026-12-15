/**
*****************************************************************************************
*     Copyright(c) 2025, Realtek Semiconductor Corporation. All rights reserved.

*
*     SPDX-License-Identifier: Apache-2.0
*****************************************************************************************
* @file    lcd_auto_detect_360_360_qspi.c
* @brief   This file provides the auto-detect 360x360 QSPI LCD driver
* @author
* @date
* @version v1.0
* *************************************************************************************
*/
#include "rtl_lcdc_dbic.h"
#include "lcd_auto_detect_360_360_qspi.h"
#include "trace.h"
#include "platform_utils.h"
#include "os_sched.h"

#include "rtl876x_rcc.h"
#include "rtl876x_pinmux.h"
#include "rtl876x_gpio.h"
#include "clock_manager.h"
#include "vector_table.h"
#include <zephyr/kernel.h>
#include <zephyr/drivers/gpio.h>
#include <zephyr/sys/printk.h>
#include <zephyr/sys/util.h>

#define LCDC_DMA_CHANNEL_NUM              0
#define LCDC_DMA_CHANNEL_INDEX            LCDC_DMA_Channel0

#define LCD_AUTO_MAX_PARA_COUNT           64

#define LCD_QSPI_INST_CMD_WRITE           (0x02)
#define LCD_QSPI_CMD_READ_ID              (0x04)
#define LCD_QSPI_CMD_ID1                  (0xDA)
#define LCD_QSPI_CMD_ID2                  (0xDB)
#define LCD_QSPI_CMD_ID3                  (0xDC)

#define LCD_PANEL_ID_ST77916              0x003F7F4FU
#define LCD_PANEL_ID_GC9B71               0x004D387FU
#define LCD_PANEL_ID_GC9B71_COMPAT        0x0044187FU

#define BIT_CMD_CH(x)           (((x) & 0x00000003) << 20)
#define BIT_DATA_CH(x)          (((x) & 0x00000003) << 18)
#define BIT_ADDR_CH(x)          (((x) & 0x00000003) << 16)
#define BIT_TMOD(x)             (((x) & 0x00000003) << 8)

#define LCD_QSPI_CS                       P9_2
#define LCD_QSPI_CLK                      P9_4
#define LCD_QSPI_D0                       P9_3
#define LCD_QSPI_D1                       P9_1
#define LCD_QSPI_D2                       P9_0
#define LCD_QSPI_D3                       P9_5
#define LCD_QSPI_RST                      P5_2
#define LCD_QSPI_TE                       P3_1
#define LCD_QSPI_RS                       P2_4

#define LCD_PIN_BL                        P5_0

static T_LCDC_TE_TYPE use_TE = LCDC_TE_TYPE_HW_TE;

#define LCD_TE_GPIO_PIN                   24U
static const struct device *lcd_te_gpio;
static struct gpio_callback lcd_te_gpio_cb;
static K_SEM_DEFINE(lcd_te_sem, 0, 1);
static volatile bool lcd_te_armed;

static void lcd_te_gpio_isr(const struct device *port, struct gpio_callback *cb, uint32_t pins)
{
    ARG_UNUSED(port);
    ARG_UNUSED(cb);
    ARG_UNUSED(pins);
    if (lcd_te_armed)
    {
        lcd_te_armed = false;
        LCDC_AutoWriteCmd(ENABLE);
        k_sem_give(&lcd_te_sem);
    }
}

static int lcd_te_gpio_init(void)
{
    if (lcd_te_gpio != NULL)
    {
        return 0;
    }

    lcd_te_gpio = DEVICE_DT_GET(DT_NODELABEL(gpioa));
    if (!device_is_ready(lcd_te_gpio))
    {
        lcd_te_gpio = NULL;
        return -1;
    }

    Pinmux_Config(LCD_QSPI_TE, DWGPIO);
    Pad_Config(LCD_QSPI_TE, PAD_PINMUX_MODE, PAD_IS_PWRON, PAD_PULL_UP, PAD_OUT_DISABLE,
               PAD_OUT_HIGH);
    if (gpio_pin_configure(lcd_te_gpio, LCD_TE_GPIO_PIN, GPIO_INPUT) != 0)
    {
        lcd_te_gpio = NULL;
        return -2;
    }

    gpio_init_callback(&lcd_te_gpio_cb, lcd_te_gpio_isr, BIT(LCD_TE_GPIO_PIN));
    gpio_add_callback(lcd_te_gpio, &lcd_te_gpio_cb);
    gpio_pin_interrupt_configure(lcd_te_gpio, LCD_TE_GPIO_PIN, GPIO_INT_EDGE_FALLING);
    return 0;
}

static void lcd_sw_te_wait_and_start(void)
{
    LCDC_HANDLER_TEAR_CTR_TypeDef tear_ctr = {.d32 = LCDC_HANDLER->TEAR_CTR};
    tear_ctr.b.tear_logic_enable = 0;
    tear_ctr.b.tear_auto_turn_on_autowritestart = 0;
    LCDC_HANDLER->TEAR_CTR = tear_ctr.d32;

    LCDC_AutoWriteCmd(DISABLE);
    while (k_sem_take(&lcd_te_sem, K_NO_WAIT) == 0)
    {
    }
    lcd_te_armed = true;
    (void)k_sem_take(&lcd_te_sem, K_FOREVER);
}

#include "lcd_st77916_360_360_init_code.txt"
#include "lcd_gc9b71_360_360_init_code.txt"


static void qspi_pad_config(void)
{
    // power en
    Pad_Config(P5_1, PAD_SW_MODE, PAD_IS_PWRON, PAD_PULL_NONE, PAD_OUT_ENABLE, PAD_OUT_HIGH);
    Pad_Config(LCD_QSPI_RS, PAD_SW_MODE, PAD_IS_PWRON, PAD_PULL_NONE, PAD_OUT_ENABLE, PAD_OUT_HIGH);

    /*QSPI Config*/
    /*QSPI Pad Config, P9_0 -> SIO2, P9_1 -> SIO1, P9_2 -> CS, P9_3 -> SIO0, P9_4 -> CLK, P9_5 -> SIO3*/
    Pad_Config(LCD_QSPI_CS, PAD_SW_MODE, PAD_IS_PWRON, PAD_PULL_UP, PAD_OUT_DISABLE, PAD_OUT_HIGH);
    Pad_Config(LCD_QSPI_CLK, PAD_SW_MODE, PAD_IS_PWRON, PAD_PULL_UP, PAD_OUT_DISABLE, PAD_OUT_HIGH);
    Pad_Config(LCD_QSPI_D0, PAD_SW_MODE, PAD_IS_PWRON, PAD_PULL_UP, PAD_OUT_DISABLE, PAD_OUT_HIGH);
    Pad_Config(LCD_QSPI_D1, PAD_SW_MODE, PAD_IS_PWRON, PAD_PULL_UP, PAD_OUT_DISABLE, PAD_OUT_HIGH);
    Pad_Config(LCD_QSPI_D2, PAD_SW_MODE, PAD_IS_PWRON, PAD_PULL_UP, PAD_OUT_DISABLE, PAD_OUT_HIGH);
    Pad_Config(LCD_QSPI_D3, PAD_SW_MODE, PAD_IS_PWRON, PAD_PULL_UP, PAD_OUT_DISABLE, PAD_OUT_HIGH);

    Pad_HighSpeedFuncSel(LCD_QSPI_CS, HS_Func0);
    Pad_HighSpeedFuncSel(LCD_QSPI_CLK, HS_Func0);
    Pad_HighSpeedFuncSel(LCD_QSPI_D0, HS_Func0);
    Pad_HighSpeedFuncSel(LCD_QSPI_D1, HS_Func0);
    Pad_HighSpeedFuncSel(LCD_QSPI_D2, HS_Func0);
    Pad_HighSpeedFuncSel(LCD_QSPI_D3, HS_Func0);

    Pad_HighSpeedMuxSel(LCD_QSPI_CS, 1); //1: FROM_CORE_DOMAIN & FROM_HS_MUX
    Pad_HighSpeedMuxSel(LCD_QSPI_CLK, 1);
    Pad_HighSpeedMuxSel(LCD_QSPI_D0, 1);
    Pad_HighSpeedMuxSel(LCD_QSPI_D1, 1);
    Pad_HighSpeedMuxSel(LCD_QSPI_D2, 1);
    Pad_HighSpeedMuxSel(LCD_QSPI_D3, 1);
}

static void lcdc_dbic_write(uint8_t *buf, uint32_t len)
{
    //DBIC_Cmd(DISABLE);
    DBIC->CTRLR0 |= BIT31;
    DBIC->CTRLR0 &= ~(BIT_CMD_CH(3) | BIT_ADDR_CH(3) | BIT_DATA_CH(3));//SET CHANNEL NUM
    DBIC->CTRLR0 &= ~(BIT_TMOD(3)); //tx mode
    DBIC_TX_NDF(len - 4);
    DBIC_CmdLength(1);
    DBIC_AddrLength(3);
    // DBIC_USER_LENGTH_t reg_val = {.d32 = DBIC->USER_LENGTH};

    for (uint32_t i = 0; i < len; i++)
    {
        DBIC->DR[0].byte = buf[i];
    }

    DBIC_Cmd(ENABLE);
    while (DBIC->SR & BIT0);// wait bus busy
    //DBIC_Cmd(DISABLE);
}

void lcd_auto_write_cmd_data(uint8_t cmd, const uint8_t *data, uint16_t data_len)
{
    uint8_t sdat[4 + LCD_AUTO_MAX_PARA_COUNT] =
    {
        LCD_QSPI_INST_CMD_WRITE, 0x00, cmd, 0x00
    };

    if (data_len > LCD_AUTO_MAX_PARA_COUNT)
    {
        return;
    }

    if (data != NULL)
    {
        for (uint16_t i = 0; i < data_len; i++)
        {
            sdat[i + 4] = data[i];
        }
    }

    lcdc_dbic_write(sdat, data_len + 4);
}


static void lcdc_dbic_write_cmd_param4(uint8_t cmd, uint8_t *data)
{
    uint8_t sdat[] = {LCD_QSPI_INST_CMD_WRITE, 0x00, cmd, 0x00, data[0], data[1], data[2], data[3]};
    lcdc_dbic_write(sdat, sizeof(sdat));
}

static void lcdc_dbic_enter_data_output_mode(uint32_t len_byte)
{
//    DBIC_Cmd(DISABLE);
    LCDC_AXIMUXMode(LCDC_FW_MODE);
    DBIC_SwitchMode(DBIC_USER_MODE);
    DBIC_SwitchDirect(DBIC_TMODE_TX);
    DBIC_CmdLength(1);
    DBIC_AddrLength(3);
    DBIC_TX_NDF(len_byte);

    DBIC->CTRLR0 &= ~(BIT_CMD_CH(3) | BIT_ADDR_CH(3) | BIT_DATA_CH(3));//SET CHANNEL NUM
    DBIC->CTRLR0 |= (BIT_CMD_CH(0) | BIT_ADDR_CH(0) | BIT_DATA_CH(2));

    DBIC->FLUSH_FIFO = 0x01;

    /* must push cmd and address to handler before SPIC enable */
    LCDC_SPICCmd(0x32);
    LCDC_SPICAddr(0x002c00);


    DBIC->DMACR = 2;
    /* change this value can not influence the result. the wave is split into two periods. the first is 32 bytes. */
    DBIC->DMATDLR = 32; /* no any influence. */
//    DBIC_Sequence_Write(ENABLE);
    DBIC->ICR = 1;
    LCDC_AXIMUXMode(LCDC_HW_MODE);
//    DBIC_Cmd(ENABLE);
}

static void lcdc_dbic_receive_buf(uint16_t addr, uint16_t data_len, uint8_t *data,
                                  uint16_t dummy_len, uint8_t so_dnum)
{
    uint32_t rd_num = 0;
    DBIC_SSIENR_TypeDef dbic_ssienr = {.d32 = DBIC->SSIENR};
    dbic_ssienr.b.spic_en = 0;
    DBIC->SSIENR = dbic_ssienr.d32;

    DBIC_CTRLR0_TypeDef dbic_ctrlr0 = {.d32 = DBIC->CTRLR0};
    dbic_ctrlr0.b.cmd_ch = DBIC_CH_SINGLE;
    dbic_ctrlr0.b.data_ch = DBIC_CH_SINGLE;
    dbic_ctrlr0.b.addr_ch = DBIC_CH_SINGLE;
    dbic_ctrlr0.b.tmod = DBIC_TMODE_RX;
    dbic_ctrlr0.b.user_mode = DBIC_USER_MODE;
    DBIC->CTRLR0 = dbic_ctrlr0.d32;

    DBIC_RX_NDF_TypeDef dbic_rx_ndf = {.d32 = DBIC->RX_NDF};
    dbic_rx_ndf.b.rx_ndf = data_len;
    DBIC->RX_NDF = dbic_rx_ndf.d32;
    DBIC_TX_NDF(0);

    DBIC_USER_LENGTH_TypeDef dbic_user_length = {.d32 = DBIC->USER_LENGTH};
    dbic_user_length.b.user_addr_length = 3;
    dbic_user_length.b.user_cmd_length = 1;
    dbic_user_length.b.user_rd_dummy_length = dummy_len > 0x0FFF ? 0x0FFF : dummy_len;
    DBIC->USER_LENGTH = dbic_user_length.d32;

    addr <<= 8;
    DBIC->DR[0].word = 0x03 | __REV(addr);

    DBIC_CTRLR2_TypeDef dbic_ctrlr2 = {.d32 = DBIC->CTRLR2};
    dbic_ctrlr2.b.so_dnum = so_dnum;
    DBIC->CTRLR2 = dbic_ctrlr2.d32;

    dbic_ssienr.b.spic_en = 1;
    DBIC->SSIENR = dbic_ssienr.d32;

    DBIC_SR_TypeDef dbic_sr;
    while (rd_num < data_len)
    {
        dbic_sr.d32 = DBIC->SR;
        if (dbic_sr.b.rfne)
        {
            data[rd_num++] = DBIC->DR[0].byte;
        }
    }

    dbic_ssienr.b.spic_en = 0;
    DBIC->SSIENR = dbic_ssienr.d32;
}

static uint32_t lcd_id_to_u32(const uint8_t id[3])
{
    return ((uint32_t)id[0] << 16) | ((uint32_t)id[1] << 8) | id[2];
}

uint32_t rtk_lcd_hal_read_id(void)
{
    uint8_t id[3] = {0};
    uint8_t data[4] = {0};

    /* RDDID returns one dummy byte followed by ID1/ID2/ID3 on this panel. */
    lcdc_dbic_receive_buf(LCD_QSPI_CMD_READ_ID, sizeof(data), data, 0, 1);
    id[0] = data[1] & 0x7F;
    id[1] = data[2] & 0x7F;
    id[2] = data[3] & 0x7F;
    uint32_t lcd_id = lcd_id_to_u32(id);
    if (lcd_id != 0U)
    {
        printk("[LCD] id: %02X %02X %02X\n", id[0], id[1], id[2]);
        DBG_DIRECT("[LCD] id: %02X %02X %02X", id[0], id[1], id[2]);
        return lcd_id;
    }

    lcdc_dbic_receive_buf(LCD_QSPI_CMD_READ_ID, sizeof(data), data, 0, 0);
    id[0] = data[1] & 0x7F;
    id[1] = data[2] & 0x7F;
    id[2] = data[3] & 0x7F;
    lcd_id = lcd_id_to_u32(id);
    if (lcd_id != 0U)
    {
        printk("[LCD] id (read mode 0): %02X %02X %02X\n", id[0], id[1], id[2]);
        DBG_DIRECT("[LCD] id (read mode 0): %02X %02X %02X", id[0], id[1], id[2]);
        return lcd_id;
    }

    lcdc_dbic_receive_buf(LCD_QSPI_CMD_ID1, 1, &id[0], 0, 1);
    lcdc_dbic_receive_buf(LCD_QSPI_CMD_ID2, 1, &id[1], 0, 1);
    lcdc_dbic_receive_buf(LCD_QSPI_CMD_ID3, 1, &id[2], 0, 1);
    id[0] &= 0x7F;
    id[1] &= 0x7F;
    id[2] &= 0x7F;
    lcd_id = lcd_id_to_u32(id);

    printk("[LCD] id from DA/DB/DC: %02X %02X %02X\n", id[0], id[1], id[2]);
    DBG_DIRECT("[LCD] id from DA/DB/DC: %02X %02X %02X", id[0], id[1], id[2]);
    return lcd_id;
}

void rtk_lcd_hal_set_window(uint16_t xStart, uint16_t yStart, uint16_t w, uint16_t h)
{
    uint8_t data[4];
    uint16_t xEnd = xStart + w - 1;
    uint16_t yEnd = yStart + h - 1;
    data[0] = xStart >> 8;
    data[1] = xStart & 0xff;
    data[2] = xEnd >> 8;
    data[3] = xEnd & 0xff;
    lcdc_dbic_write_cmd_param4(0x2A, data);


    data[0] = yStart >> 8;
    data[1] = yStart & 0xff;
    data[2] = yEnd >> 8;
    data[3] = yEnd & 0xff;
    lcdc_dbic_write_cmd_param4(0x2B, data);

    uint32_t len_byte = (xEnd - xStart + 1) * (yEnd - yStart + 1) * OUTPUT_PIXEL_BYTES;
    lcdc_dbic_enter_data_output_mode(len_byte);
}


void rtk_lcd_hal_set_TE_type(T_LCDC_TE_TYPE state)
{
    use_TE = state;
    if (state == LCDC_TE_TYPE_SW_TE)
    {
        (void)lcd_te_gpio_init();
    }
}


void rtk_lcd_hal_start_transfer(uint8_t *buf, uint32_t len)
{
    LCDC_DMA_InitTypeDef LCDC_DMA_InitStruct = {0};
    LCDC_DMA_StructInit(&LCDC_DMA_InitStruct);
    LCDC_DMA_InitStruct.LCDC_DMA_ChannelNum          = LCDC_DMA_CHANNEL_NUM;
    LCDC_DMA_InitStruct.LCDC_DMA_DIR                 = LCDC_DMA_DIR_PeripheralToMemory;
    LCDC_DMA_InitStruct.LCDC_DMA_SourceInc           = LCDC_DMA_SourceInc_Inc;
    LCDC_DMA_InitStruct.LCDC_DMA_DestinationInc      = LCDC_DMA_DestinationInc_Fix;
    LCDC_DMA_InitStruct.LCDC_DMA_SourceDataSize      = LCDC_DMA_DataSize_Word;
    LCDC_DMA_InitStruct.LCDC_DMA_DestinationDataSize = LCDC_DMA_DataSize_Word;
    LCDC_DMA_InitStruct.LCDC_DMA_SourceMsize         = LCDC_DMA_Msize_16;
    LCDC_DMA_InitStruct.LCDC_DMA_DestinationMsize    = LCDC_DMA_Msize_16;
    LCDC_DMA_InitStruct.LCDC_DMA_SourceAddr          = (uint32_t)buf;
    LCDC_DMA_InitStruct.LCDC_DMA_Multi_Block_En     = 0;
    LCDC_DMA_Init(LCDC_DMA_CHANNEL_INDEX, &LCDC_DMA_InitStruct);

    LCDC_ClearDmaFifo();
    LCDC_ClearTxPixelCnt();

    LCDC_SwitchMode(LCDC_AUTO_MODE);
    LCDC_SwitchDirect(LCDC_TX_MODE);
    LCDC_ForceBurst(ENABLE);
    LCDC_SetTxPixelLen(len);

    LCDC_Cmd(ENABLE);
    LCDC_DMAChannelCmd(LCDC_DMA_CHANNEL_NUM, ENABLE);
    LCDC_DmaCmd(ENABLE);
#if (TE_VALID == 1)
    if (use_TE == LCDC_TE_TYPE_HW_TE)
    {
        LCDC_TeCmd(ENABLE);
        LCDC_TeEnableDMA(DISABLE);
    }
    else if (use_TE == LCDC_TE_TYPE_SW_TE)
    {
        lcd_sw_te_wait_and_start();
    }
    else
    {
        LCDC_AutoWriteCmd(ENABLE);
    }
#endif
#if (TE_VALID == 0)
    LCDC_AutoWriteCmd(ENABLE);
#endif
}

void rtk_lcd_hal_transfer_done(void)
{
    LCDC_HANDLER_DMA_FIFO_CTRL_t handler_reg_0x18;
    do
    {
        handler_reg_0x18.d32 = LCDC_HANDLER->DMA_FIFO_CTRL;
    }
    while (handler_reg_0x18.b.dma_enable != RESET);
    LCDC_HANDLER_OPERATE_CTR_t handler_reg_0x14;
    LCDC_HANDLER_TX_LEN_TypeDef handler_reg_0x28;
    LCDC_HANDLER_TX_CNT_TypeDef handler_reg_0x2c;

    do
    {
        handler_reg_0x14.d32 = LCDC_HANDLER->OPERATE_CTR;
        handler_reg_0x28.d32 = LCDC_HANDLER->TX_LEN;
        handler_reg_0x2c.d32 = LCDC_HANDLER->TX_CNT;
    }
    while (handler_reg_0x14.b.auto_write_start != RESET &&
           handler_reg_0x2c.b.tx_output_pixel_cnt < handler_reg_0x28.b.tx_output_pixel_num);
    platform_delay_us(20);

#if (TE_VALID == 1)
    if (use_TE == LCDC_TE_TYPE_HW_TE)
    {
        LCDC_TeCmd(DISABLE);
    }
#endif
    LCDC_Cmd(DISABLE);
    LCDC_ClearDmaFifo();
    LCDC_ClearTxPixelCnt();
    LCDC_AXIMUXMode(LCDC_FW_MODE);
    DBIC_Cmd(DISABLE);

    DBIC_FLUSH_FIFO_TypeDef dbic_reg_0x128 = {.d32 = DBIC->FLUSH_FIFO};
    dbic_reg_0x128.b.flush_dr_fifo = 1;
    DBIC->FLUSH_FIFO = dbic_reg_0x128.d32;
}

void rtk_lcd_hal_update_framebuffer(uint8_t *buf, uint32_t len)
{
    LCDC_DMA_InitTypeDef LCDC_DMA_InitStruct = {0};
    LCDC_DMA_StructInit(&LCDC_DMA_InitStruct);
    LCDC_DMA_InitStruct.LCDC_DMA_ChannelNum          = LCDC_DMA_CHANNEL_NUM;
    LCDC_DMA_InitStruct.LCDC_DMA_SourceInc           = LCDC_DMA_SourceInc_Inc;
    LCDC_DMA_InitStruct.LCDC_DMA_DestinationInc      = LCDC_DMA_DestinationInc_Fix;
    LCDC_DMA_InitStruct.LCDC_DMA_SourceDataSize      = LCDC_DMA_DataSize_Word;
    LCDC_DMA_InitStruct.LCDC_DMA_DestinationDataSize = LCDC_DMA_DataSize_Word;
    LCDC_DMA_InitStruct.LCDC_DMA_SourceMsize         = LCDC_DMA_Msize_8;
    LCDC_DMA_InitStruct.LCDC_DMA_DestinationMsize    = LCDC_DMA_Msize_8;
    LCDC_DMA_InitStruct.LCDC_DMA_SourceAddr          = (uint32_t)buf;
    LCDC_DMA_InitStruct.LCDC_DMA_Multi_Block_En     = 0;
    LCDC_DMA_Init(LCDC_DMA_CHANNEL_INDEX, &LCDC_DMA_InitStruct);

    LCDC_ClearDmaFifo();
    LCDC_ClearTxPixelCnt();

    LCDC_SwitchMode(LCDC_AUTO_MODE);
    LCDC_SwitchDirect(LCDC_TX_MODE);

    LCDC_SetTxPixelLen(len);

    LCDC_Cmd(ENABLE);
    LCDC_DMAChannelCmd(LCDC_DMA_CHANNEL_NUM, ENABLE);
    LCDC_DmaCmd(ENABLE);
#if (TE_VALID == 1)
    if (use_TE == LCDC_TE_TYPE_HW_TE)
    {
        LCDC_HANDLER_TEAR_CTR_TypeDef handler_reg_0x10 = {.d32 = LCDC_HANDLER->TEAR_CTR};
        handler_reg_0x10.b.bypass_t2w_delay = 0;
        handler_reg_0x10.b.t2w_delay = 0xfff;
        LCDC_HANDLER->TEAR_CTR = handler_reg_0x10.d32;
        LCDC_TeCmd(ENABLE);
        LCDC_TeEnableDMA(DISABLE);
    }
    else if (use_TE == LCDC_TE_TYPE_SW_TE)
    {
        lcd_sw_te_wait_and_start();
    }
    else
    {
        LCDC_AutoWriteCmd(ENABLE);
    }
#else
    LCDC_AutoWriteCmd(ENABLE);
#endif

    DBG_DIRECT("%s %d", __FUNCTION__, __LINE__);

    while ((LCDC_HANDLER->DMA_FIFO_CTRL & LCDC_DMA_ENABLE) != RESET)//wait dma finish
    {
        os_delay(1);
    }
    while (((LCDC_HANDLER->DMA_FIFO_OFFSET & LCDC_DMA_TX_FIFO_OFFSET) != RESET) &&
           (LCDC_HANDLER->TX_CNT == LCDC_HANDLER->TX_LEN));//wait lcd tx cnt finish
#if (TE_VALID == 1)
    LCDC_TeCmd(DISABLE);                            // disable Tear trigger auto_write_start
#endif

    DBG_DIRECT("%s %d", __FUNCTION__, __LINE__);
    LCDC_Cmd(DISABLE);
    LCDC_ClearDmaFifo();
    LCDC_ClearTxPixelCnt();
    LCDC_AXIMUXMode(LCDC_FW_MODE);
}

void rtk_lcd_hal_clear_screen(uint32_t ARGB_color)
{
    rtk_lcd_hal_set_window(0, 0, LCD_AUTO_360_360_WIDTH, LCD_AUTO_360_360_HEIGHT);
    uint8_t *RGB_transfer = (uint8_t *)&ARGB_color;
    uint32_t clear_buf[64] = {0};
#if INPUT_PIXEL_BYTES == 4
    uint32_t rgba8888 = RGB_transfer[3] << 24 | RGB_transfer[0] << 16 | RGB_transfer[1] << 8 |
                        RGB_transfer[2];
    for (int i = 0; i < 64; i++)
    {
        clear_buf[i] = rgba8888;
    }
#elif INPUT_PIXEL_BYTES == 3
    uint8_t *rgb888_buf = (uint8_t *)clear_buf;
    for (int i = 0; i < 64; i++)
    {
        rgb888_buf[i * 3] = RGB_transfer[0];
        rgb888_buf[i * 3 + 1] = RGB_transfer[1];
        rgb888_buf[i * 3 + 2] = RGB_transfer[2];
    }
#elif INPUT_PIXEL_BYTES == 2
    uint16_t color = 0;
    uint16_t *rgb565_buf = (uint16_t *)clear_buf;
    color = (((RGB_transfer[0] & 0xF8) << 8) | ((RGB_transfer[1] & 0xFC) << 3) | ((
            RGB_transfer[2] & 0xF8) >> 3));
    for (int i = 0; i < 64 * 2; i++)
    {
        rgb565_buf[i] = color;
    }
#endif
    LCDC_DMA_InitTypeDef LCDC_DMA_InitStruct = {0};
    LCDC_DMA_StructInit(&LCDC_DMA_InitStruct);
    LCDC_DMA_InitStruct.LCDC_DMA_ChannelNum          = LCDC_DMA_CHANNEL_NUM;
    LCDC_DMA_InitStruct.LCDC_DMA_SourceInc           = LCDC_DMA_SourceInc_Fix;
    LCDC_DMA_InitStruct.LCDC_DMA_DestinationInc      = LCDC_DMA_DestinationInc_Fix;
    LCDC_DMA_InitStruct.LCDC_DMA_SourceDataSize      = LCDC_DMA_DataSize_Word;
    LCDC_DMA_InitStruct.LCDC_DMA_DestinationDataSize = LCDC_DMA_DataSize_Word;
    LCDC_DMA_InitStruct.LCDC_DMA_SourceMsize         = LCDC_DMA_Msize_8;
    LCDC_DMA_InitStruct.LCDC_DMA_DestinationMsize    = LCDC_DMA_Msize_8;
    LCDC_DMA_InitStruct.LCDC_DMA_SourceAddr          = (uint32_t)clear_buf;
    LCDC_DMA_InitStruct.LCDC_DMA_Multi_Block_En     = 0;
    LCDC_DMA_Init(LCDC_DMA_CHANNEL_INDEX, &LCDC_DMA_InitStruct);

    LCDC_ClearDmaFifo();
    LCDC_ClearTxPixelCnt();

    LCDC_SwitchMode(LCDC_AUTO_MODE);
    LCDC_SwitchDirect(LCDC_TX_MODE);

    LCDC_SetTxPixelLen(rtk_lcd_hal_get_height() * rtk_lcd_hal_get_width());

    LCDC_Cmd(ENABLE);

    LCDC_DMAChannelCmd(LCDC_DMA_CHANNEL_NUM, ENABLE);
    LCDC_DmaCmd(ENABLE);

    LCDC_AutoWriteCmd(ENABLE);

    while ((LCDC_HANDLER->DMA_FIFO_CTRL & LCDC_DMA_ENABLE) != RESET);//wait dma finish


    LCDC_HANDLER_OPERATE_CTR_t handler_reg_0x14;
    do
    {
        handler_reg_0x14.d32 = LCDC_HANDLER->OPERATE_CTR;
    }
    while (handler_reg_0x14.b.auto_write_start != RESET);

    LCDC_Cmd(DISABLE);
    LCDC_ClearDmaFifo();
    LCDC_ClearTxPixelCnt();
    LCDC_AXIMUXMode(LCDC_FW_MODE);
}

void rtk_lcd_hal_init(void)
{
    DBG_DIRECT("%s %d", __FUNCTION__, __LINE__);
    LCDC_Clock_Sel(LCDC_BUS_CLK_200M);
    qspi_pad_config();

    Pad_Config(LCD_PIN_BL, PAD_SW_MODE, PAD_IS_PWRON, PAD_PULL_NONE, PAD_OUT_ENABLE, PAD_OUT_HIGH);
    Pad_Config(LCD_QSPI_RST, PAD_SW_MODE, PAD_IS_PWRON, PAD_PULL_NONE, PAD_OUT_ENABLE, PAD_OUT_HIGH);
    platform_delay_ms(100);
    Pad_Config(LCD_QSPI_RST, PAD_SW_MODE, PAD_IS_PWRON, PAD_PULL_NONE, PAD_OUT_ENABLE, PAD_OUT_LOW);
    platform_delay_ms(50);
    Pad_Config(LCD_QSPI_RST, PAD_SW_MODE, PAD_IS_PWRON, PAD_PULL_NONE, PAD_OUT_ENABLE, PAD_OUT_HIGH);
    platform_delay_ms(130);

    LCDC_InitTypeDef lcdc_init = {0};
    lcdc_init.LCDC_Interface = LCDC_IF_DBIC;
#if INPUT_PIXEL_BYTES == 4
    lcdc_init.LCDC_PixelInputFormat = LCDC_INPUT_ARGB8888;
#elif INPUT_PIXEL_BYTES == 3
    lcdc_init.LCDC_PixelInputFormat = LCDC_INPUT_RGB888;
#elif INPUT_PIXEL_BYTES == 2
    lcdc_init.LCDC_PixelInputFormat = LCDC_INPUT_RGB565;
#endif

#if OUTPUT_PIXEL_BYTES == 2
    lcdc_init.LCDC_PixelOutputFormat = LCDC_OUTPUT_RGB565;
#elif OUTPUT_PIXEL_BYTES == 3
    lcdc_init.LCDC_PixelOutputFormat = LCDC_OUTPUT_RGB888;
#endif


    lcdc_init.LCDC_PixelBitSwap = LCDC_SWAP_BYPASS;
#if TE_VALID
    lcdc_init.LCDC_TeEn = ENABLE;
    lcdc_init.LCDC_TePolarity = LCDC_TE_EDGE_FALLING;
    lcdc_init.LCDC_TeInputMux = LCDC_TE_LCD_INPUT;
#endif
    lcdc_init.LCDC_GroupSel = 1;
    lcdc_init.LCDC_DmaThreshold =
        64;    //only support threshold = 8 for DMA MSIZE = 8; the other threshold setting will be support later
    lcdc_init.LCDC_PhaseShift = 0x2; // set PHI delay
    LCDC_Init(&lcdc_init);

    LCDC_ClearINTPendingBit(LCDC_CLR_WAVEFORM_FINISH);//add

    LCDC_DBICCfgTypeDef dbic_init = {0};
    dbic_init.DBIC_SPEED_SEL         = 2;
    dbic_init.DBIC_TxThr             = 0;//0 or 4
    dbic_init.DBIC_RxThr             = 0;
    dbic_init.SCPOL                  = DBIC_SCPOL_LOW;
    dbic_init.SCPH                   = DBIC_SCPH_1Edge;
    DBIC_Init(&dbic_init);

    LCDC_SwitchMode(LCDC_MANUAL_MODE);
    LCDC_SwitchDirect(LCDC_TX_MODE);
    LCDC_Cmd(ENABLE);

    LCDC_AXIMUXMode(LCDC_FW_MODE);
    DBIC_SwitchMode(DBIC_USER_MODE);
    DBIC_SwitchDirect(DBIC_TMODE_TX);

    uint32_t lcd_id = rtk_lcd_hal_read_id();
    if (lcd_id == 0U)
    {
        printk("[LCD] read id failed\n");
        DBG_DIRECT("[LCD] read id failed");
    }
    else if (lcd_id == LCD_PANEL_ID_ST77916)
    {
        ST77916_INIT_CODE();
    }
    else if (lcd_id == LCD_PANEL_ID_GC9B71 ||
             lcd_id == LCD_PANEL_ID_GC9B71_COMPAT)
    {
        GC9B71_INIT_CODE();
    }
    else
    {
        GC9B71_INIT_CODE();
        printk("[LCD] no init sequence for id: %06X\n", lcd_id);
    }

    DBIC_IMR_TypeDef dbic_reg_0x2c = {.d32 = DBIC->IMR};
    dbic_reg_0x2c.b.dreim = 1;
    DBIC->IMR = dbic_reg_0x2c.d32;
    rtk_lcd_hal_clear_screen(0x000000FF);
    DBG_DIRECT("%s %d", __FUNCTION__, __LINE__);
}

uint32_t rtk_lcd_hal_get_width(void)
{
    return LCD_AUTO_360_360_WIDTH;
}

uint32_t rtk_lcd_hal_get_height(void)
{
    return LCD_AUTO_360_360_HEIGHT;
}

uint32_t rtk_lcd_hal_get_pixel_bits(void)
{
    return LCD_AUTO_360_360_PIXEL_BITS;
}

/*
 * The panel driver does not implement a dedicated power_on/off
 * sequence (only init + transfer). Provide weak stubs so the upper
 * blanking_on/off callers have symbols to link against. To add real
 * sleep support later (e.g. 0x10 sleep-in / 0x11 sleep-out + backlight
 * toggle), define same-named strong functions in this file and they
 * will automatically override these weak defaults.
 */
__attribute__((weak)) bool rtk_lcd_hal_power_on(void)  { return true; }
__attribute__((weak)) bool rtk_lcd_hal_power_off(void) { return true; }
