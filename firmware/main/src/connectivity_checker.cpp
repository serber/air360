#include "air360/connectivity_checker.hpp"

#include <algorithm>
#include <atomic>
#include <cstdint>
#include <new>

#include "air360/config_repository.hpp"

#include "esp_log.h"
#include "esp_task_wdt.h"
#include "freertos/FreeRTOS.h"
#include "freertos/event_groups.h"
#include "lwip/ip_addr.h"
#include "ping/ping_sock.h"

namespace air360 {

namespace {

constexpr char kTag[] = "air360.connectivity";
// Wait in 1 s slices so callers subscribed to TWDT can remain responsive
// during multi-packet connectivity checks.
constexpr std::uint32_t kWaitSliceMs = 1000U;

struct PingCtx {
    StaticEventGroup_t event_storage{};
    EventGroupHandle_t done_event = xEventGroupCreateStatic(&event_storage);
    std::atomic_bool received_reply{false};
    // The waiting task and the terminal callback each own one reference.
    std::atomic<unsigned> references{2U};
    static constexpr EventBits_t kDoneBit = BIT0;

    ~PingCtx() { vEventGroupDelete(done_event); }

    void release() {
        if (references.fetch_sub(1U, std::memory_order_acq_rel) == 1U) {
            delete this;
        }
    }
};

void onPingSuccess(esp_ping_handle_t /*hdl*/, void* args) {
    static_cast<PingCtx*>(args)->received_reply.store(true, std::memory_order_relaxed);
}

void onPingEnd(esp_ping_handle_t /*hdl*/, void* args) {
    auto* ctx = static_cast<PingCtx*>(args);
    xEventGroupSetBits(ctx->done_event, PingCtx::kDoneBit);
    ctx->release();
}

}  // namespace

bool isValidConnectivityCheckAddress(std::string_view address) {
    if (!isValidIpv4Address(address)) {
        return false;
    }
    // lwIP accepts octal notation. Require unambiguous decimal octets.
    for (std::size_t start = 0U; start + 1U < address.size(); ++start) {
        if ((start == 0U || address[start - 1U] == '.') &&
            address[start] == '0' && address[start + 1U] != '.') {
            return false;
        }
    }
    return true;
}

ConnectivityCheckResult runConnectivityCheck(
    const char* host,
    std::uint32_t timeout_ms,
    std::uint32_t retries) {
    if (host == nullptr || host[0] == '\0') {
        return ConnectivityCheckResult::kSkipped;
    }

    ip_addr_t target{};
    if (!isValidConnectivityCheckAddress(host) || ipaddr_aton(host, &target) != 1) {
        ESP_LOGW(kTag, "Invalid PPP probe IPv4 address, skipping check");
        return ConnectivityCheckResult::kSkipped;
    }

    auto* ctx = new (std::nothrow) PingCtx;
    if (ctx == nullptr) {
        ESP_LOGE(kTag, "Failed to allocate ping session context");
        return ConnectivityCheckResult::kFailed;
    }

    esp_ping_config_t ping_config = ESP_PING_DEFAULT_CONFIG();
    ping_config.target_addr = target;
    ping_config.count = retries;
    ping_config.timeout_ms = timeout_ms;
    ping_config.interval_ms = 1000U;

    esp_ping_callbacks_t cbs{};
    cbs.cb_args = ctx;
    cbs.on_ping_success = onPingSuccess;
    cbs.on_ping_end = onPingEnd;

    esp_ping_handle_t ping = nullptr;
    const esp_err_t err = esp_ping_new_session(&ping_config, &cbs, &ping);
    if (err != ESP_OK || ping == nullptr) {
        ESP_LOGE(kTag, "esp_ping_new_session failed: %s", esp_err_to_name(err));
        delete ctx;
        return ConnectivityCheckResult::kFailed;
    }

    const esp_err_t start_err = esp_ping_start(ping);
    if (start_err != ESP_OK) {
        ESP_LOGE(kTag, "esp_ping_start failed: %s", esp_err_to_name(start_err));
        ESP_ERROR_CHECK_WITHOUT_ABORT(esp_ping_delete_session(ping));
        delete ctx;
        return ConnectivityCheckResult::kFailed;
    }

    // Budget: retries × (timeout + interval) + 1 s margin. Wait in bounded
    // slices so cellular task callers can stay subscribed to the TWDT safely.
    const std::uint32_t wait_budget_ms =
        retries * (timeout_ms + ping_config.interval_ms) + 1000U;
    std::uint32_t waited_ms = 0U;
    bool completed = false;
    while (waited_ms < wait_budget_ms) {
        const std::uint32_t remaining_ms = wait_budget_ms - waited_ms;
        const std::uint32_t slice_ms = std::min(remaining_ms, kWaitSliceMs);
        const EventBits_t bits = xEventGroupWaitBits(
            ctx->done_event, PingCtx::kDoneBit, pdFALSE, pdTRUE,
            pdMS_TO_TICKS(slice_ms));
        (void)esp_task_wdt_reset();
        if ((bits & PingCtx::kDoneBit) != 0U) {
            completed = true;
            break;
        }
        waited_ms += slice_ms;
    }

    // Stop/delete do not join the SDK task. Its callback retains the context
    // and signals only this session's event even if it runs after we return.
    ESP_ERROR_CHECK_WITHOUT_ABORT(esp_ping_stop(ping));
    ESP_ERROR_CHECK_WITHOUT_ABORT(esp_ping_delete_session(ping));
    const bool success = completed && ctx->received_reply.load(std::memory_order_relaxed);
    ctx->release();

    return success ? ConnectivityCheckResult::kOk : ConnectivityCheckResult::kFailed;
}

}  // namespace air360
