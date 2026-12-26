#include "air360/uploads/air360_api_credentials.hpp"

#include <array>
#include <cstdint>
#include <string>
#include <utility>

#include "air360/crypto_utils.hpp"
#include "air360/uploads/backend_config_repository.hpp"
#include "esp_random.h"

namespace air360 {

namespace {

bool isBase64UrlChar(char ch) {
    return (ch >= 'A' && ch <= 'Z') ||
           (ch >= 'a' && ch <= 'z') ||
           (ch >= '0' && ch <= '9') ||
           ch == '-' ||
           ch == '_';
}

}  // namespace

bool isValidAir360UploadSecret(const std::string& secret) {
    if (secret.size() != static_cast<std::size_t>(kAir360UploadSecretLength)) {
        return false;
    }

    if (secret.rfind(kAir360UploadSecretPrefix, 0U) != 0U) {
        return false;
    }

    for (std::size_t index = kAir360UploadSecretPrefixLength; index < secret.size();
         ++index) {
        if (!isBase64UrlChar(secret[index])) {
            return false;
        }
    }

    return true;
}

std::string generateAir360UploadSecret() {
    std::array<std::uint8_t, kAir360UploadSecretRandomBytes> random_bytes{};
    esp_fill_random(random_bytes.data(), random_bytes.size());

    std::string encoded;
    if (!encodeBase64UrlNoPadding(random_bytes.data(), random_bytes.size(), encoded)) {
        return "";
    }

    return std::string(kAir360UploadSecretPrefix) + encoded;
}

std::string hashAir360UploadSecret(const std::string& secret) {
    std::array<std::uint8_t, kSha256DigestBytes> digest{};
    if (!sha256Digest(secret, digest)) {
        return "";
    }

    std::string encoded;
    if (!encodeBase64UrlNoPadding(digest.data(), digest.size(), encoded)) {
        return "";
    }

    return std::string("sha256:") + encoded;
}

Air360ApiCredentialRepository::Air360ApiCredentialRepository() {
    mutex_ = xSemaphoreCreateMutexStatic(&mutex_buffer_);
}

esp_err_t Air360ApiCredentialRepository::loadUploadSecret(
    std::string& out_secret,
    bool& found) const {
    out_secret.clear();
    found = false;

    esp_err_t err = ensureCacheLoaded();
    if (err != ESP_OK) {
        return err;
    }

    if (mutex_ == nullptr) {
        return ESP_ERR_INVALID_STATE;
    }

    xSemaphoreTake(mutex_, portMAX_DELAY);
    found = cached_upload_secret_found_;
    if (found) {
        out_secret = cached_upload_secret_;
    }
    xSemaphoreGive(mutex_);
    return ESP_OK;
}

void Air360ApiCredentialRepository::publishCommitted(const std::string& secret) const {
    xSemaphoreTake(mutex_, portMAX_DELAY);
    cached_upload_secret_ = secret;
    cached_upload_secret_found_ = !secret.empty();
    cache_loaded_ = true;
    xSemaphoreGive(mutex_);
}

bool Air360ApiCredentialRepository::hasUploadSecret() const {
    std::string secret;
    bool found = false;
    return loadUploadSecret(secret, found) == ESP_OK && found;
}

esp_err_t Air360ApiCredentialRepository::ensureCacheLoaded() const {
    if (mutex_ == nullptr) {
        return ESP_ERR_INVALID_STATE;
    }

    xSemaphoreTake(mutex_, portMAX_DELAY);
    if (cache_loaded_) {
        xSemaphoreGive(mutex_);
        return ESP_OK;
    }

    std::string secret;
    const esp_err_t err = BackendConfigRepository::loadSettingsParts(&secret, nullptr);
    if (err == ESP_OK) {
        cached_upload_secret_ = std::move(secret);
        cached_upload_secret_found_ = !cached_upload_secret_.empty();
        cache_loaded_ = true;
    }
    xSemaphoreGive(mutex_);
    return err;
}

}  // namespace air360
