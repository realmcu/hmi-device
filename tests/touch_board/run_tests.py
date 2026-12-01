#!/usr/bin/env python3
"""Host fake-OSIF tests of board descriptor startup and explicit initialization."""
# SPDX-License-Identifier: Apache-2.0
import argparse
from pathlib import Path
import shutil
import subprocess
import tempfile

HERE=Path(__file__).resolve().parent
DEVICE=HERE.parents[1]
TOUCH=DEVICE/'input/touch'

def run(cmd):
    subprocess.run([str(c) for c in cmd],check=True)

def source_boundaries():
    wrapper=(DEVICE/'zephyr/touch/rtk_touch_zephyr.c').read_text(encoding='utf-8')
    passive=wrapper.split('static int touch_device_bind(',1)[1].split('static rtk_touch_data_t touch_device_snapshot',1)[0]
    for forbidden in ('rtk_touch_sensor_init(', 'rtk_touch_osif_start(', 'rtk_touch_device_init(',
                      'touch_power_on(', 'gpio_pin_configure_dt(', 'GPIO_INT_EDGE_FALLING'):
        assert forbidden not in passive, forbidden
    registration=wrapper.split('static int touch_bind_default(',1)[1]
    assert 'rtk_touch_register_initializer(' in registration and 'rtk_touch_device_init(' not in registration
    for relative in ('core/rtk_touch_device.c','ports/sdk/rtk_touch_board_sdk.c'):
        assert '<zephyr/' not in (TOUCH/relative).read_text(encoding='utf-8')
    print('PASS passive Zephyr registration and OS-independent board lifecycle')

def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--gcc',default=shutil.which('gcc'))
    args=parser.parse_args()
    if not args.gcc: parser.error('host GCC is required')
    source_boundaries()
    with tempfile.TemporaryDirectory(prefix='touch-board-tests-') as temporary:
        temp=Path(temporary)
        for name in ('os_msg.h','os_task.h','os_sched.h','os_sync.h'):
            (temp/name).write_text('#include "fake_osif.h"\n',encoding='utf-8')
        common=[args.gcc,'-std=c11','-Wall','-Wextra','-Werror','-I',HERE,'-I',temp,
                '-I',TOUCH/'core','-I',TOUCH/'sensor','-I',TOUCH/'ports/osif']
        source=[HERE/'board_test.c',TOUCH/'core/rtk_touch_device.c',TOUCH/'core/rtk_touch_state.c',
                TOUCH/'ports/osif/rtk_touch_osif.c',TOUCH/'sensor/rtk_touch_sensor.c']
        exe=temp/'board_test.exe'
        run(common+source+['-o',exe]);run([exe])
        exe=temp/'sdk_test.exe'
        run(common+['-I',TOUCH/'ports/sdk',HERE/'sdk_test.c',TOUCH/'ports/sdk/rtk_touch_board_sdk.c',
                    TOUCH/'core/rtk_touch_device.c',TOUCH/'core/rtk_touch_state.c',TOUCH/'core/rtk_touch.c',
                    TOUCH/'ports/osif/rtk_touch_osif.c',TOUCH/'sensor/rtk_touch_sensor.c','-o',exe]);run([exe])
    print('PASS touch board host regressions; NOT real SDK or physical hardware validation')

if __name__=='__main__': main()
