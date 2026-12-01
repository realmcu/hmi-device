# Touch OSIF runtime

This runtime uses existing `os_task_*`, `os_msg_*`, `os_lock`/`os_unlock` and
`os_sys_time_get` APIs. It contains no Zephyr headers, kernel objects, workqueue
or timer calls. The selected SDK supplies the actual OSIF implementation.

## Ownership and contexts

- Each runtime has one worker task and a one-item, one-byte wake queue. Both
  resources are allocated through OSIF, not from the GPIO interrupt handler.
- The port zero-initializes `rtk_touch_osif_t`, powers/configures the hardware and
  initializes the sensor before `start`. It enables GPIO notifications only
  after start succeeds. Start requires thread context, initialized OSIF/heap,
  and completed platform idle/PM initialization. OSIF patch availability alone
  does not prove that an early task/sleep can safely schedule the SDK idle loop.
  The Realtek Zephyr wrapper only registers descriptors during boot; the
  application calls rtk_touch_init after platform readiness, and the common
  device lifecycle starts runtime before enabling IRQ.
- The task may run inside `os_task_create`; descriptor, copied bus, state, queue
  and running flag are initialized before creation. The task never returns.
- `notify` is ISR-safe and uses `os_msg_send(..., 0)` only. Queue-full events
  coalesce: a pending wake already causes another sensor read. It does not read
  I2C, parse packets or allocate memory in interrupt context.
- Sensor reads are done in worker context outside `os_lock`. Only state/time and
  snapshot updates are short critical sections. SDK `os_sys_time_get` must be
  a nonblocking call safe under the SDK critical-section API. Obtaining time
  inside that section prevents a reader from using an older timestamp than a
  concurrently committed worker update.

## Deadline and failure behavior

The worker receives with the remaining inactivity timeout, or waits forever
when inactive. After any wake/timeout it checks actual time; a false queue
receive alone never means a gesture has expired. Successful frames update the
state/deadline, including explicit release frames. Failed reads cannot change
coordinates, increment pressing count or postpone release. The state retains
coordinates for samples without valid coordinates.

No OS timer callback is needed, so release-state mutation never runs in an OS
timer ISR. `snapshot` also checks expiry, preventing a delayed worker from
returning an expired press. The runtime retains the 64-bit OSIF time value;
public historical timestamps are truncated by core state logic. A backward
OSIF clock jump is treated conservatively as expiry rather than wrapping into
a giant new timeout. Scheduling/tick granularity still limits timing precision.
Timeout must be 1..INT32_MAX milliseconds; zero is rejected to avoid spinning.

## Cleanup

`stop` is only for another thread, never the worker or GPIO ISR. The hardware
port must disable and quiesce GPIO IRQ first, ensure no sensor/bus operation is
in flight, and serialize all start/stop calls. This API is primarily for startup
rollback: aborting a thread holding an external I2C driver's mutex is not safe
runtime cancellation. Stop marks the runtime inactive, synchronously deletes/aborts the task, and only
then deletes its queue. Snapshot/notify return released/no-op for stopped
runtimes. If OSIF deletion fails, resource handles are retained for a stop retry
and start refuses to reuse the runtime. This prevents queue deletion while a
worker might still access it.

On failed queue creation, the output handle is discarded without deleting it:
the existing SDK can leave an already-freed handle in its output parameter.
Task-creation failure rolls back the successfully created queue. Runtime and
bus context must remain alive while retained resources exist. SDK deletion must
synchronously terminate a task and return failure without freeing live resources;
these are OSIF integration requirements, not a portable promise for arbitrary
unrelated threading libraries.

The Zephyr DT adapter and SDK C-board adapter supply bus/GPIO bindings to the
same rtk_touch_device_init lifecycle. Neither replaces this runtime with
k_work/k_timer or duplicates sensor protocol logic.
