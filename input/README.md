# Input Devices

Modern input Kconfig belongs to device. The current supported application scope
is dashboard and the HoneyGUI sample. Their public API is rtk_touch.h. Historical
touch selectors, chip-specific Zephyr headers and raw-data APIs remain owned by
display/legacy_touch for other, non-migrated applications. Key configuration and
the realtek_device_driver_library target are unchanged.

```text
input/touch/
├── core/             # public registration API and pure gesture state
├── sensor/           # CHSC6417, CHSC6413, CST816D, CST820 external-IC protocols
└── ports/
    ├── osif/        # shared os_* task, message queue, time and synchronization
    └── sdk/         # portable C board/pin descriptor + actual SDK callbacks

zephyr/touch/         # Zephyr device/DT, I2C/GPIO and default-provider binding
```

The meaning of layers matches display: touch `sensor/` is the external device
layer, analogous to LCD `panel/`. It is not a SoC controller. I2C/GPIO controller
register drivers remain in the SDK/HAL, not duplicated in device/touch.

## Protocol and OS boundaries

- `core/rtk_touch.h` preserves the public data structure, registration API,
  default-provider getter, data getter and timeout getter. No registered provider
  returns released/zero data and zero timeout.
- `core/rtk_touch_state.*` maintains start/current coordinates, timestamps, packet
  count and inactivity release using caller-supplied time. It contains no OS calls.
- `sensor/` has no Zephyr or OSIF dependency. Wire transactions, packet parsing,
  chip reset timings and optional diagnostic probing use context-bearing bus,
  reset and delay callbacks. Board power rails and GPIO polarity are not sensor
  protocol. All reads parse local bytes before publishing a sample.
- `ports/osif/` uses existing `os_task_*`, `os_msg_*`, `os_sys_time_get()` and
  `os_lock()/os_unlock()`. There is no k_work, k_timer, Zephyr header or duplicated
  RTOS implementation. A length-one message queue coalesces IRQ notifications;
  the worker reads the sensor and waits with a timeout for gesture release.
- `core/rtk_touch_device.*` unifies a sensor + bus + timeout/task settings + board
  prepare/IRQ callbacks. It disables IRQ, prepares the board, resets the sensor,
  starts OSIF and enables IRQ last. Same-descriptor initialization is idempotent.
  Notifications during IRQ enable are gated until startup succeeds, so failed
  startup can quiesce IRQ and safely roll back without an in-flight I2C read.
- Module-level `zephyr/touch/` only assembles DT/device descriptors and registers
  the application-time initializer. It no longer resets sensors or starts OSIF
  automatically. `rtk_touch_init()` uses the descriptor for `touch_device` and
  registers its provider only after common device startup succeeds. Legacy chip
  headers and get_raw_touch_data are not exported by device; other applications
  retain those interfaces in display.
- `ports/sdk/` provides a C board descriptor with I2C instance/SCL/SDA/address/
  frequency, IRQ/reset/optional supply pins, polarity, sensor and timing/task
  settings. SDK callbacks implement actual bus/GPIO access. It feeds the same
  common lifecycle as the Zephyr DT adapter; setup/default binding are passive.

## State and timing semantics

Valid packets retain start coordinates until inactivity expires. Explicit release
packets set is_press=false but do not reset the packet count/start immediately,
matching previous behavior. CHSC6413 invalid hand-state packets keep coordinates
while reporting release. Packet count saturates at UINT16_MAX instead of wrapping.

Failed I2C/no-data reads do not publish partial data, increment count or extend
release time. This intentionally fixes the old work handler's ignored-read-error
behavior. A complete snapshot is protected by OSIF locking; it does not require
the GUI to happen to hold its own lock.

Deadlines use the full OSIF uint64_t millisecond value, while public timestamps
remain uint32_t. A backwards time jump expires the prior gesture conservatively:
the current Zephyr OSIF derives time from 32-bit source ticks, so a tick rollover
must not be mistaken for an ordinary 32-bit millisecond wrap. Timeout precision
is limited by the OS tick rate and scheduling; 1 ms precision is not promised.

## Configuration

Core-only fallback/custom provider:

```conf
CONFIG_REALTEK_TOUCH=y
CONFIG_REALTEK_DISPLAY=n
```

An OS-independent sensor protocol without Zephyr or OSIF:

```conf
CONFIG_REALTEK_TOUCH_SENSOR_CST820=y
```

A complete Zephyr binding (requires the corresponding enabled `touch_device`):

```conf
CONFIG_REALTEK_TOUCH_DEVICE_CHSC6417_ZEPHYR=y
CONFIG_REALTEK_DISPLAY=n
```

This selects the modern sensor, core, OSIF runtime, I2C and GPIO. Use compatible
realtek,device-touch-chsc6417 (or the matching modern IC name) in its DT node.
These distinct names avoid collision with display's old chipsemi/hynitron
bindings and REALTEK_TOUCH_<chip>_ZEPHYR selectors. Only the two supported projects
are migrated. Their pin assignments/frequency/address remain unchanged; dashboard
keeps touch disabled because its Power key shares the original I2C pad.
The optional modern choice and CMake reject multiple Zephyr bindings. Pure sensor
selections can coexist for custom integrations.
SDK C-board adapter:

```conf
CONFIG_REALTEK_TOUCH_SDK=y
CONFIG_REALTEK_TOUCH_SENSOR_CHSC6417=y
```

Populate `T_RTK_TOUCH_BOARD_SDK` and actual HAL callbacks, call
`rtk_touch_board_sdk_setup()` then `rtk_touch_board_sdk_bind_default()`, and invoke
`rtk_touch_init()` after scheduler/platform readiness. See `ports/sdk/README.md`.
The SDK adapter, the real 8773G I2C backend and the 8773G GPIO/IRQ backend are
implemented. A concrete board file with actual pins is
`boards/rtl8773g/board_touch.c`; it registers itself passively and still requires
`rtk_touch_init()`.

## Choosing the wiring source: DTS or board_touch.c

Both modes use the same public `rtk_touch_init()`; they differ only in where pin,
instance and frequency come from. They are mutually exclusive.

| | DTS mode (default) | C board mode |
|---|---|---|
| Selector | `CONFIG_REALTEK_TOUCH_DEVICE_<chip>_ZEPHYR` | `CONFIG_REALTEK_TOUCH_BOARD_RTL8773G` |
| Wiring source | device tree overlay | `boards/rtl8773g/board_touch.c` |
| I2C/GPIO owner | Zephyr drivers | SDK HAL (I2C + GPIO backends) |
| IRQ delivery | Zephyr GPIO driver | Zephyr callback bridge, or SDK router off-Zephyr |

Zephyr HoneyGUI build switch (the helper also disables the DT touch node and
`i2c1` so the SDK I2C backend is the only bus owner):

```powershell
# default DTS wiring
west build -b rtl87x3g_sample realtek-app/samples/honeygui -d build_dts

# concrete C board_touch.c wiring
west build -b rtl87x3g_sample realtek-app/samples/honeygui -d build_c `
  -- -DHONEYGUI_TOUCH_MODE=BOARD_C
```

For a non-Zephyr (FreeRTOS/SDK) application there is no overlay at all: call
`board_touch_bind_default()` during board setup, then `rtk_touch_init()` after the
OSIF/scheduler is ready. Enable `CONFIG_REALTEK_TOUCH_BOARD_RTL8773G`, which selects
the SDK adapter, the I2C HAL, the GPIO HAL and the CHSC6417 sensor.

Guard rails: Kconfig hides the DTS sensor choice while the board option is set,
CMake fails if both are selected, and the board overlay disables the duplicated DT
owner. Dashboard must not enable this board because its Power key occupies `ADC_0`.


The runtime defaults to a 2048-byte task stack and SDK OSIF priority 1 (higher
numbers mean higher priority), configurable with `REALTEK_TOUCH_TASK_STACK_SIZE`
and `REALTEK_TOUCH_TASK_PRIORITY`. This is not the device initialization priority.
Zephyr device binding uses `REALTEK_INPUT_INIT_PRIORITY` (default 60), after
I2C/GPIO, but only validates dependencies and assembles the descriptor. APPLICATION
priority 2 registers the initializer without touching hardware or creating tasks.
HoneyGUI calls `rtk_touch_init()` from `gui_port_indev_init()` after
`app_system_lower_init()` and LCD initialization. The common device lifecycle then
prepares pins/power, performs reset with busy delays, starts OSIF, enables IRQ and
registers the default provider. Repeated calls with the same descriptor are no-ops.
This avoids scheduling vendor idle/PM during early boot. Other SDK applications
must likewise call init only after scheduler/platform/OSIF readiness.

Legacy touch copies retained in device/legacy are historical data, not selected
by modern device CMake. The active legacy touch build lives in display/legacy_touch
and supplies the original interfaces for non-migrated applications. Legacy key
sources remain device-owned. Modern integrations must register the device module;
legacy touch consumers can continue using display without the modern touch API.

## Validation

From this module's root directory (self-contained host tests):

```powershell
python tests/touch_sensor/run_tests.py
python tests/touch_board/run_tests.py
python tests/touch_board_modes/run_tests.py
python tests/touch_i2c/run_tests.py
python tests/run_input_tests.py
```

These require only a host C toolchain, CMake, Ninja and `kconfiglib`. They do not
build real Zephyr firmware or touch hardware; readiness, reset/power, IRQ delivery,
coordinates and release timing still require a board test. See
[tests/README.md](../tests/README.md) for coverage and limits.
