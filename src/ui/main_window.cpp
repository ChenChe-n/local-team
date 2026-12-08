#include "main_window.hpp"

#include "background_canvas.hpp"
#include "floating_gear_button.hpp"
#include "settings_panel.hpp"

#include <QFrame>
#include <QPushButton>
#include <QResizeEvent>
#include <QWidget>

#include "../settings/preferences_service.hpp"

namespace local_team::ui {

MainWindow::MainWindow(QString cache_path, QString version,
    settings::PreferencesService& preferences, QWidget* parent)
    : QMainWindow(parent)
{
    setWindowTitle(QStringLiteral("Local Team"));
    setMinimumSize(640, 460);
    resize(1120, 760);

    auto* root = new QWidget(this);
    root->setObjectName(QStringLiteral("root"));
    background_canvas_ = new BackgroundCanvas(root);
    background_canvas_->setObjectName(QStringLiteral("backgroundCanvas"));
    content_surface_ = new QFrame(root);
    content_surface_->setObjectName(QStringLiteral("contentSurface"));
    settings_button_ = new FloatingGearButton(root);
    settings_button_->setObjectName(QStringLiteral("gearButton"));
    settings_button_->setFixedSize(48, 48);
    settings_button_->setCheckable(true);
    settings_button_->setToolTip(QStringLiteral("设置"));
    settings_button_->setAccessibleName(QStringLiteral("设置"));
    settings_panel_ = new SettingsPanel(preferences, *background_canvas_,
        *settings_button_, root, std::move(cache_path), std::move(version), root);
    settings_panel_->hide();

    setCentralWidget(root);
    connect(settings_button_, &QPushButton::toggled,
        this, &MainWindow::set_settings_visible);
    update_overlay_geometry();
}

void MainWindow::set_settings_visible(bool visible)
{
    settings_panel_->setVisible(visible);
    if (visible) settings_panel_->raise();
    settings_button_->raise();
}

void MainWindow::update_overlay_geometry()
{
    if (centralWidget() == nullptr || settings_panel_ == nullptr || settings_button_ == nullptr) return;
    const QSize area = centralWidget()->size();
    const int panel_width = area.width() < 800 ? area.width() : qMin(area.width() * 48 / 100, 560);
    background_canvas_->setGeometry(centralWidget()->rect());
    background_canvas_->lower();
    content_surface_->setGeometry(12, 12, area.width() - 24, area.height() - 24);
    settings_panel_->setGeometry(0, 0, panel_width, area.height());
    settings_button_->move(18, area.height() - settings_button_->height() - 18);
    settings_button_->raise();
}

void MainWindow::resizeEvent(QResizeEvent* event)
{
    QMainWindow::resizeEvent(event);
    update_overlay_geometry();
}

} // namespace local_team::ui
