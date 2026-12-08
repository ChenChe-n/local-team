#pragma once

#include <expected>
#include <optional>
#include <string>
#include <string_view>

namespace local_team::config { class Store; }

namespace local_team::settings {

struct PreferenceError final {
    std::string message;
};

/// @brief Application preference access, independent of the storage backend.
class PreferencesService final {
public:
    explicit PreferencesService(config::Store& store) : store_(store) {}

    [[nodiscard]] std::expected<std::optional<std::string>, PreferenceError>
    get(std::string_view key) const;
    [[nodiscard]] std::expected<void, PreferenceError>
    set(std::string_view key, std::string_view value);

private:
    config::Store& store_;
};

} // namespace local_team::settings
