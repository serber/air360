# NVS Storage

## Status

Implemented. Keep this document aligned with the current NVS blob layouts and keys used by the firmware.

## Scope

This document explains the persistent storage schema used by the firmware, including namespaces, keys, blob layouts, schema guards, and reset behavior.

This is the **binary-layout** view of persisted config. For field-level semantics, defaults, ranges, and save-time validation of the same structs, see [configuration-reference.md](configuration-reference.md); field tables here are intentionally limited to byte layout and schema guards to avoid duplicating those rules.

## Source of truth in code

- `firmware/main/src/config_repository.cpp`
- `firmware/main/src/config_transaction.cpp`
- `firmware/main/src/sensors/sensor_config_repository.cpp`
- `firmware/main/src/uploads/backend_config_repository.cpp`
- `firmware/main/src/uploads/opensensemap_mapping_repository.cpp`
- `firmware/main/src/uploads/air360_api_credentials.cpp`
- `firmware/main/src/cellular_config_repository.cpp`

## Read next

- [configuration-reference.md](configuration-reference.md)
- [startup-pipeline.md](startup-pipeline.md)
- [cellular-manager.md](cellular-manager.md)

## Namespace and keys

The table lists configuration and boot accounting in the `air360` namespace. Before migration, the `air360_cred` namespace holds the legacy `air360_us` upload secret.

| Key | NVS type | Stored structure | Written by |
|-----|----------|-----------------|------------|
| `network_cfg` | blob | `PairedConfig` (DeviceConfig + CellularConfig) | `/config` combined save; individual repository saves after migration |
| `device_cfg` | blob | `DeviceConfig` | `ConfigRepository` before migration |
| `cellular_cfg` | blob | `CellularConfig` | `CellularConfigRepository` before migration |
| `sensor_cfg` | blob | `SensorConfigList` | `SensorConfigRepository` |
| `upload_cfg` | blob | Backend list, Air360 upload secret, and openSenseMap mappings | Backends form via `BackendConfigRepository` |
| `backend_cfg` | blob | `BackendConfigList` | `BackendConfigRepository` before migration |
| `osem_map` | blob | `OpenSenseMapMappingTable` | Legacy mapping key |
| `web_auth` | blob | 16-byte random salt, 32-byte PBKDF2-HMAC-SHA256 hash, then a little-endian 32-bit iteration count (10,000) | Web password form and BOOT recovery |
| `boot_count` | u32 | `uint32_t` | `ConfigRepository` |

---

The optional `web_auth` record is the sole persistent authority for web access. Its presence enables authentication. An unreadable or malformed record locks the UI until physical recovery. Credential updates change only this key. Older device records work without migration. Diagnostics expose only `local_auth_enabled`.

A record of any other size or with an iteration count other than 10,000 is treated as malformed. PBKDF2 runs synchronously on the HTTP task. Changing a password verifies the current password and derives the new hash.

## Blob guard fields

The device, cellular, sensor and backend configuration blobs start with these guard fields:

| Field | Type | Purpose |
|-------|------|---------|
| `magic` | `uint32_t` | Identifies the struct type |
| `schema_version` | `uint16_t` | Detects schema changes |
| `record_size` | `uint16_t` | Detects struct size changes |

On load, all three fields are validated. For legacy individual blobs, a mismatch replaces the record with defaults. The combined `network_cfg` uses the error/fallback policy described below.

| Struct | Magic | Schema version |
|--------|-------|----------------|
| `DeviceConfig` | `0x41333630` ("A360") | 1 |
| `CellularConfig` | `0x43454C4C` ("CELL") | 1 |
| `SensorConfigList` | `0x41333631` ("A361") | 1 |
| `BackendConfigList` | `0x41333632` ("A362") | 1 |

Each boot records the observed load path for every repository in the status JSON under `config.<repository>`. Current sources are `nvs_primary`, `nvs_backup`, and `defaults`; the present implementation uses `nvs_primary` or `defaults` and leaves the backup counter at zero until backup storage is implemented. `wrote_defaults` distinguishes a successful default write from an in-memory fallback after an NVS error.

Device and cellular repositories first read the shared `network_cfg` blob. Its envelope contains magic `0x4E434647`, version 1, record size, and the unchanged `DeviceConfig` and `CellularConfig` records. Both records must validate before either is returned.

`saveDeviceAndCellularConfig()` validates both records and replaces this one blob with one `nvs_set_blob()`, followed by `nvs_commit()`. NVS writes are immediate; commit does not make separate keys transactional. A failed/interrupted write can leave the previous or new complete pair, never one new record with one old record. Commit errors are propagated; callers must not assume an error means the previous pair remains stored.

When `network_cfg` is absent, the repositories retain their existing separate-key load/default behavior. The next Device Configuration save migrates to the combined blob without changing field layouts or resetting settings. Legacy keys are left intact but cease to be authoritative. Individual repository saves after migration replace the combined blob while preserving the other record. Firmware predating this format reads the retained legacy settings after an OTA rollback, not later combined saves.

An unreadable or invalid existing combined blob returns an error without resurrecting stale legacy settings or overwriting storage. Boot falls back to in-memory defaults for both domains; saving a valid Device Configuration form repairs the combined blob.

---

## `device_cfg` — `DeviceConfig`

Device identity and network credentials.

```cpp
struct DeviceConfig {
    uint32_t magic;                  // 0x41333630
    uint16_t schema_version;         // 1
    uint16_t record_size;            // 384
    uint16_t http_port;              // default: 80
    uint8_t  lab_ap_enabled;         // 0 or 1
    uint8_t  local_auth_enabled;     // mirrors web_auth at runtime
    uint8_t  wifi_power_save_enabled;// 0 or 1
    uint8_t  ble_advertise_enabled;  // 0 or 1
    char     device_name[32];        // default: "air360"
    char     wifi_sta_ssid[33];
    char     wifi_sta_password[65];
    char     lab_ap_ssid[33];        // default: "air360"
    char     lab_ap_password[65];    // default: "air360password"
    char     sntp_server[64];        // default: "" (use pool.ntp.org)
    uint8_t  sta_use_static_ip;      // 0 = DHCP, 1 = static
    uint8_t  ble_adv_interval_index; // index into kBleAdvIntervalTable {100,300,1000,3000} ms
    uint8_t  reserved1[2];
    char     sta_ip[16];
    char     sta_netmask[16];
    char     sta_gateway[16];
    char     sta_dns[16];
    // ---- power gate ----
    uint8_t  power_gate_enabled;     // 0 or 1
    uint8_t  reserved2;
    uint16_t power_gate_threshold_mv;// default: 4700
    uint16_t power_gate_sleep_base_s;// default: 300
    uint16_t power_gate_sleep_max_s; // default: 1800
    uint16_t power_gate_sample_wait_s;// default: 15
};
```

| Field | Default | Notes |
|-------|---------|-------|
| `http_port` | `80` | Web server port |
| `lab_ap_enabled` | `1` | Whether setup AP is enabled by default |
| `local_auth_enabled` | `0` | Derived at web server startup from the presence of `web_auth` |
| `wifi_power_save_enabled` | `0` | 0 = off; 1 = `WIFI_PS_MIN_MODEM` in station mode |
| `ble_advertise_enabled` | `0` | 0 = BLE off; 1 = BTHome v2 advertising active |
| `device_name` | `"air360"` | Also used as the DHCP hostname and BLE device name |
| `wifi_sta_ssid` | `""` | Empty string means no station credentials |
| `lab_ap_ssid` | `"air360"` | From `CONFIG_AIR360_LAB_AP_SSID` |
| `lab_ap_password` | `"air360password"` | From `CONFIG_AIR360_LAB_AP_PASSWORD` |
| `sntp_server` | `""` | Empty means use firmware default (`pool.ntp.org`) |
| `sta_use_static_ip` | `0` | 0 = DHCP; 1 = use static IP fields |
| `ble_adv_interval_index` | `2` | Index into `{100, 300, 1000, 3000}` ms; default = 1000 ms |
| `power_gate_enabled` | `0` | 0 = boot never sleeps on low voltage; 1 = boot-time power gate active |
| `power_gate_threshold_mv` | `4700` | Bus voltage (mV) the INA219/INA226 must report for boot to continue |
| `power_gate_sleep_base_s` | `300` | First deep-sleep duration below the threshold |
| `power_gate_sleep_max_s` | `1800` | Cap for the doubling sleep duration |
| `power_gate_sample_wait_s` | `15` | Longest wait for the first voltage sample before the gate is skipped |

Compile-time defaults for AP channel and max connections are **not** stored in NVS — they are read directly from `Kconfig` constants at runtime.

---

## `cellular_cfg` — `CellularConfig`

Cellular modem configuration. Versioned independently of `DeviceConfig` — an integrity failure resets only this blob.

```cpp
struct CellularConfig {
    uint32_t magic;              // 0x43454C4C ("CELL")
    uint16_t schema_version;     // 1
    uint16_t record_size;
    uint8_t  enabled;            // 0 = disabled; non-zero = cellular uplink active
    uint8_t  uart_port;          // UART port number (1 or 2)
    uint8_t  uart_rx_gpio;       // ESP32 RX pin
    uint8_t  uart_tx_gpio;       // ESP32 TX pin
    uint32_t uart_baud;          // default: 115200
    uint8_t  pwrkey_gpio;        // 0xFF = not wired
    uint8_t  sleep_gpio;         // 0xFF = not wired; drives modem DTR/sleep
    uint8_t  reset_gpio;         // 0xFF = not wired
    uint8_t  modem_type;         // kModemType* constant; default: 0 (SIM7600 dialect)
    uint16_t wifi_debug_window_s; // seconds Wi-Fi stays up alongside cellular; default: 600
    uint16_t reserved1;
    char     apn[64];             // PDP context APN; required when enabled
    char     username[32];        // optional PAP/CHAP username; empty if not required
    char     password[64];        // optional PAP/CHAP password
    char     sim_pin[8];          // optional SIM PIN; empty if SIM has no PIN lock
    char     connectivity_check_host[64]; // IPv4 address for ICMP check; default: "8.8.8.8"
};
```

| Field | Default | Notes |
|-------|---------|-------|
| `enabled` | `0` | Non-zero enables cellular uplink and spawns the reconnect task |
| `uart_port` | `1` (UART1) | UART port for modem DTE |
| `uart_rx_gpio` | `18` | ESP32 RX pin (receives from modem TX) |
| `uart_tx_gpio` | `17` | ESP32 TX pin (transmits to modem RX) |
| `uart_baud` | `115200` | — |
| `pwrkey_gpio` | `0xFF` | `0xFF` = not wired; used for hardware power-cycle |
| `sleep_gpio` | `0xFF` | `0xFF` = not wired; asserted during reconnect backoff |
| `reset_gpio` | `0xFF` | `0xFF` = not wired; reserved, not actively used |
| `modem_type` | `0` (SIM7600 dialect) | Must be one of the known `kModemType*` constants; invalid values reset only `cellular_cfg` to defaults |
| `wifi_debug_window_s` | `600` | `0` = Wi-Fi station stops immediately when cellular is active |
| `apn` | `""` | Must be non-empty when `enabled != 0` |
| `connectivity_check_host` | `"8.8.8.8"` | Must be an IPv4 address (not a hostname); empty skips the check |

---

## `sensor_cfg` — `SensorConfigList`

The active sensor inventory. Holds up to `kMaxConfiguredSensors` (8) sensor records.

```cpp
struct SensorConfigList {
    uint32_t magic;           // 0x41333631
    uint16_t schema_version;  // 1
    uint16_t record_size;     // sizeof(SensorRecord)
    uint16_t sensor_count;    // number of valid records
    uint16_t reserved0;
    uint32_t next_sensor_id;  // auto-increment counter for new sensors
    SensorRecord sensors[8];
};
```

```cpp
struct SensorRecord {
    uint32_t     id;               // non-zero unique identifier
    uint8_t      enabled;          // 0 or 1
    SensorType   sensor_type;      // uint8_t enum
    TransportKind transport_kind;  // uint8_t enum
    uint32_t     poll_interval_ms; // 30000–1800000 ms
    uint8_t      i2c_bus_id;       // always 0 in current hardware
    uint8_t      i2c_address;      // 7-bit I2C address
    uint8_t      uart_port_id;     // UART_NUM_1 or UART_NUM_2
    uint8_t      startup_calibration; // was reserved0; 0/1, driver-defined startup calibration (SCD30/SCD40/SCD41: ASC)
    int16_t      analog_gpio_pin;  // -1 if unused
    int16_t      uart_rx_gpio_pin; // -1 if unused
    int16_t      uart_tx_gpio_pin; // -1 if unused
    uint32_t     uart_baud_rate;   // 1200–115200
    uint8_t      pending_maintenance_action; // MaintenanceActionKind; 0=none, run-once
    uint8_t      reserved1[11];
};
```

`analog_gpio_pin` stores the selected GPIO for GPIO-backed and analog-backed sensors. The allowed values are not Kconfig fields; they come from the selected sensor descriptor's `allowed_gpio_pins` list.

`startup_calibration` reuses the former `reserved0` byte, so `record_size` and the schema version are unchanged and previously stored configs load unmodified (the byte was zero, i.e. calibration off). The field is a generic, driver-interpreted flag: a sensor driver acts on it inside `init()` only when its descriptor sets `supports_startup_calibration`. For SCD30, SCD40, and SCD41 it enables/disables automatic self-calibration (ASC). Drivers must treat the action as idempotent because `init()` can run on every boot and on re-init.

`pending_maintenance_action` carves one byte out of the former `reserved1` padding (now `reserved1[11]`), so `record_size` and the schema version are again unchanged and older configs load with the byte zero (no action). It holds a `MaintenanceActionKind` value (`0` = none) describing a **one-shot** action to run after the next boot — distinct from the persistent `startup_calibration` mode. A driver arms it in `init()` when its descriptor advertises the action, executes it as a non-blocking state machine in `poll()`, and on completion `SensorManager` clears the byte back to `0` and re-saves the config, so it runs only once. A mid-action reboot re-runs it (at-least-once). SCD30, SCD40, and SCD41 advertise forced recalibration (FRC); SPS30 advertises fan cleaning. See [sensors/maintenance-actions.md](sensors/maintenance-actions.md).

### `SensorType` enum values

| Value | Sensor |
|-------|--------|
| 0 | Unknown |
| 1 | BME280 |
| 2 | GPS (NMEA) |
| 3 | DHT11 |
| 4 | DHT22 |
| 5 | BME680 |
| 6 | SPS30 |
| 7 | SDS011 |
| 8 | ME3-NO2 (retired; stored records are removed on load) |
| 9 | VEML7700 |
| 10 | DS18B20 |
| 11 | SCD30 |
| 12 | HTU2X |
| 13 | SHT4X |
| 14 | INA219 |
| 15 | MH-Z19B |
| 16 | SHT3X |
| 17 | AHT30 |
| 18 | PPD42NS |
| 19 | PMSX003 |
| 20 | OPT3001 |
| 21 | BMP390 |
| 22 | SCD40 |
| 23 | SCD41 |
| 24 | INA226 |
| 25 | LMP91000 AFE |

### `TransportKind` enum values

| Value | Transport |
|-------|-----------|
| 0 | Unknown |
| 1 | I2C |
| 2 | Analog (ADC) |
| 3 | UART |
| 4 | GPIO |

---

## `upload_cfg` — upload settings

The Backends form replaces a single versioned NVS blob containing the backend list, Air360 upload secret, and openSenseMap mappings. The first successful save migrates currently configured values from `backend_cfg`, `air360_cred/air360_us`, and `osem_map`. Those keys remain available to older firmware after rollback and reflect the settings from before migration.

The uploader stops before the write and resumes after the new configuration and both caches are published. If a write reports an error, the repository reads back the complete blob to check whether the replacement is visible. If the previous record remains in place, the uploader resumes with the previous settings.

### `BackendConfigList`

Upload backend configuration. Holds up to `kMaxConfiguredBackends` (5) backend records.

```cpp
struct BackendConfigList {
    uint32_t magic;              // 0x41333632
    uint16_t schema_version;     // 1
    uint16_t record_size;        // sizeof(BackendRecord)
    uint16_t backend_count;
    uint16_t reserved0;
    uint32_t next_backend_id;    // auto-increment counter
    uint32_t upload_interval_ms; // default: 145000 ms, range: 30000–3600000
    BackendRecord backends[5];
};
```

```cpp
struct BackendRecord {
    uint32_t    id;
    uint8_t     enabled;          // 0 or 1
    BackendType backend_type;     // uint8_t enum
    uint16_t    reserved0;
    char        display_name[32];
    char        host[96];               // backend host without protocol
    char        path[96];
    uint16_t    port;
    BackendProtocol protocol;           // uint8_t enum
    uint8_t     reserved1;
    BackendAuthConfig auth;             // auth type + Basic Auth credentials
    char        influxdb_measurement[32];   // InfluxDB only
    float       latitude;               // Air360 API only
    float       longitude;             // Air360 API only
    float       altitude_m;            // Air360 API only; 0.0 = not set
    char        opensensemap_sensebox_id[32];  // openSenseMap only
    char        opensensemap_access_token[72]; // openSenseMap only
};
```

### `BackendType` enum values

| Value | Backend |
|-------|---------|
| 0 | Unknown |
| 1 | Sensor.Community |
| 2 | Air360 API |
| 3 | Custom Upload |
| 4 | InfluxDB |
| 5 | openSenseMap |

### Default endpoint settings

| Backend | `host` | `path` | `port` | `use_https` |
|---------|--------|--------|--------|-------------|
| Sensor.Community | `api.sensor.community` | `/v1/push-sensor-data/` | `443` | `1` |
| Air360 API | `api.air360.ru` | `/v1/devices/{device_id}/batches/{batch_id}` | `443` | `1` |
| Custom Upload | `""` | `""` | `0` | `0` |
| InfluxDB | `""` | `""` | `443` | `1` with default measurement `air360` |
| openSenseMap | `api.opensensemap.org` | `/boxes/{sensebox_id}/data` | `443` | `1` |

HTTP backends store host, path, port, and `use_https` separately. `Custom Upload` and `InfluxDB` expose editable host/path; `InfluxDB` also stores `influxdb_measurement`. `openSenseMap` stores host/path too, but they are written from a `Platform` dropdown (classic vs next-gen) rather than typed, plus `opensensemap_sensebox_id` and `opensensemap_access_token`. The per-reading openSenseMap sensor-ID mapping is stored once in `upload_cfg` alongside the backend list. When the web UI saves an empty port field, the stored port becomes the selected protocol default. Generated URLs omit `:443` for HTTPS and `:80` for HTTP.

### Loading an existing backend configuration

The current list schema version is 1. The loader validates the list header and records. An incompatible legacy `backend_cfg` is replaced with defaults. An invalid existing `upload_cfg` reports a load error instead of reusing stale legacy keys.

---

### Air360 API credentials

The repository reads the legacy key in `air360_cred` before the first combined save.

| Key | Type | Purpose |
|-----|------|---------|
| `air360_us` | NVS string | Firmware-generated or user-entered Air360 API upload secret |

The secret format is `air360_us_v1_` followed by 43 base64url characters. It is
used only for Air360 API registration and ingest. It is not rendered in status
JSON, logs, or diagnostics. After saving, the Backends form shows only a
masked preview and requires an explicit **Change** action before a replacement
secret can be submitted.

The credential repository loads this value from NVS into memory on first use.
Subsequent web UI renders and upload attempts use the cached value; saving a
replacement secret writes NVS and updates the in-memory copy.

The firmware computes `upload_secret_hash` from this secret during registration
and sends the raw secret only as `Authorization: Bearer ...` on Air360 API
ingest requests.

---

### `OpenSenseMapMappingTable`

The openSenseMap adapter posts measurements with the canonical API, keyed by
openSenseMap sensor ID. The device-side mapping from each Air360 reading to a box
sensor ID is stored once alongside the backend list. The legacy key is `air360/osem_map`.

```c
struct OpenSenseMapMapping {
    SensorType      sensor_type;      // uint8
    SensorValueKind value_kind;       // uint8
    char            sensor_id[25];    // 24-char hex ObjectId + NUL
};

struct OpenSenseMapMappingTable {
    uint32_t magic;          // 'OSEM'
    uint16_t schema_version; // 1
    uint16_t entry_count;    // 0..24
    OpenSenseMapMapping entries[24];
};
```

`OpenSenseMapMappingRepository` caches the table behind a mutex. The upload task reads it through `BackendDeliveryContext::opensensemap_mappings`. A missing or incompatible legacy mapping blob loads as an empty table.

---

## `boot_count` — `uint32_t`

Incremented on every boot via `nvs_get_u32` / `nvs_set_u32`. If the key does not exist yet (first boot), starts from 0 and writes 1. Shown on the Overview page and included in the Diagnostics raw JSON dump.

---

## Validation and reset behavior

When the device or cellular repository finds `network_cfg`, it loads the pair together. An invalid combined blob causes an in-memory fallback for both domains. If the combined key is absent, the individual repositories use their legacy keys. The next Device Configuration save writes the pair.

The individual device, cellular, sensor and backend repositories write defaults for missing or incompatible blobs. For a compatible sensor list, the sensor repository removes retired sensor types (currently type 8, ME3-NO2) before validating and saving the remaining entries.

---

## Clearing NVS

To reset persistent settings, connect the station over USB and activate the ESP-IDF environment. Set `PORT` to its serial port. This command reads the device partition table and erases the partition named `nvs`:

```bash
python "$IDF_PATH/components/partition_table/parttool.py" --port "${PORT:?Set PORT to the station serial port}" erase_partition --partition-name nvs
```

On reboot the station loads defaults and starts the boot counter at 1. Erasing NVS also removes Wi-Fi credentials, sensor and backend settings, and the Air360 upload secret. To resume uploads to an existing Air360 device registration, confirm you have the original secret saved before erasing and re-enter it afterwards. See [Air360 backend setup](../guide/backends.md).

---

For field-level details, valid ranges, and validation rules enforced on save, see [configuration-reference.md](configuration-reference.md).
