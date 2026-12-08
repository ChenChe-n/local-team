#include "settings_panel.hpp"

#include "appearance_settings_page.hpp"
#include "background_canvas.hpp"
#include "floating_gear_button.hpp"
#include "../settings/preferences_service.hpp"

#include <QButtonGroup>
#include <QColor>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QScrollArea>
#include <QSizePolicy>
#include <QStackedWidget>
#include <QVBoxLayout>

#include <array>
#include <cstddef>
#include <array>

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


void apply_category_style(QPushButton* button, const QColor& text, const QColor& accent)
{
    QColor hover = text;
    hover.setAlpha(16);
    QColor selected = accent;
    selected.setAlpha(34);
    button->setStyleSheet(QStringLiteral(R"(
        QPushButton { background: transparent; color: %1; border: none;
            border-radius: 6px; text-align: left; padding: 0 12px; }
        QPushButton:hover { background-color: %2; }
        QPushButton:checked { background-color: %3; color: %1; }
        QPushButton:focus { outline: none; }
    )").arg(text.name(), QStringLiteral("rgba(%1,%2,%3,%4)").arg(hover.red()).arg(hover.green()).arg(hover.blue()).arg(hover.alpha()),
        QStringLiteral("rgba(%1,%2,%3,%4)").arg(selected.red()).arg(selected.green()).arg(selected.blue()).arg(selected.alpha())));
}

} // namespace

SettingsPanel::SettingsPanel(settings::PreferencesService& preferences,
    BackgroundCanvas& background_canvas, FloatingGearButton& settings_button,
    QWidget* root, QString cache_path, QString version, QWidget* parent)
    : QFrame(parent)
{
    setObjectName(QStringLiteral("settingsPanel"));
    setAttribute(Qt::WA_StyledBackground);

    auto* panel_layout = new QVBoxLayout(this);
    panel_layout->setContentsMargins(22, 20, 20, 18);
    panel_layout->setSpacing(16);
    auto* heading_row = new QHBoxLayout;
    auto* heading = new QLabel(QStringLiteral("设置"), this);
    heading->setObjectName(QStringLiteral("settingsHeading"));
    auto* subtitle = new QLabel(QStringLiteral("Local Team 偏好与个性化"), this);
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
    constexpr std::array categories{"常规", "外观", "视频", "音频", "网络", "好友", "存储", "关于"};
    auto* navigation = new QWidget(this);
    navigation->setFixedWidth(92);
    auto* navigation_scroll = new QScrollArea(this);
    navigation_scroll->setObjectName(QStringLiteral("settingsNavigation"));
    navigation_scroll->setWidgetResizable(true);
    navigation_scroll->setFrameShape(QFrame::NoFrame);
    navigation_scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    navigation_scroll->setWidget(navigation);
    auto* navigation_layout = new QVBoxLayout(navigation);
    navigation_layout->setContentsMargins(0, 0, 0, 0);
    navigation_layout->setSpacing(4);

    auto* category_group = new QButtonGroup(this);
    category_group->setExclusive(true);
    auto* settings_pages = new QStackedWidget(this);
    std::array<QPushButton*, 8> category_buttons{};
    QColor theme_text(QStringLiteral("#242424"));
    QColor theme_accent(QStringLiteral("#005fb8"));
    const auto update_category_styles = [&] {
        for (auto* category_button : category_buttons) {
            if (category_button != nullptr) apply_category_style(category_button, theme_text, theme_accent);
        }
    };
    auto* appearance = new AppearanceSettingsPage(preferences, background_canvas,
        settings_button, *root, *this,
        [&](const QColor& text, const QColor& accent) {
            theme_text = text;
            theme_accent = accent;
            update_category_styles();
        }, this);
    for (std::size_t index = 0; index < categories.size(); ++index) {
        const QString category = QString::fromUtf8(categories[index]);
        auto* button = new QPushButton(category, navigation);
        button->setObjectName(QStringLiteral("categoryTab"));
        button->setCheckable(true);
        button->setMinimumHeight(38);
        button->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        category_buttons[index] = button;
        apply_category_style(button, theme_text, theme_accent);
        category_group->addButton(button, static_cast<int>(index));
        navigation_layout->addWidget(button);

        QWidget* page = nullptr;
        if (index == 0) {
            page = new QWidget(settings_pages);
            auto* page_layout = new QVBoxLayout(page);
            page_layout->setContentsMargins(0, 2, 0, 0);
            page_layout->setSpacing(0);
            page_layout->addWidget(make_setting_row(QStringLiteral("缓存路径"), cache_path, page));
            auto* divider = new QFrame(page);
            divider->setObjectName(QStringLiteral("settingDivider"));
            divider->setFixedHeight(1);
            page_layout->addWidget(divider);
            page_layout->addWidget(make_setting_row(QStringLiteral("版本"), version, page));
            page_layout->addStretch();
        } else if (index == 1) {
            page = appearance->create_theme_page(settings_pages);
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
        [settings_pages](int index) { settings_pages->setCurrentIndex(index); });
}

} // namespace local_team::ui
