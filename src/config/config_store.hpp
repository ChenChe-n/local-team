#pragma once

#include <expected>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

struct sqlite3;

namespace local_team::config {

/// @brief 数据库操作失败信息。
struct StorageError final {
    int code{}; ///< SQLite 错误码。
    std::string message; ///< UTF-8 错误说明。
};

using Status = std::expected<void, StorageError>;

struct FriendRecord final {
    std::string id;
    std::string public_key_base64;
    std::string nickname;
    std::int64_t added_at{};
    std::optional<std::int64_t> confirmed_at;
    std::optional<std::int64_t> last_seen_at;
    std::optional<std::int64_t> online_since;
};

class Store;

/// @brief 具备 RAII 回滚保证的 SQLite 写事务。
class Transaction final {
public:
    Transaction(const Transaction&) = delete;
    Transaction& operator=(const Transaction&) = delete;
    Transaction& operator=(Transaction&&) = delete;
    /// @brief 转移事务及其连接锁。
    Transaction(Transaction&& other) noexcept;

    /// @brief 销毁事务；仍处于活动状态时回滚。
    ~Transaction();

    /// @brief 读取事务中的配置值。
    [[nodiscard]] std::expected<std::optional<std::string>, StorageError>
    get(std::string_view key) const;

    /// @brief 在事务中新增或覆盖配置值。
    [[nodiscard]] Status set(std::string_view key, std::string_view value);

    /// @brief 在事务中删除配置值。
    /// @return 删除时返回 true；键不存在时返回 false。
    [[nodiscard]] std::expected<bool, StorageError> erase(std::string_view key);

    /// @brief 提交事务；对象析构前未提交时自动回滚。
    [[nodiscard]] Status commit();

    /// @brief 回滚事务。
    [[nodiscard]] Status rollback();

private:
    friend class Store;

    Transaction(Store& store, std::unique_lock<std::mutex>&& lock);

    Store* store_{};
    std::unique_lock<std::mutex> lock_;
    bool active_{true};
};

/// @brief 存储应用配置；单连接访问由内部互斥锁串行化。
class Store final {
public:
    /// @brief 禁止复制或移动数据库连接。
    Store(const Store&) = delete;
    Store& operator=(const Store&) = delete;
    Store(Store&&) = delete;
    Store& operator=(Store&&) = delete;
    /// @brief 关闭数据库连接。
    ~Store();

    /// @brief 打开或创建数据库及当前 schema。
    /// @param path 数据库文件路径；父目录不存在时会创建。
    [[nodiscard]] static std::expected<std::unique_ptr<Store>, StorageError>
    open(const std::filesystem::path& path);

    /// @brief 按键读取 UTF-8 配置值。
    [[nodiscard]] std::expected<std::optional<std::string>, StorageError>
    get(std::string_view key) const;

    /// @brief 新增或覆盖 UTF-8 配置值。
    [[nodiscard]] Status set(std::string_view key, std::string_view value);

    /// @brief 删除配置值。
    /// @return 删除时返回 true；键不存在时返回 false。
    [[nodiscard]] std::expected<bool, StorageError> erase(std::string_view key);

    /// @brief 新增好友凭证。
    [[nodiscard]] Status add_friend(const FriendRecord& friend_record);

    /// @brief 获取全部好友。
    [[nodiscard]] std::expected<std::vector<FriendRecord>, StorageError> list_friends() const;

    /// @brief 删除好友。
    [[nodiscard]] Status remove_friend(std::string_view id);

    /// @brief 标记好友密钥交换已确认。
    [[nodiscard]] Status confirm_friend(std::string_view id, std::int64_t confirmed_at);

    /// @brief 更新好友在线时间和昵称。
    [[nodiscard]] Status touch_friend(std::string_view id, std::string_view nickname,
        std::int64_t last_seen_at, std::int64_t online_since);

    /// @brief 开始写事务；事务存活期间该连接的其他操作会等待。
    /// @pre Store 必须比返回的 Transaction 活得更久。
    [[nodiscard]] std::expected<Transaction, StorageError> begin_transaction();

private:
    friend class Transaction;

    explicit Store(sqlite3* database);

    [[nodiscard]] Status initialize();
    [[nodiscard]] std::expected<std::optional<std::string>, StorageError>
    get_unlocked(std::string_view key) const;
    [[nodiscard]] Status set_unlocked(std::string_view key, std::string_view value);
    [[nodiscard]] std::expected<bool, StorageError> erase_unlocked(std::string_view key);

    sqlite3* database_{};
    mutable std::mutex mutex_;
};

} // namespace local_team::config
