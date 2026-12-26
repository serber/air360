#include "air360/connectivity_checker.hpp"
#include "ping/ping_sock.h"

#include <cstdlib>
#include <iostream>

namespace {

struct Session {
    esp_ping_callbacks_t callbacks;
    bool stopped = false;
    bool finished = false;
    bool delete_requested = false;
};

Session* late_session = nullptr;
bool finish_on_start = true;
unsigned sessions_created = 0U;

void require(bool condition, const char* message) {
    if (!condition) {
        std::cerr << "FAIL: " << message << '\n';
        std::exit(1);
    }
}

void finish(Session* session) {
    session->callbacks.on_ping_end(session, session->callbacks.cb_args);
    session->finished = true;
    if (session->delete_requested) {
        delete session;
    }
}

}  // namespace

esp_err_t esp_ping_new_session(
    const esp_ping_config_t*, const esp_ping_callbacks_t* callbacks, esp_ping_handle_t* handle) {
    *handle = new Session{*callbacks};
    ++sessions_created;
    return ESP_OK;
}

esp_err_t esp_ping_start(esp_ping_handle_t handle) {
    if (late_session != nullptr) {
        auto* old = late_session;
        late_session = nullptr;
        old->callbacks.on_ping_success(old, old->callbacks.cb_args);
        finish(old);
    }

    auto* session = static_cast<Session*>(handle);
    session->callbacks.on_ping_success(session, session->callbacks.cb_args);
    if (finish_on_start) {
        finish(session);
    }
    return ESP_OK;
}

esp_err_t esp_ping_stop(esp_ping_handle_t handle) {
    static_cast<Session*>(handle)->stopped = true;
    return ESP_OK;
}

esp_err_t esp_ping_delete_session(esp_ping_handle_t handle) {
    auto* session = static_cast<Session*>(handle);
    require(session->stopped, "session is stopped before deletion");
    if (session->finished) {
        delete session;
    } else {
        require(late_session == nullptr, "prior delayed callback was drained");
        session->delete_requested = true;
        late_session = session;
    }
    return ESP_OK;
}

int main() {
    using air360::ConnectivityCheckResult;
    using air360::runConnectivityCheck;
    require(runConnectivityCheck("", 1U, 1U) == ConnectivityCheckResult::kSkipped,
            "blank config disables probes");
    require(runConnectivityCheck("example.org", 1U, 1U) == ConnectivityCheckResult::kSkipped,
            "legacy hostname skips probes");
    require(!air360::isValidConnectivityCheckAddress("010.0.0.1"), "octal octet rejected");
    require(!air360::isValidConnectivityCheckAddress("1.2.3.256"), "invalid octet rejected");
    require(!air360::isValidConnectivityCheckAddress("12.3.45"), "missing octet rejected");
    require(!air360::isValidConnectivityCheckAddress("1.2.3.4.5"), "extra octet rejected");
    require(!air360::isValidConnectivityCheckAddress("1.2.3."), "blank octet rejected");
    require(air360::isValidConnectivityCheckAddress("10.0.0.1"), "IPv4 address accepted");
    require(sessions_created == 0U, "invalid and blank addresses never create a ping session");

    require(runConnectivityCheck("8.8.8.8", 1U, 1U) == ConnectivityCheckResult::kOk,
            "completed session with a reply succeeds");

    finish_on_start = false;
    require(runConnectivityCheck("8.8.8.8", 1U, 1U) == ConnectivityCheckResult::kFailed,
            "a reply without a terminal callback still times out");
    require(runConnectivityCheck("8.8.8.8", 1U, 1U) == ConnectivityCheckResult::kFailed,
            "a late callback from the previous probe cannot complete the new one");

    finish_on_start = true;
    require(runConnectivityCheck("8.8.8.8", 1U, 1U) == ConnectivityCheckResult::kOk,
            "normal operation resumes after cancellation");
}
