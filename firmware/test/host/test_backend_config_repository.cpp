#include "air360/uploads/backend_config_repository.hpp"
#include "nvs.h"

#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <limits>

namespace {

using air360::BackendConfigList;
using air360::BackendConfigRepository;
using air360::BackendType;

void require(bool condition, const char* message) {
    if (!condition) {
        std::cerr << "FAIL: " << message << '\n';
        std::exit(1);
    }
}

void resetNvs() {
    nvs_test::blobs.clear();
    nvs_test::writes = 0U;
    nvs_test::fail_write = false;
    nvs_test::fail_commit = false;
    nvs_test::fail_read = false;
}

BackendConfigList loadFresh(bool& loaded, bool& defaults) {
    BackendConfigList config{};
    require(BackendConfigRepository{}.loadOrCreate(config, loaded, defaults) == ESP_OK,
            "loadOrCreate succeeds");
    return config;
}

void testEmptyNvsWritesDefaults() {
    resetNvs();
    bool loaded = true;
    bool defaults = false;
    const BackendConfigList config = loadFresh(loaded, defaults);
    require(!loaded && defaults, "empty NVS creates defaults");
    require(config.backend_count > 0U, "defaults contain every backend type");
    require(air360::findBackendRecordByType(config, BackendType::kAir360Api) != nullptr,
            "Air360 API record exists by default");
    require(nvs_test::blobs.count("upload_cfg") == 1U, "defaults are persisted");
}

void testSaveRoundTrip() {
    resetNvs();
    bool loaded = false;
    bool defaults = false;
    BackendConfigList config = loadFresh(loaded, defaults);
    config.upload_interval_ms = 600000U;
    auto* air360 = air360::findBackendRecordByType(config, BackendType::kAir360Api);
    air360->latitude = 55.75F;
    air360->longitude = 37.62F;
    air360->altitude_m = 150.0F;
    require(BackendConfigRepository{}.save(config) == ESP_OK, "valid config saves");

    const BackendConfigList reloaded = loadFresh(loaded, defaults);
    require(loaded && !defaults, "saved config is loaded from storage");
    require(reloaded.upload_interval_ms == 600000U, "interval round-trips");
    const auto* reloaded_air360 =
        air360::findBackendRecordByType(reloaded, BackendType::kAir360Api);
    require(reloaded_air360->latitude == 55.75F && reloaded_air360->longitude == 37.62F &&
                reloaded_air360->altitude_m == 150.0F,
            "location round-trips");
}

void testSaveRejectsInvalidConfigWithoutWriting() {
    resetNvs();
    bool loaded = false;
    bool defaults = false;
    BackendConfigList config = loadFresh(loaded, defaults);
    const auto stored = nvs_test::blobs.at("upload_cfg");

    BackendConfigList bad_interval = config;
    bad_interval.upload_interval_ms = air360::kMinUploadIntervalMs - 1U;
    require(BackendConfigRepository{}.save(bad_interval) == ESP_ERR_INVALID_ARG,
            "interval below minimum rejected");

    BackendConfigList bad_location = config;
    air360::findBackendRecordByType(bad_location, BackendType::kAir360Api)->latitude =
        std::numeric_limits<float>::quiet_NaN();
    require(BackendConfigRepository{}.save(bad_location) == ESP_ERR_INVALID_ARG,
            "NaN latitude rejected even for a disabled record");

    BackendConfigList out_of_range = config;
    air360::findBackendRecordByType(out_of_range, BackendType::kAir360Api)->longitude = 181.0F;
    require(BackendConfigRepository{}.save(out_of_range) == ESP_ERR_INVALID_ARG,
            "longitude above 180 rejected");

    require(nvs_test::blobs.at("upload_cfg") == stored, "rejected saves leave NVS untouched");
}

void testWriteFailurePropagatesAndKeepsOldConfig() {
    resetNvs();
    bool loaded = false;
    bool defaults = false;
    BackendConfigList config = loadFresh(loaded, defaults);
    config.upload_interval_ms = 300000U;
    require(BackendConfigRepository{}.save(config) == ESP_OK, "baseline save");

    config.upload_interval_ms = 900000U;
    nvs_test::fail_write = true;
    require(BackendConfigRepository{}.save(config) != ESP_OK, "write failure propagates");
    nvs_test::fail_write = false;
    require(loadFresh(loaded, defaults).upload_interval_ms == 300000U,
            "failed write keeps the previous config");
}

void testCorruptUploadSettingsAreRejected() {
    resetNvs();
    bool loaded = false;
    bool defaults = false;
    BackendConfigList config = loadFresh(loaded, defaults);
    auto& stored = nvs_test::blobs.at("upload_cfg");
    stored.front() ^= 0xFF;
    const auto writes_before = nvs_test::writes;
    require(BackendConfigRepository{}.loadOrCreate(config, loaded, defaults) == ESP_ERR_INVALID_STATE,
            "invalid upload settings header reports an error");
    require(!loaded && !defaults && nvs_test::writes == writes_before,
            "corrupt data is left on flash");

    stored.resize(7U);
    require(BackendConfigRepository{}.loadOrCreate(config, loaded, defaults) == ESP_ERR_INVALID_SIZE,
            "bad upload settings size reports an error");
}

void testLegacyUploadKeysAreIgnored() {
    resetNvs();
    BackendConfigList old_config = air360::makeDefaultBackendConfigList();
    old_config.upload_interval_ms = 300000U;
    air360::OpenSenseMapMappingTable old_table{};
    auto& entry = old_table.entries[old_table.entry_count++];
    entry.sensor_type = air360::SensorType::kSht4x;
    entry.value_kind = air360::SensorValueKind::kTemperatureC;
    std::strcpy(entry.sensor_id, "0123456789abcdef01234567");
    const auto old_secret = std::string(air360::kAir360UploadSecretPrefix) + std::string(43U, 'A');
    require(nvs_set_blob(1U, "backend_cfg", &old_config, sizeof(old_config)) == ESP_OK, "seed old config");
    require(nvs_set_blob(1U, "osem_map", &old_table, sizeof(old_table)) == ESP_OK, "seed old mappings");
    require(nvs_set_str(1U, "air360_us", old_secret.c_str()) == ESP_OK, "seed old secret");

    air360::Air360ApiCredentialRepository credentials;
    air360::OpenSenseMapMappingRepository mappings;
    std::string secret;
    bool found = true;
    air360::OpenSenseMapMappingTable table{};
    require(credentials.loadUploadSecret(secret, found) == ESP_OK && !found && secret.empty(),
            "old secret is ignored before defaults are written");
    require(mappings.load(table) == ESP_OK && table.entry_count == 0U,
            "old mappings are ignored before defaults are written");

    bool loaded = true;
    bool defaults = false;
    require(loadFresh(loaded, defaults).upload_interval_ms == air360::kDefaultUploadIntervalMs &&
                !loaded && defaults,
            "first boot creates upload defaults even when old upload keys exist");

    air360::Air360ApiCredentialRepository fresh_credentials;
    air360::OpenSenseMapMappingRepository fresh_mappings;
    require(fresh_credentials.loadUploadSecret(secret, found) == ESP_OK && !found && secret.empty(),
            "default upload record has no secret");
    require(fresh_mappings.load(table) == ESP_OK && table.entry_count == 0U,
            "default upload record has no mappings");
}

void testCombinedSettingsKeepStorageAndCachesCoherent() {
    resetNvs();
    bool loaded = false;
    bool defaults = false;
    BackendConfigList config = loadFresh(loaded, defaults);
    const auto old_secret = std::string(air360::kAir360UploadSecretPrefix) + std::string(43U, 'A');
    const auto new_secret = std::string(air360::kAir360UploadSecretPrefix) + std::string(43U, 'B');
    air360::OpenSenseMapMappingTable table{};
    auto& entry = table.entries[table.entry_count++];
    entry.sensor_type = air360::SensorType::kSht4x;
    entry.value_kind = air360::SensorValueKind::kTemperatureC;
    std::strcpy(entry.sensor_id, "0123456789abcdef01234567");

    air360::Air360ApiCredentialRepository credentials;
    air360::OpenSenseMapMappingRepository mappings;
    BackendConfigRepository repo;
    config.upload_interval_ms = 300000U;
    require(repo.saveSettings(config, old_secret, table, credentials, mappings) == ESP_OK,
            "save a complete upload record");
    require(repo.saveSettings(config, "", table, credentials, mappings) == ESP_OK,
            "leaving the secret unchanged preserves the saved value");

    const auto checkSettings = [&](std::uint32_t interval, const std::string& secret, unsigned count) {
        require(loadFresh(loaded, defaults).upload_interval_ms == interval, "reboot loads bundle");
        air360::Air360ApiCredentialRepository fresh_credentials;
        air360::OpenSenseMapMappingRepository fresh_mappings;
        for (const auto* repository : {&credentials, &fresh_credentials}) {
            std::string actual;
            bool found = false;
            require(repository->loadUploadSecret(actual, found) == ESP_OK && found && actual == secret,
                    "live and rebooted credentials match");
        }
        for (const auto* repository : {&mappings, &fresh_mappings}) {
            air360::OpenSenseMapMappingTable actual{};
            require(repository->load(actual) == ESP_OK && actual.entry_count == count,
                    "live and rebooted mappings match");
        }
    };
    checkSettings(300000U, old_secret, 1U);
    config.upload_interval_ms = 600000U;
    auto invalid_table = table;
    invalid_table.entries[0].sensor_id[0] = 'z';
    const unsigned writes_before = nvs_test::writes;
    require(repo.saveSettings(config, new_secret, invalid_table, credentials, mappings) == ESP_ERR_INVALID_ARG,
            "reject invalid table before replacing any setting");
    require(nvs_test::writes == writes_before, "invalid submission makes no writes");

    nvs_test::fail_write = true;
    require(repo.saveSettings(config, new_secret, {}, credentials, mappings) != ESP_OK, "propagate write failure");
    nvs_test::fail_write = false;
    checkSettings(300000U, old_secret, 1U);

    nvs_test::fail_commit = true;
    require(repo.saveSettings(config, new_secret, {}, credentials, mappings) == ESP_OK,
            "an already-visible complete record is published after a commit error");
    nvs_test::fail_commit = false;
    checkSettings(600000U, new_secret, 0U);
}

}  // namespace

int main() {
    testEmptyNvsWritesDefaults();
    testSaveRoundTrip();
    testSaveRejectsInvalidConfigWithoutWriting();
    testWriteFailurePropagatesAndKeepsOldConfig();
    testCorruptUploadSettingsAreRejected();
    testLegacyUploadKeysAreIgnored();
    testCombinedSettingsKeepStorageAndCachesCoherent();
    std::cout << "backend config repository tests passed\n";
    return 0;
}
