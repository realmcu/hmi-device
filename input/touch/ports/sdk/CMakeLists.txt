# Copyright (c) 2026 Realtek Semiconductor Corp.
# SPDX-License-Identifier: Apache-2.0

target_sources(${LIBRARY_NAME} PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/rtk_touch_board_sdk.c)
target_include_directories(${LIBRARY_NAME} PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})

if(CONFIG_REALTEK_TOUCH_I2C_HAL_8773G)
    if(NOT (CONFIG_SOC_SERIES_RTL87X3G OR CONFIG_SOC_SERIES_RTL8773G))
        message(FATAL_ERROR "The SDK touch I2C HAL requires RTL8773G")
    endif()
    add_subdirectory(i2c)
endif()
if(CONFIG_REALTEK_TOUCH_GPIO_HAL_8773G)
    if(NOT (CONFIG_SOC_SERIES_RTL87X3G OR CONFIG_SOC_SERIES_RTL8773G))
        message(FATAL_ERROR "The SDK touch GPIO HAL requires RTL8773G")
    endif()
    add_subdirectory(gpio)
endif()
