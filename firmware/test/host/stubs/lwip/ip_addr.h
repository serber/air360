#pragma once

#include <arpa/inet.h>

using ip_addr_t = in_addr;

inline int ipaddr_aton(const char* address, ip_addr_t* out) {
    return inet_pton(AF_INET, address, out);
}
