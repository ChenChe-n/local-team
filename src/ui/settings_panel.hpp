#pragma once

#include <QColor>
#include <QFrame>
#include <QPushButton>

#include "../network/friends_service.hpp"

#include <array>
#include <QString>

namespace local_team::settings { class PreferencesService; }
namespace local_team::ui {
inline constexpr int settings_panel_width = 560;

class BackgroundCanvas;
class FloatingGearButton;

class SettingsPanel final : public QFrame {
public:
    SettingsPanel(settings::PreferencesService& preferences, network::FriendsService& friends, BackgroundCanvas& background_canvas,
        FloatingGearButton& settings_button, QWidget* root, QString profile_directory, QString cache_path,
        QString version, QWidget* parent = nullptr);

private:
    void update_category_styles();
    void update_label_colors();

    QWidget* root_widget_{};
    std::array<QPushButton*, 9> category_buttons_{};
    QColor theme_text_{QStringLiteral("#242424")};
    QColor theme_secondary_text_{QStringLiteral("#424242")};
    QColor theme_accent_{QStringLiteral("#0F6CBD")};
    QColor theme_hover_{QStringLiteral("#F0F0F0")};
    QColor theme_selected_{QStringLiteral("#EBF3FC")};
    QColor theme_divider_{QStringLiteral("#D1D1D1")};
};

} // namespace local_team::ui
