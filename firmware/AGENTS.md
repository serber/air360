# Air360 firmware

`firmware/` owns device behavior. Start with the relevant entry in the [firmware docs](../docs/firmware/README.md), then trace the actual call sites. The [change impact map](../docs/firmware/change-impact-map.md) lists code, configuration, and docs that may need to change together.

## Build and verification

Run the ESP-IDF build from `firmware/`. On the standard local install:

```bash
source ~/.espressif/v6.0/esp-idf/export.sh && idf.py build
```

If ESP-IDF 6.0 is already active, run `idf.py build` directly. For a different installation path set `ESP_IDF_EXPORT` when using [validate.sh](../.agents/skills/esp-idf-cpp-developer/scripts/validate.sh). From the repository root, `bash .agents/skills/esp-idf-cpp-developer/scripts/validate.sh` builds and runs style, firmware docs, and host tests. Use `--build-only` or `--no-build` for narrower checks. For docs-only changes run `python3 scripts/check_firmware_docs.py`. Use the [hardware scenarios](../docs/firmware/hardware-test-scenarios.md) for behavior that requires a board.

## Invariants

- **Task watchdog.** For long-lived application tasks, subscribe on entry, feed at natural loop checkpoints and during long waits, and unsubscribe before deleting the task. Slice waits below the effective TWDT timeout. Check the build options and [watchdog contract](../docs/firmware/watchdog.md) before choosing an interval.
- **Timer callbacks.** Set flags, notify existing tasks or post to a queue without blocking. Leave allocation, task creation and I/O to the worker.
- **Return values.** Propagate, log or expose failures that affect recovery, persistence, observability or task lifecycle. If intentionally discarding a `[[nodiscard]]` result, explain it immediately above `static_cast<void>(...)`.
- **C headers.** Use self-guarded C headers directly from C++. If a header lacks a linkage guard, prefer a small shared wrapper.

### Log tags

In each translation unit that uses `ESP_LOG*`, define `constexpr char kTag[] = "air360.<subsystem>";` in an anonymous namespace. Existing tags include `app`, `backend_cfg`, `ble`, `cellular`, `cellular.cfg`, `config`, `connectivity`, `http`, `modem_gpio`, `net`, `ota`, `power_gate`, `sensor`, `sensor.i2c`, `sensor_cfg`, `upload`, `upload.osem` and `web`. Drivers use `sensor.<driver>`. Verify with `python3 scripts/check_style.py` from the root.

## Co-change expectations

- A new FreeRTOS task needs the watchdog lifecycle above and an entry in [watchdog.md](../docs/firmware/watchdog.md). Update [startup-pipeline.md](../docs/firmware/startup-pipeline.md) when boot launches it.
- Changing an NVS layout, defaults, or validation can affect devices with stored data and OTA rollback. Verify the affected repository and document its behavior in [nvs.md](../docs/firmware/nvs.md) and [configuration-reference.md](../docs/firmware/configuration-reference.md).
- For routes, forms, sensor bindings, queueing, upload adapters and build options, use the [change impact map](../docs/firmware/change-impact-map.md) for the corresponding docs and call sites. Use the [firmware doc template](../docs/firmware/doc-template.md) for new subsystem documents.
- When bumping `esp-idf-lib/i2cdev`, check whether `i2c_dev_delete_mutex()` preserves the master bus after removal of the final managed device. AHT30 and BMP390 borrow that handle. See the [I2C ownership ADR](../docs/firmware/adr/implemented-i2c-master-bus-ownership-hardening-adr.md).
