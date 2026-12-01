# Device module host tests

These tests are **self-contained**: they compile and run against this module plus a
host C toolchain, CMake, Ninja and Python `kconfiglib`. They do not require a full
west workspace, a Zephyr build, a board, a product application or the display
module, and they never touch hardware.

```powershell
python tests/touch_sensor/run_tests.py
python tests/touch_board/run_tests.py
python tests/touch_board_modes/run_tests.py
python tests/touch_i2c/run_tests.py
python tests/run_input_tests.py
```

Run from the module root (paths resolve from each script's own location, so any
working directory works). Use `--gcc <path>` where a script accepts it if the
compiler is not on `PATH`. Every executable, fake SDK header and CMake build lives
in a temporary directory and is removed on exit.

## Coverage

| Suite | Verifies |
|---|---|
| `touch_sensor` | Four external-IC wire formats and coordinate/press decoding; pure state machine (start/move/release/deadline/saturation); OSIF worker, queue coalescing, read-error semantics |
| `touch_board` | Generic `rtk_touch_device_init` ordering, idempotence, rollback; SDK C-board adapter (setup, pins, polarity, rails, passive default binding) |
| `touch_board_modes` | Concrete `boards/rtl8773g/board_touch.c` values; SDK GPIO/IRQ helper; Kconfig and CMake exclusion between DTS and C-board wiring |
| `touch_i2c` | 8773G I2C HAL: configuration, repeated START/STOP, NACK, arbitration, FIFO/bus stalls, bounded timeouts, retry cleanup |
| `run_input_tests` | Core API unit test; Kconfig isolation; CMake source graphs (touch-only, display-only, mixed, key); rejection of invalid configurations |

## Limits

Fake OSIF and fake SDK layers prove call sequences and error handling, not real
interrupt timing, electrical behaviour, stack sizing or bus waveforms. Physical
reset, coordinates and release timing must be validated on hardware. Board
descriptors and pin assignments in this repository are integration data; confirm
them against the actual schematic before use.
