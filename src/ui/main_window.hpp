#pragma once

#include <QMainWindow>
#include <QString>

class QFrame;
class QPushButton;
class QStackedWidget;

namespace cfs::ui {

/// @brief 响应式主窗口，保留空白主内容并提供侧边设置面板。
class MainWindow final : public QMainWindow {
public:
    /// @brief 创建主窗口。
    /// @param cache_path 应用缓存目录。
    /// @param version 应用版本。
    explicit MainWindow(QString cache_path, QString version, QWidget* parent = nullptr);

private:
    [[nodiscard]] QFrame* create_settings_panel(const QString& cache_path, const QString& version);
    void set_settings_visible(bool visible);

    QPushButton* settings_button_{};
    QFrame* settings_panel_{};
    QStackedWidget* settings_pages_{};
};

} // namespace cfs::ui
