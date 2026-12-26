#pragma once

#include <cstddef>
#include <cstdint>
#include <atomic>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "air360/sensors/sensor_config.hpp"
#include "air360/sensors/sensor_driver.hpp"
#include "air360/sensors/sensor_registry.hpp"
#include "air360/sensors/transport_binding.hpp"
#include "air360/uploads/measurement_store.hpp"
#include "esp_err.h"
#include "freertos/FreeRTOS.h"
#include "freertos/event_groups.h"
#include "freertos/semphr.h"
#include "freertos/task.h"

namespace air360 {

struct SensorRuntimeInfo {
    std::uint32_t id = 0U;
    bool enabled = false;
    SensorType sensor_type = SensorType::kUnknown;
    TransportKind transport_kind = TransportKind::kUnknown;
    std::string type_key;
    std::string type_name;
    std::string binding_summary;
    std::uint32_t poll_interval_ms = 0U;
    // Boot phase the sensor type belongs to; kAfterNetwork sensors report
    // kDeferred until App releases them after network bring-up.
    SensorStartupPhase startup_phase = SensorStartupPhase::kAfterNetwork;
    SensorRuntimeState state = SensorRuntimeState::kUnsupported;
    std::uint32_t failures = 0U;
    std::uint32_t soft_fails = 0U;
    std::uint64_t next_retry_ms = 0U;
    // First time the sensor reached kInitialized after a successful init.
    // Used to size the warmup window before declaring "no first sample yet" a fault.
    std::uint64_t initialized_at_uptime_ms = 0U;
    std::string last_error;
    // Live progress of a one-shot maintenance action, surfaced on the web UI
    // (e.g. "FRC: warming up (45s/120s)"); empty when no action is in progress.
    std::string maintenance_status;
};

class SensorManager {
  public:
    SensorManager();
    SensorManager(const SensorManager&) = delete;
    SensorManager& operator=(const SensorManager&) = delete;
    SensorManager(SensorManager&&) = delete;
    SensorManager& operator=(SensorManager&&) = delete;

    // Invoked (from the manager task) with a sensor id after a one-shot
    // maintenance action reaches a terminal state, so the owner can clear the
    // pending action from the persisted config (run-once). `config_generation`
    // is the value passed to the applyConfig() that started this task; the
    // owner ignores completions from a superseded configuration. Must not call
    // back into the manager. Set once at boot before applyConfig.
    using MaintenanceActionClearedFn =
        std::function<void(std::uint32_t sensor_id, std::uint32_t config_generation)>;

    void setMeasurementStore(MeasurementStore& measurement_store);
    void setMaintenanceActionClearedHandler(MaintenanceActionClearedFn handler);
    // `config_generation` identifies the configuration revision (see
    // SensorConfigStore) and is reported back with maintenance completions.
    using PersistConfigFn = std::function<esp_err_t(std::uint32_t&)>;
    [[nodiscard]] esp_err_t applyConfig(
        const SensorConfigList& config,
        std::uint32_t config_generation,
        const PersistConfigFn& persist = {});
    [[nodiscard]] esp_err_t stop();

    // Opens the kAfterNetwork startup phase: every parked (kDeferred) sensor
    // becomes eligible for init/poll and starts its own warmup window. Called
    // once by App after cellular/Wi-Fi bring-up. The release is sticky — a
    // later applyConfig() (web UI "Apply now") starts all sensors at once.
    // Logs how many sensors were released.
    void releaseAfterNetworkPhase();

    std::vector<SensorRuntimeInfo> sensors() const;
    std::size_t configuredCount() const;
    std::size_t enabledCount() const;
    std::size_t taskStackHighWaterMarkBytes() const;

  private:
    struct ManagedSensor {
        SensorRecord record{};
        const SensorDescriptor* descriptor = nullptr;
        std::unique_ptr<SensorDriver> driver;
        SensorRuntimeInfo runtime{};
        bool driver_ready = false;
        std::uint32_t consecutive_poll_failures = 0U;
        std::uint64_t next_init_allowed_ms = 0U;
        std::uint64_t next_action_time_ms = 0U;
        // Uptime at which the sensor became eligible for init/poll; anchors its
        // warmup window. 0 while the sensor is parked in kDeferred.
        std::uint64_t eligible_since_ms = 0U;
        // Driver sample_time_ms of the last measurement handed to the
        // MeasurementStore. A successful poll that returns the same cached
        // sample (no new UART frame, no new GPS sentence) is not recorded
        // again, so it is neither re-queued with a fresh Unix timestamp nor
        // refreshed as the latest reading.
        std::uint64_t last_recorded_sample_time_ms = 0U;
    };

    [[nodiscard]] esp_err_t stopTask();
    void lock() const;
    void unlock() const;
    std::vector<ManagedSensor> buildManagedSensors(const SensorConfigList& config);
    static void markDriverPending(ManagedSensor& managed, bool phase_open, std::uint64_t now_ms);
    esp_err_t startLocked();
    bool stopRequested() const;
    static void taskEntry(void* arg);
    void taskMain();

    static constexpr EventBits_t kTaskStoppedBit = BIT0;

    mutable StaticSemaphore_t mutex_buffer_{};
    mutable SemaphoreHandle_t mutex_ = nullptr;
    StaticEventGroup_t lifecycle_events_buffer_{};
    EventGroupHandle_t lifecycle_events_ = nullptr;
    TaskHandle_t task_ = nullptr;
    std::atomic_bool stop_requested_{false};
    // Sticky: once set, buildManagedSensors() no longer parks kAfterNetwork
    // sensors. Atomic because applyConfig() reads it outside the mutex.
    std::atomic_bool after_network_released_{false};
    std::vector<ManagedSensor> sensors_;
    I2cBusManager i2c_bus_manager_;
    UartPortManager uart_port_manager_;
    MeasurementStore* measurement_store_ = nullptr;
    MaintenanceActionClearedFn maintenance_action_cleared_handler_;
    // Generation of the config the running task was started with. Written in
    // applyConfig() only after the previous task stopped; read under lock.
    std::uint32_t config_generation_ = 0U;
};

}  // namespace air360
