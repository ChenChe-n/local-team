#pragma once

#include <QColor>
#include <QImage>
#include <QMainWindow>
#include <QString>

#include <array>
#include <cstddef>

namespace cfs::config { class Store; }
class QDialog;
class QFrame;
class QLabel;
class QPushButton;
class QResizeEvent;
class QStackedWidget;
class QVBoxLayout;
namespace fluent::basicinput { class Button; class ColorPicker; class Slider; }

namespace cfs::ui {

class BackgroundCanvas;

/// @brief 响应式主窗口，提供 Fluent 风格设置侧栏。
class MainWindow final : public QMainWindow {
public:
    /// @brief 创建主窗口。
    explicit MainWindow(QString cache_path, QString version, cfs::config::Store& config_store, QWidget* parent = nullptr);

protected:
    void resizeEvent(QResizeEvent* event) override;

private:
    struct ThemePalette final {
        QString id;
        QString name;
        QString description;
        QColor background;
        QColor surface;
        QColor accent;
        QColor text;
        int transparency{};
    };

    [[nodiscard]] QFrame* create_settings_panel(QWidget* parent, const QString& cache_path, const QString& version);
    [[nodiscard]] QWidget* create_theme_page(QWidget* parent);
    void add_theme_row(QVBoxLayout* layout, const QString& title, QWidget* control, QWidget* parent);
    void set_settings_visible(bool visible);
    void update_overlay_geometry();
    void load_theme_preferences();
    void apply_theme();
    void apply_fluent_tokens();
    void persist_theme(const QString& key, const QString& value);
    void select_theme(std::size_t index);
    void choose_theme_color(std::size_t color_index, QWidget* anchor);
    void update_theme_controls();
    void choose_background_image();
    void clear_background_image();
    [[nodiscard]] bool persist_background(const QString& path);

    cfs::config::Store& config_store_;
    std::array<ThemePalette, 4> themes_;
    std::size_t current_theme_{};
    QFrame* content_surface_{};
    BackgroundCanvas* background_canvas_{};
    QLabel* background_status_{};
    QPushButton* settings_button_{};
    QFrame* settings_panel_{};
    QStackedWidget* settings_pages_{};
    fluent::basicinput::Slider* opacity_slider_{};
    QLabel* opacity_value_{};
    std::array<QPushButton*, 4> preset_buttons_{};
    std::array<QPushButton*, 4> color_buttons_{};
};

} // namespace cfs::ui
