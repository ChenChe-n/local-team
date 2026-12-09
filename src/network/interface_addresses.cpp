#include "interface_addresses.hpp"

#include <asio/ip/address.hpp>

#include <algorithm>
#include <array>
#include <cstring>
#include <memory>
#include <vector>

#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#include <iphlpapi.h>
#else
#include <ifaddrs.h>
#include <net/if.h>
#include <netinet/in.h>
#include <sys/socket.h>
#endif

namespace local_team::network {

std::vector<std::string> local_ip_addresses()
{
    std::vector<std::string> result;
#ifdef _WIN32
    ULONG size = 16 * 1024;
    std::vector<unsigned char> storage(size);
    auto* adapters = reinterpret_cast<IP_ADAPTER_ADDRESSES*>(storage.data());
    ULONG status = GetAdaptersAddresses(AF_UNSPEC,
        GAA_FLAG_SKIP_ANYCAST | GAA_FLAG_SKIP_DNS_SERVER, nullptr, adapters, &size);
    if (status == ERROR_BUFFER_OVERFLOW) {
        storage.resize(size);
        adapters = reinterpret_cast<IP_ADAPTER_ADDRESSES*>(storage.data());
        status = GetAdaptersAddresses(AF_UNSPEC,
            GAA_FLAG_SKIP_ANYCAST | GAA_FLAG_SKIP_DNS_SERVER, nullptr, adapters, &size);
    }
    if (status != NO_ERROR) return result;
    for (auto* adapter = adapters; adapter; adapter = adapter->Next) {
        if (adapter->OperStatus != IfOperStatusUp) continue;
        for (auto* address = adapter->FirstUnicastAddress; address; address = address->Next) {
            const auto* socket_address = address->Address.lpSockaddr;
            if (!socket_address) continue;
            if (socket_address->sa_family == AF_INET) {
                const auto* ipv4 = reinterpret_cast<const sockaddr_in*>(socket_address);
                const asio::ip::address_v4 address(ntohl(ipv4->sin_addr.s_addr));
                if (!address.is_loopback() && !address.is_unspecified() && !address.is_multicast()) {
                    result.push_back(address.to_string());
                }
            } else if (socket_address->sa_family == AF_INET6) {
                const auto* ipv6 = reinterpret_cast<const sockaddr_in6*>(socket_address);
                asio::ip::address_v6::bytes_type bytes{};
                std::memcpy(bytes.data(), &ipv6->sin6_addr, bytes.size());
                const asio::ip::address_v6 address(bytes);
                if (!address.is_loopback() && !address.is_unspecified() && !address.is_multicast()) {
                    result.push_back(address.to_string());
                }
            }
        }
    }
#else
    ifaddrs* raw_addresses = nullptr;
    if (getifaddrs(&raw_addresses) != 0) return result;
    std::unique_ptr<ifaddrs, decltype(&freeifaddrs)> addresses(raw_addresses, freeifaddrs);
    for (auto* item = addresses.get(); item; item = item->ifa_next) {
        if (!item->ifa_addr || (item->ifa_flags & IFF_UP) == 0) continue;
        if (item->ifa_addr->sa_family == AF_INET) {
            const auto* ipv4 = reinterpret_cast<const sockaddr_in*>(item->ifa_addr);
            const asio::ip::address_v4 address(ntohl(ipv4->sin_addr.s_addr));
            if (!address.is_loopback() && !address.is_unspecified() && !address.is_multicast()) {
                result.push_back(address.to_string());
            }
        } else if (item->ifa_addr->sa_family == AF_INET6) {
            const auto* ipv6 = reinterpret_cast<const sockaddr_in6*>(item->ifa_addr);
            asio::ip::address_v6::bytes_type bytes{};
            std::memcpy(bytes.data(), &ipv6->sin6_addr, bytes.size());
            const asio::ip::address_v6 address(bytes);
            if (!address.is_loopback() && !address.is_unspecified() && !address.is_multicast()) {
                result.push_back(address.to_string());
            }
        }
    }
#endif
    std::sort(result.begin(), result.end());
    result.erase(std::unique(result.begin(), result.end()), result.end());
    return result;
}

} // namespace local_team::network
