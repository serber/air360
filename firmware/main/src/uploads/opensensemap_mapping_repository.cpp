#include "air360/uploads/opensensemap_mapping_repository.hpp"

#include "air360/uploads/backend_config_repository.hpp"

namespace air360 {

OpenSenseMapMappingRepository::OpenSenseMapMappingRepository() {
    mutex_ = xSemaphoreCreateMutexStatic(&mutex_buffer_);
}

esp_err_t OpenSenseMapMappingRepository::load(OpenSenseMapMappingTable& out_table) const {
    out_table = OpenSenseMapMappingTable{};

    const esp_err_t err = ensureCacheLoaded();
    if (err != ESP_OK) {
        return err;
    }

    if (mutex_ == nullptr) {
        return ESP_ERR_INVALID_STATE;
    }

    xSemaphoreTake(mutex_, portMAX_DELAY);
    out_table = cached_table_;
    xSemaphoreGive(mutex_);
    return ESP_OK;
}

void OpenSenseMapMappingRepository::publishCommitted(const OpenSenseMapMappingTable& table) const {
    xSemaphoreTake(mutex_, portMAX_DELAY);
    cached_table_ = table;
    cache_loaded_ = true;
    xSemaphoreGive(mutex_);
}

esp_err_t OpenSenseMapMappingRepository::ensureCacheLoaded() const {
    if (mutex_ == nullptr) {
        return ESP_ERR_INVALID_STATE;
    }

    xSemaphoreTake(mutex_, portMAX_DELAY);
    if (cache_loaded_) {
        xSemaphoreGive(mutex_);
        return ESP_OK;
    }

    OpenSenseMapMappingTable table{};
    const esp_err_t err = BackendConfigRepository::loadSettingsParts(nullptr, &table);
    if (err == ESP_OK) {
        cached_table_ = table;
        cache_loaded_ = true;
    }
    xSemaphoreGive(mutex_);
    return err;
}

}  // namespace air360
