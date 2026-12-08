#include "floating_gear_button.hpp"

#include <QPainter>
#include <QPainterPath>

#include <utility>

namespace local_team::ui {

FloatingGearButton::FloatingGearButton(QWidget* parent) : QPushButton(parent)
{
    setMouseTracking(true);
    setAttribute(Qt::WA_Hover);
}

void FloatingGearButton::set_appearance(QPixmap icon, QColor accent)
{
    icon_ = std::move(icon);
    accent_ = std::move(accent);
    update();
}

void FloatingGearButton::paintEvent(QPaintEvent*)
{
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    QColor fill = accent_;
    if (isDown()) fill = fill.darker(112);
    else if (underMouse()) fill = fill.lighter(112);
    painter.setPen(Qt::NoPen);
    painter.setBrush(fill);
    painter.drawEllipse(rect().adjusted(0, 0, -1, -1));
    if (hasFocus()) {
        const QColor focus_color = fill.lightness() > 150 ? QColor(QStringLiteral("#202020")) : QColor(Qt::white);
        painter.setBrush(Qt::NoBrush);
        painter.setPen(QPen(focus_color, 2));
        painter.drawEllipse(rect().adjusted(3, 3, -4, -4));
    }
    constexpr int icon_extent = 24;
    const QRect target((width() - icon_extent) / 2, (height() - icon_extent) / 2,
        icon_extent, icon_extent);
    if (!icon_.isNull()) {
        painter.setRenderHint(QPainter::SmoothPixmapTransform);
        painter.drawPixmap(target, icon_);
        return;
    }

    painter.save();
    painter.translate(rect().center());
    painter.setPen(Qt::NoPen);
    painter.setBrush(Qt::white);
    QPainterPath gear;
    gear.addEllipse(QRectF(-7, -7, 14, 14));
    for (int tooth = 0; tooth < 8; ++tooth) {
        painter.save();
        painter.rotate(tooth * 45.0);
        gear.addRoundedRect(QRectF(-2.1, -11, 4.2, 6), 1.0, 1.0);
        painter.restore();
    }
    painter.drawPath(gear);
    painter.setCompositionMode(QPainter::CompositionMode_DestinationOut);
    painter.drawEllipse(QRectF(-3.2, -3.2, 6.4, 6.4));
    painter.restore();
}

} // namespace local_team::ui
