#include "config_store.hpp"

#include <sqlite3.h>

#include <limits>
#include <memory>
#include <system_error>
#include <utility>

namespace local_team::config {
namespace {

using Statement = std::unique_ptr<sqlite3_stmt, decltype(&sqlite3_finalize)>;

[[nodiscard]] StorageError make_error(sqlite3* database, int code, std::string_view context)
{
    const int actual_code = database != nullptr && sqlite3_extended_errcode(database) != SQLITE_OK
        ? sqlite3_extended_errcode(database)
        : code;
    const char* detail = database != nullptr ? sqlite3_errmsg(database) : sqlite3_errstr(code);
    std::string message(context);
    message.append(": ");
    message.append(detail != nullptr ? detail : "unknown SQLite error");
    return {actual_code, std::move(message)};
}

[[nodiscard]] StorageError argument_error(std::string_view context)
{
    return {SQLITE_MISUSE, std::string(context)};
}

[[nodiscard]] Status execute(sqlite3* database, const char* sql)
{
    char* detail = nullptr;
    const int result = sqlite3_exec(database, sql, nullptr, nullptr, &detail);
    if (result == SQLITE_OK) {
        return {};
    }

    std::string message = sql;
    message.append(": ");
    message.append(detail != nullptr ? detail : sqlite3_errmsg(database));
    sqlite3_free(detail);
    return std::unexpected(StorageError{sqlite3_extended_errcode(database), std::move(message)});
}

[[nodiscard]] std::expected<Statement, StorageError> prepare(sqlite3* database, const char* sql)
{
    sqlite3_stmt* raw_statement = nullptr;
    const int result = sqlite3_prepare_v2(database, sql, -1, &raw_statement, nullptr);
    if (result != SQLITE_OK) {
        return std::unexpected(make_error(database, result, "prepare statement"));
    }
    return Statement{raw_statement, sqlite3_finalize};
}

[[nodiscard]] Status validate_text(std::string_view text, bool allow_empty, std::string_view label)
{
    if ((!allow_empty && text.empty()) || text.find('\0') != std::string_view::npos ||
        text.size() > static_cast<std::size_t>(std::numeric_limits<int>::max())) {
        return std::unexpected(argument_error(label));
    }
    return {};
}

[[nodiscard]] Status bind_text(
    sqlite3* database,
    sqlite3_stmt* statement,
    int index,
    std::string_view value)
{
    const char* data = value.empty() ? "" : value.data();
    const int result = sqlite3_bind_text(
        statement,
        index,
        data,
        static_cast<int>(value.size()),
        SQLITE_TRANSIENT);
    if (result != SQLITE_OK) {
        return std::unexpected(make_error(database, result, "bind text"));
    }
    return {};
}

[[nodiscard]] Status require_active(bool active)
{
    if (!active) {
        return std::unexpected(argument_error("transaction is no longer active"));
    }
    return {};
}

} // namespace

Transaction::Transaction(Store& store, std::unique_lock<std::mutex>&& lock)
    : store_(&store), lock_(std::move(lock))
{
}

Transaction::Transaction(Transaction&& other) noexcept
    : store_(std::exchange(other.store_, nullptr)),
      lock_(std::move(other.lock_)),
      active_(std::exchange(other.active_, false))
{
}

Transaction::~Transaction()
{
    if (active_ && store_ != nullptr) {
        (void)execute(store_->database_, "ROLLBACK");
    }
}

std::expected<std::optional<std::string>, StorageError> Transaction::get(std::string_view key) const
{
    if (auto active = require_active(active_); !active) {
        return std::unexpected(active.error());
    }
    return store_->get_unlocked(key);
}

Status Transaction::set(std::string_view key, std::string_view value)
{
    if (auto active = require_active(active_); !active) {
        return std::unexpected(active.error());
    }
    return store_->set_unlocked(key, value);
}

std::expected<bool, StorageError> Transaction::erase(std::string_view key)
{
    if (auto active = require_active(active_); !active) {
        return std::unexpected(active.error());
    }
    return store_->erase_unlocked(key);
}

Status Transaction::commit()
{
    if (auto active = require_active(active_); !active) {
        return std::unexpected(active.error());
    }

    auto result = execute(store_->database_, "COMMIT");
    if (result || sqlite3_get_autocommit(store_->database_) != 0) {
        active_ = false;
        if (lock_.owns_lock()) {
            lock_.unlock();
        }
    }
    return result;
}

Status Transaction::rollback()
{
    if (auto active = require_active(active_); !active) {
        return std::unexpected(active.error());
    }

    auto result = execute(store_->database_, "ROLLBACK");
    if (result || sqlite3_get_autocommit(store_->database_) != 0) {
        active_ = false;
        if (lock_.owns_lock()) {
            lock_.unlock();
        }
    }
    return result;
}

Store::Store(sqlite3* database)
    : database_(database)
{
}

Store::~Store()
{
    if (database_ != nullptr) {
        sqlite3_close_v2(database_);
    }
}

std::expected<std::unique_ptr<Store>, StorageError> Store::open(const std::filesystem::path& path)
{
    if (path.empty()) {
        return std::unexpected(StorageError{SQLITE_CANTOPEN, "database path is empty"});
    }

    std::error_code filesystem_error;
    if (!path.parent_path().empty()) {
        std::filesystem::create_directories(path.parent_path(), filesystem_error);
        if (filesystem_error) {
            return std::unexpected(StorageError{
                SQLITE_CANTOPEN,
                "create database directory: " + filesystem_error.message()});
        }
    }

    const auto path_utf8 = path.u8string();
    const auto* path_data = reinterpret_cast<const char*>(path_utf8.c_str());
    sqlite3* database = nullptr;
    const int result = sqlite3_open_v2(
        path_data,
        &database,
        SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE | SQLITE_OPEN_FULLMUTEX,
        nullptr);
    if (result != SQLITE_OK) {
        auto error = make_error(database, result, "open database");
        if (database != nullptr) {
            sqlite3_close_v2(database);
        }
        return std::unexpected(std::move(error));
    }

    sqlite3_extended_result_codes(database, 1);
    if (const int timeout_result = sqlite3_busy_timeout(database, 5000); timeout_result != SQLITE_OK) {
        auto error = make_error(database, timeout_result, "set busy timeout");
        sqlite3_close_v2(database);
        return std::unexpected(std::move(error));
    }

    auto store = std::unique_ptr<Store>(new Store(database));
    auto initialized = store->initialize();
    if (!initialized) {
        return std::unexpected(initialized.error());
    }
    return std::move(store);
}

Status Store::initialize()
{
    if (auto result = execute(database_, "PRAGMA foreign_keys = ON"); !result) {
        return result;
    }
    auto journal_mode = prepare(database_, "PRAGMA journal_mode = WAL");
    if (!journal_mode) {
        return std::unexpected(journal_mode.error());
    }
    const int journal_result = sqlite3_step(journal_mode->get());
    if (journal_result != SQLITE_ROW) {
        return std::unexpected(make_error(database_, journal_result, "enable WAL journal mode"));
    }
    const auto* journal_mode_text = sqlite3_column_text(journal_mode->get(), 0);
    if (journal_mode_text == nullptr || std::string_view(reinterpret_cast<const char*>(journal_mode_text)) != "wal") {
        return std::unexpected(StorageError{SQLITE_ERROR, "SQLite did not enable WAL journal mode"});
    }
    journal_mode->reset();
    if (auto result = execute(database_, "PRAGMA synchronous = FULL"); !result) {
        return result;
    }
    if (auto result = execute(database_,
            "CREATE TABLE IF NOT EXISTS settings ("
            "key TEXT PRIMARY KEY NOT NULL CHECK(length(key) > 0), "
            "value TEXT NOT NULL"
            ") WITHOUT ROWID"); !result) {
        return result;
    }
    return execute(database_,
        "CREATE TABLE IF NOT EXISTS friends ("
        "id TEXT PRIMARY KEY NOT NULL, "
        "public_key TEXT NOT NULL, "
        "nickname TEXT NOT NULL DEFAULT '', "
        "added_at INTEGER NOT NULL, "
        "confirmed_at INTEGER, "
        "last_seen_at INTEGER, "
        "online_since INTEGER"
        ") WITHOUT ROWID");
}

std::expected<std::optional<std::string>, StorageError> Store::get(std::string_view key) const
{
    std::lock_guard lock(mutex_);
    return get_unlocked(key);
}

Status Store::set(std::string_view key, std::string_view value)
{
    std::lock_guard lock(mutex_);
    return set_unlocked(key, value);
}

std::expected<bool, StorageError> Store::erase(std::string_view key)
{
    std::lock_guard lock(mutex_);
    return erase_unlocked(key);
}

Status Store::add_friend(const FriendRecord& friend_record)
{
    std::lock_guard lock(mutex_);
    auto statement = prepare(database_,
        "INSERT INTO friends(id, public_key, nickname, added_at) VALUES(?1, ?2, ?3, ?4)");
    if (!statement) return std::unexpected(statement.error());
    if (auto result = bind_text(database_, statement->get(), 1, friend_record.id); !result) return result;
    if (auto result = bind_text(database_, statement->get(), 2, friend_record.public_key_base64); !result) return result;
    if (auto result = bind_text(database_, statement->get(), 3, friend_record.nickname); !result) return result;
    if (sqlite3_bind_int64(statement->get(), 4, friend_record.added_at) != SQLITE_OK) {
        return std::unexpected(make_error(database_, sqlite3_errcode(database_), "bind friend timestamp"));
    }
    const int result = sqlite3_step(statement->get());
    if (result != SQLITE_DONE) return std::unexpected(make_error(database_, result, "add friend"));
    return {};
}

std::expected<std::vector<FriendRecord>, StorageError> Store::list_friends() const
{
    std::lock_guard lock(mutex_);
    auto statement = prepare(database_,
        "SELECT id, public_key, nickname, added_at, confirmed_at, last_seen_at, online_since "
        "FROM friends ORDER BY added_at, id");
    if (!statement) return std::unexpected(statement.error());

    std::vector<FriendRecord> friends;
    for (;;) {
        const int result = sqlite3_step(statement->get());
        if (result == SQLITE_DONE) break;
        if (result != SQLITE_ROW) return std::unexpected(make_error(database_, result, "list friends"));

        const auto read_text = [this, &statement](int column) {
            const auto* text = sqlite3_column_text(statement->get(), column);
            const int size = sqlite3_column_bytes(statement->get(), column);
            return text != nullptr && size > 0
                ? std::string(reinterpret_cast<const char*>(text), static_cast<std::size_t>(size))
                : std::string{};
        };
        FriendRecord friend_record;
        friend_record.id = read_text(0);
        friend_record.public_key_base64 = read_text(1);
        friend_record.nickname = read_text(2);
        friend_record.added_at = sqlite3_column_int64(statement->get(), 3);
        if (sqlite3_column_type(statement->get(), 4) != SQLITE_NULL) {
            friend_record.confirmed_at = sqlite3_column_int64(statement->get(), 4);
        }
        if (sqlite3_column_type(statement->get(), 5) != SQLITE_NULL) {
            friend_record.last_seen_at = sqlite3_column_int64(statement->get(), 5);
        }
        if (sqlite3_column_type(statement->get(), 6) != SQLITE_NULL) {
            friend_record.online_since = sqlite3_column_int64(statement->get(), 6);
        }
        friends.push_back(std::move(friend_record));
    }
    return friends;
}

Status Store::remove_friend(std::string_view id)
{
    std::lock_guard lock(mutex_);
    auto statement = prepare(database_, "DELETE FROM friends WHERE id = ?1");
    if (!statement) return std::unexpected(statement.error());
    if (auto result = bind_text(database_, statement->get(), 1, id); !result) return result;
    const int result = sqlite3_step(statement->get());
    if (result != SQLITE_DONE) return std::unexpected(make_error(database_, result, "remove friend"));
    return {};
}

Status Store::confirm_friend(std::string_view id, std::int64_t confirmed_at)
{
    std::lock_guard lock(mutex_);
    auto statement = prepare(database_, "UPDATE friends SET confirmed_at = COALESCE(confirmed_at, ?1) WHERE id = ?2");
    if (!statement) return std::unexpected(statement.error());
    if (sqlite3_bind_int64(statement->get(), 1, confirmed_at) != SQLITE_OK) {
        return std::unexpected(make_error(database_, sqlite3_errcode(database_), "bind friend confirmation time"));
    }
    if (auto result = bind_text(database_, statement->get(), 2, id); !result) return result;
    const int result = sqlite3_step(statement->get());
    if (result != SQLITE_DONE) return std::unexpected(make_error(database_, result, "confirm friend"));
    return {};
}

Status Store::touch_friend(std::string_view id, std::string_view nickname,
    std::int64_t last_seen_at, std::int64_t online_since)
{
    std::lock_guard lock(mutex_);
    auto statement = prepare(database_,
        "UPDATE friends SET nickname = CASE WHEN ?1 = '' THEN nickname ELSE ?1 END, "
        "last_seen_at = ?2, online_since = ?3 WHERE id = ?4");
    if (!statement) return std::unexpected(statement.error());
    if (auto result = bind_text(database_, statement->get(), 1, nickname); !result) return result;
    if (sqlite3_bind_int64(statement->get(), 2, last_seen_at) != SQLITE_OK ||
        sqlite3_bind_int64(statement->get(), 3, online_since) != SQLITE_OK) {
        return std::unexpected(make_error(database_, sqlite3_errcode(database_), "bind friend presence"));
    }
    if (auto result = bind_text(database_, statement->get(), 4, id); !result) return result;
    const int result = sqlite3_step(statement->get());
    if (result != SQLITE_DONE) return std::unexpected(make_error(database_, result, "update friend presence"));
    return {};
}

std::expected<Transaction, StorageError> Store::begin_transaction()
{
    std::unique_lock lock(mutex_);
    if (auto result = execute(database_, "BEGIN IMMEDIATE"); !result) {
        return std::unexpected(result.error());
    }

    Transaction transaction(*this, std::move(lock));
    return std::expected<Transaction, StorageError>{std::move(transaction)};
}

std::expected<std::optional<std::string>, StorageError> Store::get_unlocked(std::string_view key) const
{
    if (auto result = validate_text(key, false, "configuration key must be non-empty and contain no NUL"); !result) {
        return std::unexpected(result.error());
    }

    auto statement = prepare(database_, "SELECT value FROM settings WHERE key = ?1");
    if (!statement) {
        return std::unexpected(statement.error());
    }
    if (auto result = bind_text(database_, statement->get(), 1, key); !result) {
        return std::unexpected(result.error());
    }

    const int step_result = sqlite3_step(statement->get());
    if (step_result == SQLITE_DONE) {
        return std::optional<std::string>{};
    }
    if (step_result != SQLITE_ROW) {
        return std::unexpected(make_error(database_, step_result, "read configuration"));
    }

    const auto* text = sqlite3_column_text(statement->get(), 0);
    const int length = sqlite3_column_bytes(statement->get(), 0);
    std::string value;
    if (length > 0 && text != nullptr) {
        value.assign(reinterpret_cast<const char*>(text), static_cast<std::size_t>(length));
    }
    return std::optional<std::string>{std::move(value)};
}

Status Store::set_unlocked(std::string_view key, std::string_view value)
{
    if (auto result = validate_text(key, false, "configuration key must be non-empty and contain no NUL"); !result) {
        return result;
    }
    if (auto result = validate_text(value, true, "configuration value must not contain NUL"); !result) {
        return result;
    }

    auto statement = prepare(
        database_,
        "INSERT INTO settings(key, value) VALUES(?1, ?2) "
        "ON CONFLICT(key) DO UPDATE SET value = excluded.value");
    if (!statement) {
        return std::unexpected(statement.error());
    }
    if (auto result = bind_text(database_, statement->get(), 1, key); !result) {
        return result;
    }
    if (auto result = bind_text(database_, statement->get(), 2, value); !result) {
        return result;
    }

    const int step_result = sqlite3_step(statement->get());
    if (step_result != SQLITE_DONE) {
        return std::unexpected(make_error(database_, step_result, "write configuration"));
    }
    return {};
}

std::expected<bool, StorageError> Store::erase_unlocked(std::string_view key)
{
    if (auto result = validate_text(key, false, "configuration key must be non-empty and contain no NUL"); !result) {
        return std::unexpected(result.error());
    }

    auto statement = prepare(database_, "DELETE FROM settings WHERE key = ?1");
    if (!statement) {
        return std::unexpected(statement.error());
    }
    if (auto result = bind_text(database_, statement->get(), 1, key); !result) {
        return std::unexpected(result.error());
    }

    const int step_result = sqlite3_step(statement->get());
    if (step_result != SQLITE_DONE) {
        return std::unexpected(make_error(database_, step_result, "delete configuration"));
    }
    return sqlite3_changes64(database_) > 0;
}

} // namespace local_team::config
