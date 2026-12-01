# Copyright (c) 2026 Realtek Semiconductor Corp.
# SPDX-License-Identifier: Apache-2.0

set(touch_selected_count 0)
foreach(chip CHSC6417 CHSC6413 CST816D CST820)
    if(CONFIG_REALTEK_TOUCH_DEVICE_${chip}_ZEPHYR)
        math(EXPR touch_selected_count "${touch_selected_count} + 1")
    endif()
endforeach()
if(touch_selected_count GREATER 1)
    message(FATAL_ERROR "Select only one Realtek Zephyr touch sensor")
endif()
if(touch_selected_count EQUAL 1)
    target_sources(${LIBRARY_NAME} PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/rtk_touch_zephyr.c)
endif()
