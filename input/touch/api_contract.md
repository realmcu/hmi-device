# Public touch contract (dashboard and HoneyGUI sample)

Scope: the modern device touch API is used by dashboard and the HoneyGUI sample.
Other legacy examples/applications retain their display-module touch API. The
modern Zephyr binding uses distinct configuration/compatible names so both paths
can coexist without selecting duplicate devices or symbols.

## Public application API

- Include rtk_touch.h only; no chip-specific Zephyr headers, TOUCH_DATA aliases,
  or get_raw_touch_data(device) in either target application.
- rtk_touch_init() is application-serialized and invoked from a thread after
  platform/OSIF/scheduler/idle services are ready, never from an ISR or early boot.
- 0 means a default provider with a valid get_data callback is available.
- -ENODEV means no modern device/initializer is configured, or an initializer
  returned success without a usable provider. This is expected on dashboard when
  its touch panel remains intentionally disabled.
- -EBUSY means recursive initialization; other negative returns are setup errors.
- Failed initialization may be retried with the same persistent board descriptor.
  Already successful same-descriptor init must not repeat reset/queue/task/IRQ setup.
- rtk_touch_get_data() returns released/zero data without a registered provider.
  rtk_touch_get_timeout_ms() returns zero without a provider. GUI may use its 30ms
  fallback timeout and continue booting; absence of touch must not block the UI.
- Device/DT ready indicates dependency/descriptor readiness, not completed sensor
  reset or active OSIF sampling. Applications do not infer runtime readiness from
  Zephyr device_is_ready.

## Default device vs explicit instances

The registered initializer starts only the configured default modern device and
publishes its provider on success. Board integrations must keep descriptor and
context alive. Other instances use explicit rtk_touch_device_init/get_data with
persistent configuration; public default getters do not iterate all devices.
A live device is not rebound to another descriptor or arbitrarily aborted during
an I2C transaction. Board callbacks must not recursively invoke initialization.

## Hardware and OS boundaries

Sensor protocol is OS-independent, board data owns wiring, runtime uses SDK os_*
interfaces, and Zephyr/SDK adapters provide I2C/GPIO operations. Reset remains a
busy delay; automatic boot registration performs no reset/task creation/IRQ enable.
Applications choose actual startup time. IRQ-enable notifications are gated until
successful initialization, permitting safe startup rollback before bus sampling.
