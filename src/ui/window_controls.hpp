#pragma once

#include <QColor>
#include <QFrame>

class QMainWindow;

namespace local_team::ui {

class WindowControlButton;

/// @brief Provides compact floating window controls for the frameless main window.
class WindowControls final : public QFrame {
public:
    /// @brief Creates minimize, maximize, and close controls for the owning window.
    explicit WindowControls(QMainWindow& window, QWidget* parent = nullptr);

    /// @brief Applies the active theme colors to the floating controls.
    void set_theme(const QColor& background, const QColor& foreground);
    /// @brief Updates the maximize control to match the window state.
    void set_maximized(bool maximized);

private:
    QMainWindow& window_;
    WindowControlButton* maximize_button_{};
};

} // namespace local_team::ui
