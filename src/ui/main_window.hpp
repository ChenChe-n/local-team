#pragma once

#include <QMainWindow>
#include <QString>

class QFrame;
class QPushButton;
class QResizeEvent;
class QStackedWidget;

namespace cfs::ui {

/// @brief 响应式主窗口，提供悬浮设置入口和左侧设置面板。
class MainWindow final : public QMainWindow {
public:
    /// @brief 创建主窗口。
    /// @param cache_path 应用缓存目录。
    /// @param version 应用版本。
    explicit MainWindow(QString cache_path, QString version, QWidget* parent = nullptr);

protected:
    /// @brief 调整覆盖面板和悬浮按钮的位置。
    void resizeEvent(QResizeEvent* event) override;

private:
    [[nodiscard]] QFrame* create_settings_panel(QWidget* parent, const QString& cache_path, const QString& version);
    void set_settings_visible(bool visible);
    void update_overlay_geometry();

    QFrame* content_surface_{};
    QPushButton* settings_button_{};
    QFrame* settings_panel_{};
    QStackedWidget* settings_pages_{};
};

} // namespace cfs::ui


