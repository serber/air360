#pragma once

#include <cstdint>
#include <string_view>

namespace air360 {

enum class ConnectivityCheckResult : std::uint8_t {
    kSkipped,  // probe disabled or the saved address is invalid
    kOk,       // at least one ICMP echo reply received
    kFailed,   // no reply within timeout × retries
};

[[nodiscard]] bool isValidConnectivityCheckAddress(std::string_view address);

// Performs a bounded, synchronous ICMP connectivity check.
//   host       — IPv4 address string (e.g. "8.8.8.8"); null or empty = skip
//   timeout_ms — per-attempt deadline in milliseconds
//   retries    — number of echo requests to send
// Returns success when the completed session received at least one reply.
ConnectivityCheckResult runConnectivityCheck(
    const char* host,
    std::uint32_t timeout_ms,
    std::uint32_t retries);

}  // namespace air360
