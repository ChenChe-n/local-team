#pragma once

#include <QColor>
#include <QObject>
#include <QString>
#include <QTimer>

#include <array>
#include <cstddef>
#include <functional>

namespace local_team::settings { class PreferencesService; }
namespace local_team::ui {
class BackgroundCanvas;
class FloatingGearButton;
}
class QLabel;
class QPushButton;
class QVBoxLayout;
class QWidget;
class QFrame;
namespace fluent::basicinput { class Slider; }

namespace local_team::ui {

/// @brief Owns appearance preference controls and applies theme changes.
class AppearanceSettingsPage final : public QObject {
public:
    AppearanceSettingsPage(settings::PreferencesService& preferences,
        BackgroundCanvas& background_canvas, FloatingGearButton& settings_button,
        QWidget& root, QFrame& settings_panel, QString profile_directory,
        std::function<void(const QColor&, const QColor&, const QColor&, const QColor&, const QColor&, const QColor&)> theme_changed,
        QObject* parent = nullptr);

    [[nodiscard]] QWidget* create_theme_page(QWidget* parent);

private:
    struct ThemePalette final {
        QString id;
        QString name;
        QColor background;
        QColor surface;
        QColor accent;
        QColor text;
        QColor secondary_text;
        QColor divider;
        QColor hover;
        QColor selected;
        int transparency{};
    };

    void add_theme_row(QVBoxLayout* layout, const QString& title, QWidget* control, QWidget* parent);
    void load_theme_preferences();
    void apply_theme();
    void apply_fluent_tokens();
    void persist_theme(const QString& key, const QString& value);
    void select_theme(std::size_t index);
    void choose_theme_color(std::size_t color_index, QWidget* anchor);
    void update_theme_controls();
    void save_pending_color_preference();
    void choose_background_image();
    void clear_background_image();
    [[nodiscard]] bool persist_background(const QString& path);

    settings::PreferencesService& preferences_;
    BackgroundCanvas& background_canvas_;
    FloatingGearButton& settings_button_;
    QWidget& root_;
    QFrame& settings_panel_;
    QString profile_directory_;
    std::function<void(const QColor&, const QColor&, const QColor&, const QColor&, const QColor&, const QColor&)> theme_changed_;
    std::array<ThemePalette, 8> themes_;
    std::size_t current_theme_{};
    QLabel* background_status_{};
    QWidget* custom_colors_section_{};
    QPushButton* choose_image_button_{};
    QPushButton* clear_image_button_{};
    fluent::basicinput::Slider* opacity_slider_{};
    QLabel* opacity_value_{};
    std::array<QPushButton*, 8> preset_buttons_{};
    std::array<QPushButton*, 8> color_buttons_{};
    QTimer theme_apply_timer_;
    QTimer preference_save_timer_;
    QString pending_color_key_;
    QString pending_color_value_;
    QColor applied_background_;
    QColor applied_accent_;
};

} // namespace local_team::ui
