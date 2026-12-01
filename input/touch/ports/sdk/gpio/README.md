# RTL8773G SDK GPIO/IRQ helper

Assign the five callbacks in rtk_touch_gpio_8773g.h to SDK_OPS GPIO/input/output/
write/IRQ/delay operations, with a persistent zero-initialized
rtk_touch_gpio_8773g_t as ops.ctx. I2C callbacks ignore this context.

- Input uses real hal_gpio_init_pin(CORE), DWGPIO routing and requested pull.
- Output/write use PAD_SW_MODE with an explicit physical latch/output level,
  avoiding a reset low glitch from CORE GPIO's default-low initialization.
- Delay uses platform_delay_ms busy wait, not scheduling before boot readiness.
- IRQ is deliberately limited to ADC_2 (GPIOA2). It masks/disables/clears only
  that pin, installs a static shim via hal_gpio_register_isr_callback and enables
  through hal_gpio_irq_enable. SDK per-pin routing updates GPIOA2_VECTORn; this
  helper never replaces the physical grouped GPIO_A2_7_IRQn vector or resets the
  entire GPIO router. The SDK registration sets NVIC priority 4.
- Falling/rising is passed explicitly; it is independent from reset/power polarity.
- A preexisting foreign per-pin callback or another helper context yields EBUSY.
  Callback context is held as a full pointer, not truncated into SDK's uint32 token.
- Disable must be application-serialized, in thread context, on the unicore
  platform; masking occurs under os_lock and callback delivery is gated. The
  static SDK shim remains registered but becomes inert. No unrelated pin/IRQ
  group is disabled. Normal arbitrary runtime cancellation is not provided.

The SDK GPIO router must already be initialized by platform setup and must own
the physical GPIO_A2_7_IRQn dispatcher. A Zephyr GPIO device installs its own
physical grouped ISR; SDK per-pin registration does not automatically bridge
into that dispatcher. Do NOT use this IRQ callback when Zephyr owns that group.
For a C-described board under Zephyr, integration must use a Zephyr GPIO callback
bridge for IRQ while still using C board wiring. This is an ownership/dispatch
requirement, not a reason to overwrite Zephyr's grouped vector and break keys.

GPIO Pad identifiers are SDK native. Optional supply pins must be skipped by the
board adapter; invalid/no-pin values are rejected here. Other IRQ pads are not
silently mapped to ADC_2. The actual board owns reset, power and bus pin choices.

Validation: real RTL8773G ARM SDK syntax compile under -Wall -Wextra -Werror passed.
This is not FreeRTOS full-firmware, physical GPIO/IRQ, electrical reset or shared
interrupt stress validation. Such tests and SDK router readiness remain required.
