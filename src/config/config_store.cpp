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

    if (auto result = execute(database_, "BEGIN IMMEDIATE"); !result) {
        return result;
    }

    auto version_statement = prepare(database_, "PRAGMA user_version");
    if (!version_statement) {
        (void)execute(database_, "ROLLBACK");
        return std::unexpected(version_statement.error());
    }

    const int step_result = sqlite3_step(version_statement->get());
    if (step_result != SQLITE_ROW) {
        auto error = make_error(database_, step_result, "read schema version");
        (void)execute(database_, "ROLLBACK");
        return std::unexpected(std::move(error));
    }

    const int schema_version = sqlite3_column_int(version_statement->get(), 0);
    version_statement->reset();

    if (schema_version < 0 || schema_version > 1) {
        (void)execute(database_, "ROLLBACK");
        return std::unexpected(StorageError{SQLITE_SCHEMA, "unsupported database schema version"});
    }

    if (schema_version == 0) {
        if (auto result = execute(database_,
                "CREATE TABLE settings ("
                "key TEXT PRIMARY KEY NOT NULL CHECK(length(key) > 0), "
                "value TEXT NOT NULL"
                ") WITHOUT ROWID"); !result) {
            (void)execute(database_, "ROLLBACK");
            return result;
        }
        if (auto result = execute(database_, "PRAGMA user_version = 1"); !result) {
            (void)execute(database_, "ROLLBACK");
            return result;
        }
    }

    return execute(database_, "COMMIT");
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
