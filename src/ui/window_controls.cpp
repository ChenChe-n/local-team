#include "window_controls.hpp"

#include <QHBoxLayout>
#include <QMainWindow>
#include <QPainter>
#include <QPaintEvent>
#include <QPushButton>
#include <QStyleOptionButton>

namespace local_team::ui {
namespace {
enum class ControlIcon { Minimize, Maximize, Restore, Close };

[[nodiscard]] QString rgba(const QColor& color, int alpha)
{
    return QStringLiteral("rgba(%1, %2, %3, %4)")
        .arg(color.red()).arg(color.green()).arg(color.blue()).arg(alpha);
}
} // namespace

class WindowControlButton final : public QPushButton {
public:
    explicit WindowControlButton(ControlIcon icon, QWidget* parent = nullptr)
        : QPushButton(parent), icon_(icon)
    {
        setFixedSize(33, 27);
        setFocusPolicy(Qt::NoFocus);
    }

    void set_icon(ControlIcon icon)
    {
        if (icon_ == icon) return;
        icon_ = icon;
        update();
    }

protected:
    void paintEvent(QPaintEvent* event) override
    {
        QPushButton::paintEvent(event);

        QStyleOptionButton option;
        initStyleOption(&option);
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setPen(QPen(option.palette.color(QPalette::ButtonText), 1.5,
            Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        painter.setBrush(Qt::NoBrush);

        const QPointF center = rect().center();
        painter.translate(center);
        painter.scale(0.75, 0.75);
        painter.translate(-center);
        switch (icon_) {
        case ControlIcon::Minimize:
            painter.drawLine(center + QPointF(-5.5, 3.5), center + QPointF(5.5, 3.5));
            break;
        case ControlIcon::Maximize:
            painter.drawRect(QRectF(center.x() - 5.5, center.y() - 5.5, 11, 11));
            break;
        case ControlIcon::Restore:
            painter.drawRect(QRectF(center.x() - 3, center.y() - 5.5, 8.5, 8.5));
            painter.drawLine(center + QPointF(-5.5, -1.5), center + QPointF(-5.5, 5.5));
            painter.drawLine(center + QPointF(-5.5, 5.5), center + QPointF(1.5, 5.5));
            painter.drawLine(center + QPointF(-5.5, -1.5), center + QPointF(0.5, -1.5));
            break;
        case ControlIcon::Close:
            painter.drawLine(center + QPointF(-4.5, -4.5), center + QPointF(4.5, 4.5));
            painter.drawLine(center + QPointF(4.5, -4.5), center + QPointF(-4.5, 4.5));
            break;
        }
    }

private:
    ControlIcon icon_;
};

WindowControls::WindowControls(QMainWindow& window, QWidget* parent)
    : QFrame(parent), window_(window)
{
    setObjectName(QStringLiteral("windowControls"));
    setAttribute(Qt::WA_StyledBackground);
    setFixedSize(99, 27);

    auto* layout = new QHBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);

    auto* minimize_button = new WindowControlButton(ControlIcon::Minimize, this);
    minimize_button->setObjectName(QStringLiteral("windowMinimizeButton"));
    minimize_button->setAccessibleName(QStringLiteral("最小化"));
    layout->addWidget(minimize_button);
    connect(minimize_button, &QPushButton::clicked, &window_, &QMainWindow::showMinimized);

    maximize_button_ = new WindowControlButton(ControlIcon::Maximize, this);
    maximize_button_->setObjectName(QStringLiteral("windowMaximizeButton"));
    layout->addWidget(maximize_button_);
    connect(maximize_button_, &QPushButton::clicked, this, [this] {
        if (window_.isMaximized()) window_.showNormal();
        else window_.showMaximized();
    });

    auto* close_button = new WindowControlButton(ControlIcon::Close, this);
    close_button->setObjectName(QStringLiteral("windowCloseButton"));
    close_button->setAccessibleName(QStringLiteral("关闭"));
    layout->addWidget(close_button);
    connect(close_button, &QPushButton::clicked, &window_, &QMainWindow::close);
    set_maximized(window_.isMaximized());
}

void WindowControls::set_theme(const QColor& background, const QColor& foreground)
{
    const QColor surface = foreground.lightness() < 128
        ? QColor(QStringLiteral("#F8F8F8")) : QColor(QStringLiteral("#202020"));
    setStyleSheet(QStringLiteral(R"(
        QFrame#windowControls { background-color: %1; border: 1px solid %2; border-radius: 7px; }
        QPushButton { color: %3; background: transparent; border: none; border-radius: 5px; }
        QPushButton:hover { background-color: %4; }
        QPushButton#windowCloseButton:hover { color: white; background-color: #C42B1C; }
    )").arg(rgba(surface, 220), rgba(foreground, 36), foreground.name(), rgba(background, 55)));
}

void WindowControls::set_maximized(bool maximized)
{
    maximize_button_->set_icon(maximized ? ControlIcon::Restore : ControlIcon::Maximize);
    maximize_button_->setAccessibleName(maximized ? QStringLiteral("还原") : QStringLiteral("最大化"));
}

} // namespace local_team::ui
