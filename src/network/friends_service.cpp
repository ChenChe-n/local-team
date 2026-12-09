#include "friends_service.hpp"

#include <asio/ip/multicast.hpp>
#include <asio/ip/v6_only.hpp>

#include <openssl/evp.h>
#include <openssl/rsa.h>
#include <openssl/pem.h>

#include <QByteArray>
#include <QCryptographicHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdlib>
#include <memory>
#include <string>
#include <unordered_set>
#include <utility>
#include <vector>

#ifdef _WIN32
#include <winsock2.h>
#include <iphlpapi.h>
#include <ws2tcpip.h>
#else
#include <ifaddrs.h>
#include <net/if.h>
#include <netinet/in.h>
#include <sys/socket.h>
#endif

namespace local_team::network {
namespace {

using KeyPtr = std::unique_ptr<EVP_PKEY, decltype(&EVP_PKEY_free)>;
using DigestContextPtr = std::unique_ptr<EVP_MD_CTX, decltype(&EVP_MD_CTX_free)>;
using KeyContextPtr = std::unique_ptr<EVP_PKEY_CTX, decltype(&EVP_PKEY_CTX_free)>;

struct InterfaceAddress final {
    asio::ip::address_v4 ipv4;
    unsigned int ipv6_index{};
};

[[nodiscard]] std::vector<InterfaceAddress> network_interfaces()
{
    std::vector<InterfaceAddress> result;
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
        const unsigned int ipv6_index = adapter->Ipv6IfIndex;
        for (auto* unicast = adapter->FirstUnicastAddress; unicast; unicast = unicast->Next) {
            const auto* address = unicast->Address.lpSockaddr;
            if (!address || address->sa_family != AF_INET) continue;
            const auto* ipv4 = reinterpret_cast<const sockaddr_in*>(address);
            const asio::ip::address_v4 local(ntohl(ipv4->sin_addr.s_addr));
            if (!local.is_unspecified() && !local.is_loopback()) result.push_back({local, ipv6_index});
        }
        if (ipv6_index != 0) result.push_back({asio::ip::address_v4{}, ipv6_index});
    }
#else
    ifaddrs* raw_addresses = nullptr;
    if (getifaddrs(&raw_addresses) != 0) return result;
    std::unique_ptr<ifaddrs, decltype(&freeifaddrs)> addresses(raw_addresses, freeifaddrs);
    for (auto* item = addresses.get(); item; item = item->ifa_next) {
        if (!item->ifa_addr || (item->ifa_flags & IFF_UP) == 0 || (item->ifa_flags & IFF_MULTICAST) == 0) continue;
        if (item->ifa_addr->sa_family == AF_INET) {
            const auto* ipv4 = reinterpret_cast<const sockaddr_in*>(item->ifa_addr);
            const asio::ip::address_v4 local(ntohl(ipv4->sin_addr.s_addr));
            if (!local.is_unspecified() && !local.is_loopback()) {
                result.push_back({local, if_nametoindex(item->ifa_name)});
            }
        } else if (item->ifa_addr->sa_family == AF_INET6) {
            const unsigned int index = if_nametoindex(item->ifa_name);
            if (index != 0) result.push_back({asio::ip::address_v4{}, index});
        }
    }
#endif
    return result;
}

constexpr auto multicast_address = "239.255.42.99";
constexpr auto multicast_address_v6 = "ff12::4242";
constexpr unsigned short multicast_port = 39242;
constexpr std::int64_t heartbeat_interval_seconds = 5;
constexpr std::int64_t offline_after_seconds = 20;

[[nodiscard]] std::int64_t unix_seconds()
{
    return std::chrono::duration_cast<std::chrono::seconds>(
        std::chrono::system_clock::now().time_since_epoch()).count();
}

[[nodiscard]] std::expected<QByteArray, std::string> keypair_json(settings::PreferencesService& preferences)
{
    const auto value = preferences.get("account.keypair");
    if (!value || !*value) return std::unexpected("账号密钥不可用");
    const QByteArray json((**value).data(), static_cast<qsizetype>((**value).size()));
    const auto document = QJsonDocument::fromJson(json);
    if (!document.isObject()) return std::unexpected("账号密钥不可用");
    const QByteArray private_key = document.object().value(QStringLiteral("privateKey")).toString().toUtf8();
    if (private_key.isEmpty()) return std::unexpected("账号密钥不可用");
    return private_key;
}

[[nodiscard]] std::expected<KeyPtr, std::string> decode_public(std::string_view base64)
{
    const QByteArray encoded(base64.data(), static_cast<qsizetype>(base64.size()));
    const QByteArray der = QByteArray::fromBase64(encoded, QByteArray::AbortOnBase64DecodingErrors);
    if (der.isEmpty() || der.toBase64() != encoded) return std::unexpected("公钥格式无效");
    const unsigned char* cursor = reinterpret_cast<const unsigned char*>(der.constData());
    KeyPtr key(d2i_PUBKEY(nullptr, &cursor, der.size()), EVP_PKEY_free);
    if (!key || cursor != reinterpret_cast<const unsigned char*>(der.constData()) + der.size() ||
        EVP_PKEY_base_id(key.get()) != EVP_PKEY_RSA || EVP_PKEY_bits(key.get()) != 4096) {
        return std::unexpected("仅支持 RSA-4096 公钥");
    }
    return key;
}

[[nodiscard]] std::expected<std::string, std::string> id_for_public(std::string_view base64)
{
    auto key = decode_public(base64);
    if (!key) return std::unexpected(key.error());
    const int size = i2d_PUBKEY(key->get(), nullptr);
    if (size <= 0) return std::unexpected("公钥格式无效");
    QByteArray der(size, Qt::Uninitialized);
    unsigned char* output = reinterpret_cast<unsigned char*>(der.data());
    if (i2d_PUBKEY(key->get(), &output) != size) return std::unexpected("公钥格式无效");
    return QCryptographicHash::hash(der, QCryptographicHash::Sha256).toBase64().toStdString();
}

[[nodiscard]] bool verify_signature(EVP_PKEY* key, std::string_view data, std::string_view signature)
{
    const QByteArray encoded(signature.data(), static_cast<qsizetype>(signature.size()));
    const QByteArray bytes = QByteArray::fromBase64(encoded, QByteArray::AbortOnBase64DecodingErrors);
    if (bytes.isEmpty() || bytes.toBase64() != encoded) return false;
    DigestContextPtr context(EVP_MD_CTX_new(), EVP_MD_CTX_free);
    EVP_PKEY_CTX* key_context = nullptr;
    if (!context || EVP_DigestVerifyInit(context.get(), &key_context, EVP_sha256(), nullptr, key) != 1 ||
        EVP_PKEY_CTX_set_rsa_padding(key_context, RSA_PKCS1_PSS_PADDING) <= 0 ||
        EVP_PKEY_CTX_set_rsa_pss_saltlen(key_context, -1) <= 0) return false;
    return EVP_DigestVerifyUpdate(context.get(), data.data(), data.size()) == 1 &&
        EVP_DigestVerifyFinal(context.get(), reinterpret_cast<const unsigned char*>(bytes.constData()),
            static_cast<std::size_t>(bytes.size())) == 1;
}

[[nodiscard]] std::expected<QByteArray, std::string> sign(EVP_PKEY* key, const QByteArray& data)
{
    DigestContextPtr context(EVP_MD_CTX_new(), EVP_MD_CTX_free);
    EVP_PKEY_CTX* key_context = nullptr;
    if (!context || EVP_DigestSignInit(context.get(), &key_context, EVP_sha256(), nullptr, key) != 1 ||
        EVP_PKEY_CTX_set_rsa_padding(key_context, RSA_PKCS1_PSS_PADDING) <= 0 ||
        EVP_PKEY_CTX_set_rsa_pss_saltlen(key_context, -1) <= 0 ||
        EVP_DigestSignUpdate(context.get(), data.constData(), static_cast<std::size_t>(data.size())) != 1) {
        return std::unexpected("心跳签名失败");
    }
    std::size_t size = 0;
    if (EVP_DigestSignFinal(context.get(), nullptr, &size) != 1) return std::unexpected("心跳签名失败");
    QByteArray signature(static_cast<qsizetype>(size), Qt::Uninitialized);
    if (EVP_DigestSignFinal(context.get(), reinterpret_cast<unsigned char*>(signature.data()), &size) != 1) {
        return std::unexpected("心跳签名失败");
    }
    signature.resize(static_cast<qsizetype>(size));
    return signature;
}

} // namespace

struct FriendsService::MulticastLink final {
    explicit MulticastLink(asio::io_context& io) : socket(io) {}
    asio::ip::udp::socket socket;
    asio::ip::udp::endpoint group;
    asio::ip::udp::endpoint sender;
    std::array<char, 8192> receive_buffer{};
};

FriendsService::FriendsService(settings::PreferencesService& preferences, config::Store& store)
    : preferences_(preferences), store_(store)
{
}

FriendsService::~FriendsService()
{
    io_.stop();
    if (worker_.joinable()) worker_.join();
    asio::error_code ignored;
    for (const auto& link : links_) link->socket.close(ignored);
}

std::expected<void, std::string> FriendsService::start()
{
    if (started_.exchange(true)) return {};
    asio::error_code error;
    const auto group_v4 = asio::ip::make_address_v4(multicast_address, error);
    if (error) {
        started_ = false;
        return std::unexpected(error.message());
    }
    auto group_v6 = asio::ip::make_address_v6(multicast_address_v6, error);
    if (error) {
        started_ = false;
        return std::unexpected(error.message());
    }

    std::unordered_set<std::string> configured_links;
    std::string last_error;
    for (const auto& interface : network_interfaces()) {
        if (!interface.ipv4.is_unspecified()) {
            const std::string key = "4:" + interface.ipv4.to_string();
            if (configured_links.insert(key).second) {
                auto link = std::make_shared<MulticastLink>(io_);
                link->group = asio::ip::udp::endpoint(group_v4, multicast_port);
                link->socket.open(asio::ip::udp::v4(), error);
                if (!error) link->socket.set_option(asio::socket_base::reuse_address(true), error);
                if (!error) link->socket.bind(asio::ip::udp::endpoint(asio::ip::udp::v4(), multicast_port), error);
                if (!error) link->socket.set_option(asio::ip::multicast::enable_loopback(true), error);
                if (!error) link->socket.set_option(asio::ip::multicast::outbound_interface(interface.ipv4), error);
                if (!error) link->socket.set_option(asio::ip::multicast::join_group(group_v4, interface.ipv4), error);
                if (!error) {
                    links_.push_back(std::move(link));
                } else {
                    last_error = error.message();
                    link->socket.close();
                }
            }
        }
        if (interface.ipv6_index != 0) {
            const std::string key = "6:" + std::to_string(interface.ipv6_index);
            if (configured_links.insert(key).second) {
                auto link = std::make_shared<MulticastLink>(io_);
                auto scoped_group = group_v6;
                scoped_group.scope_id(interface.ipv6_index);
                link->group = asio::ip::udp::endpoint(scoped_group, multicast_port);
                link->socket.open(asio::ip::udp::v6(), error);
                if (!error) link->socket.set_option(asio::socket_base::reuse_address(true), error);
                if (!error) link->socket.set_option(asio::ip::v6_only(true), error);
                if (!error) link->socket.bind(asio::ip::udp::endpoint(asio::ip::udp::v6(), multicast_port), error);
                if (!error) link->socket.set_option(asio::ip::multicast::enable_loopback(true), error);
                if (!error) link->socket.set_option(asio::ip::multicast::outbound_interface(interface.ipv6_index), error);
                if (!error) link->socket.set_option(asio::ip::multicast::join_group(group_v6, interface.ipv6_index), error);
                if (!error) {
                    links_.push_back(std::move(link));
                } else {
                    last_error = error.message();
                    link->socket.close();
                }
            }
        }
    }
    if (links_.empty()) {
        started_ = false;
        return std::unexpected(last_error.empty() ? "没有可用的多播网络接口" : last_error);
    }
    for (const auto& link : links_) receive(link);
    broadcast();
    worker_ = std::thread([this] { io_.run(); });
    return {};
}

void FriendsService::receive(const std::shared_ptr<MulticastLink>& link)
{
    link->socket.async_receive_from(asio::buffer(link->receive_buffer), link->sender,
        [this, link](const asio::error_code& error, std::size_t bytes) {
            if (!error) (void)process_datagram(std::string_view(link->receive_buffer.data(), bytes));
            if (link->socket.is_open()) receive(link);
        });
}

void FriendsService::broadcast()
{
    const auto private_pem = keypair_json(preferences_);
    if (private_pem) {
        const QByteArray& pem = *private_pem;
        BIO* raw_bio = BIO_new_mem_buf(pem.constData(), pem.size());
        std::unique_ptr<BIO, decltype(&BIO_free)> bio(raw_bio, BIO_free);
        KeyPtr key(bio ? PEM_read_bio_PrivateKey(bio.get(), nullptr, nullptr, nullptr) : nullptr, EVP_PKEY_free);
        if (key) {
            const std::string id = account_id();
            const auto nickname_value = preferences_.get("account.nickname");
            const QString nickname = nickname_value && *nickname_value
                ? QString::fromUtf8((**nickname_value).c_str()) : QString{};
            QJsonArray operations;
            {
                std::lock_guard lock(operations_mutex_);
                const auto own_operations = operations_.find(id);
                if (own_operations != operations_.end()) {
                    for (const auto& operation : own_operations->second) {
                        operations.append(QString::fromUtf8(operation.c_str()));
                    }
                }
            }
            QJsonObject payload;
            payload.insert(QStringLiteral("id"), QString::fromStdString(id));
            payload.insert(QStringLiteral("nickname"), nickname);
            payload.insert(QStringLiteral("timestamp"), static_cast<qint64>(unix_seconds()));
            payload.insert(QStringLiteral("operations"), operations);
            const QByteArray payload_bytes = QJsonDocument(payload).toJson(QJsonDocument::Compact);
            const auto signature = sign(key.get(), payload_bytes);
            if (signature) {
                QJsonObject packet;
                packet.insert(QStringLiteral("payload"), payload);
                packet.insert(QStringLiteral("signature"), QString::fromLatin1(signature->toBase64()));
                auto bytes = std::make_shared<QByteArray>(QJsonDocument(packet).toJson(QJsonDocument::Compact));
                for (const auto& link : links_) {
                    link->socket.async_send_to(asio::buffer(bytes->constData(), static_cast<std::size_t>(bytes->size())), link->group,
                        [bytes](const asio::error_code&, std::size_t) {});
                }
            }
        }
    }
    schedule_broadcast();
}

void FriendsService::schedule_broadcast()
{
    timer_.expires_after(std::chrono::seconds(heartbeat_interval_seconds));
    timer_.async_wait([this](const asio::error_code& error) {
        if (!error) broadcast();
    });
}

std::expected<void, std::string> FriendsService::process_datagram(std::string_view packet)
{
    const QByteArray bytes(packet.data(), static_cast<qsizetype>(packet.size()));
    const auto document = QJsonDocument::fromJson(bytes);
    if (!document.isObject()) return std::unexpected("无效心跳");
    const auto object = document.object();
    const auto payload = object.value(QStringLiteral("payload")).toObject();
    const std::string id = payload.value(QStringLiteral("id")).toString().toStdString();
    if (id.empty() || id == account_id()) return std::unexpected("无效心跳账号");
    const auto listed = store_.list_friends();
    if (!listed) return std::unexpected(listed.error().message);
    const auto found = std::find_if(listed->begin(), listed->end(), [&id](const auto& item) { return item.id == id; });
    if (found == listed->end()) return std::unexpected("未添加的账号");
    auto key = decode_public(found->public_key_base64);
    if (!key) return std::unexpected(key.error());
    const QByteArray canonical = QJsonDocument(payload).toJson(QJsonDocument::Compact);
    const std::string signature = object.value(QStringLiteral("signature")).toString().toLatin1().toStdString();
    if (!verify_signature(key->get(), std::string_view(canonical.constData(), static_cast<std::size_t>(canonical.size())), signature)) {
        return std::unexpected("心跳签名无效");
    }
    const auto now = unix_seconds();
    const auto timestamp = payload.value(QStringLiteral("timestamp")).toInteger();
    if (timestamp <= 0 || std::abs(now - timestamp) > offline_after_seconds) return std::unexpected("心跳已过期");
    {
        std::lock_guard lock(operations_mutex_);
        if (const auto previous = last_received_signatures_.find(id);
            previous != last_received_signatures_.end() && previous->second == signature) return {};
    }
    const std::int64_t online_since = found->last_seen_at && now - *found->last_seen_at <= offline_after_seconds && found->online_since
        ? *found->online_since : now;
    if (auto result = store_.confirm_friend(id, now); !result) return std::unexpected(result.error().message);
    const std::string nickname = payload.value(QStringLiteral("nickname")).toString().toUtf8().toStdString();
    if (auto result = store_.touch_friend(id, nickname, now, online_since); !result) return std::unexpected(result.error().message);
    std::vector<std::string> operations;
    for (const auto& item : payload.value(QStringLiteral("operations")).toArray()) {
        if (item.isString()) operations.push_back(item.toString().toUtf8().toStdString());
    }
    {
        std::lock_guard lock(operations_mutex_);
        last_received_signatures_[id] = signature;
        operations_[id] = std::move(operations);
    }
    return {};
}

std::expected<std::vector<FriendView>, std::string> FriendsService::friends() const
{
    const auto records = store_.list_friends();
    if (!records) return std::unexpected(records.error().message);
    const auto now = unix_seconds();
    std::unordered_map<std::string, std::vector<std::string>> cached_addresses;
    const auto endpoint_value = preferences_.get("network.friend_endpoints");
    if (endpoint_value && *endpoint_value) {
        const QByteArray json((**endpoint_value).data(), static_cast<qsizetype>((**endpoint_value).size()));
        const auto document = QJsonDocument::fromJson(json);
        if (document.isObject()) {
            const auto object = document.object();
            for (const auto& record : *records) {
                for (const auto& address : object.value(QString::fromStdString(record.id)).toArray()) {
                    if (address.isString()) cached_addresses[record.id].push_back(address.toString().toStdString());
                }
            }
        }
    }
    std::vector<FriendView> result;
    result.reserve(records->size());
    std::lock_guard lock(operations_mutex_);
    for (const auto& record : *records) {
        FriendView view;
        view.record = record;
        if (const auto addresses = cached_addresses.find(record.id); addresses != cached_addresses.end()) {
            view.addresses = addresses->second;
        }
        if (!record.confirmed_at) {
            view.presence = Presence::unknown;
            view.duration_seconds = std::max<std::int64_t>(0, now - record.added_at);
        } else if (record.last_seen_at && now - *record.last_seen_at <= offline_after_seconds) {
            view.presence = Presence::online;
            view.duration_seconds = record.online_since ? std::max<std::int64_t>(0, now - *record.online_since) : 0;
        } else {
            view.presence = Presence::offline;
            view.duration_seconds = record.last_seen_at ? std::max<std::int64_t>(0, now - *record.last_seen_at - offline_after_seconds) : 0;
        }
        if (const auto found = operations_.find(record.id); found != operations_.end()) view.operations = found->second;
        result.push_back(std::move(view));
    }
    return result;
}

std::expected<void, std::string> FriendsService::add_friend(std::string public_key_base64, std::string nickname)
{
    const auto id = id_for_public(public_key_base64);
    if (!id) return std::unexpected(id.error());
    if (*id == account_id()) return std::unexpected("不能添加自己的账号");
    const auto now = unix_seconds();
    const auto result = store_.add_friend(config::FriendRecord{*id, std::move(public_key_base64), std::move(nickname), now});
    if (!result) return std::unexpected((result.error().code & 0xff) == 19 ? "好友已存在" : result.error().message);
    return {};
}

void FriendsService::set_operations(std::vector<std::string> operations)
{
    std::lock_guard lock(operations_mutex_);
    operations_[account_id()] = std::move(operations);
}

std::expected<void, std::string> FriendsService::remove_friend(std::string_view id)
{
    const auto result = store_.remove_friend(id);
    if (!result) return std::unexpected(result.error().message);
    std::lock_guard lock(operations_mutex_);
    last_received_signatures_.erase(std::string(id));
    operations_.erase(std::string(id));
    return {};
}

std::string FriendsService::account_id() const
{
    const auto value = public_key_base64();
    const auto id = id_for_public(value);
    return id ? *id : std::string{};
}

std::string FriendsService::public_key_base64() const
{
    const auto value = preferences_.get("account.keypair");
    if (!value || !*value) return {};
    const QByteArray json((**value).data(), static_cast<qsizetype>((**value).size()));
    const auto document = QJsonDocument::fromJson(json);
    if (!document.isObject()) return {};
    const QByteArray pem = document.object().value(QStringLiteral("publicKey")).toString().toUtf8();
    BIO* raw_bio = BIO_new_mem_buf(pem.constData(), pem.size());
    std::unique_ptr<BIO, decltype(&BIO_free)> bio(raw_bio, BIO_free);
    KeyPtr key(bio ? PEM_read_bio_PUBKEY(bio.get(), nullptr, nullptr, nullptr) : nullptr, EVP_PKEY_free);
    if (!key || EVP_PKEY_base_id(key.get()) != EVP_PKEY_RSA || EVP_PKEY_bits(key.get()) != 4096) return {};
    const int size = i2d_PUBKEY(key.get(), nullptr);
    if (size <= 0) return {};
    QByteArray der(size, Qt::Uninitialized);
    unsigned char* output = reinterpret_cast<unsigned char*>(der.data());
    if (i2d_PUBKEY(key.get(), &output) != size) return {};
    return der.toBase64().toStdString();
}

} // namespace local_team::network
