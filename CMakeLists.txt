# Copyright (c) 2026, Realtek Semiconductor Corporation
# SPDX-License-Identifier: Apache-2.0

cmake_minimum_required(VERSION 3.10)

add_subdirectory(zephyr)

if(CONFIG_REALTEK_LCD_AUTO_360_360_QSPI)
    target_sources(${LIBRARY_NAME} PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/lcd/lcd_auto_detect_360_360_qspi.c)
    target_include_directories(${LIBRARY_NAME} PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/lcd)
endif()
