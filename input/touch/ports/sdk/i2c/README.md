# RTL8773G touch I2C HAL backend

These callbacks use the actual RTL8773G I2C/Pinmux/RCC SDK interfaces and register
model. Assign `rtk_touch_i2c_8773g_config` and `rtk_touch_i2c_8773g_write_read` to
the SDK board adapter's `i2c_config` and `write_read` operations. Their context is
ignored so the GPIO/IRQ callbacks retain the application's existing context.

Configuration accepts I2C0/1/2, SDK-native Pad indices with pinmux support,
unshifted 7-bit address and 100/400 kHz bus speed. It enables the matching RCC
clock and routes the supplied SCL/SDA pins to the matching I2Cx CLK/DAT functions.
The documented 40 MHz source with I2C_CLOCK_DIV_1 is explicitly configured;
DMA and controller interrupts are disabled for this polling implementation.
No DTS/overlay is required. Source clock availability and board electrical
wiring/pull-up requirements must be verified by the SDK integration.

Each instance has one persistent OSIF mutex and an exclusive pin/frequency
claim. Board configuration calls must be serialized and happen only after
OSIF/heap/scheduler/platform readiness. Repeated same-pin/frequency configuration
is a no-op; reconfiguration or cross-instance overlap of identical Pad IDs is
rejected with EBUSY. Board pin aliases and ownership by unrelated drivers cannot
be detected: never simultaneously use this instance through Zephyr I2C, another
SDK HAL, or another peripheral routed to the same physical pads. There is no
runtime unclaim/deinit API.

Transfers support nonempty TX and RX lengths of at most 64 bytes each. The write
phase has no STOP; the first READ command explicitly requests RESTART; the final
READ requests STOP. Reading DATA_CMD consumes RX data, so the RESTART command is
written directly, never read-modify-written. One outstanding read at a time
avoids RX FIFO overflow. Completion requires raw STOP_DET, idle bus and empty TX
FIFO. The configured address may vary per transaction under the same bus claim.
RX output is copied from a local buffer only after complete success.

Raw abort status is polled even though controller IRQs are masked. Address NACK
returns ENXIO, arbitration loss EAGAIN, other abort/FIFO failures EIO; mutex or
controller timeout returns ETIMEDOUT. Invalid parameters return EINVAL and an
unconfigured instance ENODEV. Failed transfers perform a bounded disable and
interrupt clear, leaving the controller disabled; the next transfer runs a
checked disable/clear/address/enable sequence. This is controller recovery,
not electrical stuck-SDA recovery or clock-pulse bus clearing.

CONFIG_REALTEK_TOUCH_I2C_TIMEOUT_MS defaults to 50 ms. A whole-transaction OSIF
millisecond deadline and a shared polling budget of timeout_ms * 1000 one-us
pauses bound controller waits even if OS time freezes. Backwards time expires
conservatively. Error cleanup has its own bounded disable budget, so total
failure latency can include mutex wait, transfer timeout and cleanup timeout.
The OSIF mutex itself relies on the selected SDK's bounded-wait implementation.

Validation completed: real ARM SDK syntax compilation and a complete 8773G
SDK link-smoke firmware build (Zephyr OSIF, Zephyr I2C disabled) passed. The ELF
retains both backend callbacks and actual SDK I2C functions. The smoke app calls
only invalid-parameter paths, so it never remaps physical pins or transfers data.
24 scripted fake-SDK host cases passed with warnings as errors. These do not prove
FreeRTOS firmware linkage, physical I2C timing, IRQ/pin mux ownership, electrical
recovery or sensor function on real hardware; those tests remain required.
