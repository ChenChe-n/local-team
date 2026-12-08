#pragma once

#include <QMainWindow>

class QFrame;
class QPushButton;
class QResizeEvent;

namespace local_team::settings { class PreferencesService; }
namespace local_team::ui {
class BackgroundCanvas;
class FloatingGearButton;
class SettingsPanel;

/// @brief Main application window and overlay layout.
class MainWindow final : public QMainWindow {
public:
    explicit MainWindow(QString cache_path, QString version,
        settings::PreferencesService& preferences, QWidget* parent = nullptr);

protected:
    void resizeEvent(QResizeEvent* event) override;

private:
    void set_settings_visible(bool visible);
    void update_overlay_geometry();

    QFrame* content_surface_{};
    BackgroundCanvas* background_canvas_{};
    FloatingGearButton* settings_button_{};
    SettingsPanel* settings_panel_{};
};

} // namespace local_team::ui
