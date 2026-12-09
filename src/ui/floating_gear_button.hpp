#pragma once

#include <QColor>
#include <QPushButton>

namespace local_team::ui {

class FloatingGearButton final : public QPushButton {
public:
    explicit FloatingGearButton(QWidget* parent = nullptr);
    void set_accent(QColor accent);

protected:
    void paintEvent(QPaintEvent* event) override;

private:
    QColor accent_{QStringLiteral("#005fb8")};
};

} // namespace local_team::ui
