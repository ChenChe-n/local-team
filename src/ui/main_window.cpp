#include "main_window.hpp"

#include <QButtonGroup>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QResizeEvent>
#include <QScrollArea>
#include <QSizePolicy>
#include <QStackedWidget>
#include <QVBoxLayout>
#include <QWidget>

#include <array>
#include <utility>

namespace cfs::ui {
namespace {

[[nodiscard]] QWidget* make_setting_row(const QString& title, const QString& value, QWidget* parent)
{
    auto* row = new QWidget(parent);
    auto* layout = new QVBoxLayout(row);
    layout->setContentsMargins(0, 10, 0, 10);
    layout->setSpacing(5);

    auto* title_label = new QLabel(title, row);
    title_label->setObjectName(QStringLiteral("settingTitle"));
    auto* value_label = new QLabel(value, row);
    value_label->setObjectName(QStringLiteral("settingValue"));
    value_label->setWordWrap(true);
    value_label->setTextInteractionFlags(Qt::TextSelectableByMouse);
    layout->addWidget(title_label);
    layout->addWidget(value_label);
    return row;
}

[[nodiscard]] QWidget* make_placeholder_page(const QString& title, QWidget* parent)
{
    auto* page = new QWidget(parent);
    auto* layout = new QVBoxLayout(page);
    layout->setContentsMargins(16, 8, 4, 4);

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
    content_surface_ = new QFrame(root);
    content_surface_->setObjectName(QStringLiteral("contentSurface"));
    content_surface_->setGeometry(12, 12, 1096, 736);

    settings_panel_ = create_settings_panel(root, cache_path, version);
    settings_panel_->hide();

    settings_button_ = new QPushButton(root);
    settings_button_->setObjectName(QStringLiteral("gearButton"));
    settings_button_->setText(QStringLiteral("⚙"));
    settings_button_->setFixedSize(44, 44);
    settings_button_->setCheckable(true);
    settings_button_->setToolTip(QStringLiteral("设置"));
    settings_button_->setAccessibleName(QStringLiteral("设置"));
    settings_button_->raise();

    setCentralWidget(root);
    connect(settings_button_, &QPushButton::toggled, this, &MainWindow::set_settings_visible);
    update_overlay_geometry();

    setStyleSheet(QStringLiteral(R"(
        QWidget#root {
            background: #f5f5f5;
            color: #242424;
            font-family: "Segoe UI";
            font-size: 14px;
        }
        QFrame#contentSurface {
            background: #fafafa;
            border: 1px solid #e5e5e5;
            border-radius: 8px;
        }
        QFrame#settingsPanel {
            background: rgba(250, 250, 250, 238);
            color: #242424;
            border: none;
            border-right: 1px solid rgba(0, 0, 0, 22);
        }
        QPushButton#gearButton, QPushButton#closeSettings {
            color: #242424;
            background: rgba(255, 255, 255, 224);
            border: 1px solid #d1d1d1;
            border-radius: 8px;
            font-size: 20px;
        }
        QPushButton#gearButton:hover, QPushButton#closeSettings:hover {
            background: #ebebeb;
            border-color: #bdbdbd;
        }
        QPushButton#gearButton:checked {
            color: #005fb8;
            background: #e8f2fc;
            border-color: #005fb8;
        }
        QLabel#settingsHeading {
            color: #242424;
            font-size: 20px;
            font-weight: 600;
        }
        QFrame#navigationDivider, QFrame#settingDivider {
            background: rgba(0, 0, 0, 28);
            border: none;
            max-width: 1px;
            max-height: 1px;
        }
        QPushButton#categoryTab {
            color: #424242;
            background: transparent;
            border: none;
            border-radius: 4px;
            padding: 8px 10px;
            text-align: left;
        }
        QPushButton#categoryTab:hover {
            background: rgba(0, 0, 0, 12);
        }
        QPushButton#categoryTab:checked {
            color: #005fb8;
            background: rgba(0, 95, 184, 18);
            font-weight: 600;
        }
        QLabel#settingTitle {
            color: #242424;
            font-weight: 600;
        }
        QLabel#settingValue, QLabel#settingsPlaceholder {
            color: #616161;
        }
        QScrollArea {
            background: transparent;
            border: none;
        }
        QScrollArea QWidget, QStackedWidget {
            background: transparent;
        }
        QScrollBar:vertical {
            width: 6px;
            margin: 2px 0;
            background: transparent;
        }
        QScrollBar::handle:vertical {
            min-height: 28px;
            background: rgba(0, 0, 0, 72);
            border-radius: 3px;
        }
        QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical,
        QScrollBar::add-page:vertical, QScrollBar::sub-page:vertical {
            height: 0;
            background: transparent;
        }
    )"));
}

QFrame* MainWindow::create_settings_panel(QWidget* parent, const QString& cache_path, const QString& version)
{
    auto* panel = new QFrame(parent);
    panel->setObjectName(QStringLiteral("settingsPanel"));
    panel->setAttribute(Qt::WA_StyledBackground);

    auto* panel_layout = new QVBoxLayout(panel);
    panel_layout->setContentsMargins(20, 18, 16, 16);
    panel_layout->setSpacing(14);

    auto* heading_row = new QHBoxLayout;
    auto* heading = new QLabel(QStringLiteral("设置"), panel);
    heading->setObjectName(QStringLiteral("settingsHeading"));
    heading_row->addWidget(heading);
    heading_row->addStretch();

    auto* close_button = new QPushButton(QStringLiteral("×"), panel);
    close_button->setObjectName(QStringLiteral("closeSettings"));
    close_button->setFixedSize(32, 32);
    close_button->setToolTip(QStringLiteral("关闭设置"));
    close_button->setAccessibleName(QStringLiteral("关闭设置"));
    heading_row->addWidget(close_button);
    panel_layout->addLayout(heading_row);

    auto* body = new QHBoxLayout;
    body->setContentsMargins(0, 0, 0, 0);
    body->setSpacing(12);

    constexpr std::array categories{
        "常规", "外观", "视频", "音频", "网络", "好友", "存储", "关于"
    };
    auto* navigation = new QWidget(panel);
    navigation->setFixedWidth(94);
    auto* navigation_layout = new QVBoxLayout(navigation);
    navigation_layout->setContentsMargins(0, 0, 0, 0);
    navigation_layout->setSpacing(3);

    auto* category_group = new QButtonGroup(panel);
    category_group->setExclusive(true);
    settings_pages_ = new QStackedWidget(panel);

    for (std::size_t index = 0; index < categories.size(); ++index) {
        const QString category = QString::fromUtf8(categories[index]);
        auto* button = new QPushButton(category, navigation);
        button->setObjectName(QStringLiteral("categoryTab"));
        button->setCheckable(true);
        button->setMinimumHeight(36);
        button->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        category_group->addButton(button, static_cast<int>(index));
        navigation_layout->addWidget(button);

        QWidget* page = nullptr;
        if (index == 0) {
            page = new QWidget(settings_pages_);
            auto* page_layout = new QVBoxLayout(page);
            page_layout->setContentsMargins(4, 0, 4, 0);
            page_layout->setSpacing(0);
            page_layout->addWidget(make_setting_row(QStringLiteral("缓存路径"), cache_path, page));
            auto* divider = new QFrame(page);
            divider->setObjectName(QStringLiteral("settingDivider"));
            divider->setFixedHeight(1);
            page_layout->addWidget(divider);
            page_layout->addWidget(make_setting_row(QStringLiteral("版本"), version, page));
            page_layout->addStretch();
        } else {
            page = make_placeholder_page(category, settings_pages_);
        }
        settings_pages_->addWidget(page);
    }
    navigation_layout->addStretch();

    auto* divider = new QFrame(panel);
    divider->setObjectName(QStringLiteral("navigationDivider"));
    divider->setFixedWidth(1);
    body->addWidget(navigation);
    body->addWidget(divider);
    body->addWidget(settings_pages_, 1);
    panel_layout->addLayout(body, 1);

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
    if (visible) {
        settings_panel_->raise();
        settings_button_->raise();
    }
}

void MainWindow::update_overlay_geometry()
{
    if (centralWidget() == nullptr || settings_panel_ == nullptr || settings_button_ == nullptr) {
        return;
    }

    const QSize area = centralWidget()->size();
    const int panel_width = qBound(340, area.width() * 38 / 100, 460);
    content_surface_->setGeometry(12, 12, area.width() - 24, area.height() - 24);
    settings_panel_->setGeometry(0, 0, panel_width, area.height());
    settings_button_->move(18, area.height() - settings_button_->height() - 18);
    settings_button_->raise();
}

void MainWindow::resizeEvent(QResizeEvent* event)
{
    QMainWindow::resizeEvent(event);
    update_overlay_geometry();
}

} // namespace cfs::ui



