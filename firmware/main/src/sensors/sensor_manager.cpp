#include "air360/sensors/sensor_manager.hpp"

#include <algorithm>
#include <array>
#include <cinttypes>
#include <cstdio>
#include <cstdint>
#include <limits>
#include <string>
#include <utility>

#include "air360/time_utils.hpp"
#include "esp_err.h"
#include "esp_log.h"
#include "esp_task_wdt.h"

namespace air360 {

namespace {

constexpr char kTag[] = "air360.sensor";
// First re-init retry after 1 s catches transient bus-settle issues quickly.
constexpr std::uint32_t kInitBackoffBaseMs = 1000U;
// Stop exponential growth at 5 min so failed sensors do not wake the task too
// often, but still retry eventually after long outages.
constexpr std::uint32_t kInitBackoffCapMs = 5U * 60U * 1000U;
// Eight shifts already exceed the 5 min cap, so further growth is wasted.
constexpr std::uint32_t kInitBackoffShiftCap = 8U;
// After 16 consecutive failures the sensor is treated as operator-visiblely
// broken and automatic retries stop until config is rebuilt.
constexpr std::uint32_t kSensorFailureStopThreshold = 16U;
// Soft poll failures retry after at most 5 s to absorb short bus glitches
// without tearing down a driver that was otherwise healthy.
constexpr std::uint64_t kSoftPollRetryDelayMs = 5000U;
// While a one-shot maintenance action is running, poll its sensor at least this
// often so the driver's state machine advances independently of the (possibly
// much longer) configured poll interval. Without this, a time-based action like
// SCD30 FRC could never accumulate its warm-up window on a slow-polling sensor.
constexpr std::uint64_t kMaintenanceActivePollIntervalMs = 5000U;
// 250 ms loop cadence is fast enough for 1 s retry granularity while keeping
// the manager mostly idle between scheduled sensor actions.
constexpr TickType_t kManagerLoopDelay = pdMS_TO_TICKS(250);
// For the first kWarmupDurationMs after a sensor becomes eligible (task start
// for kBeforeNetwork sensors, the after-network release for the rest) it is
// polled at this interval so the device reaches a healthy (measured) state
// quickly. Readings taken during warmup are NOT queued for upload — they only
// update the latest-measurement snapshot used by the status page and diagnostics.
constexpr std::uint64_t kWarmupDurationMs = 60'000U;
constexpr std::uint64_t kWarmupPollIntervalMs = 5'000U;
// 6 KB covers the driver registry walk plus per-sensor error formatting.
constexpr uint32_t kManagerTaskStackSize = 6144U;
// Run above idle so scheduled polls are not delayed by background maintenance.
constexpr UBaseType_t kManagerTaskPriority = 5U;
// Stop should complete within one short loop iteration plus driver cleanup.
constexpr std::uint32_t kStopTimeoutMs = 5000U;

std::uint32_t initBackoffDelayMs(std::uint32_t consecutive_failures) {
    const std::uint32_t shift =
        std::min<std::uint32_t>(consecutive_failures, kInitBackoffShiftCap);
    const std::uint32_t delay = kInitBackoffBaseMs << shift;
    return std::min(delay, kInitBackoffCapMs);
}

SensorRuntimeState classifyFailureState(esp_err_t err) {
    if (err == ESP_ERR_NOT_FOUND ||
        err == ESP_ERR_INVALID_RESPONSE ||
        err == ESP_ERR_TIMEOUT) {
        return SensorRuntimeState::kAbsent;
    }

    return SensorRuntimeState::kError;
}

std::string errorText(const SensorDriver& driver, esp_err_t err) {
    const std::string driver_error = driver.lastError();
    if (!driver_error.empty()) {
        return driver_error;
    }

    return esp_err_to_name(err);
}

std::string bindingSummary(const SensorRecord& record) {
    char buffer[64];
    switch (record.transport_kind) {
        case TransportKind::kI2c:
            std::snprintf(
                buffer,
                sizeof(buffer),
                "i2c%u @ 0x%02x",
                static_cast<unsigned>(record.i2c_bus_id),
                static_cast<unsigned>(record.i2c_address));
            return buffer;
        case TransportKind::kAnalog:
            std::snprintf(
                buffer,
                sizeof(buffer),
                "GPIO %d",
                static_cast<int>(record.analog_gpio_pin));
            return buffer;
        case TransportKind::kGpio:
            std::snprintf(
                buffer,
                sizeof(buffer),
                "GPIO %d",
                static_cast<int>(record.analog_gpio_pin));
            return buffer;
        case TransportKind::kUart:
            std::snprintf(
                buffer,
                sizeof(buffer),
                "uart%u RX%d TX%d @ %u",
                static_cast<unsigned>(record.uart_port_id),
                static_cast<int>(record.uart_rx_gpio_pin),
                static_cast<int>(record.uart_tx_gpio_pin),
                static_cast<unsigned>(record.uart_baud_rate));
            return buffer;
        case TransportKind::kUnknown:
        default:
            return "unbound";
    }
}

struct ClaimedUartBinding {
    std::uint8_t port_id = 0U;
    std::int16_t rx_pin = -1;
    std::int16_t tx_pin = -1;
    std::uint32_t baud_rate = 0U;
    std::uint32_t owner_id = 0U;
    std::string owner_name;
};

const ClaimedUartBinding* findClaimedUartBinding(
    const std::vector<ClaimedUartBinding>& claims,
    const SensorRecord& record) {
    for (const auto& claim : claims) {
        if (claim.port_id == record.uart_port_id &&
            claim.rx_pin == record.uart_rx_gpio_pin &&
            claim.tx_pin == record.uart_tx_gpio_pin &&
            claim.baud_rate == record.uart_baud_rate) {
            return &claim;
        }
    }

    return nullptr;
}

}  // namespace

SensorManager::SensorManager() {
    mutex_ = xSemaphoreCreateMutexStatic(&mutex_buffer_);
    lifecycle_events_ = xEventGroupCreateStatic(&lifecycle_events_buffer_);
}

void SensorManager::setMeasurementStore(MeasurementStore& measurement_store) {
    measurement_store_ = &measurement_store;
}

void SensorManager::setMaintenanceActionClearedHandler(MaintenanceActionClearedFn handler) {
    maintenance_action_cleared_handler_ = std::move(handler);
}

esp_err_t SensorManager::applyConfig(
    const SensorConfigList& config,
    std::uint32_t config_generation,
    const PersistConfigFn& persist) {
    const esp_err_t stop_err = stopTask();
    if (stop_err != ESP_OK) {
        ESP_LOGE(
            kTag,
            "Sensor reconfigure aborted: previous task did not stop within %" PRIu32 " ms",
            kStopTimeoutMs);
        return stop_err;
    }

    // Let the old task finish and publish any maintenance completion before merging.
    if (persist) {
        const esp_err_t persist_err = persist(config_generation);
        if (persist_err != ESP_OK) {
            lock();
            const esp_err_t restart_err = startLocked();
            unlock();
            if (restart_err != ESP_OK) {
                ESP_LOGE(kTag, "Failed to resume previous sensor config: %s", esp_err_to_name(restart_err));
            }
            return persist_err;
        }
    }

    uart_port_manager_.shutdown();
    const esp_err_t i2c_err = i2c_bus_manager_.init();
    if (i2c_err != ESP_OK) {
        ESP_LOGE(kTag, "I2C bus manager init failed: %s", esp_err_to_name(i2c_err));
    }

    std::vector<ManagedSensor> next_sensors = buildManagedSensors(config);

    if (measurement_store_ != nullptr) {
        std::array<std::uint32_t, kMaxConfiguredSensors> active_ids{};
        std::size_t active_count = 0U;
        for (const auto& sensor : next_sensors) {
            if (sensor.runtime.enabled && active_count < active_ids.size()) {
                active_ids[active_count++] = sensor.runtime.id;
            }
        }
        measurement_store_->retainLatestMeasurements(active_ids.data(), active_count);
    }

    lock();
    sensors_ = std::move(next_sensors);
    config_generation_ = config_generation;
    const esp_err_t start_err = startLocked();
    unlock();
    return start_err;
}

std::vector<SensorManager::ManagedSensor> SensorManager::buildManagedSensors(
    const SensorConfigList& config) {
    SensorRegistry registry;
    const std::uint64_t now_ms = uptimeMilliseconds();
    const bool after_network_released =
        after_network_released_.load(std::memory_order_acquire);
    std::vector<ManagedSensor> sensors;
    std::vector<ClaimedUartBinding> claimed_uart_bindings;
    sensors.reserve(config.sensor_count);
    claimed_uart_bindings.reserve(config.sensor_count);

    for (std::size_t index = 0; index < config.sensor_count; ++index) {
        const SensorRecord& record = config.sensors[index];
        const SensorDescriptor* descriptor = registry.findByType(record.sensor_type);

        ManagedSensor managed;
        managed.record = record;
        managed.descriptor = descriptor;
        managed.runtime.id = record.id;
        managed.runtime.enabled = record.enabled != 0U;
        managed.runtime.sensor_type = record.sensor_type;
        managed.runtime.transport_kind = record.transport_kind;
        managed.runtime.type_key =
            descriptor != nullptr ? descriptor->type_key : std::string("unknown");
        managed.runtime.type_name =
            descriptor != nullptr ? descriptor->display_name : std::string("Unknown sensor");
        managed.runtime.binding_summary = bindingSummary(record);
        managed.runtime.poll_interval_ms = record.poll_interval_ms;
        managed.runtime.startup_phase = descriptor != nullptr
                                            ? descriptor->startup_phase
                                            : SensorStartupPhase::kAfterNetwork;
        const bool phase_open =
            managed.runtime.startup_phase == SensorStartupPhase::kBeforeNetwork ||
            after_network_released;

        if (!managed.runtime.enabled) {
            managed.runtime.state = SensorRuntimeState::kDisabled;
        } else if (descriptor == nullptr) {
            managed.runtime.state = SensorRuntimeState::kUnsupported;
            managed.runtime.last_error = "Unsupported sensor type";
        } else if (!registry.supportsTransport(*descriptor, record.transport_kind)) {
            managed.runtime.state = SensorRuntimeState::kUnsupported;
            managed.runtime.last_error = "Unsupported transport for selected sensor";
        } else if (!descriptor->driver_implemented || descriptor->create_driver == nullptr) {
            managed.runtime.state = SensorRuntimeState::kConfigured;
        } else if (record.transport_kind == TransportKind::kUart) {
            const ClaimedUartBinding* claim =
                findClaimedUartBinding(claimed_uart_bindings, record);
            if (claim != nullptr) {
                managed.runtime.state = SensorRuntimeState::kError;
                managed.runtime.last_error =
                    "UART binding conflicts with enabled sensor " + claim->owner_name +
                    " (#" + std::to_string(claim->owner_id) + ").";
            } else {
                claimed_uart_bindings.push_back(
                    ClaimedUartBinding{
                        record.uart_port_id,
                        record.uart_rx_gpio_pin,
                        record.uart_tx_gpio_pin,
                        record.uart_baud_rate,
                        record.id,
                        managed.runtime.type_name,
                    });
                managed.driver = descriptor->create_driver();
                if (!managed.driver) {
                    managed.runtime.state = SensorRuntimeState::kError;
                    managed.runtime.last_error = "Failed to allocate sensor driver.";
                } else {
                    markDriverPending(managed, phase_open, now_ms);
                }
            }
        } else {
            managed.driver = descriptor->create_driver();
            if (!managed.driver) {
                managed.runtime.state = SensorRuntimeState::kError;
                managed.runtime.last_error = "Failed to allocate sensor driver.";
            } else {
                markDriverPending(managed, phase_open, now_ms);
            }
        }

        sensors.push_back(std::move(managed));
    }

    return sensors;
}

void SensorManager::markDriverPending(
    ManagedSensor& managed,
    bool phase_open,
    std::uint64_t now_ms) {
    managed.driver_ready = false;
    managed.runtime.last_error.clear();
    if (phase_open) {
        managed.runtime.state = SensorRuntimeState::kConfigured;
        managed.next_init_allowed_ms = now_ms;
        managed.next_action_time_ms = now_ms;
        managed.eligible_since_ms = now_ms;
    } else {
        // Parked until releaseAfterNetworkPhase(); the task skips sensors whose
        // eligible_since_ms is still 0.
        managed.runtime.state = SensorRuntimeState::kDeferred;
        managed.next_init_allowed_ms = 0U;
        managed.next_action_time_ms = 0U;
        managed.eligible_since_ms = 0U;
    }
}

void SensorManager::releaseAfterNetworkPhase() {
    const std::uint64_t now_ms = uptimeMilliseconds();
    std::size_t released = 0U;

    lock();
    after_network_released_.store(true, std::memory_order_release);
    for (auto& sensor : sensors_) {
        if (sensor.driver == nullptr || sensor.eligible_since_ms != 0U) {
            continue;
        }
        sensor.eligible_since_ms = now_ms;
        sensor.next_init_allowed_ms = now_ms;
        sensor.next_action_time_ms = now_ms;
        sensor.runtime.state = SensorRuntimeState::kConfigured;
        ++released;
    }
    const TaskHandle_t task = task_;
    unlock();

    ESP_LOGI(
        kTag,
        "After-network phase released: %u sensor(s) start now; warmup polling at %" PRIu64
        " ms for %" PRIu64 " ms per sensor",
        static_cast<unsigned>(released),
        kWarmupPollIntervalMs,
        kWarmupDurationMs);
    if (released > 0U && task != nullptr) {
        // Wake the polling loop early; the notification carries no state.
        xTaskNotifyGive(task);
    }
}

esp_err_t SensorManager::stop() {
    const esp_err_t err = stopTask();
    if (err == ESP_OK) {
        uart_port_manager_.shutdown();
    }
    return err;
}

esp_err_t SensorManager::stopTask() {
    lock();
    const TaskHandle_t task = task_;
    if (task != nullptr) {
        stop_requested_.store(true, std::memory_order_release);
        xTaskNotifyGive(task);
    }
    unlock();

    if (task != nullptr) {
        const EventBits_t bits = xEventGroupWaitBits(
            lifecycle_events_,
            kTaskStoppedBit,
            pdTRUE,
            pdFALSE,
            pdMS_TO_TICKS(kStopTimeoutMs));
        // Acknowledge the stop only after the worker releases the manager mutex.
        lock();
        const bool still_running = task_ != nullptr;
        stop_requested_.store(false, std::memory_order_release);
        unlock();
        if ((bits & kTaskStoppedBit) == 0U && still_running) {
            ESP_LOGE(
                kTag,
                "Timed out waiting for sensor manager task to stop (%" PRIu32 " ms)",
                kStopTimeoutMs);
            return ESP_ERR_TIMEOUT;
        }
    }

    return ESP_OK;
}

std::vector<SensorRuntimeInfo> SensorManager::sensors() const {
    lock();
    std::vector<SensorRuntimeInfo> snapshot;
    snapshot.reserve(sensors_.size());
    for (const auto& sensor : sensors_) {
        snapshot.push_back(sensor.runtime);
    }
    unlock();
    return snapshot;
}

std::size_t SensorManager::configuredCount() const {
    lock();
    const std::size_t count = sensors_.size();
    unlock();
    return count;
}

std::size_t SensorManager::enabledCount() const {
    lock();
    std::size_t count = 0U;
    for (const auto& sensor : sensors_) {
        if (sensor.runtime.enabled) {
            ++count;
        }
    }
    unlock();
    return count;
}

std::size_t SensorManager::taskStackHighWaterMarkBytes() const {
    lock();
    const TaskHandle_t task = task_;
    unlock();

    if (task == nullptr) {
        return 0U;
    }

    return static_cast<std::size_t>(uxTaskGetStackHighWaterMark(task)) * sizeof(StackType_t);
}

void SensorManager::lock() const {
    xSemaphoreTake(mutex_, portMAX_DELAY);
}

void SensorManager::unlock() const {
    xSemaphoreGive(mutex_);
}

esp_err_t SensorManager::startLocked() {
    if (task_ != nullptr) {
        return ESP_OK;
    }

    bool has_pollable_sensor = false;
    for (const auto& sensor : sensors_) {
        if (sensor.runtime.enabled && sensor.driver != nullptr) {
            has_pollable_sensor = true;
            break;
        }
    }

    if (!has_pollable_sensor) {
        return ESP_OK;
    }

    stop_requested_.store(false, std::memory_order_release);
    xEventGroupClearBits(lifecycle_events_, kTaskStoppedBit);

    const BaseType_t created = xTaskCreate(
        &SensorManager::taskEntry,
        "air360_sensor",
        kManagerTaskStackSize,
        this,
        kManagerTaskPriority,
        &task_);
    if (created != pdPASS) {
        ESP_LOGE(kTag, "Failed to start sensor manager task");
        task_ = nullptr;
        for (auto& sensor : sensors_) {
            if (sensor.runtime.enabled && sensor.driver != nullptr) {
                sensor.runtime.state = SensorRuntimeState::kError;
                sensor.runtime.last_error = "Failed to start sensor manager task.";
            }
        }
        return ESP_FAIL;
    }

    return ESP_OK;
}

bool SensorManager::stopRequested() const {
    return stop_requested_.load(std::memory_order_acquire);
}

void SensorManager::taskEntry(void* arg) {
    static_cast<SensorManager*>(arg)->taskMain();
}

void SensorManager::taskMain() {
    esp_task_wdt_add(nullptr);
    ESP_LOGI(kTag, "TWDT: air360_sensor subscribed");

    ESP_LOGI(kTag,
        "Warmup: each sensor polls at %" PRIu64 " ms for its first %" PRIu64
        " ms after release; warmup readings not queued",
        kWarmupPollIntervalMs, kWarmupDurationMs);

    const SensorDriverContext driver_context{&i2c_bus_manager_, &uart_port_manager_};

    for (;;) {
        const std::uint64_t now_ms = uptimeMilliseconds();

        lock();
        if (stopRequested()) {
            esp_task_wdt_delete(nullptr);
            task_ = nullptr;
            xEventGroupSetBits(lifecycle_events_, kTaskStoppedBit);
            unlock();
            vTaskDelete(nullptr);
            return;
        }
        const std::size_t sensor_count = sensors_.size();
        unlock();

        for (std::size_t index = 0; index < sensor_count; ++index) {
            if (stopRequested()) {
                break;
            }

            SensorDriver* driver = nullptr;
            SensorRecord record{};
            bool needs_init = false;
            bool in_warmup = false;
            bool clear_pending_action = false;
            std::uint32_t cleared_action_sensor_id = 0U;
            std::uint32_t cleared_action_generation = 0U;

            lock();
            if (index < sensors_.size()) {
                auto& sensor = sensors_[index];
                // eligible_since_ms == 0 means the sensor is parked in its
                // startup phase (kDeferred) and must not touch the bus yet.
                if (sensor.runtime.enabled && sensor.driver != nullptr &&
                    sensor.eligible_since_ms != 0U &&
                    sensor.runtime.state != SensorRuntimeState::kFailed &&
                    now_ms >= sensor.next_action_time_ms) {
                    driver = sensor.driver.get();
                    record = sensor.record;
                    needs_init = !sensor.driver_ready;
                    in_warmup = (now_ms - sensor.eligible_since_ms) < kWarmupDurationMs;
                }
            }
            unlock();

            if (driver == nullptr) {
                continue;
            }

            const std::uint64_t effective_poll_ms =
                in_warmup
                    ? std::min<std::uint64_t>(record.poll_interval_ms, kWarmupPollIntervalMs)
                    : static_cast<std::uint64_t>(record.poll_interval_ms);

            const esp_err_t op_err =
                needs_init ? driver->init(record, driver_context) : driver->poll();
            SensorMeasurement measurement =
                op_err == ESP_OK ? driver->latestMeasurement() : SensorMeasurement{};
            const std::string driver_status =
                op_err == ESP_OK ? driver->lastError() : std::string{};
            const std::string last_error =
                op_err == ESP_OK ? std::string{} : errorText(*driver, op_err);

            // Drivers keep their last measurement across polls that did not
            // acquire a new sample; sample_time_ms only changes when they do.
            bool fresh_sample = false;
            if (op_err == ESP_OK) {
                lock();
                if (index < sensors_.size() && sensors_[index].driver.get() == driver &&
                    isFreshSample(measurement, sensors_[index].last_recorded_sample_time_ms)) {
                    sensors_[index].last_recorded_sample_time_ms = measurement.sample_time_ms;
                    fresh_sample = true;
                }
                unlock();
            }

            if (fresh_sample && measurement_store_ != nullptr) {
                measurement_store_->recordMeasurement(
                    record.id,
                    record.sensor_type,
                    measurement,
                    in_warmup ? 0 : currentUnixMilliseconds());
            }

            lock();
            if (index >= sensors_.size()) {
                unlock();
                continue;
            }

            auto& sensor = sensors_[index];
            if (sensor.driver.get() != driver) {
                unlock();
                continue;
            }

            if (op_err == ESP_OK) {
                sensor.driver_ready = true;
                sensor.consecutive_poll_failures = 0U;
                sensor.runtime.state = needs_init ? SensorRuntimeState::kInitialized
                                                  : SensorRuntimeState::kPolling;
                if (sensor.runtime.initialized_at_uptime_ms == 0U) {
                    sensor.runtime.initialized_at_uptime_ms = now_ms;
                }
                if (!needs_init) {
                    sensor.runtime.failures = 0U;
                }
                sensor.runtime.soft_fails = driver->softFailCount();
                sensor.runtime.next_retry_ms = 0U;
                sensor.runtime.last_error = driver_status;
                sensor.next_action_time_ms =
                    now_ms + (needs_init ? 0U : effective_poll_ms);

                // Surface live maintenance-action progress, keep a running action
                // polling fast enough to advance, and clear a pending one-shot
                // action once its driver state machine finishes. The NVS write is
                // deferred until after the lock is released.
                sensor.runtime.maintenance_status = driver->maintenanceStatus();
                const MaintenanceActionState ma_state = driver->maintenanceActionState();
                if (ma_state == MaintenanceActionState::kRunning) {
                    sensor.next_action_time_ms =
                        now_ms + std::min<std::uint64_t>(
                                     needs_init ? 0U : effective_poll_ms,
                                     kMaintenanceActivePollIntervalMs);
                } else if (!needs_init && (ma_state == MaintenanceActionState::kCompleted ||
                                           ma_state == MaintenanceActionState::kFailed)) {
                    sensor.record.pending_maintenance_action =
                        static_cast<std::uint8_t>(MaintenanceActionKind::kNone);
                    cleared_action_sensor_id = sensor.record.id;
                    cleared_action_generation = config_generation_;
                    clear_pending_action = true;
                    driver->acknowledgeMaintenanceAction();
                    ESP_LOGI(
                        kTag,
                        "Sensor #%" PRIu32 " (%s) maintenance action %s: %s",
                        sensor.runtime.id,
                        sensor.runtime.type_key.c_str(),
                        ma_state == MaintenanceActionState::kCompleted ? "completed"
                                                                       : "failed",
                        sensor.runtime.maintenance_status.c_str());
                }
            } else {
                sensor.runtime.state = classifyFailureState(op_err);
                sensor.runtime.last_error = last_error;
                sensor.runtime.failures++;

                if (!needs_init) {
                    sensor.consecutive_poll_failures++;
                }

                const bool soft_poll_failure =
                    !needs_init &&
                    sensor.consecutive_poll_failures < kSensorPollFailureReinitThreshold;
                if (soft_poll_failure) {
                    sensor.driver_ready = true;
                    sensor.next_action_time_ms =
                        now_ms + std::min<std::uint64_t>(
                                     effective_poll_ms,
                                     kSoftPollRetryDelayMs);
                    sensor.runtime.next_retry_ms = sensor.next_action_time_ms;
                    sensor.runtime.soft_fails = driver->softFailCount();
                    unlock();
                    continue;
                }
                sensor.runtime.soft_fails = driver->softFailCount();

                sensor.driver_ready = false;
                sensor.consecutive_poll_failures = 0U;

                if (sensor.runtime.failures >= kSensorFailureStopThreshold) {
                    sensor.runtime.state = SensorRuntimeState::kFailed;
                    sensor.runtime.next_retry_ms = 0U;
                    sensor.next_init_allowed_ms = 0U;
                    sensor.next_action_time_ms = std::numeric_limits<std::uint64_t>::max();
                    ESP_LOGE(
                        kTag,
                        "Sensor #%" PRIu32 " (%s) marked failed after %" PRIu32
                        " consecutive failures; re-enable or reload config to retry",
                        sensor.runtime.id,
                        sensor.runtime.type_key.c_str(),
                        sensor.runtime.failures);
                    unlock();
                    continue;
                }

                const std::uint32_t delay_ms = initBackoffDelayMs(sensor.runtime.failures - 1U);
                sensor.next_init_allowed_ms = now_ms + delay_ms;
                sensor.next_action_time_ms = sensor.next_init_allowed_ms;
                sensor.runtime.next_retry_ms = sensor.next_init_allowed_ms;
                ESP_LOGW(
                    kTag,
                    "Sensor #%" PRIu32 " (%s) init backoff after %" PRIu32
                    " consecutive failures; retry in %" PRIu32 " ms at uptime %" PRIu64 " ms",
                    sensor.runtime.id,
                    sensor.runtime.type_key.c_str(),
                    sensor.runtime.failures,
                    delay_ms,
                    sensor.next_init_allowed_ms);
            }
            unlock();

            // Persist the cleared one-shot maintenance action outside the lock
            // so next boot does not re-run it. The handler must not re-enter the
            // manager.
            if (clear_pending_action && maintenance_action_cleared_handler_) {
                maintenance_action_cleared_handler_(
                    cleared_action_sensor_id,
                    cleared_action_generation);
            }
        }

        // The notification count only wakes the polling loop; no per-notification state is encoded.
        static_cast<void>(ulTaskNotifyTake(pdTRUE, kManagerLoopDelay));
        esp_task_wdt_reset();
    }
}

}  // namespace air360
