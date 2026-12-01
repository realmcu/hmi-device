# Copyright (c) 2026 Realtek Semiconductor Corp.
# SPDX-License-Identifier: Apache-2.0

# Sensor protocol code is OS-independent and may be used without Zephyr.
target_sources(${LIBRARY_NAME} PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/rtk_touch_sensor.c)
target_include_directories(${LIBRARY_NAME} PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})

foreach(chip CHSC6417 CHSC6413 CST816D CST820)
    if(CONFIG_REALTEK_TOUCH_SENSOR_${chip})
        string(TOLOWER "${chip}" sensor_source)
        target_sources(${LIBRARY_NAME} PRIVATE
            ${CMAKE_CURRENT_SOURCE_DIR}/${sensor_source}.c)
    endif()
endforeach()
