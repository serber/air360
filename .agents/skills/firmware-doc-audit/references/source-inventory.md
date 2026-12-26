# Firmware documentation source inventory

Select rows for the requested scope. Paths in the table are relative to the repository root.

| Claim | Evidence to inspect | Docs to compare |
|---|---|---|
| Boot order and tasks | `firmware/main/src/app.cpp`, the boot facades under `firmware/main/src/`, and task creation sites | Startup pipeline, architecture, watchdog and subsystem docs |
| NVS layouts, keys and defaults | Repository and transaction modules in `firmware/main/src/`; follow the load/save paths to the struct and validator | NVS and configuration reference |
| HTTP paths and methods | Route table in `firmware/main/src/web_server.cpp` and handlers under `firmware/main/src/web/` | Web UI route table and project structure |
| Form fields and operator behavior | `firmware/main/webui/`, view-model bindings, mutating handlers and `app.cpp` for LED indications | Web UI and device guide |
| Status JSON and state keys | `firmware/main/src/status_service.cpp`, measurement and network status types | Web UI diagnostics and configuration reference |
| Build options and timing | `firmware/main/Kconfig.projbuild`, `firmware/sdkconfig.defaults`, `firmware/main/include/air360/tuning.hpp` and the subsystem constants; inspect the effective `sdkconfig` for a particular build | Configuration reference and subsystem docs |
| Sensor models, channels, allowed bindings and phases | `firmware/main/include/air360/sensors/sensor_types.hpp`, `firmware/main/src/sensors/sensor_registry.cpp` and affected drivers | Supported sensors, transport binding, configuration reference and device guide |
| Components and host verification | `firmware/main/idf_component.yml`, `firmware/dependencies.lock` and `firmware/test/host/CMakeLists.txt` | Project structure and firmware README |

Search for `Boot step`, `xTaskCreate`, `nvs_open`, `nvs_get_`, `nvs_set_` and `httpd_method_t` as applicable. Resolve names in their declaring file and follow wrapper calls. Check links from each document's "Source of truth in code" and its index. Run the style checker if the audit includes firmware log tags.
