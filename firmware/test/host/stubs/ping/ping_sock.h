#pragma once

#include <cstdint>

#include "esp_err.h"
#include "lwip/ip_addr.h"

using esp_ping_handle_t = void*;

struct esp_ping_config_t {
    ip_addr_t target_addr{};
    std::uint32_t count = 0U;
    std::uint32_t timeout_ms = 0U;
    std::uint32_t interval_ms = 0U;
};

#define ESP_PING_DEFAULT_CONFIG() esp_ping_config_t{}

struct esp_ping_callbacks_t {
    void* cb_args = nullptr;
    void (*on_ping_success)(esp_ping_handle_t, void*) = nullptr;
    void (*on_ping_end)(esp_ping_handle_t, void*) = nullptr;
};

esp_err_t esp_ping_new_session(const esp_ping_config_t*, const esp_ping_callbacks_t*, esp_ping_handle_t*);
esp_err_t esp_ping_start(esp_ping_handle_t handle);
esp_err_t esp_ping_stop(esp_ping_handle_t handle);
esp_err_t esp_ping_delete_session(esp_ping_handle_t handle);
