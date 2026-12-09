#pragma once

#include <QColor>
#include <QMainWindow>

class QFrame;
class QPushButton;
class QResizeEvent;
class QByteArray;
class QEvent;

namespace local_team::settings { class PreferencesService; }
namespace local_team::ui {
class BackgroundCanvas;
class FloatingGearButton;
class SettingsPanel;
class WindowTitleBar;

/// @brief Main application window and overlay layout.
class MainWindow final : public QMainWindow {
public:
    explicit MainWindow(QString cache_path, QString version,
        settings::PreferencesService& preferences, QWidget* parent = nullptr);
    /// @brief Applies the active theme to the custom title bar.
    void set_theme_colors(const QColor& accent, const QColor& foreground);

protected:
    void resizeEvent(QResizeEvent* event) override;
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
    WindowTitleBar* title_bar_{};
#endif
};

} // namespace local_team::ui
