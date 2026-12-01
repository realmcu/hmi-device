# RTL8773G touch SDK I2C host regression

Run from the workspace root:

```powershell
python tests/touch_i2c/run_tests.py
```

Requires host GCC (`--gcc` overrides). The real SDK I2C adapter is compiled and
linked under `-std=c11 -Wall -Wextra -Werror` with explicit fake SDK registers and
HAL callbacks. All generated headers/executables live in TemporaryDirectory.
Each test case runs in a fresh process because production instance ownership is
static and is not reset through test-only hooks.

## Actual coverage (24 passing cases)

- Instance 0/1/2, 100/400 kHz, 40 MHz source configuration and SDK Pad/Pinmux/RCC
  argument dispatch; repeated-start enable and masked controller interrupts.
- Invalid instance/address/frequency, absent/oversized/zero-length buffers, invalid
  or dedicated SPIC0 pins, duplicate SCL/SDA, same-config idempotence, changed
  frequency/pin rebinding rejection and cross-instance claimed-pad conflicts.
- SDK `IS_PIN_NUMBER` includes pins 75/76; they are deliberately accepted rather
  than inventing a reserved-pin restriction.
- Mutex creation failure/retry and mutex take failure with no hardware activity.
- Four TX/eight RX and one TX/24 RX wire sequences, one-byte RX, and full 64/64
  byte buffers: first read has RESTART, only final read has STOP, byte ordering
  and unchanged bytes outside output range.
- Address NACK -> ENXIO, data NACK/FIFO error -> EIO, arbitration loss -> EAGAIN.
- TX FIFO, RX FIFO, STOP, initial/final bus activity and enable/disable status
  stuck conditions -> ETIMEDOUT, bounded recovery/disable, clear and retry.
- Frozen OS clock still times out via the polling budget. Caller output remains
  unchanged on failures, including a failure after two bytes have been received;
  instance mutex is released on every completed acquired path.

The adapter polls volatile status/raw interrupt registers directly. The fake
`platform_delay_us(1)` advances scripted register state and observes the first
READ/RESTART raw command write; remaining HAL SendCmd calls are captured. No test
hooks were added to production code.

These scripts validate software ordering, not actual FIFO/electrical timing or RTOS
scheduling. Fake contracts cannot certify clocks, pad routing, actual
repeated-start waveforms, shared-owner arbitration, sensor behavior or native
FreeRTOS hardware support. A separate real-SDK compile/link smoke target is kept
outside this released module.
