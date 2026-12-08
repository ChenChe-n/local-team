#pragma once

#include <QColor>
#include <QPushButton>
#include <QPixmap>

namespace local_team::ui {

class FloatingGearButton final : public QPushButton {
public:
    explicit FloatingGearButton(QWidget* parent = nullptr);
    void set_appearance(QPixmap icon, QColor accent);

protected:
    void paintEvent(QPaintEvent* event) override;

private:
    QPixmap icon_;
    QColor accent_{QStringLiteral("#005fb8")};
};

} // namespace local_team::ui
