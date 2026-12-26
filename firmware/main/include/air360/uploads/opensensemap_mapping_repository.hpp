#pragma once

#include "air360/uploads/opensensemap_mapping.hpp"
#include "esp_err.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"

namespace air360 {

// Caches the reading-to-sensor-ID mappings for the web and upload tasks.
class OpenSenseMapMappingRepository {
  public:
    OpenSenseMapMappingRepository();

    // Returns an empty table when upload settings have yet to be saved.
    [[nodiscard]] esp_err_t load(OpenSenseMapMappingTable& out_table) const;

  private:
    friend class BackendConfigRepository;
    void publishCommitted(const OpenSenseMapMappingTable& table) const;
    [[nodiscard]] esp_err_t ensureCacheLoaded() const;

    mutable StaticSemaphore_t mutex_buffer_{};
    mutable SemaphoreHandle_t mutex_ = nullptr;
    mutable bool cache_loaded_ = false;
    mutable OpenSenseMapMappingTable cached_table_{};
};

}  // namespace air360
