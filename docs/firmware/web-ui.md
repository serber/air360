# Web UI

## Status

Implemented. Keep this document aligned with the current embedded HTTP server routes, rendered pages, and form-handling behavior.

## Scope

This document covers the local firmware web interface, including routes, page purpose, server-side rendering, actions, and route-level interactions with runtime state.

## Source of truth in code

- `firmware/main/src/web_server.cpp`
- `firmware/main/src/web/web_auth_routes.cpp`, `web_auth.cpp`, `web_auth_store.cpp`
- `firmware/main/src/web/web_form.cpp`
- `firmware/main/src/web/web_runtime_routes.cpp`
- `firmware/main/src/web/web_mutating_routes.cpp`
- `firmware/main/src/web/web_ota_routes.cpp`
- `firmware/main/src/web/web_server_helpers.cpp`
- `firmware/main/src/web_ui.cpp`
- `firmware/main/src/web_assets.cpp`
- `firmware/main/src/status_service.cpp`
- `firmware/main/src/ota_service.cpp`
- `firmware/main/webui/`

## Read next

- [configuration-reference.md](configuration-reference.md)
- [network-manager.md](network-manager.md)
- [sensors/README.md](sensors/README.md)

The firmware includes an embedded HTTP server that serves a multi-page configuration and monitoring interface. All pages are rendered server-side by template substitution — no client-side rendering framework is used.

---

## Server parameters

| Parameter | Value |
|-----------|-------|
| Port | `http_port` from `DeviceConfig` (default 80) |
| Task stack | 16 384 bytes (`web::kHttpdStackBytes`) |
| Worker model | Single httpd task; all concurrent connections share the one stack |
| URI handlers | up to 28 |
| URI matching | wildcard (`httpd_uri_match_wildcard`) |
| Request body limit | 4 096 bytes; oversized POST bodies return `413 Payload Too Large` |
| Request body receive timeouts | `httpd_req_recv()` timeout results are retried up to 5 consecutive times before the request fails with a timeout |
| Response caching | `Cache-Control: no-store` on all pages |
| Log tag | `air360.web` |
| mDNS name | `{device_name}.local` (station mode only) |
| Stack overflow | `CONFIG_FREERTOS_CHECK_STACKOVERFLOW_CANARY=y`; `vApplicationStackOverflowHook` logs and reboots |

The server starts during boot step 12/12. A startup failure is fatal — the boot LED is set to the error state.

In station mode the web UI is reachable at both the DHCP IP address and `{device_name}.local` — the mDNS hostname is derived from the configured device name (see [network-manager.md](network-manager.md#mdns-local-discovery)).

`WebServer::start()` in `web_server.cpp` owns HTTP server setup and URI registration. Read-only/runtime endpoints (`/`, `/diagnostics`, `/logs/data`, `/assets/*`, `GET /wifi-scan`, `POST /wifi-scan`, `/check-sntp`, `/api/gps-location`, `/api/opensensemap/box-sensors`) live in `main/src/web/web_runtime_routes.cpp`. Mutating config, sensor, and backend handlers live in `main/src/web/web_mutating_routes.cpp` with their persistence and runtime-apply flows. OTA endpoints (`/ota`, `/ota/status`, `/ota/rollback`) live in `main/src/web/web_ota_routes.cpp` and dispatch through `OtaService`. URL/form decoding lives in the host-testable `main/src/web/web_form.cpp`; HTTP request-body and response helpers live in `main/src/web/web_server_helpers.cpp`.

**Response streaming**: all HTML page handlers use `web::sendHtmlResponse()` which sends the response body in 1 KB chunks via `httpd_resp_send_chunk`, avoiding the need for a contiguous HTTP transport buffer equal to the full page size.

**Stack watermark monitoring**: each HTML handler calls `web::logHttpHandlerWatermark()` on entry. This compares the FreeRTOS `uxTaskGetStackHighWaterMark` against `kHttpdStackBytes` and logs at `INFO` when usage historically exceeded 50 %, and at `WARN` when it exceeded 70 % or 90 %. Monitor the `air360.web` log tag during worst-case page renders (maximum sensors, backends, and Wi-Fi scan results) to verify the stack headroom.

---

## Optional web password

In **Device → Web interface password**, set a password to require login in both station and setup AP modes. A device without a password allows setup and normal use immediately. Anyone with network access to it can set the first password. The password form takes effect without rebooting. Changing or removing a password requires an active session and the current password.

Unauthenticated page requests redirect to `/login?next=/page` (302). API, log, JSON and POST requests receive 401 before their handlers run. Static assets, the favicon and the login page are public. The captive portal can still redirect a client to the device. A successful login sets the `air360_session` cookie with `HttpOnly; SameSite=Strict; Path=/`. Protected POSTs and password setup reject foreign browser origins.

There are four sessions in RAM. Each expires after 30 minutes idle or 24 hours from login. A fifth login replaces the least recently used session. Log out on the Device page to end one session. Password changes, removal, physical recovery and reboot end all sessions.

Hold BOOT (GPIO0) for 10 seconds while the device is running to clear the password. The status LED blinks when the erase succeeds. Wi-Fi, sensors and backends retain their settings.

The UI uses plain HTTP. Someone able to observe traffic on the network can read the login password and session cookie. OTA uses the same optional session guard and checks the firmware project name. Images have no cryptographic authenticity check.

## Routes

| Method | Path | Handler |
|--------|------|---------|
| `GET` / `POST` | `/login` | Show the password form or open a session |
| `POST` | `/logout` | End the current session |
| `POST` | `/config/password` | Set, change or remove the web password |
| `GET` | `/` | Overview page |
| `GET` | `/diagnostics` | Diagnostics page (includes live log console) |
| `GET` | `/logs/data` | Plain-text log buffer (polled by diagnostics page JS) |
| `GET` | `/assets/*` | Static assets (CSS, JS) |
| `GET` | `/favicon.ico` | Browser favicon (ICO binary) |
| `GET` | `/wifi-scan` | JSON Wi-Fi scan results (cached; non-blocking) |
| `POST` | `/wifi-scan` | Trigger a new async Wi-Fi scan (202 / 429) |
| `GET` / `POST` | `/config` | Device configuration page |
| `POST` | `/check-sntp` | SNTP server reachability check |
| `GET` / `POST` | `/sensors` | Sensor configuration page |
| `GET` / `POST` | `/backends` | Backend configuration page |
| `GET` | `/backends/air360-upload-secret` | Generate a new Air360 upload secret (JSON response) |
| `GET` | `/api/opensensemap/box-sensors` | Proxy the configured openSenseMap box document for sensor auto-mapping (JSON) |
| `GET` | `/api/gps-location` | Latest GPS coordinates from an active GPS sensor (JSON) |
| `POST` | `/ota` | Streamed firmware upload (raw `application/octet-stream` body) |
| `GET` | `/ota/status` | Current OTA state as JSON (used by the Device page progress UI and diagnostics) |
| `POST` | `/ota/rollback` | Force rollback to the previous OTA slot; requires `?confirm=yes` |

All HTML pages set `Content-Type: text/html; charset=utf-8`. JSON endpoints set `Content-Type: application/json`.

---

## Setup AP redirect

When the device is in `kSetupAp` mode (no station credentials, or station connection failed), `GET /`, `GET /sensors`, and `GET /backends` redirect with `302 Found` to `/config`. Navigation links on the config page are also hidden in this mode — only the Device page is shown. The Firmware Update card is part of `/config`, so an operator can still recover a device by flashing new firmware over the setup AP.

## Captive portal

When a client connects to the setup AP, the OS attempts a captive portal probe. The `nordesems/esp-captive-portal` component intercepts this: a DNS server resolves all hostnames to `192.168.4.1`, and a wildcard `/*` HTTP handler (registered last in `WebServer::start()`) redirects any unrecognised request to `/`. The result is that most phones and laptops surface a "sign in to network" prompt automatically and open the config page without the user having to type an IP address.

---

## Page: Overview (`/`)

Displays a read-only dashboard. Refreshed on every page load (no auto-refresh).

**Health pill** — aggregated top-level status rendered inline under the page heading. No separate panel. Possible labels and palettes:

| Label | Status key | Meaning |
|-------|------------|---------|
| `Healthy` | `healthy` | All applicable checks succeeded. |
| `Starting up` | `booting` | One or more checks are still inside their warmup window (e.g. SNTP not synced yet, sensors awaiting first sample). |
| `Degraded` | `degraded` | A check that previously reached `ok` regressed to `stale`. |
| `Offline` | `offline` | Station uplink is past its warmup window and not connected. |
| `Fault` | `fault` | A check is in `failed` state — explicit hardware/config error that will not self-heal. |
| `Setup` | `setup_required` | Station Wi-Fi credentials are not configured yet. |

Each individual check (`time_synced`, `sensors_reporting`, `uplink_available`, `backends_healthy`) follows the same lifecycle: `skipped` (not applicable), `pending` (still warming up), `ok`, `stale` (was ok, regressed), `failed` (never reached ok within its warmup window or hard error).

**Stats bar** — four cells:

| Stat | Content |
|------|---------|
| Mode | Network mode (`kStation` / `kSetupAp`) |
| Uplink | `wifi`, `cellular`, `cellular (connecting)`, or `offline`. When cellular is enabled it is always the primary uplink regardless of Wi-Fi state. |
| Uptime | Human-readable uptime since last boot |
| Boot Count | Total boot count from NVS |

**Connection section** — current connection details:
- Current date and time (UTC; shown from SNTP if synced, otherwise best-effort uptime-based estimate).
- Wi-Fi: SSID and current IP address (or `not connected`).
- Cellular (shown only when `cellular_enabled = 1`): PPP IP address, RSSI in dBm, and ping status (`ping ok` / `ping failed`). RSSI and ping are omitted when not available.

**Backends section** — one row per configured backend showing type, enabled state, last upload result, and last upload time.

**System section** — also shows a `Power gate` row while `power_gate_enabled = 1`: a `Passed` chip with the measured bus voltage and threshold, or a `Skipped` chip explaining why the gate did not run (no INA reading within the wait window, or no INA219/INA226 configured), plus the number and length of low-voltage deep sleeps that preceded this boot. See [power-gate.md](power-gate.md).

**Sensors section** — one row per configured sensor showing sensor type, runtime state, transport summary, and the latest reading values. When a one-shot maintenance action is in progress (or finished) the row shows a `Maintenance: <status>` line (e.g. `FRC: warming up (45s/120s)`); the same string is exposed as `maintenance_status` on each sensor object in the Raw Status JSON. See [sensors/maintenance-actions.md](sensors/maintenance-actions.md).

---

## Page: Diagnostics (`/diagnostics`)

Read-only troubleshooting page with runtime internals that are useful when the device appears unstable or memory-constrained.

The page currently shows:

- **Stats bar**: total available 8-bit heap, current free heap, minimum free heap seen since boot, and largest free block
- **Tasks**: FreeRTOS stack high watermark for the sensor task, upload task, and cellular task
- **Network Recovery**: current Wi-Fi mode / last Wi-Fi error, cellular reconnect counters, consecutive cellular failures, and PWRKEY cycle count
- **Application Logs**: live log console that polls `GET /logs/data` every 2 seconds and auto-scrolls to the bottom. Logs are captured via `esp_log_set_vprintf` into an 8 KB in-memory ring buffer (`log_buffer.cpp`). The hook writes to UART and the ring buffer in parallel; the buffer is installed at the very start of boot.
- **Raw Status JSON**: a pretty-printed, read-only console-style dump with build, health, sensor, backend, configuration-load, and diagnostics fields. The `config` object reports `load_source`, per-source load counters, `wrote_defaults`, and `last_error` for the device, cellular, sensor, and backend repositories. The cellular object includes `pwrkey_cycles_total`, `last_pwrkey_ms_ago`, and `consecutive_failures`; each sensor object includes `status`, `startup_phase` (`before_network` or `after_network`), `failures`, `next_retry_ms`, and `maintenance_status`. The top-level `power_gate` object (`enabled`, `outcome`, `threshold_mv`, `has_voltage`, `voltage_mv`, `sensor_id`, `wait_ms`, `prior_sleeps`, `last_sleep_s`, `detail`) records the boot-time power gate decision; see [power-gate.md](power-gate.md).
- **Copy JSON** button: copies the formatted JSON dump to the clipboard, with a manual-selection fallback if the browser clipboard API is unavailable

This page is intended for diagnostics and capacity checks, not for normal day-to-day operation.

---

## Page: Device Configuration (`/config`)

Form for network credentials, device identity, static IP, cellular modem, BLE, and boot-time power gate settings. Accessible in all network modes (including setup AP). Field constraints and validation rules are in [configuration-reference.md](configuration-reference.md#device-configuration-device_cfg). The network mode logic that determines when setup AP is active is in [network-manager.md](network-manager.md).

**Network and identity fields:**

| Field | Input | Notes |
|-------|-------|-------|
| Device name | `<input maxlength=31>` | Stored as `device_name` in `DeviceConfig` |
| Wi-Fi SSID | `<input maxlength=32>` | Empty = setup AP mode on next boot |
| Wi-Fi password | `<input type=password maxlength=63>` | Show/Hide toggle button; disabled when SSID is empty |
| SNTP server | `<input maxlength=63>` + Check SNTP button | Empty = use firmware default (`pool.ntp.org`) |

In `kSetupAp` mode, the SSID field also shows a **network selector** dropdown populated from a `GET /wifi-scan` request fired on page load. Selecting a network fills the SSID text input. The dropdown is hidden in station mode.

The **Check SNTP** button fires `POST /check-sntp` with the current input value and displays the result inline below the field. It does not submit the form.

**Static IP fields** (collapsed unless the Static IP switch is on):

| Field | Input | Notes |
|-------|-------|-------|
| Use static IP | `.switch` button + hidden `<input type=checkbox name=sta_use_static_ip>` | Switch shows/hides the section body; checkbox carries the value in POST |
| IP address | `<input maxlength=15>` | `sta_ip` in `DeviceConfig`; placeholder `192.168.1.100` |
| Subnet mask | `<input maxlength=15>` | `sta_netmask`; placeholder `255.255.255.0` |
| Gateway | `<input maxlength=15>` | `sta_gateway`; placeholder `192.168.1.1` |
| DNS server | `<input maxlength=15>` | `sta_dns`; placeholder `8.8.8.8`; empty = use gateway |

When `sta_ip` is not yet stored and the device is currently connected via DHCP, the IP, netmask, and gateway fields are **pre-filled from the current DHCP lease** (`esp_netif_get_ip_info` on `WIFI_STA_DEF`) to make it easier to convert an existing lease to a static assignment. DNS is pre-filled from the primary DNS server if available.

**Mobile Uplink fields** (collapsed unless the Mobile uplink switch is on):

| Field | Input | Notes |
|-------|-------|-------|
| Enable cellular | `.switch` button + hidden `<input type=checkbox name=cellular_enabled>` | Switch shows/hides the section body; checkbox carries the value in POST |
| APN | `<input maxlength=63>` | Required; pre-filled with `internet` when empty |
| Username | `<input maxlength=31>` | Optional; leave empty if carrier does not require it |
| Password | `<input type=password maxlength=63>` | Optional; Show/Hide toggle |
| SIM PIN | `<input type=password maxlength=7>` | Optional; leave empty if SIM has no PIN lock |
| Modem type | `<select name=cellular_modem_type>` | AT command dialect for the attached modem; SIM7600 is the default |
| Connectivity check host | `<input maxlength=63>` | IPv4 address to ping after PPP connects. Leave blank to disable probes |
| Wi-Fi debug window | `<input type=number min=0 max=3600>` | Seconds Wi-Fi station stays active alongside cellular after boot; `0` = disabled |

**BLE fields** (collapsed unless the BLE advertising switch is on):

| Field | Input | Notes |
|-------|-------|-------|
| Enable BLE advertising | `.switch` button + hidden `<input type=checkbox name=ble_advertise_enabled>` | Switch shows/hides the section body; checkbox carries the value in POST |
| Advertising interval | `<select>` | Stored as `ble_adv_interval_index`; options map to `100 ms`, `300 ms`, `1 s`, and `3 s` |

**Wi-Fi power save card:**

| Field | Input | Notes |
|-------|-------|-------|
| Wi-Fi power save | `.switch` button + hidden `<input type=checkbox name=wifi_power_save>` | Enables `WIFI_PS_MIN_MODEM` (modem sleep between DTIM beacons); station mode only; off by default |

**Power gate (INA) card** — rendered with the `hidden` attribute unless the sensor list contains an enabled INA219 or INA226 (`sensorTypeIsPowerMonitor()`); hidden inputs are still submitted, so stored values round-trip even while the card is not shown. The card body is collapsed unless the switch is on and starts with a hint showing the latest bus-voltage reading of the first enabled power monitor (`MeasurementStore::runtimeInfoForSensor`, value kind `kVoltageMv`) or "no reading yet".

| Field | Input | Notes |
|-------|-------|-------|
| Enable power gate | `.switch` button + hidden `<input type=checkbox name=power_gate_enabled>` | Switch shows/hides the section body; checkbox carries the value in POST |
| Start threshold | `<input type=number min=1000 max=36000>` | `power_gate_threshold_mv`; boot continues only when the INA bus voltage is at or above it |
| Sample wait | `<input type=number min=5 max=120>` | `power_gate_sample_wait_s`; longest wait for the first INA reading before the gate is skipped |
| First sleep | `<input type=number min=30 max=7200>` | `power_gate_sleep_base_s`; deep-sleep duration after the first low-voltage boot |
| Maximum sleep | `<input type=number min=30 max=7200>` | `power_gate_sleep_max_s`; cap for the doubling sleep duration; must be ≥ first sleep |

Unparsable numeric values fall back to the currently stored ones before validation, so a browser that submits an empty field cannot wipe a setting.

**Submit action:** `POST /config`
- Validates field lengths, password constraints, SNTP server characters, and power gate ranges server-side.
- Builds `DeviceConfig` and `CellularConfig`, validates both records, and saves `device_cfg` plus `cellular_cfg` with one NVS commit through `saveDeviceAndCellularConfig()`.
- Responds with "Configuration saved. Device is rebooting now." and schedules a short one-shot reboot task after the response has been sent; `esp_restart()` is not called from an ESP timer callback.
- On validation or save failure, re-renders the form with the submitted values preserved and an error notice. Runtime config pointers and status are updated only after the combined save succeeds.

---

## Page: Sensor Configuration (`/sensors`)

Sensor edits use a **two-phase staged commit** pattern. Field constraints, per-sensor address rules, and poll interval ranges are in [configuration-reference.md](configuration-reference.md#sensor-configuration-sensor_cfg).

1. Each form action (`add`, `update`, `delete`) modifies an in-memory **staged config** (`staged_sensor_config_`) and sets `has_pending_sensor_changes_ = true`. Nothing is written to NVS yet.
2. "Apply now" (`action=apply`) hands the staged config to `SensorConfigStore::replace()`, which merges firmware-owned fields, writes it to NVS, publishes it as the live config and bumps the configuration generation; the handler then calls `SensorManager::applyConfig()` with that generation — changes normally take effect immediately without a reboot. If the old sensor task does not acknowledge stop before its runtime timeout, the page reports that the config was saved but requires a reboot to apply.
3. "Discard pending changes" (`action=discard`) resets the staged config to the last saved config.

**Page header actions** — **Apply** and **Discard** buttons are always visible in the page `title-row` (rendered via `lead_html` in `renderPageDocument`). The notice area below the title row shows a staging summary message when `has_pending_sensor_changes_` is true.

**Sensor categories** — sensors are grouped into seven fixed categories:

| Category | Sensors | Multiple allowed |
|----------|---------|-----------------|
| Climate | BME280, BME680, DHT11, DHT22, DS18B20, HTU2X, SHT3X, SHT4X | No |
| Light | VEML7700, OPT3001 | No |
| Particulate Matter | SPS30, SDS011, PMSX003 | No |
| Dust Count | PPD42NS | No |
| Location | GPS (NMEA) | No |
| Gas | SCD30, SCD40, SCD41, LMP91000 AFE, MH-Z19B | Yes |
| Power | INA219, INA226 | No |

For single-sensor categories, the "Add sensor" form is hidden if the category already has one configured sensor. The Gas category allows multiple sensors simultaneously.

**Per-sensor card** — each configured sensor shows:
- Display name and runtime state chip (`kDeferred`, `kInitialized`, `kPolling`, `kAbsent`, `kError`, `kFailed`) in the card header alongside **Save** and **Remove** buttons
- Status block: transport summary (e.g., `I2C bus 0 @ 0x76`, `GPIO 4`), poll interval, queued sample count, consecutive failure count, and next retry uptime when backing off; latest reading values
- Edit form (model selector, poll interval, I2C address selector, UART port selector, or GPIO pin selector)
- Calibration checkbox, rendered server-side only for sensor types whose descriptor sets `supports_startup_calibration` (currently SCD30, SCD40, and SCD41, labelled "Automatic self-calibration (ASC)"). It maps to the `startup_calibration` field; the driver applies it on the next `init()`. Unlike the transport selectors this control is not JS-toggled by the model selector — it is only present when the rendered sensor already advertises the capability, so calibration on a freshly added sensor is enabled by saving the sensor first and then ticking the checkbox on its card.
- "Run on next boot" maintenance-action selector (`maintenance_action`), rendered server-side only for sensor types whose descriptor advertises one-shot maintenance actions (SCD30/SCD40/SCD41 → forced recalibration; SPS30 → fan cleaning). It maps to the `pending_maintenance_action` field. The action runs once after the next apply/reboot and is then cleared automatically, so the selector returns to "None"; live progress (e.g. "FRC: warming up (45s/120s)") is shown as a hint beneath the selector. Like the calibration checkbox it is present only when the rendered sensor already advertises the capability. See [sensors/maintenance-actions.md](sensors/maintenance-actions.md).
- Sensors are always expanded; there is no collapse/expand toggle

**Model selector behaviour** — when the sensor type is changed within a form, JavaScript updates the visible I2C address selector, UART port selector, or GPIO pin selector to match the new sensor's transport type. I2C address, UART port, and GPIO pin options come from the selected sensor descriptor; the current binding is preserved when it is still valid, otherwise the descriptor default or first allowed GPIO pin is selected. The UART selector shows the RX/TX pins for the selected UART port.

**POST `/sensors` actions:**

| `action` value | Effect |
|---------------|--------|
| `add` | Creates a new `SensorRecord`, assigns next ID, stages it |
| `update` | Updates the existing record with matching `sensor_id`, stages it |
| `delete` | Removes the record by `sensor_id`, stages the deletion |
| `apply` | `SensorConfigStore::replace()` (merge, NVS write, publish, new generation), then `applyConfig()`; reports runtime apply failure if the old task cannot stop |
| `discard` | Resets staged config to last saved config |

Category uniqueness is enforced at stage time — staging a second sensor in a single-sensor category returns an error.

When there are no pending staged changes, `handleSensors()` re-syncs the staged buffer from the live config on each request. This reflects firmware-owned changes the operator did not make — in particular a one-shot maintenance action the sensor manager cleared after it ran — so the "Run on next boot" selector returns to "None" instead of lingering as a stale, re-appliable value. The re-sync is skipped while edits are pending so unsaved selections are preserved.

Alongside the staged buffer the server keeps `staged_sensor_base_`, the live config the edits started from. On Apply, the sensor task finishes its current operation and records any maintenance completion before `SensorConfigStore` compares each record's `pending_maintenance_action` with the base: if the operator did not change it, the live value wins, so an action that completed while edits were pending is not re-armed by the stale staged copy; an explicit new selection is kept.

---

## Page: Backend Configuration (`/backends`)

A single form containing upload settings and one card per backend type.

**Upload settings panel** — `upload_interval_ms` numeric input (range 30 000–3 600 000 ms). Validated server-side.

**Backend cards** — one card per registered backend, in registry order (`Air360 API`, `Sensor.Community`, `openSenseMap`, `Custom Upload`, `InfluxDB`):
- Enabled checkbox — toggling it dims the card via JavaScript and disables the rest of the card controls until re-enabled.
- Project links — Sensor.Community links to `https://sensor.community/`; Air360 API links to `https://github.com/serber/air360`.
- Map links — when coordinates are saved, each card shows its own `Maps` link: the Air360 API card links to `https://air360.ru/map#15/<latitude>/<longitude>`; the Sensor.Community card links to `https://maps.sensor.community/#15/<latitude>/<longitude>`. Cards without saved coordinates show no map link.
- `Use HTTPS` checkbox — enabled by default for new configs; saving updates the stored protocol.
- `Sensor.Community` and `Air360 API`: endpoint label — shows the configured backend address without the protocol prefix and without `:443` / `:80` when that port is the protocol default.
- `Custom Upload` and `InfluxDB`: editable `Use HTTPS`, `Host`, `Path`, and `Port` fields. The browser updates an empty or standard port field between `443` and `80`; custom ports are preserved.
- `InfluxDB`: editable `User`, `Password`, and `Measurement` fields.
- `Air360 API` only: `Latitude` and `Longitude` numeric inputs (`step="any"`, required) plus an `Altitude (m above sea level)` numeric input (`step="any"`, optional; empty or `0` means not set), followed by an embedded OpenStreetMap/MapLibre picker. Clicking the map updates the latitude/longitude fields; editing those fields moves the map marker. The numeric fields remain the submitted source of truth and are persisted in the `BackendRecord`. The server rejects non-finite input (`nan`, `inf`, `1e999`) and out-of-range coordinates. Upload cycles are blocked until both latitude and longitude are non-zero. When the backends page loads, JavaScript calls `GET /api/gps-location`; if a GPS sensor has a fix, the coordinate fields are pre-filled automatically (when empty) or a **Use GPS** button appears in the map status area (when fields already have saved values).
- `Air360 API` only: upload secret UI. When no secret is stored, the page shows an empty `Upload secret` textarea plus **Generate** button; the button calls `/backends/air360-upload-secret` and fills the textarea with a locally generated secret. When a secret already exists, the page shows `Configured` with a masked preview and keeps the replacement textarea hidden/disabled until the user presses **Change**.
- Sensor.Community only: read-only **Sensor ID** display showing the device's `short_device_id`; users must register this value as their sensor ID in the sensor.community personal account.
- `openSenseMap` only: a `Platform` dropdown (`Classic` → `api.opensensemap.org` + `/boxes/{sensebox_id}/data`; `Next-gen` → `staging.opensensemap.org` + `/api/boxes/{sensebox_id}/data`), a required `senseBox ID` text input (16–31 char alphanumeric box ID from the box URL), and an optional `Access token` text input (required for boxes with authentication enabled). There is no editable host/path or port field — the dropdown sets host and path, the `Use HTTPS` checkbox sets the protocol (and thus the default port 443/80), and `{sensebox_id}` in the path is substituted with the box ID at request time.
- `openSenseMap` only: a **Sensor mapping** section. Measurements are posted with openSenseMap's canonical API keyed by sensor ID, so each device reading must be bound to a box sensor ID. The section renders one 24-character-hex input per **live** `(sensor model, phenomenon)` reading — the set is derived from the measurement store joined to the runtime sensor list, so a reading only appears once its sensor has produced at least one sample. Each input's field name is `osemmap-<sensor_type>-<value_kind>` (numeric enum values). A **Fetch sensors from openSenseMap** button calls `GET /api/opensensemap/box-sensors`; the returned box document's `sensors[]` are matched to each reading by `title`/`sensorType` and the sensor-ID inputs are pre-filled. Readings left blank are not uploaded. The mapping is available even when the backend is disabled.
- Upload status summary (last result, last upload timestamp).

**Submit action:** `POST /backends`
- Validates upload interval.
- Reads enabled state from checkboxes (unchecked = absent from form body = `enabled = 0`).
- Updates `Sensor.Community` and `Air360 API` by changing the stored protocol; host and path stay in dedicated config fields.
- Validates and stores `Custom Upload` in the common backend HTTP fields (`host`, `path`, `port`, `use_https`).
- Validates and stores `InfluxDB` in the common backend HTTP fields (`host`, `path`, `port`, `use_https`, `username`, `password`) plus `measurement_name`.
- Sets the `openSenseMap` host and path from the `Platform` dropdown (classic vs next-gen), and validates and stores the senseBox ID (16–31 char alphanumeric) and access token (printable non-space ASCII) in the `BackendRecord`; protocol comes from the HTTPS checkbox and the port defaults from it.
- Parses the `osemmap-<sensor_type>-<value_kind>` inputs into the openSenseMap sensor-ID mapping table. Each non-empty value must be exactly 24 hexadecimal characters; blank inputs mean the reading is unmapped. This runs regardless of whether the openSenseMap backend is enabled.
- Empty editable port fields save as the selected protocol default. Request URLs omit `:443` for HTTPS and `:80` for HTTP.
- Validates the form and stops the upload task before saving. One `upload_cfg` record contains the backend list, Air360 upload secret, and openSenseMap mappings. On success the new settings take effect without a reboot. On a write failure that leaves the previous record in place, the previous upload task configuration resumes.

### Section: Firmware update (on `/config`)

The Device page renders a "Firmware update" card at the bottom that lets an operator install a new firmware image without USB access. The card shows the running version, the active OTA slot, and the inactive (target) slot. A file picker submits the chosen `.bin` directly to `POST /ota`; the browser drives the progress bar locally from `XMLHttpRequest.upload.onprogress` rather than polling the device (the single esp_http_server task is busy streaming the body and concurrent status polls would just queue behind it). After a successful commit the device schedules `esp_restart()` and the card reloads the page.

The card is reachable in both station mode and setup-AP mode — `/config` is the only navigable page in setup-AP, so a device with broken station credentials can still be recovered by flashing replacement firmware over the Lab AP.

The runtime behaviour (state machine, partition selection, rollback) is owned by `OtaService`; see `firmware/main/src/ota_service.cpp` and the implemented OTA ADR in `docs/firmware/adr/`.

### `POST /ota`

Accepts `application/octet-stream` request bodies. The handler:

1. Rejects requests without a positive `Content-Length` (`400`).
2. Rejects requests larger than 4 MB (`413`).
3. Calls `OtaService::begin(content_length)`; returns `409 Conflict` if a transfer is already in progress or a committed update is waiting for its deferred reboot.
4. Streams the body in 4 KB chunks via `httpd_req_recv`, calling `OtaService::writeChunk()` each time. Up to 5 consecutive socket timeouts are tolerated before the transfer aborts.
5. Calls `OtaService::commitAndScheduleReboot()`. On success the response is JSON `state=success`; on any failure the response is a JSON OTA status with the failure reason and an appropriate HTTP status code.

### `GET /ota/status`

Returns the OTA `snapshot()` as JSON:

```json
{
  "state": "in_progress",
  "bytes_written": 1048576,
  "content_length": 1245184,
  "running_version": "v0.4.2",
  "running_slot": "ota_0",
  "target_slot": "ota_1",
  "target_slot_size": 6291456,
  "pending_version": "",
  "rollback_armed": false,
  "error": ""
}
```

`state` is one of `idle`, `in_progress`, `success`, `error`. `rollback_armed` is `true` when the running image is in `ESP_OTA_IMG_PENDING_VERIFY`; it flips to `false` after `OtaService::confirmRunningImage()` runs successfully at the end of boot. The Device page only consults this endpoint to render the initial card state on page load — progress during an upload comes from the browser's local upload events, not from polling.

### `POST /ota/rollback`

Forces the running image to be marked invalid and reboots back to the previous slot. To prevent accidents the endpoint requires `?confirm=yes` in the query string; without it the response is `400 Bad Request`. Calls `esp_ota_mark_app_invalid_rollback_and_reboot()` — on success the device reboots and the request never receives a body; on failure the response is JSON with the ESP-IDF error name — `409 Conflict` while a transfer is running or a committed update awaits its reboot, `500` otherwise.

---

## Endpoint: `/wifi-scan`

The Wi-Fi scan endpoint uses an async, event-driven model. Scans run on the `air360_net` worker task and complete via `WIFI_EVENT_SCAN_DONE`. The HTTP handlers never block waiting for a scan to finish.

### `GET /wifi-scan`

Returns the **cached** scan result immediately, regardless of whether a scan is in progress. The response always includes:

- `X-Scan-Age: <seconds>` — seconds since the last successful scan (`"none"` if no scan has run yet)
- `Content-Type: application/json`
- `Cache-Control: no-store`

Response body:

```json
{
  "networks": [
    { "ssid": "MyNetwork", "rssi": -62 },
    { "ssid": "OtherNet",  "rssi": -78 }
  ],
  "last_scan_uptime_ms": 12345,
  "scan_in_progress": false,
  "last_scan_error": ""
}
```

When `scan_in_progress` is `true`, the cached `networks` list is from the previous scan. Clients should poll `GET /wifi-scan` until `scan_in_progress` becomes `false` to see fresh results. Duplicate SSIDs and hidden networks (empty SSID) are filtered by `NetworkManager` before storing.

### `POST /wifi-scan`

Triggers a new async Wi-Fi scan. Returns immediately — the scan runs in the background and results become available via `GET /wifi-scan`.

| Condition | Status | Body |
|-----------|--------|------|
| Scan started | `202 Accepted` | `{"scanning":true}` |
| Scan already running | `429 Too Many Requests` | `{"scanning":true}` |
| WiFi not ready | `503 Service Unavailable` | `{"error":"<reason>"}` |

A scan started by `startLabAp()` at boot (when the device enters setup AP mode) counts as an in-progress scan for the purposes of the 429 response. The client should call `GET /wifi-scan` and wait for `scan_in_progress: false` before retrying.

---

## Endpoint: `/check-sntp`

`POST /check-sntp` performs a runtime reachability check for a candidate NTP server. The request body is form-encoded: `server=<hostname>`. The response is JSON.

**Success:**
```json
{ "success": true }
```

**Failure:**
```json
{ "success": false, "error": "<reason>" }
```

| `error` value | Meaning |
|---------------|---------|
| `invalid_input` | Server string is empty, too long, or contains invalid characters |
| `not_connected` | Device has no connected uplink (station Wi-Fi or cellular PPP) |
| `busy` | A background time sync (or another check) currently owns the SNTP client; retry shortly |
| `request_timeout` | The device timed out while receiving the form body |
| `sync_failed` | SNTP init failed or server did not respond within the timeout |

The check takes the SNTP lifecycle lock shared with background time sync (non-blocking; `busy` if held), deinitialises the existing SNTP session (if any), and initialises a temporary one with the test server. Whatever the outcome, the temporary client is then deinitialised; if a background client was running before the check it is re-created with the configured server, so the diagnostic server never replaces the device's SNTP source. A successful check still marks time as synchronized.

This endpoint does not modify stored configuration. Use `POST /config` followed by a reboot to persist the server.

---

## Endpoint: `/api/gps-location`

`GET /api/gps-location` returns the latest GPS fix from whichever configured sensor has a `kLatitudeDeg` and `kLongitudeDeg` reading in the `MeasurementStore`.

**Fix available:**
```json
{ "lat": 55.751244, "lon": 37.617816, "alt": 200.0 }
```

**Fix available, altitude not reported by sensor:**
```json
{ "lat": 55.751244, "lon": 37.617816, "alt": null }
```

**No GPS sensor configured or no fix yet:**
```json
{ "lat": null, "lon": null, "alt": null }
```

The `/backends` page JavaScript calls this endpoint when the Air360 API card map initialises. If the returned coordinates are valid and the latitude/longitude inputs are empty (no saved location), the fields are auto-filled and the map marker is placed. If the inputs already hold saved values, a **Use GPS** button appears in the map status area; clicking it replaces the inputs with GPS coordinates and repositions the marker.

---

## Endpoint: `/api/opensensemap/box-sensors`

`GET /api/opensensemap/box-sensors` supports the openSenseMap sensor auto-mapping button. The device server-side fetches the configured box document (`GET {scheme}://{host}/[api/]boxes/{sensebox_id}`, derived from the stored ingest endpoint by substituting the box ID and dropping the trailing `/data`), sending the box access token in `Authorization` and `x-osem-device-api-key` when configured. On success it forwards the box JSON **verbatim** (the browser extracts `sensors[]`); the device does not parse it.

Errors are reported as `{ "error": "..." }` with a non-2xx status: `400` when the openSenseMap backend or senseBox ID is not configured, `502` when the upstream request fails or returns a non-2xx status (for example, a `useAuth` box with a missing/invalid token). The `/backends` page JavaScript matches each returned box sensor to a mapping input by `title` (against the phenomenon) and `sensorType` (against the sensor model) and pre-fills the sensor-ID fields.

---

## Static assets (`/assets/*` and `/favicon.ico`)

CSS (`air360.css`) and JavaScript (`air360.js`) are served from `/assets/air360.css` and `/assets/air360.js`. The browser favicon is served from `/favicon.ico` (`image/x-icon`). All three are compiled into the firmware binary via `EMBED_TXTFILES` / `EMBED_FILES` in `CMakeLists.txt` and exposed through linker symbols in `web_assets.cpp`. Asset lookup is centralised in `findEmbeddedWebAsset()`. Requests to unrecognised asset paths return HTTP 404.

The CSS uses a token-based design system with full light/dark theme support (`[data-theme="dark"]` on `<html>`). Theme preference is stored in `localStorage` under `air360-theme` and restored before first paint by `air360.js`. No external font or library CDN is used — all fallbacks are system fonts.

---

## JavaScript behaviour

`air360.js` wraps all code in an IIFE. Theme restoration runs immediately (before `DOMContentLoaded`) to avoid a flash of unstyled content. Click delegation and switch initialisation run inside `DOMContentLoaded`.

| Feature | Mechanism |
|---------|-----------|
| **Theme toggle** | `#theme-toggle` button toggles `data-theme="dark"` on `<html>` and persists to `localStorage`. |
| **Switch buttons** | Buttons with `.switch[data-drives-checkbox="name"]` toggle `.on`, show/hide the element identified by `data-reveals`, and sync a hidden `<input type="checkbox" name="name">`. The checkbox dispatches a `change` event so existing sync functions (`syncStaticIpFields`, `syncCellularFields`, `syncBleFields`) still fire. Initialised from the server-rendered checkbox `checked` attribute. |
| **Dirty tracking** | Forms with `data-dirty-track` mark their parent panel with `panel--dirty` when any field changes. A `beforeunload` guard warns if unsaved changes exist when leaving the page. |
| **Sensor form sync** | When the sensor type `<select>` changes, the I2C address selector, UART port selector, or GPIO pin selector is shown/hidden. I2C, UART, and GPIO options come from descriptor allowed lists. |
| **Config form sync** | When the Wi-Fi SSID field is cleared, the password field is disabled and the hint text updates. |
| **Wi-Fi network selector** | On the config page, `loadWifiNetworks()` calls `GET /wifi-scan`, populates the SSID `<select>`, and — if a `.wifi-menu-list` element is present — also populates the custom picker. Selecting a `.wifi-option` updates the hidden `<select>` value. |
| **Check SNTP** | On the config page, `checkSntp()` fires `POST /check-sntp` with the current SNTP server input value and displays the result in an inline status span. |
| **Backend card sync** | The enabled checkbox toggles the `panel--inactive` CSS class on the backend card panel. |
| **Air360 coordinate map** | The `/backends` page loads local MapLibre assets and OpenStreetMap tiles. The map is progressive enhancement for the Air360 API latitude/longitude fields; if tiles or JavaScript fail, manual coordinate entry still works. On map init, `GET /api/gps-location` is called; if a fix is available the empty coordinate fields are auto-filled, or a **Use GPS** button is shown when fields already have values. |
| **Confirm dialogs** | Forms with `data-confirm` show a `window.confirm()` dialog before submitting (used for Apply, Discard, Delete, and Save-and-reboot). |
| **Password visibility** | Buttons with `data-toggle-pw="id"` (new) or `data-secret-toggle="id"` (legacy) toggle `input.type` between `"password"` and `"text"`. |

No external libraries are used. The script is plain ES2020.

---

## Template rendering

HTML pages are assembled server-side using a simple `{{PLACEHOLDER}}` substitution engine (`renderTemplate` / `renderPageDocument`). Templates live in `firmware/main/webui/` and are compiled into the binary as C string literals. All user-supplied values passed into templates are HTML-escaped before substitution to prevent injection.

The page shell (navigation, `<head>`, layout wrapper) is generated by `renderPageDocument()`, which takes an active page key to highlight the correct navigation link. The generated `<body>` element receives a `data-page` attribute (`overview`, `device`, `sensors`, `backends`, `diagnostics`) that can be used as a CSS hook. The top navigation bar is rendered server-side as `<header class="topnav">` containing a `<div class="topnav-inner">` that constrains brand, nav links, and theme toggle to the same 80 % / 1200 px column as the page content; it does not depend on client-side JavaScript to render. On narrow viewports the nav links stack vertically below the brand. Each page emits a `.crumb` (uppercase section label) and `<h1 class="page-title">` in a `.page-header` wrapper above the template content. Pages with a primary form action (Device Configuration, Backends, Sensor Configuration) place their submit button(s) in the `.title-row` alongside the heading via the `lead_html` parameter of `renderPageDocument()`.
