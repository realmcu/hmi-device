# Unified touch board description and explicit initialization

The common lifecycle combines a sensor, transport/reset/delay callbacks, timeout,
task settings and board prepare/IRQ operations in `rtk_touch_device_config_t`.
It is shared by the Zephyr DT adapter and SDK C-board adapter. No pin data lives
in a sensor protocol implementation.

## Modern Zephyr device path (dashboard / HoneyGUI sample)

Modern bindings use CONFIG_REALTEK_TOUCH_DEVICE_<chip>_ZEPHYR and compatible
realtek,device-touch-<chip>. Historical display drivers keep their original
CONFIG_REALTEK_TOUCH_<chip>_ZEPHYR and chipsemi/hynitron compatibles. The scopes are
separate. Dashboard keeps its touch hardware disabled and uses public fallback.

```text
Zephyr POST_KERNEL (default priority 60)
 → touch_device_bind(dev)
   → validate I2C/GPIO dependencies
   → assemble stable sensor/bus/board descriptor only
Zephyr APPLICATION priority 2
 → touch_bind_default()
   → rtk_touch_register_initializer(touch_default_initialize, dev)
   → no reset, power changes, queue/task or IRQ enable
main()
 → app_system_lower_init()
 → gui_server_init()
   → gui_port_dc_init()                  # existing LCD lifecycle
   → gui_port_indev_init()
     → rtk_touch_init()
       → touch_default_initialize(dev)
       → rtk_touch_device_init(device, descriptor)
         → disable/quiesce IRQ
         → board.prepare()
           → prepare bus/pins and optional rails (5/10 ms)
           → reset output configuration
         → rtk_touch_sensor_init()
           → reset high/low/high + descriptor delays
           → optional nonfatal CST820 chip-ID probe
         → rtk_touch_osif_start()
           → state initialization, os_msg_queue_create, os_task_create
         → attach/enable IRQ last (notifications gated until success)
         → mark device initialized; forward any pending initialization IRQ
       → rtk_touch_register(default_provider) only on success
     → read timeout, register HoneyGUI input callbacks
```

Same-descriptor successful init is idempotent. Failed startup is retryable with
that descriptor; unsupported descriptor replacement is rejected. IRQ must be
quiesced before rollback resources are released. A callback during IRQ enable is
recorded but cannot wake a worker into I2C before initialization succeeds.

Zephyr keeps the existing device-tree pinctrl, I2C address, IRQ/reset GPIOs,
optional supply GPIOs and timeout. Reset uses platform busy delay, preserving the
boot fix; automatic boot registration never invokes scheduling-dependent startup.

## FreeRTOS / SDK C configuration

Enable the sensor, REALTEK_TOUCH_SDK and an SDK providing existing os_* interfaces.
Populate `T_RTK_TOUCH_BOARD_SDK` with sensor, I2C instance/SCL/SDA/7-bit address/
frequency, IRQ/reset/optional power pins, polarity, timeout and stack/priority.
Provide `T_RTK_TOUCH_SDK_OPS` for actual HAL bus/GPIO/IRQ/delay calls.

```text
SDK/application static descriptor
 → rtk_touch_board_sdk_setup(adapter, board, ops)      # no hardware
 → rtk_touch_board_sdk_bind_default(adapter)          # no hardware
scheduler/platform/OSIF ready, application task
 → rtk_touch_init()
   → SDK default initializer
   → rtk_touch_board_sdk_init()
   → same rtk_touch_device_init lifecycle as Zephyr
   → default provider registration
```

The adapter copies board/ops, but its callback context and device must outlive
all tasks. IRQ-disable HAL callbacks must work before GPIO prepare and guarantee
quiescence. Reset logical levels and power assertions are translated through the
configured active-low flags. SDK operations are physical levels, not DT objects.
No fabricated board pins or chip-specific FreeRTOS HAL implementation is supplied.

## Runtime data path

GPIO IRQ -> board callback -> generic device notification gate ->
rtk_touch_osif_notify -> os_msg_send(wait=0) -> worker os_msg_recv -> sensor.read ->
bus.write_read -> local packet parsing -> short os_lock state commit.
Inactivity uses OSIF time and bounded message waits; failed reads do not extend it.

HoneyGUI -> rtk_touch_get_data -> registered provider -> common device snapshot ->
OSIF snapshot. No old get_raw_touch_data(dev) interface is exported by device;
legacy applications retain it in display.
Without a provider, public data/timeout remain released/zero. rtk_touch_init returns
-ENODEV when no device is configured; GUI can continue with no-touch fallback.

Initialization callback and lifecycle operations are application-serialized and
not ISR-safe. Board/bus callbacks must not recursively invoke device init.
No arbitrary running deinit is provided because aborting a task holding an I2C
mutex is not safe cancellation. Startup rollback uses gated notifications to
ensure no transaction was started before successful enable.
