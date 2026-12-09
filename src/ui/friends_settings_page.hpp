#pragma once

#include "../network/friends_service.hpp"

#include <QWidget>

#include <vector>

class QLineEdit;
class QVBoxLayout;

namespace local_team::ui {

/// @brief 搜索、添加并管理已保存的好友身份。
class FriendsSettingsPage final : public QWidget {
public:
    /// @brief 创建好友管理界面。
    explicit FriendsSettingsPage(network::FriendsService& friends, QWidget* parent = nullptr);

private:
    void refresh();
    void add_friend();
    void rebuild_rows(const std::vector<network::FriendView>& friends);

    network::FriendsService& friends_;
    QLineEdit* search_{};
    QVBoxLayout* rows_layout_{};
};

} // namespace local_team::ui
