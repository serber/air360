#pragma once

#include "air360/uploads/air360_api_credentials.hpp"
#include "air360/uploads/backend_config.hpp"
#include "air360/uploads/opensensemap_mapping_repository.hpp"
#include "esp_err.h"

namespace air360 {

class BackendConfigRepository {
  public:
    [[nodiscard]] esp_err_t loadOrCreate(
        BackendConfigList& out_config,
        bool& loaded_from_storage,
        bool& wrote_defaults);
    [[nodiscard]] esp_err_t save(const BackendConfigList& config);

    // Empty replacement secret means keep the currently stored value.
    [[nodiscard]] esp_err_t saveSettings(
        const BackendConfigList& config,
        const std::string& replacement_secret,
        const OpenSenseMapMappingTable& table,
        const Air360ApiCredentialRepository& credentials,
        const OpenSenseMapMappingRepository& mappings);

  private:
    friend class Air360ApiCredentialRepository;
    friend class OpenSenseMapMappingRepository;
    [[nodiscard]] static esp_err_t loadSettingsParts(
        std::string* secret, OpenSenseMapMappingTable* mappings);
    bool isValid(const BackendConfigList& config) const;
};

}  // namespace air360
