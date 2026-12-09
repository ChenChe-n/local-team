#include "window_title_bar.hpp"

#include <QHBoxLayout>
#include <QLabel>
#include <QMainWindow>
#include <QMouseEvent>
#include <QPushButton>
#include <QWindow>

namespace local_team::ui {

WindowTitleBar::WindowTitleBar(QMainWindow& window, QWidget* parent)
    : QFrame(parent), window_(window)
{
    setObjectName(QStringLiteral("windowTitleBar"));
    setFixedHeight(36);

    auto* layout = new QHBoxLayout(this);
    layout->setContentsMargins(12, 0, 0, 0);
    layout->setSpacing(0);
    auto* title = new QLabel(window.windowTitle(), this);
    title->setObjectName(QStringLiteral("windowTitle"));
    title->setAttribute(Qt::WA_TransparentForMouseEvents);
    layout->addWidget(title, 1);

    auto* minimize_button = new QPushButton(QStringLiteral("—"), this);
    minimize_button->setObjectName(QStringLiteral("windowMinimizeButton"));
    minimize_button->setAccessibleName(QStringLiteral("最小化"));
    minimize_button->setFixedSize(44, height());
    layout->addWidget(minimize_button);
    connect(minimize_button, &QPushButton::clicked, &window_, &QMainWindow::showMinimized);

    maximize_button_ = new QPushButton(this);
    maximize_button_->setObjectName(QStringLiteral("windowMaximizeButton"));
    maximize_button_->setAccessibleName(QStringLiteral("最大化"));
    maximize_button_->setFixedSize(44, height());
    layout->addWidget(maximize_button_);
    connect(maximize_button_, &QPushButton::clicked, this, [this] {
        if (window_.isMaximized()) window_.showNormal();
        else window_.showMaximized();
    });

    auto* close_button = new QPushButton(QStringLiteral("×"), this);
    close_button->setObjectName(QStringLiteral("windowCloseButton"));
    close_button->setAccessibleName(QStringLiteral("关闭"));
    close_button->setFixedSize(48, height());
    layout->addWidget(close_button);
    connect(close_button, &QPushButton::clicked, &window_, &QMainWindow::close);
    set_maximized(window_.isMaximized());
}

void WindowTitleBar::set_theme(const QColor& background, const QColor& foreground)
{
    setStyleSheet(QStringLiteral(R"(
        QFrame#windowTitleBar { background-color: %1; }
        QLabel#windowTitle { color: %2; font-family: "Segoe UI"; font-size: 13px; }
        QPushButton { color: %2; background: transparent; border: none; font-family: "Segoe UI"; font-size: 15px; }
        QPushButton:hover { background: rgba(255, 255, 255, 38); }
        QPushButton#windowCloseButton:hover { color: white; background: #C42B1C; }
    )").arg(background.name(), foreground.name()));
}

void WindowTitleBar::set_maximized(bool maximized)
{
    maximize_button_->setText(maximized ? QStringLiteral("❐") : QStringLiteral("□"));
    maximize_button_->setAccessibleName(maximized ? QStringLiteral("还原") : QStringLiteral("最大化"));
}

void WindowTitleBar::mouseDoubleClickEvent(QMouseEvent* event)
{
    if (event->button() == Qt::LeftButton) {
        if (window_.isMaximized()) window_.showNormal();
        else window_.showMaximized();
        event->accept();
        return;
    }
    QFrame::mouseDoubleClickEvent(event);
}

void WindowTitleBar::mousePressEvent(QMouseEvent* event)
{
    if (event->button() == Qt::LeftButton && window_.windowHandle() != nullptr &&
        window_.windowHandle()->startSystemMove()) {
        event->accept();
        return;
    }
    QFrame::mousePressEvent(event);
}

} // namespace local_team::ui
