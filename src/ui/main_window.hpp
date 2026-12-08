#pragma once

#include <QColor>
#include <QMainWindow>
#include <QString>

#include <array>
#include <cstddef>

namespace cfs::config { class Store; }
class QComboBox;
class QFrame;
class QPushButton;
class QResizeEvent;
class QSlider;
class QLabel;
class QStackedWidget;
class QVBoxLayout;

namespace cfs::ui {

/// @brief 响应式主窗口，提供悬浮设置入口和左侧设置面板。
class MainWindow final : public QMainWindow {
public:
    /// @brief 创建主窗口。
    /// @param cache_path 应用缓存目录。
    /// @param version 应用版本。
    /// @param config_store 本地配置存储。
    explicit MainWindow(QString cache_path, QString version, cfs::config::Store& config_store, QWidget* parent = nullptr);

protected:
    /// @brief 调整覆盖面板和悬浮按钮的位置。
    void resizeEvent(QResizeEvent* event) override;

private:
    struct ThemePalette final {
        QString id;
        QString name;
        QColor background;
        QColor surface;
        QColor accent;
        QColor text;
        int opacity{};
    };

    [[nodiscard]] QFrame* create_settings_panel(QWidget* parent, const QString& cache_path, const QString& version);
    [[nodiscard]] QWidget* create_theme_page(QWidget* parent);
    void add_theme_row(QVBoxLayout* layout, const QString& title, QWidget* control, QWidget* parent);
    void set_settings_visible(bool visible);
    void update_overlay_geometry();
    void load_theme_preferences();
    void apply_theme();
    void persist_theme(const QString& key, const QString& value);
    void select_theme(int index);
    void choose_theme_color(std::size_t color_index);
    void update_theme_controls();

    cfs::config::Store& config_store_;
    std::array<ThemePalette, 4> themes_;
    std::size_t current_theme_{};
    bool acrylic_enabled_{};
    QFrame* content_surface_{};
    QPushButton* settings_button_{};
    QFrame* settings_panel_{};
    QStackedWidget* settings_pages_{};
    QComboBox* theme_selector_{};
    QSlider* opacity_slider_{};
    QLabel* opacity_value_{};
    std::array<QPushButton*, 4> color_buttons_{};
};

} // namespace cfs::ui
