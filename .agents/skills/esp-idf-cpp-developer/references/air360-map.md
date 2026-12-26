# Air360 firmware map

Use the [project structure](../../../../docs/firmware/PROJECT_STRUCTURE.md) for a full inventory and the [change impact map](../../../../docs/firmware/change-impact-map.md) for companion edits. The table starts each investigation. Source paths are relative to `firmware/`.

| Concern | Code entry point | Implementation doc |
|---|---|---|
| Boot order | `main/src/app.cpp` and the owning facade in `main/src/{platform,network,data}/` | [Startup pipeline](../../../../docs/firmware/startup-pipeline.md) |
| Power gate and deep sleep | `main/src/power_gate.cpp` and `App::bootPowerGate` | [Power gate](../../../../docs/firmware/power-gate.md) |
| Device and cellular settings | `main/src/config_transaction.cpp`, the device and cellular repositories, `main/src/web/web_mutating_routes.cpp` | [NVS](../../../../docs/firmware/nvs.md), [configuration](../../../../docs/firmware/configuration-reference.md) |
| Wi-Fi, AP and SNTP | `main/src/network_manager.cpp` | [Network manager](../../../../docs/firmware/network-manager.md), [time](../../../../docs/firmware/time.md) |
| Cellular and PPP | `main/src/cellular_manager.cpp`, `main/src/connectivity_checker.cpp`, `main/src/modem_gpio.cpp` | [Cellular manager](../../../../docs/firmware/cellular-manager.md) |
| Sensor models, warmup and polling | `main/src/sensors/sensor_registry.cpp`, `sensor_manager.cpp`, `drivers/` | [Sensors](../../../../docs/firmware/sensors/README.md), [measurement pipeline](../../../../docs/firmware/measurement-pipeline.md) |
| Sensor Apply and maintenance | `main/src/sensors/sensor_config_store.cpp`, `main/src/data/data_layer.cpp`, `main/src/web/web_mutating_routes.cpp` | [Maintenance actions](../../../../docs/firmware/sensors/maintenance-actions.md) |
| UART and I2C ownership | `main/src/sensors/transport_binding.cpp` | [Transport binding](../../../../docs/firmware/transport-binding.md) |
| Uploads and backend settings | `main/src/uploads/upload_manager.cpp`, `measurement_store.cpp`, `backend_config_repository.cpp`, `adapters/` | [Measurement pipeline](../../../../docs/firmware/measurement-pipeline.md), [adapters](../../../../docs/firmware/upload-adapters.md) |
| HTTP routing, forms and status | `main/src/web_server.cpp`, `main/src/web/`, `main/webui/`, `main/src/status_service.cpp` | [Web UI](../../../../docs/firmware/web-ui.md) |
| OTA update and rollback | `main/src/ota_service.cpp`, `main/src/web/web_ota_routes.cpp` and `App::runFailedBootLoop` | [OTA](../../../../docs/firmware/ota.md) |
| BLE advertising | `main/src/ble_advertiser.cpp`, `main/include/air360/ble_encoding.hpp` | [BLE advertiser](../../../../docs/firmware/ble-advertiser.md) |
| Tasks and watchdog | Task creation and loop in the owning module, `main/src/app.cpp` and SDK config | [Watchdog](../../../../docs/firmware/watchdog.md) |
| Host tests and hardware checks | `test/host/CMakeLists.txt`, `test/host/stubs/`, `test/host/fakes/` | [Host tests](../../../../firmware/README.md#host-tests), [hardware scenarios](../../../../docs/firmware/hardware-test-scenarios.md) |
