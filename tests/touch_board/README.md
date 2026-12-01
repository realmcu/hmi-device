# Explicit touch board initialization host regressions

From the workspace root:

```powershell
python tests/touch_board/run_tests.py
```

Requires host GCC on PATH (`--gcc` overrides). All executables and fake SDK
include files are created in TemporaryDirectory, not production source folders.

## Coverage

- Common board descriptor initializes in disable -> prepare -> reset -> OSIF
  queue/task -> IRQ enable -> initialized order.
- Same configuration pointer initialization is idempotent; a different pointer
  cannot rebind an initialized or previously bound device.
- A synchronous IRQ callback during enable is gated: no queue wake until success;
  success sends one pending wake, failure sends none before startup rollback.
- Prepare/reset/IRQ/queue/task failures, stale failed queue handle, task-before-
  queue cleanup, retained handles on deletion failure and successful cleanup retry.
- Public `rtk_touch_init()` no-initializer/no-provider fallback, existing-provider
  compatibility, initializer failure retry, success-without-provider rejection,
  recursive initialization guard and provider ABI preservation.
- SDK C descriptors dispatch I2C instance/SCL/SDA/address/frequency, IRQ pin/edge,
  pull-up, reset and power polarity, optional absent rails, supply settle delays,
  reset timing, passive default binding and repeated explicit public initialization.
- Source checks ensure Zephyr device construction and automatic initializer
  registration do not initialize hardware/runtime, and GUI explicitly calls init
  before timeout lookup and HoneyGUI input registration.

## Limits

Fake OSIF task creation records but does not actually run the worker. IRQ delivery
is deliberately synchronous to reproduce the enable-time race deterministically.
These tests do not establish preemptive ISR quiescence, electrical pin mappings,
real SDK I2C calls, real RTOS stack sizes or physical touch behavior. GPIO callbacks
must satisfy the production board-ops disable/quiesce contract. Core/sensor/OSIF
runtime protocol tests remain in the separate touch_sensor suite. Real firmware
builds and hardware testing must be performed separately.
