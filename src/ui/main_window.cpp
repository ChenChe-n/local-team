#include "main_window.hpp"

#include <QButtonGroup>
#include <QColor>
#include <QFrame>
#include <QHBoxLayout>
#include <QIcon>
#include <QLabel>
#include <QPainter>
#include <QPainterPath>
#include <QPixmap>
#include <QPushButton>
#include <QScrollArea>
#include <QSizePolicy>
#include <QStackedWidget>
#include <QStyle>
#include <QTransform>
#include <QVBoxLayout>
#include <QWidget>

#include <array>
#include <utility>

namespace cfs::ui {
namespace {

[[nodiscard]] QIcon make_gear_icon()
{
    constexpr int canvas_size = 72;
    constexpr qreal center = 36.0;
    QPixmap pixmap(canvas_size, canvas_size);
    pixmap.fill(Qt::transparent);

    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing);

    QPainterPath gear;
    gear.addEllipse(QRectF(22.0, 22.0, 28.0, 28.0));
    for (int tooth_index = 0; tooth_index < 8; ++tooth_index) {
        QPainterPath tooth;
        tooth.addRoundedRect(QRectF(31.0, 6.0, 10.0, 22.0), 2.5, 2.5);
        QTransform transform;
        transform.translate(center, center);
        transform.rotate(static_cast<qreal>(tooth_index) * 45.0);
        transform.translate(-center, -center);
        gear = gear.united(transform.map(tooth));
    }

    QPainterPath center_hole;
    center_hole.addEllipse(QRectF(31.0, 31.0, 10.0, 10.0));
    gear = gear.subtracted(center_hole);

    painter.setPen(Qt::NoPen);
    painter.setBrush(QColor(QStringLiteral("#d7e1ec")));
    painter.drawPath(gear);
    return QIcon(pixmap);
}

[[nodiscard]] QFrame* make_setting_card(const QString& title, const QString& value)
{
    auto* card = new QFrame;
    card->setObjectName(QStringLiteral("settingCard"));

    auto* layout = new QVBoxLayout(card);
    layout->setContentsMargins(16, 14, 16, 14);
    layout->setSpacing(7);

    auto* title_label = new QLabel(title, card);
    title_label->setObjectName(QStringLiteral("settingTitle"));

    auto* value_label = new QLabel(value, card);
    value_label->setObjectName(QStringLiteral("settingValue"));
    value_label->setWordWrap(true);
    value_label->setTextInteractionFlags(Qt::TextSelectableByMouse);

    layout->addWidget(title_label);
    layout->addWidget(value_label);
    return card;
}

[[nodiscard]] QWidget* make_placeholder_page(const QString& title)
{
    auto* page = new QWidget;
    auto* layout = new QVBoxLayout(page);
    layout->setContentsMargins(4, 8, 4, 4);

    auto* placeholder = new QLabel(QStringLiteral("%1 设置将在后续版本开放").arg(title), page);
    placeholder->setObjectName(QStringLiteral("settingsPlaceholder"));
    placeholder->setAlignment(Qt::AlignCenter);
    placeholder->setWordWrap(true);

    layout->addStretch();
    layout->addWidget(placeholder);
    layout->addStretch();
    return page;
}

} // namespace

MainWindow::MainWindow(QString cache_path, QString version, QWidget* parent)
    : QMainWindow(parent)
{
    setWindowTitle(QStringLiteral("CFS"));
    setMinimumSize(640, 460);
    resize(1120, 760);

    auto* root = new QWidget(this);
    root->setObjectName(QStringLiteral("root"));
    auto* root_layout = new QHBoxLayout(root);
    root_layout->setContentsMargins(16, 16, 16, 16);
    root_layout->setSpacing(12);

    auto* rail = new QFrame(root);
    rail->setObjectName(QStringLiteral("navigationRail"));
    rail->setFixedWidth(64);
    auto* rail_layout = new QVBoxLayout(rail);
    rail_layout->setContentsMargins(8, 10, 8, 10);
    rail_layout->setSpacing(8);
    rail_layout->addStretch();

    settings_button_ = new QPushButton(rail);
    settings_button_->setObjectName(QStringLiteral("gearButton"));
    settings_button_->setIcon(make_gear_icon());
    settings_button_->setIconSize(QSize(24, 24));
    settings_button_->setFixedSize(46, 46);
    settings_button_->setCheckable(true);
    settings_button_->setToolTip(QStringLiteral("设置"));
    settings_button_->setAccessibleName(QStringLiteral("设置"));
    rail_layout->addWidget(settings_button_, 0, Qt::AlignHCenter);

    settings_panel_ = create_settings_panel(cache_path, version);
    settings_panel_->setFixedWidth(340);
    settings_panel_->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Expanding);
    settings_panel_->hide();

    auto* content = new QFrame(root);
    content->setObjectName(QStringLiteral("contentSurface"));
    content->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);

    root_layout->addWidget(rail, 0);
    root_layout->addWidget(settings_panel_, 0);
    root_layout->addWidget(content, 1);
    setCentralWidget(root);

    connect(settings_button_, &QPushButton::toggled, this, &MainWindow::set_settings_visible);
    setStyleSheet(QStringLiteral(R"(
        QWidget#root {
            background: #0b0f14;
            color: #e6edf5;
            font-family: "Segoe UI";
            font-size: 14px;
        }
        QFrame#navigationRail, QFrame#settingsPanel, QFrame#contentSurface {
            background: #111820;
            border: 1px solid #202b38;
            border-radius: 20px;
        }
        QFrame#contentSurface {
            background: #0e141b;
        }
        QPushButton#gearButton, QPushButton#closeSettings {
            background: #18222d;
            border: 1px solid #273543;
            border-radius: 14px;
        }
        QPushButton#gearButton:hover, QPushButton#closeSettings:hover {
            background: #223141;
            border-color: #3a5065;
        }
        QPushButton#gearButton:checked {
            background: #25394b;
            border-color: #5c86aa;
        }
        QLabel#settingsHeading {
            color: #f1f5f9;
            font-size: 20px;
            font-weight: 650;
        }
        QScrollArea {
            background: transparent;
            border: none;
        }
        QScrollArea QWidget, QStackedWidget {
            background: transparent;
        }
        QScrollArea QWidget#settingsScrollContent {
            background: transparent;
        }
        QPushButton#categoryTab {
            color: #9eacbb;
            background: #151e28;
            border: 1px solid #222f3c;
            border-radius: 12px;
            padding: 7px 13px;
        }
        QPushButton#categoryTab:hover {
            color: #e6edf5;
            background: #1b2835;
        }
        QPushButton#categoryTab:checked {
            color: #f5f9ff;
            background: #263b4e;
            border-color: #456985;
        }
        QFrame#settingCard {
            background: #151e28;
            border: 1px solid #24313e;
            border-radius: 15px;
        }
        QLabel#settingTitle {
            color: #dfe7ef;
            font-weight: 600;
        }
        QLabel#settingValue, QLabel#settingsPlaceholder {
            color: #91a0af;
        }
        QScrollBar:vertical {
            width: 8px;
            margin: 4px 1px;
            background: transparent;
        }
        QScrollBar::handle:vertical {
            min-height: 28px;
            background: #344454;
            border-radius: 4px;
        }
        QScrollBar::handle:vertical:hover {
            background: #496176;
        }
        QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical,
        QScrollBar::add-page:vertical, QScrollBar::sub-page:vertical {
            height: 0;
            background: transparent;
        }
        QScrollBar:horizontal {
            height: 7px;
            margin: 1px 4px;
            background: transparent;
        }
        QScrollBar::handle:horizontal {
            min-width: 24px;
            background: #344454;
            border-radius: 3px;
        }
        QScrollBar::add-line:horizontal, QScrollBar::sub-line:horizontal,
        QScrollBar::add-page:horizontal, QScrollBar::sub-page:horizontal {
            width: 0;
            background: transparent;
        }
    )"));
}

QFrame* MainWindow::create_settings_panel(const QString& cache_path, const QString& version)
{
    auto* panel = new QFrame;
    panel->setObjectName(QStringLiteral("settingsPanel"));

    auto* panel_layout = new QVBoxLayout(panel);
    panel_layout->setContentsMargins(18, 18, 18, 16);
    panel_layout->setSpacing(16);

    auto* heading_row = new QHBoxLayout;
    heading_row->setSpacing(8);
    auto* heading = new QLabel(QStringLiteral("设置"), panel);
    heading->setObjectName(QStringLiteral("settingsHeading"));
    heading_row->addWidget(heading);
    heading_row->addStretch();

    auto* close_button = new QPushButton(QStringLiteral("×"), panel);
    close_button->setObjectName(QStringLiteral("closeSettings"));
    close_button->setFixedSize(34, 34);
    close_button->setToolTip(QStringLiteral("关闭设置"));
    close_button->setAccessibleName(QStringLiteral("关闭设置"));
    heading_row->addWidget(close_button);
    panel_layout->addLayout(heading_row);

    constexpr std::array categories{
        "常规", "外观", "视频", "音频", "网络", "好友", "存储", "关于"
    };
    auto* tab_scroller = new QScrollArea(panel);
    tab_scroller->setObjectName(QStringLiteral("categoryScroller"));
    tab_scroller->setWidgetResizable(true);
    tab_scroller->setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    tab_scroller->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    tab_scroller->setFixedHeight(47);

    auto* tab_content = new QWidget(tab_scroller);
    tab_content->setObjectName(QStringLiteral("settingsScrollContent"));
    auto* tab_layout = new QHBoxLayout(tab_content);
    tab_layout->setContentsMargins(0, 1, 0, 5);
    tab_layout->setSpacing(7);

    auto* category_group = new QButtonGroup(panel);
    category_group->setExclusive(true);
    settings_pages_ = new QStackedWidget(panel);

    for (std::size_t index = 0; index < categories.size(); ++index) {
        const QString category = QString::fromUtf8(categories[index]);
        auto* button = new QPushButton(category, tab_content);
        button->setObjectName(QStringLiteral("categoryTab"));
        button->setCheckable(true);
        button->setMinimumHeight(34);
        button->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
        category_group->addButton(button, static_cast<int>(index));
        tab_layout->addWidget(button);

        QWidget* page = nullptr;
        if (index == 0) {
            page = new QWidget(settings_pages_);
            auto* page_layout = new QVBoxLayout(page);
            page_layout->setContentsMargins(2, 4, 2, 4);
            page_layout->setSpacing(10);
            page_layout->addWidget(make_setting_card(QStringLiteral("缓存路径"), cache_path));
            page_layout->addWidget(make_setting_card(QStringLiteral("版本"), version));
            page_layout->addStretch();
        } else {
            page = make_placeholder_page(category);
        }
        settings_pages_->addWidget(page);
    }

    tab_scroller->setWidget(tab_content);
    panel_layout->addWidget(tab_scroller);

    auto* pages_scroller = new QScrollArea(panel);
    pages_scroller->setObjectName(QStringLiteral("settingsPagesScroller"));
    pages_scroller->setWidgetResizable(true);
    pages_scroller->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    pages_scroller->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    pages_scroller->setWidget(settings_pages_);
    panel_layout->addWidget(pages_scroller, 1);

    if (auto* first_button = category_group->button(0); first_button != nullptr) {
        first_button->setChecked(true);
    }
    connect(category_group, &QButtonGroup::idClicked, settings_pages_, [this](int index) {
        settings_pages_->setCurrentIndex(index);
    });
    connect(close_button, &QPushButton::clicked, settings_button_, &QPushButton::click);

    return panel;
}

void MainWindow::set_settings_visible(bool visible)
{
    settings_panel_->setVisible(visible);
}

} // namespace cfs::ui
