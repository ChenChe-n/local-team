#pragma once

#include "friends_service.hpp"
#include "../settings/preferences_service.hpp"

#include <asio/io_context.hpp>
#include <asio/ssl/context.hpp>
#include <asio/steady_timer.hpp>

#include <atomic>
#include <chrono>
#include <cstdint>
#include <deque>
#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

namespace local_team::network {

/// @brief 通过签名 HTTPS 请求发布账号好友关系和地址，并缓存发现结果。
class PublicServerService final {
public:
    /// @brief 使用本机账号、好友数据和偏好设置创建公共发现客户端。
    PublicServerService(settings::PreferencesService& preferences, FriendsService& friends);
    PublicServerService(const PublicServerService&) = delete;
    PublicServerService& operator=(const PublicServerService&) = delete;
    /// @brief 停止 HTTPS 请求、轮询和工作线程。
    ~PublicServerService();

    /// @brief 启动服务器同步与五秒心跳。
    [[nodiscard]] bool start();

private:
    struct Job final {
        std::string path;
        std::string payload;
        std::string friend_snapshot;
        std::string ip_snapshot;
        bool updates_friends{};
        bool updates_ips{};
        bool full_sync{};
        bool pulse{};
        std::uint64_t generation{};
    };
    void tick();
    void schedule_tick();
    void enqueue(Job job);
    void start_next();
    void update_peer_cache(std::string_view response);

    settings::PreferencesService& preferences_;
    FriendsService& friends_;
    asio::ssl::context tls_context_{asio::ssl::context::tls_client};
    asio::io_context io_;
    asio::steady_timer timer_{io_};
    std::thread worker_;
    std::atomic_bool started_{};
    std::deque<Job> jobs_;
    bool request_active_{};
    bool full_sync_required_{true};
    bool set_request_pending_{};
    bool pulse_pending_{};
    std::string server_url_;
    std::uint64_t server_generation_{};
    std::string synced_friend_ids_;
    std::string synced_ips_;
    std::chrono::steady_clock::time_point last_pulse_{};
    std::vector<std::string> observed_friend_ids_;
    std::vector<std::string> observed_ips_;
};

} // namespace local_team::network
