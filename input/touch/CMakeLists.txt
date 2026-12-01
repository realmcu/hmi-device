# Copyright (c) 2026, Realtek Semiconductor Corporation. All rights reserved.
#
# SPDX-License-Identifier: Apache-2.0

if(NOT ZEPHYR_BASE AND (CONFIG_REALTEK_TOUCH_DEVICE_CHSC6417_ZEPHYR OR
   CONFIG_REALTEK_TOUCH_DEVICE_CHSC6413_ZEPHYR OR CONFIG_REALTEK_TOUCH_DEVICE_CST816D_ZEPHYR OR
   CONFIG_REALTEK_TOUCH_DEVICE_CST820_ZEPHYR))
    message(FATAL_ERROR "Realtek _ZEPHYR touch controllers require a Zephyr build")
endif()

if(CONFIG_REALTEK_TOUCH_BOARD_RTL8773G AND
   (CONFIG_REALTEK_TOUCH_DEVICE_CHSC6417_ZEPHYR OR CONFIG_REALTEK_TOUCH_DEVICE_CHSC6413_ZEPHYR OR
    CONFIG_REALTEK_TOUCH_DEVICE_CST816D_ZEPHYR OR CONFIG_REALTEK_TOUCH_DEVICE_CST820_ZEPHYR))
    message(FATAL_ERROR "Select DTS touch or C board_touch.c, not both")
endif()

add_subdirectory(core)

add_subdirectory(sensor)

if(CONFIG_REALTEK_TOUCH_OSIF)
    target_sources(${LIBRARY_NAME} PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/core/rtk_touch_device.c)
    add_subdirectory(ports/osif)
endif()
if(CONFIG_REALTEK_TOUCH_SDK)
    add_subdirectory(ports/sdk)
endif()
if(CONFIG_REALTEK_TOUCH_BOARD_RTL8773G)
    add_subdirectory(boards/rtl8773g)
endif()
