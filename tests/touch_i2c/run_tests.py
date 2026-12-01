#!/usr/bin/env python3
"""Compile real RTL8773G I2C adapter against scripted fake SDK; not hardware."""
# SPDX-License-Identifier: Apache-2.0
import argparse
from pathlib import Path
import shutil
import subprocess
import tempfile

HERE = Path(__file__).resolve().parent
DEVICE = HERE.parents[1]
TOUCH = DEVICE / 'input/touch'
SOURCE = TOUCH / 'ports/sdk/i2c/rtk_touch_i2c_8773g.c'


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--gcc', default=shutil.which('gcc'))
    args = parser.parse_args()
    if not args.gcc:
        parser.error('host GCC required')
    if not SOURCE.is_file():
        parser.error('I2C adapter implementation is not yet available')
    with tempfile.TemporaryDirectory(prefix='touch-i2c-tests-') as tmp:
        temp = Path(tmp)
        for name in ('rtl876x_i2c.h', 'rtl876x_pinmux.h', 'rtl876x_rcc.h',
                     'platform_utils.h', 'os_sync.h', 'os_sched.h'):
            (temp / name).write_text('#include "fake_sdk.h"\n', encoding='utf-8')
        exe = temp / 'touch_i2c_test.exe'
        command = [args.gcc, '-std=c11', '-Wall', '-Wextra', '-Werror',
                   '-DCONFIG_REALTEK_TOUCH_I2C_TIMEOUT_MS=2',
                   '-I', str(temp), '-I', str(HERE),
                   '-I', str(TOUCH / 'core'), '-I', str(TOUCH / 'sensor'),
                   '-I', str(TOUCH / 'ports/osif'), '-I', str(TOUCH / 'ports/sdk'),
                   '-I', str(TOUCH / 'ports/sdk/i2c'),
                   str(HERE / 'test.c'), str(SOURCE), '-o', str(exe)]
        subprocess.run(command, check=True)
        cases = ['config', 'mutex-create', 'success-8', 'success-24', 'address-nack',
                 'data-nack', 'arbitration', 'abort', 'tx-stuck', 'rx-stuck',
                 'stop-stuck', 'bus-stuck', 'mutex-take', 'instance-1', 'instance-2',
                 '100khz', 'enable-stuck', 'disable-stuck', 'initial-bus-stuck',
                 'partial-error', 'one-byte', '64-byte', 'pin-conflict', 'pads-75-76']
        for case in cases:
            subprocess.run([str(exe), case], check=True)
    print('PASS RTL8773G I2C fake-SDK contract tests; NOT physical bus/RTOS certification')


if __name__ == '__main__':
    main()
