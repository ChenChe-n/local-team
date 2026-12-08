#include "background_canvas.hpp"

#include <QImage>
#include <QPainter>
#include <QPixmap>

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

void BackgroundCanvas::set_theme_color(const QColor& background)
{
    const int hue = background.hslHue() < 0 ? 0 : background.hslHue();
    const int saturation = (std::min)(background.hslSaturation(), 34);
    const int lightness = background.lightness();
    first_ = QColor::fromHsl(hue, saturation, lightness);
    const int offset = lightness < 128 ? 4 : -4;
    second_ = QColor::fromHsl(hue, saturation, std::clamp(lightness + offset, 0, 255));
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

    constexpr int tile = 56;
    for (int y = 0; y < height(); y += tile) {
        for (int x = 0; x < width(); x += tile) {
            painter.fillRect(QRect(x, y, tile, tile), ((x / tile + y / tile) % 2) ? second_ : first_);
        }
    }
}

} // namespace local_team::ui
