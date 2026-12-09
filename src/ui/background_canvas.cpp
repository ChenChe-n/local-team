#include "background_canvas.hpp"

#include <QImage>
#include <QLinearGradient>
#include <QPainter>
#include <QPixmap>
#include <QRadialGradient>

#include <algorithm>
#include <utility>

namespace local_team::ui {

BackgroundCanvas::BackgroundCanvas(QWidget* parent) : QWidget(parent)
{
    setAttribute(Qt::WA_StyledBackground, false);
}

void BackgroundCanvas::set_image(QImage image)
{
    image_ = std::move(image);
    update();
}

void BackgroundCanvas::set_theme_color(const QColor& background, const QColor& accent)
{
    const int hue = background.hslHue() < 0 ? 0 : background.hslHue();
    const int saturation = (std::min)(background.hslSaturation(), 34);
    const int lightness = background.lightness();
    first_ = QColor::fromHsl(hue, saturation, lightness);
    const int offset = lightness < 128 ? 4 : -4;
    second_ = QColor::fromHsl(hue, saturation, std::clamp(lightness + offset, 0, 255));
    accent_ = accent;
    update();
}

void BackgroundCanvas::paintEvent(QPaintEvent*)
{
    QPainter painter(this);
    if (!image_.isNull()) {
        const QSize target = size();
        const QPixmap scaled = QPixmap::fromImage(image_).scaled(
            target, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation);
        const QRect crop((scaled.width() - target.width()) / 2,
            (scaled.height() - target.height()) / 2, target.width(), target.height());
        painter.drawPixmap(rect(), scaled, crop);
        return;
    }

    QLinearGradient base(rect().topLeft(), rect().bottomRight());
    base.setColorAt(0.0, first_);
    base.setColorAt(1.0, second_);
    painter.fillRect(rect(), base);

    QColor glow(accent_);
    glow.setAlpha(18);
    QRadialGradient upper_glow(QPointF(width() * 0.86, height() * 0.18), width() * 0.72);
    upper_glow.setColorAt(0.0, glow);
    glow.setAlpha(0);
    upper_glow.setColorAt(1.0, glow);
    painter.fillRect(rect(), upper_glow);
}

} // namespace local_team::ui
