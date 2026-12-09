#include "main_window.hpp"

#include "background_canvas.hpp"
#include "floating_gear_button.hpp"
#include "settings_panel.hpp"
#include "window_title_bar.hpp"

#include <QEvent>
#include <QFrame>
#include <QPushButton>
#include <QResizeEvent>
#include <QWidget>

#ifdef Q_OS_WIN
#include <windows.h>
#include <windowsx.h>
#endif

#include "../settings/preferences_service.hpp"

namespace local_team::ui {

MainWindow::MainWindow(QString cache_path, QString version,
    settings::PreferencesService& preferences, QWidget* parent)
    : QMainWindow(parent)
{
#ifdef Q_OS_WIN
    setWindowFlags(Qt::Window | Qt::FramelessWindowHint |
        Qt::WindowSystemMenuHint | Qt::WindowMinMaxButtonsHint);
#endif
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
#ifdef Q_OS_WIN
    title_bar_ = new WindowTitleBar(*this, root);
#endif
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
#ifdef Q_OS_WIN
    if (title_bar_ != nullptr) title_bar_->raise();
#endif
    settings_button_->raise();
}

void MainWindow::update_overlay_geometry()
{
    if (centralWidget() == nullptr || settings_panel_ == nullptr || settings_button_ == nullptr) return;
    const QSize area = centralWidget()->size();
    const int panel_width = area.width() < 800 ? area.width() : qMin(area.width() * 48 / 100, 560);
    int title_bar_height = 0;
#ifdef Q_OS_WIN
    if (title_bar_ != nullptr) title_bar_height = title_bar_->height();
#endif
    const QRect content_rect(0, title_bar_height, area.width(), area.height() - title_bar_height);
    background_canvas_->setGeometry(content_rect);
    background_canvas_->lower();
    content_surface_->setGeometry(12, title_bar_height + 12, area.width() - 24, area.height() - title_bar_height - 24);
    settings_panel_->setGeometry(0, title_bar_height, panel_width, area.height() - title_bar_height);
#ifdef Q_OS_WIN
    if (title_bar_ != nullptr) {
        title_bar_->setGeometry(0, 0, area.width(), title_bar_height);
        title_bar_->raise();
    }
#endif
    settings_button_->move(18, area.height() - settings_button_->height() - 18);
    settings_button_->raise();
}

void MainWindow::resizeEvent(QResizeEvent* event)
{
    QMainWindow::resizeEvent(event);
    update_overlay_geometry();
}

void MainWindow::changeEvent(QEvent* event)
{
    QMainWindow::changeEvent(event);
#ifdef Q_OS_WIN
    if (event->type() == QEvent::WindowStateChange && title_bar_ != nullptr) {
        title_bar_->set_maximized(isMaximized());
    }
#endif
}

void MainWindow::set_theme_colors(const QColor& accent, const QColor& foreground)
{
#ifdef Q_OS_WIN
    if (title_bar_ != nullptr) title_bar_->set_theme(accent, foreground);
#else
    Q_UNUSED(accent);
    Q_UNUSED(foreground);
#endif
}

bool MainWindow::nativeEvent(const QByteArray& event_type, void* message, qintptr* result)
{
#ifdef Q_OS_WIN
    Q_UNUSED(event_type);
    const auto* native_message = static_cast<MSG*>(message);
    if (native_message != nullptr && native_message->message == WM_NCHITTEST && !isMaximized()) {
        const QPoint position = mapFromGlobal(QPoint(GET_X_LPARAM(native_message->lParam),
            GET_Y_LPARAM(native_message->lParam)));
        constexpr int resize_border = 6;
        const bool left = position.x() < resize_border;
        const bool right = position.x() >= width() - resize_border;
        const bool top = position.y() < resize_border;
        const bool bottom = position.y() >= height() - resize_border;
        if (top && left) *result = HTTOPLEFT;
        else if (top && right) *result = HTTOPRIGHT;
        else if (bottom && left) *result = HTBOTTOMLEFT;
        else if (bottom && right) *result = HTBOTTOMRIGHT;
        else if (left) *result = HTLEFT;
        else if (right) *result = HTRIGHT;
        else if (top) *result = HTTOP;
        else if (bottom) *result = HTBOTTOM;
        else return QMainWindow::nativeEvent(event_type, message, result);
        return true;
    }
#endif
    return QMainWindow::nativeEvent(event_type, message, result);
}

} // namespace local_team::ui
