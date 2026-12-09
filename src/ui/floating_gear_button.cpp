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

void FloatingGearButton::set_accent(QColor accent)
{
    if (accent_ == accent) return;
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

    painter.save();
    painter.translate(rect().center());
    painter.scale(0.75, 0.75);
    painter.setPen(Qt::NoPen);
    painter.setBrush(fill.lightness() > 155 ? QColor(QStringLiteral("#202020")) : QColor(Qt::white));
    for (int tooth = 0; tooth < 8; ++tooth) {
        painter.save();
        painter.rotate(tooth * 45.0);
        painter.drawRoundedRect(QRectF(-2.5, -12.5, 5.0, 6.5), 1.0, 1.0);
        painter.restore();
    }
    QPainterPath gear;
    gear.addEllipse(QRectF(-8.2, -8.2, 16.4, 16.4));
    painter.drawPath(gear);
    painter.setBrush(fill);
    painter.drawEllipse(QRectF(-3.6, -3.6, 7.2, 7.2));
    painter.restore();
}

} // namespace local_team::ui
