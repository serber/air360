---
name: esp-idf-cpp-developer
description: Implement or debug Air360 ESP-IDF firmware changes in C++20, including drivers, FreeRTOS tasks, Wi-Fi or cellular, NVS, web handlers, CMake and Kconfig. Use for code and build changes, including their companion documentation.
---

# Air360 firmware development

Read the [firmware instructions](../../../firmware/AGENTS.md) for the ESP-IDF 6.0 build, watchdog, callback rules and project checks. Use the [firmware map](references/air360-map.md) to select the subsystem and trace the normal entry point through its implementation and callers.

- For compiler warnings, lifecycle, locking, sensor or web patterns, open the relevant section of [coding rules](references/coding-rules.md).
- For a new driver, configuration field, task, boot step or host test, open the matching [recipe](references/recipes.md). Follow the current repository and driver rather than copying old constants from an example.
- For persistence changes, verify how existing records load, how a failed write affects runtime, and how OTA rollback reads the data. Treat migration and intentional resets as product decisions.
- Use the [change impact map](../../../docs/firmware/change-impact-map.md) to identify matching docs, UI bindings and shared API contracts. Keep unrelated refactors outside the patch.

From the repo root, run `bash .agents/skills/esp-idf-cpp-developer/scripts/validate.sh` for build, style, docs and host tests, or use `--build-only` and `--no-build` for a narrower run. Run `python3 scripts/check_api_contracts.py` when changing shared types or measurement kinds. Report any behavior left for target verification.
