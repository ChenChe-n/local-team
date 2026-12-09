#include "settings_panel.hpp"

#include "account_settings_page.hpp"
#include "appearance_settings_page.hpp"
#include "background_canvas.hpp"
#include "floating_gear_button.hpp"
#include "friends_settings_page.hpp"
#include "../settings/preferences_service.hpp"

#include <QButtonGroup>
#include <QColor>
#include <QFrame>
#include <QFont>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QScrollArea>
#include <QSizePolicy>
#include <QStackedWidget>
#include <QVBoxLayout>

#include <array>
#include <cstddef>

namespace local_team::ui {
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


void apply_category_style(QPushButton* button, const QColor& text, const QColor& accent,
    const QColor& hover, const QColor& selected, const QColor& divider)
{
    button->setStyleSheet(QStringLiteral(R"(
        QPushButton { background: transparent; color: %1; border: 1px solid transparent;
            border-radius: 6px; text-align: left; padding: 0 6px; }
        QPushButton:hover { background-color: %2; }
        QPushButton:checked { background-color: %3; color: %1; border-color: %5; }
        QPushButton:focus { border: 2px solid %4; }
)").arg(text.name(), hover.name(), selected.name(), accent.name(), divider.name()));
}

} // namespace

SettingsPanel::SettingsPanel(settings::PreferencesService& preferences, network::FriendsService& friends,
    BackgroundCanvas& background_canvas, FloatingGearButton& settings_button,
    QWidget* root, QString profile_directory, QString cache_path, QString version, QWidget* parent)
    : QFrame(parent)
{
    root_widget_ = root;
    setObjectName(QStringLiteral("settingsPanel"));
    setFixedWidth(settings_panel_width);
    setAttribute(Qt::WA_StyledBackground);

    auto* panel_layout = new QVBoxLayout(this);
    panel_layout->setContentsMargins(28, 24, 24, 22);
    panel_layout->setSpacing(20);
    auto* heading_row = new QHBoxLayout;
    auto* heading = new QLabel(QStringLiteral("设置"), this);
    heading->setObjectName(QStringLiteral("settingsHeading"));
    auto* subtitle = new QLabel(QStringLiteral("偏好设置"), this);
    subtitle->setObjectName(QStringLiteral("settingsSubtitle"));
    auto* heading_stack = new QVBoxLayout;
    heading_stack->setSpacing(2);
    heading_stack->addWidget(heading);
    heading_stack->addWidget(subtitle);
    heading_row->addLayout(heading_stack);
    heading_row->addStretch();
    panel_layout->addLayout(heading_row);

    auto* body = new QHBoxLayout;
    body->setContentsMargins(0, 0, 0, 0);
    body->setSpacing(14);
    constexpr std::array categories{"常规", "外观", "视频", "音频", "网络", "好友", "存储", "关于", "账号"};
    auto* navigation = new QWidget(this);
    navigation->setFixedWidth(116);
    auto* navigation_scroll = new QScrollArea(this);
    navigation_scroll->setObjectName(QStringLiteral("settingsNavigation"));
    navigation_scroll->setWidgetResizable(true);
    navigation_scroll->setFrameShape(QFrame::NoFrame);
    navigation_scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    navigation_scroll->setWidget(navigation);
    auto* navigation_layout = new QVBoxLayout(navigation);
    navigation_layout->setContentsMargins(0, 0, 8, 0);
    navigation_layout->setSpacing(4);

    auto* category_group = new QButtonGroup(this);
    category_group->setExclusive(true);
    auto* settings_pages = new QStackedWidget(this);
    auto* account_page = new AccountSettingsPage(preferences, profile_directory, settings_pages);
    account_page->initialize();
    auto* friends_page = new FriendsSettingsPage(friends, settings_pages);
    auto* appearance = new AppearanceSettingsPage(preferences, background_canvas,
        settings_button, *root, *this, profile_directory,
        [&](const QColor& text, const QColor& accent, const QColor& hover,
            const QColor& selected, const QColor& divider_color, const QColor& secondary_text) {
            theme_text_ = text;
            theme_secondary_text_ = secondary_text;
            theme_accent_ = accent;
            theme_hover_ = hover;
            theme_selected_ = selected;
            theme_divider_ = divider_color;
            update_category_styles();
            update_label_colors();
        }, this);
    for (std::size_t index = 0; index < categories.size(); ++index) {
        const QString category = QString::fromUtf8(categories[index]);
        auto* button = new QPushButton(category, navigation);
        button->setObjectName(QStringLiteral("categoryTab"));
        button->setCheckable(true);
        button->setMinimumHeight(42);
        button->setFont(QFont(QStringLiteral("Segoe UI"), 11, QFont::Medium));
        button->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        category_buttons_[index] = button;
        apply_category_style(button, theme_text_, theme_accent_, theme_hover_, theme_selected_, theme_divider_);
        category_group->addButton(button, static_cast<int>(index));
        navigation_layout->addWidget(button);

        QWidget* page = nullptr;
        if (index == 0) {
            page = new QWidget(settings_pages);
            auto* page_layout = new QVBoxLayout(page);
            page_layout->setContentsMargins(0, 2, 0, 0);
            page_layout->setSpacing(0);
            auto* server_row = new QWidget(page);
            auto* server_layout = new QVBoxLayout(server_row);
            server_layout->setContentsMargins(0, 10, 0, 10);
            server_layout->setSpacing(5);
            auto* server_label = new QLabel(QStringLiteral("公共服务器"), server_row);
            server_label->setObjectName(QStringLiteral("settingTitle"));
            auto* server_address = new QLineEdit(server_row);
            server_address->setObjectName(QStringLiteral("publicServerAddress"));
            server_address->setPlaceholderText(QStringLiteral("https://example.com"));
            server_address->setClearButtonEnabled(true);
            const auto configured_server = preferences.get("network.public_server");
            if (configured_server && *configured_server) {
                server_address->setText(QString::fromUtf8((**configured_server).c_str()));
            }
            QObject::connect(server_address, &QLineEdit::editingFinished, server_address,
                [&preferences, server_address] {
                    const std::string value = server_address->text().trimmed().toStdString();
                    (void)preferences.set("network.public_server", value);
                });
            server_layout->addWidget(server_label);
            server_layout->addWidget(server_address);
            page_layout->addWidget(server_row);
            auto* divider = new QFrame(page);
            divider->setObjectName(QStringLiteral("settingDivider"));
            divider->setFixedHeight(1);
            page_layout->addWidget(divider);
            page_layout->addWidget(make_setting_row(QStringLiteral("版本"), version, page));
            page_layout->addStretch();
        } else if (index == 1) {
            page = appearance->create_theme_page(settings_pages);
        } else if (index == 5) {
            page = friends_page;
        } else if (index == 8) {
            page = account_page;
        } else {
            page = make_placeholder_page(category, settings_pages);
        }
        auto* page_scroll = new QScrollArea(settings_pages);
        page_scroll->setObjectName(QStringLiteral("settingsPageScroll"));
        page_scroll->setWidgetResizable(true);
        page_scroll->setFrameShape(QFrame::NoFrame);
        page_scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        page_scroll->setWidget(page);
        settings_pages->addWidget(page_scroll);
    }
    navigation_layout->addStretch();
    update_label_colors();

    auto* divider = new QFrame(this);
    divider->setObjectName(QStringLiteral("navigationDivider"));
    divider->setFixedWidth(1);
    body->addWidget(navigation_scroll);
    body->addWidget(divider);
    body->addWidget(settings_pages, 1);
    panel_layout->addLayout(body, 1);

    if (auto* first_button = category_group->button(0); first_button != nullptr) {
        first_button->setChecked(true);
    }
    connect(category_group, &QButtonGroup::idClicked, settings_pages,
        [settings_pages, account_page](int index) {
            settings_pages->setCurrentIndex(index);
            if (index == 8) account_page->initialize();
        });
}

} // namespace local_team::ui


void local_team::ui::SettingsPanel::update_category_styles()
{
    for (auto* button : category_buttons_) {
        if (button != nullptr) {
            apply_category_style(button, theme_text_, theme_accent_, theme_hover_, theme_selected_, theme_divider_);
        }
    }
}

void local_team::ui::SettingsPanel::update_label_colors()
{
    if (root_widget_ == nullptr) return;
    const auto labels = root_widget_->findChildren<QLabel*>();
    for (auto* label : labels) {
        const QString name = label->objectName();
        if (name == QStringLiteral("settingsHeading") || name == QStringLiteral("sectionHeading") ||
            name == QStringLiteral("settingTitle") || name == QStringLiteral("accountId")) {
            label->setStyleSheet(QStringLiteral("color: %1;").arg(theme_text_.name()));
        } else if (name == QStringLiteral("settingsSubtitle") || name == QStringLiteral("sectionHint") ||
            name == QStringLiteral("settingValue") || name == QStringLiteral("settingsPlaceholder")) {
            label->setStyleSheet(QStringLiteral("color: %1;").arg(theme_secondary_text_.name()));
        }
    }
}
