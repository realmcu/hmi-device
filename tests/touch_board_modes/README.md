# Touch DTS versus C board-mode regressions

Run from the workspace root:

```powershell
python tests/touch_board_modes/run_tests.py
```

Requires Python with kconfiglib, host GCC, CMake and Ninja on PATH. Generated fake
SDK headers, executables and mock build graphs are placed in TemporaryDirectory.
Only this test directory is edited; no production board or pin configuration is
changed by running the tests.

## Coverage

- Compile and execute the actual `input/touch/boards/rtl8773g/board_touch.c` in its
  SDK/non-Zephyr branch with fake HAL calls. Assert public CHSC6417 board wiring:
  I2C1, SCL ADC_0=0, SDA ADC_1=1, IRQ ADC_2=2, reset ADC_3=3, address0x2e,
  400kHz, absent supply pins, false active-low flags, explicitly falling IRQ,
  30ms timeout, task stack2048 and OSIF priority1.
- Passive board binding does not call HAL or allocate tasks/queues. Public
  rtk_touch_init prepares I2C/GPIO, resets high/low/high for10/10/50ms, creates
  OSIF resources, then enables IRQ. Repeated init does not repeat hardware setup.
- GPIO helper real C implementation compiled against explicit fake SDK contracts:
  valid/invalid pins, software Pad output levels, per-pin ISR routing, refusal
  to steal a foreign callback or another owner, falling/rising selection,
  pending acknowledgement and notification gating after disable. No grouped
  ISR replacement functions exist in the fake contract.
- Kconfig C-board selection activates SDK/I2C/GPIO/sensor/runtime dependencies,
  hides DTS sensor choice, and suppresses attempted simultaneous DTS selection.
- Mock CMake source graphs select board_touch.c only in C mode, Zephyr touch
  wrapper only in DTS mode, and reject explicit simultaneous mode selection.
- Execute the application's touch_mode.cmake in both modes. BOARD_C generates a
  config without stale DTS-choice enables, appends the C-board selection, and
  loads the overlay disabling only touch_device/I2C1 (not the shared GPIO/key
  controller). Invalid mode values fail clearly. DTS remains the unchanged default.

## Limits

Host tests stub real electrical I2C/GPIO effects and capture OSIF task creation
without scheduling a real worker. They are not FreeRTOS firmware, physical pin,
ISR concurrency or boot validation. The Zephyr-specific C-board GPIO bridge is
validated by real SDK firmware builds separately, not by this non-Zephyr host
executable. Additional on-device boot, keys, IRQ, coordinates and release timeout
checks remain necessary.
