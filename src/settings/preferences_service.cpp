#include "preferences_service.hpp"

#include "../config/config_store.hpp"

#include <utility>

namespace local_team::settings {

std::expected<std::optional<std::string>, PreferenceError>
PreferencesService::get(std::string_view key) const
{
    auto result = store_.get(key);
    if (!result) return std::unexpected(PreferenceError{result.error().message});
    return std::move(*result);
}

std::expected<void, PreferenceError>
PreferencesService::set(std::string_view key, std::string_view value)
{
    auto transaction_result = store_.begin_transaction();
    if (!transaction_result) return std::unexpected(PreferenceError{transaction_result.error().message});
    auto transaction = std::move(*transaction_result);
    if (auto result = transaction.set(key, value); !result) {
        return std::unexpected(PreferenceError{result.error().message});
    }
    if (auto result = transaction.commit(); !result) {
        return std::unexpected(PreferenceError{result.error().message});
    }
    return {};
}

} // namespace local_team::settings
