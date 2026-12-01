#!/usr/bin/env python3
"""Compile and execute OS-independent touch sensor/state regressions."""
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


def run(command):
    subprocess.run([str(x) for x in command], check=True)


def pure_sources():
    for directory in ('sensor', 'core'):
        for path in (TOUCH / directory).glob('*'):
            if path.suffix not in ('.c', '.h'):
                continue
            text = path.read_text(encoding='utf-8')
            assert not re.search(r'#\s*include\s*[<"]zephyr/', text), path
            assert not re.search(r'\bk_(?:timer|work|mutex|sem|uptime|sleep)\w*\s*\(', text), path
    print('PASS core/sensor do not include Zephyr or call kernel work/timer/time APIs')


def kconfig_tests(temp):
    import kconfiglib
    external = ('REALTEK_HONEYGUI', 'GPIO', 'I2C')
    root = temp/'Kconfig'
    root.write_text('\n'.join(f'config {name}\n    bool "{name}"' for name in external)
                    + f'\nsource "{(TOUCH/"Kconfig").as_posix()}"\n', encoding='utf-8')
    chips = ('CHSC6417', 'CHSC6413', 'CST816D', 'CST820')
    for chip in chips:
        fragment = temp/f'{chip}.conf'
        fragment.write_text(f'CONFIG_REALTEK_TOUCH_SENSOR_{chip}=y\n', encoding='utf-8')
        config = kconfiglib.Kconfig(str(root), warn_to_stderr=False)
        config.load_config(str(fragment))
        assert config.syms['REALTEK_TOUCH'].str_value == 'y'
        assert config.syms['REALTEK_TOUCH_OSIF'].str_value == 'n'
        assert config.syms['GPIO'].str_value == 'n' and config.syms['I2C'].str_value == 'n'
        fragment.write_text(f'CONFIG_REALTEK_TOUCH_DEVICE_{chip}_ZEPHYR=y\n', encoding='utf-8')
        config = kconfiglib.Kconfig(str(root), warn_to_stderr=False)
        config.load_config(str(fragment))
        for symbol in ('REALTEK_TOUCH', 'REALTEK_TOUCH_OSIF', f'REALTEK_TOUCH_SENSOR_{chip}', 'GPIO', 'I2C'):
            assert config.syms[symbol].str_value == 'y', (chip, symbol)
        assert sum(config.syms[f'REALTEK_TOUCH_DEVICE_{c}_ZEPHYR'].str_value == 'y' for c in chips) == 1
    print('PASS pure sensor selection without GPIO/I2C/OSIF and compatible Zephyr selection dependencies')


def sensor_build(temp, gcc):
    project = temp/'sensor-project'
    project.mkdir()
    (project/'CMakeLists.txt').write_text(
        'cmake_minimum_required(VERSION 3.20)\nproject(touch_sensor C)\n'
        'set(LIBRARY_NAME touch_sensor)\nadd_library(touch_sensor STATIC)\n'
        'set(CONFIG_REALTEK_TOUCH_OSIF OFF)\n'
        + '\n'.join(f'set(CONFIG_REALTEK_TOUCH_SENSOR_{chip} ON)' for chip in ('CHSC6417','CHSC6413','CST816D','CST820'))
        + f'\nadd_subdirectory("{TOUCH.as_posix()}" touch)\n'
        + 'get_target_property(sources touch_sensor SOURCES)\nfile(WRITE "${CMAKE_BINARY_DIR}/sources.txt" "${sources}")\n', encoding='utf-8')
    build = temp/'sensor-build'
    run(['cmake', '-S', project, '-B', build, '-G', 'Ninja', f'-DCMAKE_C_COMPILER={gcc}', '-DCMAKE_C_FLAGS=-Wall -Wextra -Werror'])
    sources = (build/'sources.txt').read_text(encoding='utf-8').replace('\\', '/')
    assert '/core/rtk_touch.c' in sources and '/sensor/chsc6417.c' in sources
    assert '/ports/' not in sources and '/zephyr/' not in sources
    assert '/core/rtk_touch_state.c' in sources
    run(['cmake', '--build', build])
    print('PASS pure sensor/core static library builds with no SDK/OSIF/Zephyr')


def wrapper_boundaries():
    wrapper = DEVICE/'zephyr/touch/rtk_touch_zephyr.c'
    assert wrapper.is_file()
    text = wrapper.read_text(encoding='utf-8')
    assert not re.search(r'\bk_(?:work|timer)\w*|K_TIMER_DEFINE', text)
    assert 'i2c_write_read_dt' in text and 'gpio_pin_set_dt' in text and 'data->notify(data->notify_ctx)' in text
    assert not (TOUCH/'controller/zephyr').exists() and not (TOUCH/'ports/zephyr').exists()
    early = text.split('static int touch_device_bind(', 1)[1].split('static rtk_touch_data_t touch_device_snapshot', 1)[0]
    for forbidden in ('rtk_touch_device_init(', 'rtk_touch_sensor_init(', 'rtk_touch_osif_start(',
                      'gpio_pin_configure_dt(', 'GPIO_INT_EDGE_FALLING'):
        assert forbidden not in early, ('passive device binding', forbidden)
    assert not re.search(r'\bos_delay\s*\(', text), 'reset callback uses busy delay'
    assert 'platform_delay_ms(ms)' in text and 'platform_delay_ms(settle_ms)' in text
    assert 'SYS_INIT(touch_bind_default, APPLICATION, 2)' in text
    auto = text.split('static int touch_bind_default(void)', 1)[1]
    assert 'rtk_touch_register_initializer' in auto and 'rtk_touch_device_init(' not in auto
    assert 'rtk_touch_osif_start(' not in text, 'common lifecycle owns OSIF startup'
    print('PASS passive Zephyr binding; only explicit application init starts board/sensor/runtime')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--gcc', default=shutil.which('gcc'))
    args = parser.parse_args()
    if not args.gcc:
        parser.error('host gcc required (or pass --gcc)')
    pure_sources()
    wrapper_boundaries()
    with tempfile.TemporaryDirectory(prefix='touch-sensor-tests-') as temporary:
        kconfig_tests(Path(temporary))
        sensor_build(Path(temporary), args.gcc)
        executable = Path(temporary) / 'sensor-state-test.exe'
        run([args.gcc, '-std=c11', '-Wall', '-Wextra', '-Werror', '-I', TOUCH/'sensor',
             '-I', TOUCH/'core', HERE/'sensor_state_test.c', TOUCH/'core/rtk_touch_state.c',
             TOUCH/'sensor/rtk_touch_sensor.c',
             *[TOUCH/f'sensor/{chip}.c' for chip in ('chsc6417','chsc6413','cst816d','cst820')],
             '-o', executable])
        run([executable])
        temp = Path(temporary)
        for header in ('os_msg.h', 'os_sched.h', 'os_sync.h', 'os_task.h'):
            (temp/header).write_text('#include "fake_osif.h"\n', encoding='utf-8')
        runtime = TOUCH/'ports/osif/rtk_touch_osif.c'
        if runtime.exists():
            text = runtime.read_text(encoding='utf-8')
            assert not re.search(r'#\s*include\s*[<"]zephyr/|\bk_(?:work|timer)\w*\s*\(', text)
            executable = temp/'runtime-test.exe'
            run([args.gcc, '-std=c11', '-Wall', '-Wextra', '-Werror', '-I', HERE,
                 '-I', temp, '-I', TOUCH/'sensor', '-I', TOUCH/'core', '-I', runtime.parent,
                 HERE/'runtime_test.c', runtime, TOUCH/'core/rtk_touch_state.c', '-o', executable])
            run([executable])
    print('PASS touch sensor/state/OSIF host tests; not hardware/SDK validation')


if __name__ == '__main__':
    main()
