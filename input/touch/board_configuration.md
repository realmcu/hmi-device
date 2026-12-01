# Board configuration: DT and SDK C descriptors

The external IC is selected by rtk_touch_sensor_t, analogous to LCD panel data.
Wiring belongs to the board, not the sensor protocol. Both adapters produce
rtk_touch_device_config_t and share rtk_touch_device_init().

| Setting | Zephyr DT | SDK C descriptor |
|---|---|---|
| Sensor | compatible + CONFIG_REALTEK_TOUCH_<chip>_ZEPHYR | board.sensor |
| I2C instance | parent i2c node | board.i2c.instance |
| SCL/SDA pads | parent pinctrl | board.i2c.scl_pin / sda_pin |
| Device address | reg | board.i2c.address (unshifted 7-bit) |
| Bus frequency | clock-frequency | board.i2c.frequency_hz |
| IRQ/reset | irq-gpios / rst-gpios | irq_pin / reset_pin and polarity flags |
| Supply enable | pwr-en-gpios / pwr-gpios | power_enable_pin / power_pin |
| No supply pin | omitted property | RTK_TOUCH_PIN_NONE (not zero) |
| Release timeout | gesture-release-timeout-ms | timeout_ms |
| Task stack/priority | Kconfig | stack_size / priority |

Zephyr config preserves existing gpio_dt logical-level semantics. The SDK adapter
uses physical GPIO operations and translates logical reset/power levels according
to active_low flags. IRQ edge and pull must match the verified board/sensor wiring.
GPIO identifiers are SDK native; do not assume DT pin indices equal physical Pad
constants. See ports/sdk/example_board.h for a macro-driven template that does not
invent pin assignments.

Common lifecycle:
1. Passive configuration/initializer registration (no hardware).
2. Application invokes rtk_touch_init after OSIF/scheduler/platform readiness.
3. Disable and quiesce IRQ; board prepare configures bus, input, supplies/reset.
4. Sensor reset through callbacks; create OSIF queue and task.
5. Attach/enable IRQ; gated notifications are published only after success.
6. Register the default data provider. Repeated same-descriptor init is a no-op.

Default init owns only the default device. Additional instances can explicitly
call rtk_touch_device_init with their own persistent descriptor and device. A
failed default initializer leaves public reads at the released/zero fallback.
No automatic remapping of pins or initialization of other sensors is implied.

FreeRTOS applications supply real HAL callbacks to T_RTK_TOUCH_SDK_OPS. The
portable adapter is implemented and host-tested; physical board and native SDK
verification remain application responsibilities.
