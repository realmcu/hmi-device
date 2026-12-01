# Touch sensor, pure state and OSIF runtime host tests

From the workspace root:

```powershell
python tests/touch_sensor/run_tests.py
```

Requires host GCC, CMake, Ninja and Python `kconfiglib` on PATH (`--gcc` overrides
GCC). Every executable, fake SDK header, config fragment and CMake build is
created in `TemporaryDirectory`; tests do not generate files in source folders.

## Coverage

- All four sensor protocols: exact wire TX bytes and RX lengths, CHSC6417 first
  point/nibble decoding and no-point error, CHSC6413 coordinate high bits and
  invalid-state coordinate-preservation flag, CST coordinate nibble masks,
  press/release packets, transport failures and sample immutability.
- Sensor descriptor reset levels/timings, each reset failure, diagnostic CST820
  probe failure ignored, and NULL/missing callback contracts.
- Pure state: start/move/start-coordinate retention, explicit release count
  semantics, inactivity deadline, a new gesture after expiry, uint64 time across
  the public uint32 timestamp wrap, backwards time expires, saturating count,
  absent sample and transport-error no-commit behavior.
- OSIF fake contracts: one-byte queue of capacity one, task arguments and
  initialization-before-task-start, failed queue/task allocation, retained
  cleanup handles and stop retry, task-before-queue deletion, notification
  coalescing, locking, snapshots, worker successful samples, error no-commit/no
  deadline extension, timed receive release, expiry during a bus read, and
  running=false during a read preventing state commit.
- Kconfig: pure sensor selection does not require GPIO/I2C/OSIF; existing
  single `_ZEPHYR` settings select the matching sensor, OSIF, core, GPIO and I2C.
- Actual host CMake compile of all sensor protocols plus public core without
  SDK/OSIF/Zephyr, with warnings treated as errors.
- Source boundaries: core/sensor/runtime contain no Zephyr includes or
  work/timer kernel calls, one Zephyr wrapper binds device/bus callbacks, and
  old controller/zephyr and ports/zephyr directories are removed.

## Limitations

The runtime worker is driven deterministically through fake `os_msg_recv()`
boundaries using `setjmp`/`longjmp`. It is not a preemptive-thread, ISR timing or
hardware stress test. Fake OSIF callbacks validate resource/call ordering, not
real SDK thread deletion semantics or actual bus/GPIO behavior. Sensor packets
are synthetic fixtures following the retained protocol format, not captured
hardware reports. Run real Zephyr compile/link and on-device readiness, reset,
coordinate, release/timeout tests separately.

The companion `tests/run_input_tests.py` remains a separate full input/display
build graph and core API regression suite; its controller paths were updated to
assert the new sensor + OSIF runtime + single Zephyr wrapper decomposition.
