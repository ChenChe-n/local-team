#include "main_window.hpp"

#include <FluentQt/BasicInput.h>
#include <FluentQt/Foundation.h>

#include <QButtonGroup>
#include <QColor>
#include <QDialog>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QSaveFile>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QPainter>
#include <QPainterPath>
#include <QPaintEvent>
#include <QPixmap>
#include <QPushButton>
#include <QResizeEvent>
#include <QScrollArea>
#include <QSignalBlocker>
#include <QSizePolicy>
#include <QStackedWidget>
#include <QStandardPaths>
#include <QVBoxLayout>
#include <QWidget>

#include <algorithm>
#include <array>
#include <optional>
#include <string>
#include <utility>

#include "../config/config_store.hpp"
#include "../media/image_file.hpp"

#ifdef Q_OS_WIN
#include <windows.h>
#endif

namespace cfs::ui {

class FloatingGearButton final : public QPushButton {
public:
    explicit FloatingGearButton(QWidget* parent = nullptr) : QPushButton(parent)
    {
        setMouseTracking(true);
        setAttribute(Qt::WA_Hover);
    }

    void set_appearance(QPixmap icon, QColor accent)
    {
        icon_ = std::move(icon);
        accent_ = std::move(accent);
        update();
    }

protected:
    void paintEvent(QPaintEvent*) override
    {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        QColor fill = accent_;
        if (isDown()) fill = fill.darker(112);
        else if (underMouse()) fill = fill.lighter(112);
        painter.setPen(Qt::NoPen);
        painter.setBrush(fill);
        painter.drawEllipse(rect().adjusted(0, 0, -1, -1));
        constexpr int icon_extent = 24;
        const QRect target((width() - icon_extent) / 2, (height() - icon_extent) / 2,
            icon_extent, icon_extent);
        if (!icon_.isNull()) {
            painter.setRenderHint(QPainter::SmoothPixmapTransform);
            painter.drawPixmap(target, icon_);
        } else {
            painter.save();
            painter.translate(rect().center());
            painter.setPen(Qt::NoPen);
            painter.setBrush(Qt::white);
            QPainterPath gear;
            gear.addEllipse(QRectF(-7, -7, 14, 14));
            for (int tooth = 0; tooth < 8; ++tooth) {
                painter.save();
                painter.rotate(tooth * 45.0);
                gear.addRoundedRect(QRectF(-2.1, -11, 4.2, 6), 1.0, 1.0);
                painter.restore();
            }
            painter.drawPath(gear);
            painter.setCompositionMode(QPainter::CompositionMode_DestinationOut);
            painter.drawEllipse(QRectF(-3.2, -3.2, 6.4, 6.4));
            painter.restore();
        }
    }

private:
    QPixmap icon_;
    QColor accent_{QStringLiteral("#005fb8")};
};

class BackgroundCanvas final : public QWidget {
public:
    explicit BackgroundCanvas(QWidget* parent = nullptr) : QWidget(parent)
    {
        setAttribute(Qt::WA_StyledBackground, false);
    }

    void set_image(QImage image)
    {
        image_ = std::move(image);
        update();
    }

    void set_theme_color(const QColor& background)
    {
        const int hue = background.hslHue() < 0 ? 0 : background.hslHue();
        const int saturation = (std::min)(background.hslSaturation(), 34);
        const int lightness = background.lightness();
        first_ = QColor::fromHsl(hue, saturation, lightness);
        const int offset = lightness < 128 ? 4 : -4;
        second_ = QColor::fromHsl(hue, saturation, std::clamp(lightness + offset, 0, 255));
        update();
    }

protected:
    void paintEvent(QPaintEvent*) override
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

private:
    QImage image_;
    QColor first_{QStringLiteral("#f3f3f3")};
    QColor second_{QStringLiteral("#e9e9e9")};
};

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
    return QStringLiteral("rgba(%1, %2, %3, %4)")
        .arg(color.red()).arg(color.green()).arg(color.blue()).arg(color.alpha());
}

[[nodiscard]] QIcon palette_icon(const QColor& background, const QColor& surface,
    const QColor& accent, const QColor& text)
{
    QPixmap pixmap(48, 32);
    pixmap.fill(Qt::transparent);
    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(Qt::NoPen);
    painter.setBrush(background);
    painter.drawRoundedRect(QRectF(1, 2, 46, 28), 7, 7);
    painter.setBrush(surface);
    painter.drawRoundedRect(QRectF(5, 6, 38, 20), 5, 5);
    painter.setBrush(accent);
    painter.drawRoundedRect(QRectF(9, 12, 10, 8), 4, 4);
    painter.setBrush(text);
    painter.drawRoundedRect(QRectF(23, 12, 14, 2), 1, 1);
    painter.setOpacity(0.55);
    painter.drawRoundedRect(QRectF(23, 17, 10, 2), 1, 1);
    return QIcon(pixmap);
}

#ifdef Q_OS_WIN
struct AccentPolicy final { int state; int flags; unsigned int gradient_color; int animation_id; };
struct WindowCompositionData final { int attribute; void* data; std::size_t size; };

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
        4, 2,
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
          {QStringLiteral("light"), QStringLiteral("浅色"), QStringLiteral("明亮、清爽"), QColor(QStringLiteral("#f3f3f3")), QColor(QStringLiteral("#ffffff")), QColor(QStringLiteral("#005fb8")), QColor(QStringLiteral("#242424")), 14},
          {QStringLiteral("dark"), QStringLiteral("深色"), QStringLiteral("柔和、耐看"), QColor(QStringLiteral("#202020")), QColor(QStringLiteral("#2b2b2b")), QColor(QStringLiteral("#60cdff")), QColor(QStringLiteral("#ffffff")), 16},
          {QStringLiteral("midnight"), QStringLiteral("午夜蓝"), QStringLiteral("沉静、低亮度"), QColor(QStringLiteral("#101827")), QColor(QStringLiteral("#19263a")), QColor(QStringLiteral("#79c8ff")), QColor(QStringLiteral("#e7edf5")), 14},
          {QStringLiteral("forest"), QStringLiteral("森林绿"), QStringLiteral("自然、克制"), QColor(QStringLiteral("#142019")), QColor(QStringLiteral("#203127")), QColor(QStringLiteral("#68d391")), QColor(QStringLiteral("#e8f3eb")), 14}
      }}
{
    setWindowTitle(QStringLiteral("CFS"));
    setMinimumSize(640, 460);
    resize(1120, 760);
    load_theme_preferences();

    auto* root = new QWidget(this);
    root->setObjectName(QStringLiteral("root"));
    background_canvas_ = new BackgroundCanvas(root);
    background_canvas_->setObjectName(QStringLiteral("backgroundCanvas"));
    content_surface_ = new QFrame(root);
    content_surface_->setObjectName(QStringLiteral("contentSurface"));

    settings_panel_ = create_settings_panel(root, cache_path, version);
    settings_panel_->hide();

    settings_button_ = new FloatingGearButton(root);
    settings_button_->setObjectName(QStringLiteral("gearButton"));
    settings_button_->setIcon(QIcon(QStringLiteral(":/icons/settings-gear.png")));
    settings_button_->setIconSize(QSize(24, 24));
    settings_button_->setFixedSize(48, 48);
    settings_button_->setCheckable(true);
    settings_button_->setToolTip(QStringLiteral("设置"));
    settings_button_->setAccessibleName(QStringLiteral("设置"));

    setCentralWidget(root);
    const auto saved_background = config_store_.get("ui.background.image");
    if (saved_background && *saved_background) {
        const QString path = QString::fromUtf8((**saved_background).c_str());
        const auto image = cfs::media::decode_image(path);
        if (image) {
            background_canvas_->set_image(*image);
            background_status_->setText(QFileInfo(path).fileName());
        } else if (background_status_ != nullptr) {
            background_status_->setText(QStringLiteral("背景图片不可用；使用主题棋盘格。"));
        }
    } else if (background_status_ != nullptr) {
        background_status_->setText(QStringLiteral("使用当前主题色生成的棋盘格"));
    }
    connect(settings_button_, &QPushButton::toggled, this, &MainWindow::set_settings_visible);
    update_overlay_geometry();
    apply_theme();
}

QFrame* MainWindow::create_settings_panel(QWidget* parent, const QString& cache_path, const QString& version)
{
    auto* panel = new QFrame(parent);
    panel->setObjectName(QStringLiteral("settingsPanel"));
    panel->setAttribute(Qt::WA_StyledBackground);

    auto* panel_layout = new QVBoxLayout(panel);
    panel_layout->setContentsMargins(22, 20, 20, 18);
    panel_layout->setSpacing(16);

    auto* heading_row = new QHBoxLayout;
    auto* heading = new QLabel(QStringLiteral("设置"), panel);
    heading->setObjectName(QStringLiteral("settingsHeading"));
    auto* subtitle = new QLabel(QStringLiteral("偏好与个性化"), panel);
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
    auto* navigation = new QWidget(panel);
    navigation->setFixedWidth(92);
    auto* navigation_scroll = new QScrollArea(panel);
    navigation_scroll->setObjectName(QStringLiteral("settingsNavigation"));
    navigation_scroll->setWidgetResizable(true);
    navigation_scroll->setFrameShape(QFrame::NoFrame);
    navigation_scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    navigation_scroll->setWidget(navigation);
    auto* navigation_layout = new QVBoxLayout(navigation);
    navigation_layout->setContentsMargins(0, 0, 0, 0);
    navigation_layout->setSpacing(4);

    auto* category_group = new QButtonGroup(panel);
    category_group->setExclusive(true);
    settings_pages_ = new QStackedWidget(panel);
    for (std::size_t index = 0; index < categories.size(); ++index) {
        const QString category = QString::fromUtf8(categories[index]);
        auto* button = new QPushButton(category, navigation);
        button->setObjectName(QStringLiteral("categoryTab"));
        button->setCheckable(true);
        button->setMinimumHeight(38);
        button->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        category_group->addButton(button, static_cast<int>(index));
        navigation_layout->addWidget(button);

        QWidget* page = nullptr;
        if (index == 0) {
            page = new QWidget(settings_pages_);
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
            page = create_theme_page(settings_pages_);
        } else {
            page = make_placeholder_page(category, settings_pages_);
        }
        auto* page_scroll = new QScrollArea(settings_pages_);
        page_scroll->setObjectName(QStringLiteral("settingsPageScroll"));
        page_scroll->setWidgetResizable(true);
        page_scroll->setFrameShape(QFrame::NoFrame);
        page_scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        page_scroll->setWidget(page);
        settings_pages_->addWidget(page_scroll);
    }
    navigation_layout->addStretch();

    auto* divider = new QFrame(panel);
    divider->setObjectName(QStringLiteral("navigationDivider"));
    divider->setFixedWidth(1);
    body->addWidget(navigation_scroll);
    body->addWidget(divider);
    body->addWidget(settings_pages_, 1);
    panel_layout->addLayout(body, 1);

    if (auto* first_button = category_group->button(0); first_button != nullptr) {
        first_button->setChecked(true);
    }
    connect(category_group, &QButtonGroup::idClicked, settings_pages_, [this](int index) {
        settings_pages_->setCurrentIndex(index);
    });
    return panel;
}

QWidget* MainWindow::create_theme_page(QWidget* parent)
{
    auto* page = new QWidget(parent);
    auto* layout = new QVBoxLayout(page);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);

    auto* section_heading = new QLabel(QStringLiteral("外观"), page);
    section_heading->setObjectName(QStringLiteral("sectionHeading"));
    layout->addWidget(section_heading);
    auto* section_hint = new QLabel(QStringLiteral("选择预设，再按喜好微调颜色与透明度。"), page);
    section_hint->setObjectName(QStringLiteral("sectionHint"));
    section_hint->setWordWrap(true);
    layout->addWidget(section_hint);

    auto* image_actions = new QWidget(page);
    auto* image_actions_layout = new QHBoxLayout(image_actions);
    image_actions_layout->setContentsMargins(0, 10, 0, 2);
    image_actions_layout->setSpacing(8);
    auto* choose_image = new QPushButton(QStringLiteral("选择图片…"), image_actions);
    choose_image->setObjectName(QStringLiteral("themeColorButton"));
    auto* clear_image = new QPushButton(QStringLiteral("使用棋盘格"), image_actions);
    clear_image->setObjectName(QStringLiteral("themeColorButton"));
    image_actions_layout->addWidget(choose_image);
    image_actions_layout->addWidget(clear_image);
    image_actions_layout->addStretch();
    layout->addWidget(image_actions);
    background_status_ = new QLabel(page);
    background_status_->setObjectName(QStringLiteral("settingValue"));
    background_status_->setWordWrap(true);
    layout->addWidget(background_status_);
    connect(choose_image, &QPushButton::clicked, this, &MainWindow::choose_background_image);
    connect(clear_image, &QPushButton::clicked, this, &MainWindow::clear_background_image);

    auto* grid = new QGridLayout;
    grid->setContentsMargins(0, 14, 0, 14);
    grid->setHorizontalSpacing(8);
    grid->setVerticalSpacing(8);
    for (std::size_t index = 0; index < themes_.size(); ++index) {
        const auto& theme = themes_[index];
        auto* button = new QPushButton(theme.name, page);
        button->setObjectName(QStringLiteral("themePreset"));
        button->setCheckable(true);
        button->setIcon(palette_icon(theme.background, theme.surface, theme.accent, theme.text));
        button->setIconSize(QSize(44, 30));
        button->setMinimumHeight(48);
        button->setToolTip(theme.description);
        button->setAccessibleDescription(theme.description);
        preset_buttons_[index] = button;
        grid->addWidget(button, static_cast<int>(index / 2), static_cast<int>(index % 2));
        connect(button, &QPushButton::clicked, this, [this, index] { select_theme(index); });
    }
    layout->addLayout(grid);

    auto* opacity_control = new QWidget(page);
    auto* opacity_layout = new QHBoxLayout(opacity_control);
    opacity_layout->setContentsMargins(0, 0, 0, 0);
    opacity_layout->setSpacing(10);
    opacity_slider_ = new fluent::basicinput::Slider(Qt::Horizontal, opacity_control);
    opacity_slider_->setRange(4, 45);
    opacity_value_ = new QLabel(opacity_control);
    opacity_value_->setObjectName(QStringLiteral("settingValue"));
    opacity_value_->setMinimumWidth(38);
    opacity_value_->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    opacity_layout->addWidget(opacity_slider_, 1);
    opacity_layout->addWidget(opacity_value_);
    add_theme_row(layout, QStringLiteral("菜单透明度"), opacity_control, page);
    connect(opacity_slider_, &QSlider::valueChanged, this, [this](int value) {
        themes_[current_theme_].transparency = value;
        opacity_value_->setText(QStringLiteral("%1%").arg(value));
        apply_theme();
        if (!opacity_slider_->isSliderDown()) {
            const auto& theme = themes_[current_theme_];
            persist_theme(QStringLiteral("ui.theme.%1.transparency").arg(theme.id), QString::number(value));
        }
    });
    connect(opacity_slider_, &QSlider::sliderReleased, this, [this] {
        const auto& theme = themes_[current_theme_];
        persist_theme(QStringLiteral("ui.theme.%1.transparency").arg(theme.id), QString::number(theme.transparency));
    });

    constexpr std::array color_names{"窗口背景", "菜单表面", "强调色", "文字颜色"};
    for (std::size_t index = 0; index < color_buttons_.size(); ++index) {
        auto* button = new QPushButton(page);
        button->setObjectName(QStringLiteral("themeColorButton"));
        button->setMinimumWidth(120);
        button->setMinimumHeight(36);
        color_buttons_[index] = button;
        add_theme_row(layout, QString::fromUtf8(color_names[index]), button, page);
        connect(button, &QPushButton::clicked, this, [this, index, button] {
            choose_theme_color(index, button);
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
    row_layout->setContentsMargins(0, 8, 0, 8);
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
        if (!result || !*result) return std::nullopt;
        return **result;
    };
    if (const auto active = read_value(QStringLiteral("ui.theme.active")); active) {
        for (std::size_t i = 0; i < themes_.size(); ++i) {
            if (themes_[i].id.toStdString() == *active) { current_theme_ = i; break; }
        }
    }
    for (auto& theme : themes_) {
        const QString prefix = QStringLiteral("ui.theme.%1.").arg(theme.id);
        const auto load_color = [&read_value, &prefix](const QString& name, QColor& color) {
            if (const auto value = read_value(prefix + name); value) {
                const QColor parsed(QString::fromStdString(*value));
                if (parsed.isValid()) color = parsed;
            }
        };
        load_color(QStringLiteral("background"), theme.background);
        load_color(QStringLiteral("surface"), theme.surface);
        load_color(QStringLiteral("accent"), theme.accent);
        load_color(QStringLiteral("text"), theme.text);
        if (const auto value = read_value(prefix + QStringLiteral("transparency")); value) {
            bool valid = false;
            const int transparency = QString::fromStdString(*value).toInt(&valid);
            if (valid) theme.transparency = std::clamp(transparency, 4, 45);
        } else if (const auto legacy = read_value(prefix + QStringLiteral("opacity")); legacy) {
            bool valid = false;
            const int opacity = QString::fromStdString(*legacy).toInt(&valid);
            if (valid) theme.transparency = std::clamp(100 - opacity, 4, 45);
        }
    }
}

void MainWindow::apply_fluent_tokens()
{
    auto& registry = fluent::ThemeRegistry::instance();
    auto snapshot = fluent::ThemeRegistry::defaultExtendedSnapshot();
    const auto& theme = themes_[current_theme_];
    auto colors = theme.id == QStringLiteral("light") ? snapshot.base.lightColors : snapshot.base.darkColors;
    colors.accentDefault = theme.accent;
    colors.accentSecondary = theme.accent.lighter(112);
    colors.accentTertiary = theme.accent.darker(112);
    colors.accentDisabled = theme.accent;
    colors.textPrimary = theme.text;
    colors.textSecondary = theme.text;
    colors.textTertiary = theme.text;
    colors.textAccentPrimary = theme.accent;
    colors.controlDefault = theme.surface;
    colors.controlSecondary = theme.surface.lighter(theme.id == QStringLiteral("light") ? 104 : 112);
    colors.controlTertiary = theme.surface.darker(108);
    colors.bgCanvas = theme.background;
    colors.bgLayer = theme.surface;
    colors.bgLayerAlt = theme.surface;
    colors.bgSolid = theme.surface;
    colors.strokeDefault = theme.surface;
    colors.strokeSecondary = theme.surface;
    colors.strokeStrong = theme.accent;
    colors.strokeDivider = theme.text;
    colors.strokeDivider.setAlpha(36);
    if (theme.id == QStringLiteral("light")) {
        registry.setColors(fluent::FluentElement::Light, colors);
        fluent::FluentElement::setTheme(fluent::FluentElement::Light);
    } else {
        registry.setColors(fluent::FluentElement::Dark, colors);
        fluent::FluentElement::setTheme(fluent::FluentElement::Dark);
    }
}

void MainWindow::apply_theme()
{
    const auto& theme = themes_[current_theme_];
    apply_fluent_tokens();
    QColor panel = theme.surface;
    panel.setAlpha((100 - theme.transparency) * 255 / 100);
    QColor divider = theme.text;
    divider.setAlpha(36);
    QColor hover = theme.text;
    hover.setAlpha(16);
    QColor background = theme.background;
    background.setAlpha(218);
#ifdef Q_OS_WIN
    (void)enable_acrylic(reinterpret_cast<HWND>(winId()), panel);
#endif
    setStyleSheet(QStringLiteral(R"(
        QWidget#root { background: %7; color: %1; font-family: "Segoe UI"; font-size: 14px; }
        QFrame#contentSurface { background: transparent; border: none; }
        QFrame#settingsPanel { background-color: %4; color: %1; border: none; border-right: 1px solid %5; }
        QLabel#settingsHeading { color: %1; font-size: 23px; font-weight: 600; }
        QLabel#settingsSubtitle, QLabel#sectionHint { color: %6; }
        QLabel#sectionHeading { color: %1; font-size: 17px; font-weight: 600; }
        QFrame#navigationDivider, QFrame#settingDivider { background: %5; border: none; max-width: 1px; max-height: 1px; }
        QLabel#settingTitle { color: %1; font-weight: 600; }
        QLabel#settingValue, QLabel#settingsPlaceholder { color: %6; }
        QDialog { background: %4; color: %1; border: 1px solid %5; border-radius: 10px; }
        QScrollArea { background: transparent; border: none; }
        QScrollArea QWidget { background: transparent; }
        QScrollBar:vertical { width: 6px; margin: 2px 0; background: transparent; }
        QScrollBar::handle:vertical { min-height: 28px; background: %5; border-radius: 3px; }
        QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical,
        QScrollBar::add-page:vertical, QScrollBar::sub-page:vertical { height: 0; background: transparent; }
        QPushButton#gearButton { background: %8; color: white; border: none; border-radius: 24px; padding: 0; }
        QPushButton#gearButton:hover { background: %9; }
        QPushButton#gearButton:pressed { background: %10; }
        QPushButton#gearButton:focus { outline: none; }
        QPushButton#categoryTab { background: transparent; color: %1; border: none; border-radius: 6px; text-align: left; padding: 0 12px; }
        QPushButton#categoryTab:hover { background: %11; }
        QPushButton#categoryTab:checked { background: %12; color: %1; }
        QPushButton#categoryTab:focus { outline: none; }
        QPushButton#themePreset { background: transparent; color: %1; border: 1px solid transparent; border-radius: 8px; padding: 8px; text-align: left; }
        QPushButton#themePreset:hover { background: %11; }
        QPushButton#themePreset:checked { background: %12; border: 1px solid transparent; }
        QPushButton#themePreset:focus { outline: none; }
        QPushButton#themeColorButton { background: %12; color: %1; border: none; border-radius: 6px; padding: 6px 10px; text-align: left; }
        QPushButton#themeColorButton:hover { background: %11; }
        QPushButton#themeColorButton:focus { outline: none; }
    )").arg(theme.text.name(), rgba(background), rgba(divider), rgba(panel), rgba(divider), theme.text.darker(145).name(), rgba(background), theme.accent.name(), theme.accent.lighter(112).name(), theme.accent.darker(112).name(), rgba(hover), rgba(QColor(theme.accent.red(), theme.accent.green(), theme.accent.blue(), 32))));
    const int icon_luminance = theme.accent.lightness();
    const QColor icon_color = icon_luminance > 150 ? QColor(QStringLiteral("#202020")) : QColor(Qt::white);
    QImage source_icon(QStringLiteral(":/icons/settings-gear.png"));
    if (!source_icon.isNull()) {
        source_icon = source_icon.convertToFormat(QImage::Format_ARGB32);
        for (int y = 0; y < source_icon.height(); ++y) {
            auto* pixels = reinterpret_cast<QRgb*>(source_icon.scanLine(y));
            for (int x = 0; x < source_icon.width(); ++x) {
                const int alpha = qAlpha(pixels[x]);
                pixels[x] = qRgba(icon_color.red(), icon_color.green(), icon_color.blue(), alpha);
            }
        }
        static_cast<FloatingGearButton*>(settings_button_)->set_appearance(
            QPixmap::fromImage(source_icon), theme.accent);
    } else {
        static_cast<FloatingGearButton*>(settings_button_)->set_appearance({}, theme.accent);
    }
    settings_button_->setStyleSheet(QStringLiteral("QPushButton { background: transparent; border: none; padding: 0; }"));
    settings_panel_->setStyleSheet(QStringLiteral(
        "QFrame#settingsPanel { background-color: %1; color: %2; border: none; border-right: 1px solid %3; }")
        .arg(rgba(panel), theme.text.name(), rgba(divider)));
    background_canvas_->set_theme_color(theme.background);
    update_theme_controls();
}

bool MainWindow::persist_background(const QString& path)
{
    auto result = config_store_.begin_transaction();
    if (!result) return false;
    auto transaction = std::move(*result);
    if (!transaction.set("ui.background.image", path.toUtf8().toStdString())) return false;
    return static_cast<bool>(transaction.commit());
}

void MainWindow::choose_background_image()
{
    const QString source = QFileDialog::getOpenFileName(
        this, QStringLiteral("选择背景图片"),
        QStandardPaths::writableLocation(QStandardPaths::PicturesLocation),
        QStringLiteral("图片文件 (*.png *.jpg *.jpeg *.bmp *.webp *.gif *.tif *.tiff)"));
    if (source.isEmpty()) return;

    const auto decoded = cfs::media::decode_image(source);
    if (!decoded) {
        background_status_->setText(decoded.error());
        return;
    }
    const auto png = cfs::media::encode_png(*decoded);
    if (!png) {
        background_status_->setText(png.error());
        return;
    }

    const QString directory = QDir(QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation))
        .filePath(QStringLiteral("background"));
    if (!QDir().mkpath(directory)) {
        background_status_->setText(QStringLiteral("无法创建背景图片目录。"));
        return;
    }
    const QString destination = QDir(directory).filePath(QStringLiteral("user0.png"));
    QSaveFile output(destination);
    if (!output.open(QIODevice::WriteOnly) || output.write(*png) != png->size() || !output.commit()) {
        output.cancelWriting();
        background_status_->setText(QStringLiteral("背景图片保存失败。"));
        return;
    }
    if (!persist_background(destination)) {
        background_status_->setText(QStringLiteral("图片已保存，但设置写入失败。"));
        return;
    }

    background_canvas_->set_image(*decoded);
    background_status_->setText(QFileInfo(source).fileName() + QStringLiteral(" · 已转换为 PNG"));
}

void MainWindow::clear_background_image()
{
    if (!persist_background(QString())) {
        background_status_->setText(QStringLiteral("背景设置写入失败。"));
        return;
    }
    background_canvas_->set_image(QImage());
    background_status_->setText(QStringLiteral("使用当前主题色生成的棋盘格"));
}

void MainWindow::persist_theme(const QString& key, const QString& value)
{
    auto transaction_result = config_store_.begin_transaction();
    if (!transaction_result) return;
    auto transaction = std::move(*transaction_result);
    if (transaction.set(key.toStdString(), value.toStdString())) (void)transaction.commit();
}

void MainWindow::select_theme(std::size_t index)
{
    if (index >= themes_.size()) return;
    current_theme_ = index;
    persist_theme(QStringLiteral("ui.theme.active"), themes_[index].id);
    update_theme_controls();
    apply_theme();
}

void MainWindow::choose_theme_color(std::size_t color_index, QWidget* anchor)
{
    if (color_index >= 4) return;
    auto& theme = themes_[current_theme_];
    std::array<QColor*, 4> colors{&theme.background, &theme.surface, &theme.accent, &theme.text};
    constexpr std::array names{"窗口背景", "菜单表面", "强调色", "文字颜色"};
    constexpr std::array keys{"background", "surface", "accent", "text"};

    auto* dialog = new QDialog(settings_panel_, Qt::Popup | Qt::FramelessWindowHint);
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialog->setMinimumWidth(300);
    auto* layout = new QVBoxLayout(dialog);
    layout->setContentsMargins(12, 12, 12, 12);
    layout->setSpacing(8);
    auto* label = new QLabel(QString::fromUtf8(names[color_index]), dialog);
    label->setObjectName(QStringLiteral("sectionHeading"));
    layout->addWidget(label);
    auto* picker = new fluent::basicinput::ColorPicker(dialog);
    picker->setAlphaEnabled(false);
    picker->setColor(*colors[color_index]);
    layout->addWidget(picker);
    connect(picker, &fluent::basicinput::ColorPicker::colorChanged, this,
        [this, color_index, keys](const QColor& color) {
            auto& active_theme = themes_[current_theme_];
            std::array<QColor*, 4> active_colors{&active_theme.background, &active_theme.surface, &active_theme.accent, &active_theme.text};
            *active_colors[color_index] = color;
            persist_theme(QStringLiteral("ui.theme.%1.%2").arg(active_theme.id, QString::fromUtf8(keys[color_index])), color.name(QColor::HexRgb));
            apply_theme();
        });
    const QPoint anchor_bottom = anchor->mapToGlobal(QPoint(0, anchor->height()));
    dialog->move(anchor_bottom.x() - dialog->sizeHint().width() + anchor->width(), anchor_bottom.y() + 4);
    dialog->show();
}

void MainWindow::update_theme_controls()
{
    for (std::size_t i = 0; i < preset_buttons_.size(); ++i) {
        if (preset_buttons_[i] != nullptr) {
            const auto& theme = themes_[i];
            preset_buttons_[i]->setText(theme.name);
            preset_buttons_[i]->setIcon(palette_icon(theme.background, theme.surface, theme.accent, theme.text));
            const QSignalBlocker blocker(preset_buttons_[i]);
            preset_buttons_[i]->setChecked(i == current_theme_);
        }
    }
    const auto& theme = themes_[current_theme_];
    if (opacity_slider_ != nullptr) {
        const QSignalBlocker blocker(opacity_slider_);
        opacity_slider_->setValue(theme.transparency);
        opacity_value_->setText(QStringLiteral("%1%").arg(theme.transparency));
    }
    std::array<QColor, 4> colors{theme.background, theme.surface, theme.accent, theme.text};
    for (std::size_t i = 0; i < color_buttons_.size(); ++i) {
        if (color_buttons_[i] == nullptr) continue;
        color_buttons_[i]->setText(colors[i].name(QColor::HexRgb).toUpper());
        color_buttons_[i]->setIcon(palette_icon(colors[i], colors[i], theme.accent, theme.text));
        color_buttons_[i]->setIconSize(QSize(20, 14));
    }
}

void MainWindow::set_settings_visible(bool visible)
{
    settings_panel_->setVisible(visible);
    if (visible) settings_panel_->raise();
    settings_button_->raise();
}

void MainWindow::update_overlay_geometry()
{
    if (centralWidget() == nullptr || settings_panel_ == nullptr || settings_button_ == nullptr) return;
    const QSize area = centralWidget()->size();
    const int panel_width = qBound(380, area.width() * 43 / 100, 500);
    background_canvas_->setGeometry(centralWidget()->rect());
    background_canvas_->lower();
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
