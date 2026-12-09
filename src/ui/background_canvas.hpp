#pragma once

#include <QColor>
#include <QImage>
#include <QWidget>

namespace local_team::ui {

class BackgroundCanvas final : public QWidget {
public:
    explicit BackgroundCanvas(QWidget* parent = nullptr);
    void set_image(QImage image);
    void set_theme_color(const QColor& background, const QColor& accent);

protected:
    void paintEvent(QPaintEvent* event) override;

private:
    QImage image_;
    QColor first_{QStringLiteral("#f3f3f3")};
    QColor second_{QStringLiteral("#e9e9e9")};
    QColor accent_{QStringLiteral("#0f6cbd")};
};

} // namespace local_team::ui
