#include "main_window.hpp"

#include "background_canvas.hpp"
#include "floating_gear_button.hpp"
#include "settings_panel.hpp"
#include "window_controls.hpp"
#include "../network/friends_service.hpp"

#include <QEvent>
#include <QFrame>
#include <QPushButton>
#include <QResizeEvent>
#include <QShowEvent>
#include <QWidget>

#ifdef Q_OS_WIN
#include <windows.h>
#include <windowsx.h>
#endif

#include "../settings/preferences_service.hpp"

namespace local_team::ui {

MainWindow::MainWindow(QString profile_directory, QString cache_path, QString version,
    settings::PreferencesService& preferences, network::FriendsService& friends, QWidget* parent)
    : QMainWindow(parent)
{
#ifdef Q_OS_WIN
    setWindowFlags(Qt::Window | Qt::FramelessWindowHint |
        Qt::WindowSystemMenuHint | Qt::WindowMinMaxButtonsHint);
#endif
    setWindowTitle(QStringLiteral("Local Team"));
    setMinimumSize(settings_panel_width, 460);
    resize(1120, 760);

    auto* root = new QWidget(this);
    root->setObjectName(QStringLiteral("root"));
    background_canvas_ = new BackgroundCanvas(root);
    background_canvas_->setObjectName(QStringLiteral("backgroundCanvas"));
    content_surface_ = new QFrame(root);
    content_surface_->setObjectName(QStringLiteral("contentSurface"));
    settings_button_ = new FloatingGearButton(root);
    settings_button_->setObjectName(QStringLiteral("gearButton"));
    settings_button_->setFixedSize(36, 36);
    settings_button_->setCheckable(true);
    settings_button_->setToolTip(QStringLiteral("设置"));
    settings_button_->setAccessibleName(QStringLiteral("设置"));
#ifdef Q_OS_WIN
    window_controls_ = new WindowControls(*this, root);
#endif
    settings_panel_ = new SettingsPanel(preferences, friends, *background_canvas_,
        *settings_button_, root, std::move(profile_directory), std::move(cache_path), std::move(version), root);
    settings_panel_->hide();
    (void)friends.start();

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
    if (window_controls_ != nullptr) window_controls_->raise();
#endif
    settings_button_->raise();
}

void MainWindow::update_overlay_geometry()
{
    if (centralWidget() == nullptr || settings_panel_ == nullptr || settings_button_ == nullptr) return;
    const QSize area = centralWidget()->size();
    background_canvas_->setGeometry(centralWidget()->rect());
    background_canvas_->lower();
    content_surface_->setGeometry(12, 12, area.width() - 24, area.height() - 24);
    settings_panel_->setGeometry(0, 0, settings_panel_width, area.height());
#ifdef Q_OS_WIN
    if (window_controls_ != nullptr) {
        window_controls_->move(area.width() - window_controls_->width() - 12, 12);
        window_controls_->raise();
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

void MainWindow::showEvent(QShowEvent* event)
{
    QMainWindow::showEvent(event);
#ifdef Q_OS_WIN
    const HWND window = reinterpret_cast<HWND>(winId());
    const LONG_PTR style = GetWindowLongPtrW(window, GWL_STYLE);
    const LONG_PTR resize_styles = static_cast<LONG_PTR>(WS_THICKFRAME | WS_MINIMIZEBOX | WS_MAXIMIZEBOX);
    if ((style & resize_styles) != resize_styles) {
        SetWindowLongPtrW(window, GWL_STYLE, style | resize_styles);
        SetWindowPos(window, nullptr, 0, 0, 0, 0,
            SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
    }
#endif
}

void MainWindow::changeEvent(QEvent* event)
{
    QMainWindow::changeEvent(event);
#ifdef Q_OS_WIN
    if (event->type() == QEvent::WindowStateChange && window_controls_ != nullptr) {
        window_controls_->set_maximized(isMaximized());
    }
#endif
}

void MainWindow::set_window_controls_theme(const QColor& accent, const QColor& foreground)
{
#ifdef Q_OS_WIN
    if (window_controls_ != nullptr) window_controls_->set_theme(accent, foreground);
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
    if (native_message != nullptr && native_message->message == WM_NCHITTEST) {
        const HWND window = reinterpret_cast<HWND>(winId());
        RECT bounds{};
        RECT client{};
        if (GetWindowRect(window, &bounds) != 0 && GetClientRect(window, &client) != 0) {
            const int x = GET_X_LPARAM(native_message->lParam);
            const int y = GET_Y_LPARAM(native_message->lParam);
            const int resize_x = qMax(6, GetSystemMetrics(SM_CXSIZEFRAME) + GetSystemMetrics(SM_CXPADDEDBORDER));
            const int resize_y = qMax(6, GetSystemMetrics(SM_CYSIZEFRAME) + GetSystemMetrics(SM_CXPADDEDBORDER));
            const bool left = x < bounds.left + resize_x;
            const bool right = x >= bounds.right - resize_x;
            const bool top = y < bounds.top + resize_y;
            const bool bottom = y >= bounds.bottom - resize_y;
            LRESULT resize_hit = 0;

            if (!isMaximized()) {
                if (top && left) resize_hit = HTTOPLEFT;
                else if (top && right) resize_hit = HTTOPRIGHT;
                else if (bottom && left) resize_hit = HTBOTTOMLEFT;
                else if (bottom && right) resize_hit = HTBOTTOMRIGHT;
                else if (left) resize_hit = HTLEFT;
                else if (right) resize_hit = HTRIGHT;
                else if (top) resize_hit = HTTOP;
                else if (bottom) resize_hit = HTBOTTOM;
            }
            if (resize_hit != 0) {
                *result = resize_hit;
                return true;
            }

            if (centralWidget() != nullptr) {
                POINT client_origin{};
                if (ClientToScreen(window, &client_origin) != 0) {
                    const int client_width = client.right - client.left;
                    const int client_height = client.bottom - client.top;
                    if (client_width > 0 && client_height > 0) {
                        const QPoint logical_point(
                            (x - client_origin.x) * centralWidget()->width() / client_width,
                            (y - client_origin.y) * centralWidget()->height() / client_height);
                        const int drag_height = qRound(60.0 * centralWidget()->height() / client_height);
                        const bool over_controls = window_controls_ != nullptr &&
                            window_controls_->geometry().contains(logical_point);
                        if (logical_point.y() >= 0 && logical_point.y() < drag_height && !over_controls) {
                            *result = HTCAPTION;
                            return true;
                        }
                    }
                }
            }
        }
    }
#endif
    return QMainWindow::nativeEvent(event_type, message, result);
}

} // namespace local_team::ui
