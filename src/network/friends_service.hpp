#pragma once

#include "../config/config_store.hpp"
#include "../settings/preferences_service.hpp"

#include <asio/io_context.hpp>
#include <asio/ip/udp.hpp>
#include <asio/steady_timer.hpp>

#include <cstdint>
#include <atomic>
#include <expected>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>
#include <thread>
#include <unordered_map>
#include <vector>

namespace local_team::network {

enum class Presence { unknown, online, offline };

struct FriendView final {
    config::FriendRecord record;
    Presence presence{Presence::unknown};
    std::int64_t duration_seconds{};
    std::vector<std::string> operations;
    std::vector<std::string> addresses;
};

/// @brief 通过已签名的 UDP 多播心跳发现好友并维护在线状态。
class FriendsService final {
public:
    /// @brief 使用配置数据库创建本地发现服务。
    explicit FriendsService(settings::PreferencesService& preferences, config::Store& store);
    FriendsService(const FriendsService&) = delete;
    FriendsService& operator=(const FriendsService&) = delete;
    /// @brief 停止 Asio 接收、定时器和工作线程。
    ~FriendsService();

    /// @brief 启动异步广播和接收。
    [[nodiscard]] std::expected<void, std::string> start();
    /// @brief 获取按当前心跳时间计算的好友状态。
    [[nodiscard]] std::expected<std::vector<FriendView>, std::string> friends() const;
    /// @brief 校验并添加 DER Base64 公钥凭证。
    [[nodiscard]] std::expected<void, std::string> add_friend(std::string public_key_base64, std::string nickname);
    /// @brief 删除好友。
    [[nodiscard]] std::expected<void, std::string> remove_friend(std::string_view id);
    /// @brief 设置下一次心跳发布的活动名称。
    void set_operations(std::vector<std::string> operations);
    /// @brief 获取本机账号 ID。
    [[nodiscard]] std::string account_id() const;
    /// @brief 获取可分享的完整 DER Base64 公钥。
    [[nodiscard]] std::string public_key_base64() const;

private:
    struct MulticastLink;
    void receive(const std::shared_ptr<MulticastLink>& link);
    void broadcast();
    void schedule_broadcast();
    [[nodiscard]] std::expected<void, std::string> process_datagram(std::string_view packet);

    settings::PreferencesService& preferences_;
    config::Store& store_;
    asio::io_context io_;
    asio::steady_timer timer_{io_};
    std::vector<std::shared_ptr<MulticastLink>> links_;
    std::thread worker_;
    std::atomic_bool started_{};
    mutable std::mutex operations_mutex_;
    std::unordered_map<std::string, std::vector<std::string>> operations_;
    std::unordered_map<std::string, std::string> last_received_signatures_;
};

} // namespace local_team::network
