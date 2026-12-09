#pragma once

#include <string>
#include <vector>

namespace local_team::network {

/// @brief 获取本机可用于发现的非回环 IPv4 和 IPv6 地址。
[[nodiscard]] std::vector<std::string> local_ip_addresses();

} // namespace local_team::network
