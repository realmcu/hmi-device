# SPDX-License-Identifier: Apache-2.0
if(NOT (CONFIG_SOC_SERIES_RTL87X3G OR CONFIG_SOC_SERIES_RTL8773G))
    message(FATAL_ERROR "board_touch.c sample wiring requires RTL8773G")
endif()
target_sources(${LIBRARY_NAME} PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/board_touch.c)
target_include_directories(${LIBRARY_NAME} PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
