#pragma once

#include <QFrame>
#include <QString>

namespace local_team::settings { class PreferencesService; }
namespace local_team::ui {
class BackgroundCanvas;
class FloatingGearButton;

class SettingsPanel final : public QFrame {
public:
    SettingsPanel(settings::PreferencesService& preferences, BackgroundCanvas& background_canvas,
        FloatingGearButton& settings_button, QWidget* root, QString cache_path,
        QString version, QWidget* parent = nullptr);
};

} // namespace local_team::ui
