#include "main_window.hpp"

#include <QButtonGroup>
#include <QColorDialog>
#include <QComboBox>
#include <QFrame>
#include <QSlider>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QResizeEvent>
#include <QScrollArea>
#include <QSizePolicy>
#include <QStackedWidget>
#include <QVBoxLayout>
#include <QSignalBlocker>
#include <QWidget>

#include <algorithm>
#include <array>
#include <optional>
#include <string>
#include <utility>

#include "../config/config_store.hpp"

#ifdef Q_OS_WIN
#include <windows.h>
#endif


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

[[nodiscard]] QString rgba(const QColor& color)
{
    return QStringLiteral("rgba(%1, %2, %3, %4)").arg(color.red()).arg(color.green()).arg(color.blue()).arg(color.alpha());
}

#ifdef Q_OS_WIN
struct AccentPolicy final {
    int state;
    int flags;
    unsigned int gradient_color;
    int animation_id;
};

struct WindowCompositionData final {
    int attribute;
    void* data;
    std::size_t size;
};

[[nodiscard]] bool enable_acrylic(HWND window, const QColor& tint)
{
    using SetWindowCompositionAttribute = BOOL(WINAPI*)(HWND, WindowCompositionData*);
    const HMODULE user32 = GetModuleHandleW(L"user32.dll");
    const auto set_composition = user32 != nullptr
        ? reinterpret_cast<SetWindowCompositionAttribute>(GetProcAddress(user32, "SetWindowCompositionAttribute"))
        : nullptr;
    if (set_composition == nullptr) {
        return false;
    }

    AccentPolicy policy{
        4,
        2,
        (static_cast<unsigned int>(tint.alpha()) << 24U) |
            (static_cast<unsigned int>(tint.blue()) << 16U) |
            (static_cast<unsigned int>(tint.green()) << 8U) |
            static_cast<unsigned int>(tint.red()),
        0};
    WindowCompositionData data{19, &policy, sizeof(policy)};
    return set_composition(window, &data) != FALSE;
}
#endif

} // namespace

MainWindow::MainWindow(QString cache_path, QString version, cfs::config::Store& config_store, QWidget* parent)
    : QMainWindow(parent),
      config_store_(config_store),
      themes_{{
          {QStringLiteral("light"), QStringLiteral("浅色"), QColor(QStringLiteral("#f3f3f3")), QColor(QStringLiteral("#ffffff")), QColor(QStringLiteral("#005fb8")), QColor(QStringLiteral("#242424")), 86},
          {QStringLiteral("dark"), QStringLiteral("深色"), QColor(QStringLiteral("#202020")), QColor(QStringLiteral("#2b2b2b")), QColor(QStringLiteral("#60cdff")), QColor(QStringLiteral("#ffffff")), 84},
          {QStringLiteral("midnight"), QStringLiteral("午夜蓝"), QColor(QStringLiteral("#101827")), QColor(QStringLiteral("#19263a")), QColor(QStringLiteral("#79c8ff")), QColor(QStringLiteral("#e7edf5")), 86},
          {QStringLiteral("forest"), QStringLiteral("森林绿"), QColor(QStringLiteral("#142019")), QColor(QStringLiteral("#203127")), QColor(QStringLiteral("#68d391")), QColor(QStringLiteral("#e8f3eb")), 86}
      }}
{
    setWindowTitle(QStringLiteral("CFS"));
    setMinimumSize(640, 460);
    resize(1120, 760);

    load_theme_preferences();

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

    apply_theme();
}

QFrame* MainWindow::create_settings_panel(QWidget* parent, const QString& cache_path, const QString& version)
{
    auto* panel = new QFrame(parent);
    panel->setObjectName(QStringLiteral("settingsPanel"));
    panel->setAttribute(Qt::WA_StyledBackground);
    panel->setAttribute(Qt::WA_TranslucentBackground);
    panel->setAttribute(Qt::WA_NativeWindow);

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
        } else if (index == 1) {
            page = create_theme_page(settings_pages_);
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


QWidget* MainWindow::create_theme_page(QWidget* parent)
{
    auto* page = new QWidget(parent);
    auto* layout = new QVBoxLayout(page);
    layout->setContentsMargins(4, 0, 4, 0);
    layout->setSpacing(0);

    theme_selector_ = new QComboBox(page);
    for (const auto& theme : themes_) {
        theme_selector_->addItem(theme.name);
    }
    add_theme_row(layout, QStringLiteral("预设"), theme_selector_, page);
    connect(theme_selector_, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this](int index) {
        select_theme(index);
    });

    auto* opacity_control = new QWidget(page);
    auto* opacity_layout = new QHBoxLayout(opacity_control);
    opacity_layout->setContentsMargins(0, 0, 0, 0);
    opacity_layout->setSpacing(8);
    opacity_slider_ = new QSlider(Qt::Horizontal, opacity_control);
    opacity_slider_->setRange(55, 96);
    opacity_value_ = new QLabel(opacity_control);
    opacity_value_->setMinimumWidth(34);
    opacity_value_->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    opacity_layout->addWidget(opacity_slider_, 1);
    opacity_layout->addWidget(opacity_value_);
    add_theme_row(layout, QStringLiteral("菜单透明度"), opacity_control, page);
    connect(opacity_slider_, &QSlider::valueChanged, this, [this](int value) {
        themes_[current_theme_].opacity = value;
        opacity_value_->setText(QStringLiteral("%1%").arg(value));
        apply_theme();
    });
    connect(opacity_slider_, &QSlider::sliderReleased, this, [this] {
        const auto& theme = themes_[current_theme_];
        persist_theme(QStringLiteral("ui.theme.%1.opacity").arg(theme.id), QString::number(theme.opacity));
    });

    constexpr std::array color_names{
        "窗口背景", "菜单表面", "强调色", "文字颜色"
    };
    for (std::size_t index = 0; index < color_buttons_.size(); ++index) {
        auto* button = new QPushButton(page);
        button->setObjectName(QStringLiteral("themeColorButton"));
        button->setMinimumWidth(84);
        button->setCursor(Qt::PointingHandCursor);
        color_buttons_[index] = button;
        add_theme_row(layout, QString::fromUtf8(color_names[index]), button, page);
        connect(button, &QPushButton::clicked, this, [this, index] {
            choose_theme_color(index);
        });
    }
    layout->addStretch();
    update_theme_controls();
    return page;
}

void MainWindow::add_theme_row(QVBoxLayout* layout, const QString& title, QWidget* control, QWidget* parent)
{
    auto* row = new QWidget(parent);
    auto* row_layout = new QHBoxLayout(row);
    row_layout->setContentsMargins(0, 9, 0, 9);
    row_layout->setSpacing(8);
    auto* label = new QLabel(title, row);
    label->setObjectName(QStringLiteral("settingTitle"));
    row_layout->addWidget(label, 1);
    row_layout->addWidget(control, 0, Qt::AlignRight | Qt::AlignVCenter);
    layout->addWidget(row);
    auto* divider = new QFrame(parent);
    divider->setObjectName(QStringLiteral("settingDivider"));
    divider->setFixedHeight(1);
    layout->addWidget(divider);
}

void MainWindow::load_theme_preferences()
{
    const auto read_value = [this](const QString& key) -> std::optional<std::string> {
        const auto result = config_store_.get(key.toStdString());
        if (!result || !*result) {
            return std::nullopt;
        }
        return **result;
    };

    if (const auto active = read_value(QStringLiteral("ui.theme.active")); active) {
        for (std::size_t i = 0; i < themes_.size(); ++i) {
            if (themes_[i].id.toStdString() == *active) {
                current_theme_ = i;
                break;
            }
        }
    }

    for (auto& theme : themes_) {
        const QString prefix = QStringLiteral("ui.theme.%1.").arg(theme.id);
        const auto load_color = [&read_value, &prefix](const QString& name, QColor& color) {
            if (const auto value = read_value(prefix + name); value) {
                const QColor parsed(QString::fromStdString(*value));
                if (parsed.isValid()) {
                    color = parsed;
                }
            }
        };
        load_color(QStringLiteral("background"), theme.background);
        load_color(QStringLiteral("surface"), theme.surface);
        load_color(QStringLiteral("accent"), theme.accent);
        load_color(QStringLiteral("text"), theme.text);
        if (const auto value = read_value(prefix + QStringLiteral("opacity")); value) {
            bool valid = false;
            const int opacity = QString::fromStdString(*value).toInt(&valid);
            if (valid) {
                theme.opacity = std::clamp(opacity, 55, 96);
            }
        }
    }
}

void MainWindow::apply_theme()
{
    const auto& theme = themes_[current_theme_];
    QColor panel = theme.surface;
    panel.setAlpha(theme.opacity * 255 / 100);
    QColor divider = theme.text;
    divider.setAlpha(36);
    QColor hover = theme.text;
    hover.setAlpha(14);
    QColor selected = theme.accent;
    selected.setAlpha(28);
    QColor scrollbar = theme.text;
    scrollbar.setAlpha(88);
    acrylic_enabled_ = false;
#ifdef Q_OS_WIN
    if (settings_panel_ != nullptr) {
        acrylic_enabled_ = enable_acrylic(reinterpret_cast<HWND>(settings_panel_->winId()), panel);
    }
#endif
    const QString panel_background = acrylic_enabled_ ? QStringLiteral("transparent") : rgba(panel);

    setStyleSheet(QStringLiteral(R"(
        QWidget#root { background: %1; color: %2; font-family: "Segoe UI"; font-size: 14px; }
        QFrame#contentSurface { background: %12; border: 1px solid %4; border-radius: 8px; }
        QFrame#settingsPanel { background: %5; color: %2; border: none; border-right: 1px solid %6; }
        QPushButton#gearButton, QPushButton#closeSettings, QPushButton#themeColorButton {
            color: %2; background: %3; border: 1px solid %4; border-radius: 6px; padding: 5px 8px;
        }
        QPushButton#gearButton { border-radius: 8px; font-size: 20px; padding: 0; }
        QPushButton#gearButton:hover, QPushButton#closeSettings:hover, QPushButton#themeColorButton:hover { background: %7; }
        QPushButton#gearButton:checked { color: %8; border-color: %8; }
        QLabel#settingsHeading { color: %2; font-size: 20px; font-weight: 600; }
        QFrame#navigationDivider, QFrame#settingDivider { background: %6; border: none; max-width: 1px; max-height: 1px; }
        QPushButton#categoryTab { color: %2; background: transparent; border: none; border-radius: 4px; padding: 8px 10px; text-align: left; }
        QPushButton#categoryTab:hover { background: %7; }
        QPushButton#categoryTab:checked { color: %8; background: %9; font-weight: 600; }
        QLabel#settingTitle { color: %2; font-weight: 600; }
        QLabel#settingValue, QLabel#settingsPlaceholder { color: %10; }
        QComboBox { color: %2; background: %3; border: 1px solid %4; border-radius: 6px; padding: 5px 8px; }
        QComboBox QAbstractItemView { color: %2; background: %3; selection-background-color: %9; }
        QSlider::groove:horizontal { height: 4px; background: %6; border-radius: 2px; }
        QSlider::sub-page:horizontal { background: %8; border-radius: 2px; }
        QSlider::handle:horizontal { width: 14px; margin: -5px 0; background: %8; border: 1px solid %3; border-radius: 7px; }
        QScrollArea { background: transparent; border: none; }
        QScrollArea QWidget, QStackedWidget { background: transparent; }
        QScrollBar:vertical { width: 6px; margin: 2px 0; background: transparent; }
        QScrollBar::handle:vertical { min-height: 28px; background: %11; border-radius: 3px; }
        QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical, QScrollBar::add-page:vertical, QScrollBar::sub-page:vertical { height: 0; background: transparent; }
    )").arg(theme.background.name(), theme.text.name(), theme.surface.name(), rgba(divider), panel_background, rgba(divider), rgba(hover), theme.accent.name(), rgba(selected)).arg(theme.text.darker(145).name()).arg(rgba(scrollbar)).arg(theme.background.name()));

    update_theme_controls();
}

void MainWindow::persist_theme(const QString& key, const QString& value)
{
    auto transaction_result = config_store_.begin_transaction();
    if (!transaction_result) {
        return;
    }
    auto transaction = std::move(*transaction_result);
    const auto key_utf8 = key.toStdString();
    const auto value_utf8 = value.toStdString();
    if (transaction.set(key_utf8, value_utf8)) {
        (void)transaction.commit();
    }
}

void MainWindow::select_theme(int index)
{
    if (index < 0 || static_cast<std::size_t>(index) >= themes_.size()) {
        return;
    }
    current_theme_ = static_cast<std::size_t>(index);
    persist_theme(QStringLiteral("ui.theme.active"), themes_[current_theme_].id);
    update_theme_controls();
    apply_theme();
}

void MainWindow::choose_theme_color(std::size_t color_index)
{
    auto& theme = themes_[current_theme_];
    std::array<QColor*, 4> colors{&theme.background, &theme.surface, &theme.accent, &theme.text};
    constexpr std::array names{
        "窗口背景", "菜单表面", "强调色", "文字颜色"
    };
    if (color_index >= colors.size()) {
        return;
    }
    const QColor chosen = QColorDialog::getColor(*colors[color_index], settings_panel_, QString::fromUtf8(names[color_index]));
    if (!chosen.isValid()) {
        return;
    }
    *colors[color_index] = chosen;
    constexpr std::array keys{
        "background", "surface", "accent", "text"
    };
    const QString key = QStringLiteral("ui.theme.%1.%2").arg(theme.id, QString::fromUtf8(keys[color_index]));
    persist_theme(key, chosen.name(QColor::HexRgb));
    apply_theme();
}

void MainWindow::update_theme_controls()
{
    if (theme_selector_ != nullptr) {
        const QSignalBlocker blocker(theme_selector_);
        theme_selector_->setCurrentIndex(static_cast<int>(current_theme_));
    }
    const auto& theme = themes_[current_theme_];
    if (opacity_slider_ != nullptr) {
        const QSignalBlocker blocker(opacity_slider_);
        opacity_slider_->setValue(theme.opacity);
    }
    std::array<QColor, 4> colors{theme.background, theme.surface, theme.accent, theme.text};
    for (std::size_t i = 0; i < color_buttons_.size(); ++i) {
        if (color_buttons_[i] == nullptr) {
            continue;
        }
        color_buttons_[i]->setText(colors[i].name(QColor::HexRgb).toUpper());
        color_buttons_[i]->setStyleSheet(QStringLiteral("QPushButton { border-left: 5px solid %1; }").arg(colors[i].name()));
    }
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
