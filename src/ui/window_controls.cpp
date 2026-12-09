#include "window_controls.hpp"

#include <QHBoxLayout>
#include <QMainWindow>
#include <QPushButton>

namespace local_team::ui {

WindowControls::WindowControls(QMainWindow& window, QWidget* parent)
    : QFrame(parent), window_(window)
{
    setObjectName(QStringLiteral("windowControls"));
    setAttribute(Qt::WA_StyledBackground);
    setFixedSize(132, 36);

    auto* layout = new QHBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);

    auto* minimize_button = new QPushButton(QStringLiteral("—"), this);
    minimize_button->setObjectName(QStringLiteral("windowMinimizeButton"));
    minimize_button->setAccessibleName(QStringLiteral("最小化"));
    minimize_button->setFixedSize(44, height());
    layout->addWidget(minimize_button);
    connect(minimize_button, &QPushButton::clicked, &window_, &QMainWindow::showMinimized);

    maximize_button_ = new QPushButton(this);
    maximize_button_->setObjectName(QStringLiteral("windowMaximizeButton"));
    maximize_button_->setFixedSize(44, height());
    layout->addWidget(maximize_button_);
    connect(maximize_button_, &QPushButton::clicked, this, [this] {
        if (window_.isMaximized()) window_.showNormal();
        else window_.showMaximized();
    });

    auto* close_button = new QPushButton(QStringLiteral("×"), this);
    close_button->setObjectName(QStringLiteral("windowCloseButton"));
    close_button->setAccessibleName(QStringLiteral("关闭"));
    close_button->setFixedSize(44, height());
    layout->addWidget(close_button);
    connect(close_button, &QPushButton::clicked, &window_, &QMainWindow::close);
    set_maximized(window_.isMaximized());
}

void WindowControls::set_theme(const QColor& background, const QColor& foreground)
{
    const QString capsule = QStringLiteral("rgba(%1, %2, %3, 232)")
        .arg(background.red()).arg(background.green()).arg(background.blue());
    setStyleSheet(QStringLiteral(R"(
        QFrame#windowControls { background-color: %1; border: 1px solid rgba(255, 255, 255, 45); border-radius: 8px; }
        QPushButton { color: %2; background: transparent; border: none; font-family: "Segoe UI"; font-size: 15px; }
        QPushButton:hover { background: rgba(255, 255, 255, 38); }
        QPushButton#windowCloseButton:hover { color: white; background: #C42B1C; border-top-right-radius: 7px; border-bottom-right-radius: 7px; }
    )").arg(capsule, foreground.name()));
}

void WindowControls::set_maximized(bool maximized)
{
    maximize_button_->setText(maximized ? QStringLiteral("❐") : QStringLiteral("□"));
    maximize_button_->setAccessibleName(maximized ? QStringLiteral("还原") : QStringLiteral("最大化"));
}

} // namespace local_team::ui
