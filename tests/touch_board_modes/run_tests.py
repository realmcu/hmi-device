#!/usr/bin/env python3
"""Host and source-graph checks for C board versus DTS touch selection."""
# SPDX-License-Identifier: Apache-2.0
import argparse
from pathlib import Path
import re
import shutil
import subprocess
import tempfile

HERE = Path(__file__).resolve().parent
DEVICE = HERE.parents[1]
TOUCH = DEVICE / 'input/touch'


def run(command, expected_success=True):
    result = subprocess.run([str(x) for x in command], check=False)
    assert (result.returncode == 0) == expected_success, (command, result.returncode)


def kconfig_modes(temp):
    import kconfiglib
    mock = temp / 'Kconfig'
    external = ('REALTEK_DISPLAY', 'REALTEK_HONEYGUI', 'GPIO', 'I2C',
                'GPIO_ENABLE_DISABLE_INTERRUPT', 'REALTEK_DISPLAY_ENABLE_LCDC',
                'SOC_SERIES_RTL87X3G', 'SOC_SERIES_RTL8773G', 'SOC_SERIES_RTL8773E',
                'SOC_SERIES_RTL87X3E', 'SOC_SERIES_RTL87X2G')
    mock.write_text('\n'.join(f'config {name}\n    bool "{name}"' for name in external)
                    + f'\nsource "{(DEVICE / "Kconfig").as_posix()}"\n', encoding='utf-8')
    def load(text):
        fragment = temp / 'mode.conf'
        fragment.write_text(text, encoding='utf-8')
        config = kconfiglib.Kconfig(str(mock), warn_to_stderr=False)
        config.load_config(str(fragment))
        return config
    c = load('CONFIG_SOC_SERIES_RTL87X3G=y\nCONFIG_REALTEK_TOUCH_BOARD_RTL8773G=y\n')
    assert c.syms['REALTEK_TOUCH_BOARD_RTL8773G'].str_value == 'y'
    for name in ('REALTEK_TOUCH', 'REALTEK_TOUCH_SDK', 'REALTEK_TOUCH_OSIF',
                 'REALTEK_TOUCH_SENSOR_CHSC6417', 'REALTEK_TOUCH_I2C_HAL_8773G',
                 'REALTEK_TOUCH_GPIO_HAL_8773G'):
        assert c.syms[name].str_value == 'y', name
    for chip in ('CHSC6417', 'CHSC6413', 'CST816D', 'CST820'):
        assert c.syms[f'REALTEK_TOUCH_DEVICE_{chip}_ZEPHYR'].visibility == 0, chip
    d = load('CONFIG_SOC_SERIES_RTL87X3G=y\nCONFIG_REALTEK_TOUCH_DEVICE_CHSC6417_ZEPHYR=y\n')
    assert d.syms['REALTEK_TOUCH_DEVICE_CHSC6417_ZEPHYR'].str_value == 'y'
    assert d.syms['REALTEK_TOUCH_BOARD_RTL8773G'].str_value == 'n'
    both = load('CONFIG_SOC_SERIES_RTL87X3G=y\nCONFIG_REALTEK_TOUCH_BOARD_RTL8773G=y\n'
                'CONFIG_REALTEK_TOUCH_DEVICE_CHSC6417_ZEPHYR=y\n')
    assert both.syms['REALTEK_TOUCH_BOARD_RTL8773G'].str_value == 'y'
    assert both.syms['REALTEK_TOUCH_DEVICE_CHSC6417_ZEPHYR'].str_value == 'n'
    print('PASS Kconfig C-board versus DTS-binding exclusivity and dependencies')


HARNESS = '''cmake_minimum_required(VERSION 3.20)
project(board_mode_graph C)
set(ZEPHYR_BASE "mock")
set(LIBRARY_NAME graph)
add_library(graph STATIC "${CMAKE_CURRENT_SOURCE_DIR}/dummy.c")
add_subdirectory("@TOUCH@" touch)
add_subdirectory("@DEVICE@/zephyr/touch" zephyr_touch)
get_target_property(sources graph SOURCES)
file(WRITE "${CMAKE_BINARY_DIR}/sources.txt" "${sources}")
'''


def graph_modes(temp, gcc):
    project = temp / 'graph'
    project.mkdir()
    (project / 'dummy.c').write_text('int board_mode_graph_dummy;\n', encoding='utf-8')
    (project / 'CMakeLists.txt').write_text(HARNESS.replace('@TOUCH@', TOUCH.as_posix()).replace('@DEVICE@', DEVICE.as_posix()), encoding='utf-8')
    base = {'CONFIG_SOC_SERIES_RTL87X3G':'y', 'CONFIG_REALTEK_TOUCH':'y',
            'CONFIG_REALTEK_TOUCH_OSIF':'y', 'CONFIG_REALTEK_TOUCH_SENSOR_CHSC6417':'y'}
    cases = {'c': {'CONFIG_REALTEK_TOUCH_BOARD_RTL8773G':'y', 'CONFIG_REALTEK_TOUCH_SDK':'y',
                   'CONFIG_REALTEK_TOUCH_I2C_HAL_8773G':'y'},
             'dts': {'CONFIG_REALTEK_TOUCH_DEVICE_CHSC6417_ZEPHYR':'y'}}
    for name, extra in cases.items():
        build = temp / f'graph-{name}'
        values = dict(base, **extra)
        run(['cmake','-S',project,'-B',build,'-G','Ninja',f'-DCMAKE_C_COMPILER={gcc}']
            + [f'-D{k}={v}' for k,v in values.items()])
        sources = (build / 'sources.txt').read_text(encoding='utf-8').replace('\\','/')
        assert ('/boards/rtl8773g/board_touch.c' in sources) == (name=='c'), sources
        assert ('/zephyr/touch/rtk_touch_zephyr.c' in sources) == (name=='dts'), sources
        assert '/sensor/chsc6417.c' in sources and '/ports/osif/rtk_touch_osif.c' in sources
        print('PASS CMake graph',name)
    bad = dict(base, **cases['c'], CONFIG_REALTEK_TOUCH_DEVICE_CHSC6417_ZEPHYR='y')
    run(['cmake','-S',project,'-B',temp/'graph-invalid','-G','Ninja',f'-DCMAKE_C_COMPILER={gcc}']
        + [f'-D{k}={v}' for k,v in bad.items()], expected_success=False)
    print('PASS CMake rejects simultaneous C-board and DTS selection (expected error above)')


def board_contract(temp, gcc):
    stub=temp/'board-sdk'
    stub.mkdir()
    (stub/'pin_def.h').write_text('#define ADC_0 0\n#define ADC_1 1\n#define ADC_2 2\n#define ADC_3 3\n',encoding='utf-8')
    for name in ('os_msg.h','os_task.h','os_sched.h','os_sync.h'):
        (stub/name).write_text('#include "fake_osif.h"\n',encoding='utf-8')
    exe=temp/'actual_board.exe'
    sources=[HERE/'board_test.c',TOUCH/'boards/rtl8773g/board_touch.c',
             TOUCH/'ports/sdk/rtk_touch_board_sdk.c',TOUCH/'core/rtk_touch_device.c',
             TOUCH/'core/rtk_touch.c',TOUCH/'core/rtk_touch_state.c',
             TOUCH/'ports/osif/rtk_touch_osif.c',TOUCH/'sensor/rtk_touch_sensor.c',
             TOUCH/'sensor/chsc6417.c']
    includes=[HERE,stub,TOUCH/'boards/rtl8773g',TOUCH/'core',TOUCH/'sensor',
              TOUCH/'ports/osif',TOUCH/'ports/sdk',TOUCH/'ports/sdk/i2c',TOUCH/'ports/sdk/gpio']
    command=[gcc,'-std=c11','-Wall','-Wextra','-Werror',
             '-DCONFIG_REALTEK_TOUCH_TASK_STACK_SIZE=2048','-DCONFIG_REALTEK_TOUCH_TASK_PRIORITY=1']
    for path in includes: command += ['-I',path]
    run(command+sources+['-o',exe]); run([exe])


def gpio_contract(temp, gcc):
    stub=temp/'gpio-sdk'
    stub.mkdir()
    for name in ('rtl876x_pinmux.h','rtl876x_gpio.h','rtl876x_rcc.h','hal_gpio.h',
                 'hal_gpio_int.h','os_sync.h','platform_utils.h'):
        (stub/name).write_text('#include "fake_gpio_sdk.h"\n',encoding='utf-8')
    exe=temp/'gpio_contract.exe'
    run([gcc,'-std=c11','-Wall','-Wextra','-Werror','-I',HERE,'-I',stub,
         '-I',TOUCH/'ports/sdk/gpio',HERE/'gpio_test.c',
         TOUCH/'ports/sdk/gpio/rtk_touch_gpio_8773g.c','-o',exe])
    run([exe])


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--gcc',default=shutil.which('gcc'))
    args=parser.parse_args()
    if not args.gcc: parser.error('Host GCC required')
    with tempfile.TemporaryDirectory(prefix='touch-board-modes-') as temporary:
        temp=Path(temporary)
        board_contract(temp,args.gcc)
        gpio_contract(temp,args.gcc)
        kconfig_modes(temp)
        graph_modes(temp,args.gcc)
    print('PASS board-mode configuration/source graphs; not firmware or physical pin validation')

if __name__=='__main__': main()
