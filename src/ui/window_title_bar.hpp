#pragma once

#include <QColor>
#include <QFrame>

class QMainWindow;
class QPushButton;
class QMouseEvent;

namespace local_team::ui {

/// @brief Provides a themeable title bar for the frameless Windows window.
class WindowTitleBar final : public QFrame {
public:
    /// @brief Creates title-bar controls wired to the owning window.
    explicit WindowTitleBar(QMainWindow& window, QWidget* parent = nullptr);

    /// @brief Applies the theme colors to the title bar and its controls.
    void set_theme(const QColor& background, const QColor& foreground);
    /// @brief Updates the maximize control to match the window state.
    void set_maximized(bool maximized);

protected:
    void mouseDoubleClickEvent(QMouseEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;

private:
    QMainWindow& window_;
    QPushButton* maximize_button_{};
};

} // namespace local_team::ui
