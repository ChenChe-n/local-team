#pragma once

#include <QColor>
#include <QMainWindow>

class QFrame;
class QPushButton;
class QResizeEvent;
class QShowEvent;
class QByteArray;
class QEvent;

namespace local_team::settings { class PreferencesService; }
namespace local_team::network { class FriendsService; }
namespace local_team::ui {
class BackgroundCanvas;
class FloatingGearButton;
class SettingsPanel;
class WindowControls;

/// @brief Main application window and overlay layout.
class MainWindow final : public QMainWindow {
public:
    explicit MainWindow(QString profile_directory, QString cache_path, QString version,
        settings::PreferencesService& preferences, network::FriendsService& friends, QWidget* parent = nullptr);
    /// @brief Applies the active theme to the floating window controls.
    void set_window_controls_theme(const QColor& accent, const QColor& foreground);

protected:
    void resizeEvent(QResizeEvent* event) override;
    void showEvent(QShowEvent* event) override;
    void changeEvent(QEvent* event) override;
    bool nativeEvent(const QByteArray& event_type, void* message, qintptr* result) override;

private:
    void set_settings_visible(bool visible);
    void update_overlay_geometry();

    QFrame* content_surface_{};
    BackgroundCanvas* background_canvas_{};
    FloatingGearButton* settings_button_{};
    SettingsPanel* settings_panel_{};
#ifdef Q_OS_WIN
    WindowControls* window_controls_{};
#endif
};

} // namespace local_team::ui
