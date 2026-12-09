#include "appearance_settings_page.hpp"

#include "background_canvas.hpp"
#include "floating_gear_button.hpp"
#include "main_window.hpp"
#include "../media/image_file.hpp"
#include "../settings/preferences_service.hpp"

#include <FluentQt/BasicInput.h>
#include <FluentQt/Foundation.h>

#include <QColorDialog>
#include <QDialog>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFrame>
#include <QScreen>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QImage>
#include <QLabel>
#include <QPainter>
#include <QPixmap>
#include <QPushButton>
#include <QSaveFile>
#include <QSignalBlocker>
#include <QStandardPaths>
#include <QVBoxLayout>
#include <QTimer>
#include <QUuid>

#include <algorithm>
#include <array>
#include <optional>
#include <string>
#include <utility>

namespace local_team::ui {
namespace {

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



} // namespace

AppearanceSettingsPage::AppearanceSettingsPage(settings::PreferencesService& preferences,
    BackgroundCanvas& background_canvas, FloatingGearButton& settings_button,
    QWidget& root, QFrame& settings_panel,
    std::function<void(const QColor&, const QColor&, const QColor&, const QColor&, const QColor&, const QColor&)> theme_changed, QObject* parent)
    : QObject(parent), preferences_(preferences), background_canvas_(background_canvas),
      settings_button_(settings_button), root_(root), settings_panel_(settings_panel),
      theme_changed_(std::move(theme_changed)),
      themes_{{
          {QStringLiteral("light"), QStringLiteral("云白"), QColor(QStringLiteral("#F3F2F1")), QColor(QStringLiteral("#FFFFFF")), QColor(QStringLiteral("#0F6CBD")), QColor(QStringLiteral("#242424")), QColor(QStringLiteral("#424242")), QColor(QStringLiteral("#D1D1D1")), QColor(QStringLiteral("#F0F0F0")), QColor(QStringLiteral("#EBF3FC")), 8},
          {QStringLiteral("dark"), QStringLiteral("石墨"), QColor(QStringLiteral("#1F1F1F")), QColor(QStringLiteral("#292929")), QColor(QStringLiteral("#479EF5")), QColor(QStringLiteral("#FFFFFF")), QColor(QStringLiteral("#D6D6D6")), QColor(QStringLiteral("#484848")), QColor(QStringLiteral("#333333")), QColor(QStringLiteral("#1F3A4D")), 8},
          {QStringLiteral("midnight"), QStringLiteral("午夜蓝"), QColor(QStringLiteral("#111827")), QColor(QStringLiteral("#19263A")), QColor(QStringLiteral("#79C8FF")), QColor(QStringLiteral("#F2F5FA")), QColor(QStringLiteral("#C0CAD8")), QColor(QStringLiteral("#39485F")), QColor(QStringLiteral("#22334B")), QColor(QStringLiteral("#284663")), 8},
          {QStringLiteral("forest"), QStringLiteral("森林绿"), QColor(QStringLiteral("#142019")), QColor(QStringLiteral("#203127")), QColor(QStringLiteral("#68D391")), QColor(QStringLiteral("#E8F3EB")), QColor(QStringLiteral("#C0D0C5")), QColor(QStringLiteral("#405448")), QColor(QStringLiteral("#2A3D31")), QColor(QStringLiteral("#31513A")), 8},
          {QStringLiteral("violet"), QStringLiteral("暮紫"), QColor(QStringLiteral("#211B2B")), QColor(QStringLiteral("#2B2338")), QColor(QStringLiteral("#C6A0F6")), QColor(QStringLiteral("#F8F5FC")), QColor(QStringLiteral("#D3CADD")), QColor(QStringLiteral("#50435F")), QColor(QStringLiteral("#382B49")), QColor(QStringLiteral("#49315F")), 8},
          {QStringLiteral("rose"), QStringLiteral("玫瑰"), QColor(QStringLiteral("#241B1E")), QColor(QStringLiteral("#302427")), QColor(QStringLiteral("#F28B9A")), QColor(QStringLiteral("#FFF7F8")), QColor(QStringLiteral("#DCC9CD")), QColor(QStringLiteral("#584449")), QColor(QStringLiteral("#3B2A30")), QColor(QStringLiteral("#57313D")), 8},
          {QStringLiteral("ocean"), QStringLiteral("海岸青"), QColor(QStringLiteral("#172326")), QColor(QStringLiteral("#203034")), QColor(QStringLiteral("#5DD6C0")), QColor(QStringLiteral("#F1FAF8")), QColor(QStringLiteral("#C2D8D4")), QColor(QStringLiteral("#3A5150")), QColor(QStringLiteral("#293B3D")), QColor(QStringLiteral("#294B49")), 8},
          {QStringLiteral("custom"), QStringLiteral("自定义"), QColor(QStringLiteral("#F3F2F1")), QColor(QStringLiteral("#FFFFFF")), QColor(QStringLiteral("#0F6CBD")), QColor(QStringLiteral("#242424")), QColor(QStringLiteral("#424242")), QColor(QStringLiteral("#D1D1D1")), QColor(QStringLiteral("#F0F0F0")), QColor(QStringLiteral("#EBF3FC")), 8}
      }}
{
    theme_apply_timer_.setSingleShot(true);
    theme_apply_timer_.setInterval(16);
    connect(&theme_apply_timer_, &QTimer::timeout, this, &AppearanceSettingsPage::apply_theme);
    preference_save_timer_.setSingleShot(true);
    preference_save_timer_.setInterval(250);
    connect(&preference_save_timer_, &QTimer::timeout,
        this, &AppearanceSettingsPage::save_pending_color_preference);
    load_theme_preferences();
}

QWidget* AppearanceSettingsPage::create_theme_page(QWidget* parent)
{
    auto* page = new QWidget(parent);
    auto* layout = new QVBoxLayout(page);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);

    auto* section_heading = new QLabel(QStringLiteral("外观"), page);
    section_heading->setObjectName(QStringLiteral("sectionHeading"));
    layout->addWidget(section_heading);
    auto* image_actions = new QWidget(page);
    auto* image_actions_layout = new QHBoxLayout(image_actions);
    image_actions_layout->setContentsMargins(0, 10, 0, 2);
    image_actions_layout->setSpacing(8);
    choose_image_button_ = new QPushButton(QStringLiteral("导入背景…"), image_actions);
    choose_image_button_->setObjectName(QStringLiteral("themeColorButton"));
    clear_image_button_ = new QPushButton(QStringLiteral("移除背景图"), image_actions);
    clear_image_button_->setObjectName(QStringLiteral("themeColorButton"));
    image_actions_layout->addWidget(choose_image_button_);
    image_actions_layout->addWidget(clear_image_button_);
    image_actions_layout->addStretch();
    layout->addWidget(image_actions);
    background_status_ = new QLabel(page);
    background_status_->setObjectName(QStringLiteral("settingValue"));
    background_status_->setWordWrap(true);
    layout->addWidget(background_status_);
    connect(choose_image_button_, &QPushButton::clicked, this, &AppearanceSettingsPage::choose_background_image);
    connect(clear_image_button_, &QPushButton::clicked, this, &AppearanceSettingsPage::clear_background_image);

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
        button->setFocusPolicy(Qt::StrongFocus);
        button->setAccessibleName(theme.name);
        preset_buttons_[index] = button;
        grid->addWidget(button, static_cast<int>(index / 2), static_cast<int>(index % 2));
        connect(button, &QPushButton::clicked, this, [this, index, button] {
            select_theme(index);
            button->clearFocus();
        });
    }
    layout->addLayout(grid);

    auto* opacity_control = new QWidget(page);
    auto* opacity_layout = new QHBoxLayout(opacity_control);
    opacity_layout->setContentsMargins(0, 0, 0, 0);
    opacity_layout->setSpacing(10);
    opacity_slider_ = new fluent::basicinput::Slider(Qt::Horizontal, opacity_control);
    opacity_slider_->setRange(4, 20);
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

    custom_colors_section_ = new QWidget(page);
    auto* custom_colors_layout = new QVBoxLayout(custom_colors_section_);
    custom_colors_layout->setContentsMargins(0, 12, 0, 0);
    custom_colors_layout->setSpacing(0);
    auto* color_grid = new QGridLayout;
    color_grid->setContentsMargins(0, 0, 0, 4);
    color_grid->setHorizontalSpacing(10);
    color_grid->setVerticalSpacing(8);
    for (std::size_t index = 0; index < color_buttons_.size(); ++index) {
        auto* button = new QPushButton(page);
        button->setObjectName(QStringLiteral("themeColorButton"));
        button->setMinimumHeight(54);
        button->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        button->setIconSize(QSize(20, 20));
        color_buttons_[index] = button;
        color_grid->addWidget(button, static_cast<int>(index / 2), static_cast<int>(index % 2));
        connect(button, &QPushButton::clicked, this, [this, index, button] {
            choose_theme_color(index, button);
        });
    }
    custom_colors_layout->addLayout(color_grid);
    layout->addWidget(custom_colors_section_);
    layout->addStretch();
    const auto saved_background = preferences_.get("ui.background.image");
    if (saved_background && *saved_background && !(**saved_background).empty()) {
        const QString path = QString::fromUtf8((**saved_background).c_str());
        const auto image = local_team::media::decode_image(path);
        if (image) {
            background_canvas_.set_image(*image);
            background_status_->setText(QFileInfo(path).fileName());
        } else {
            background_status_->setText(QStringLiteral("背景图片不可用；使用主题渐变背景。"));
        }
    } else {
        background_status_->setText(QStringLiteral("使用当前主题渐变背景"));
    }
    update_theme_controls();
    apply_theme();
    return page;
}

void AppearanceSettingsPage::add_theme_row(QVBoxLayout* layout, const QString& title, QWidget* control, QWidget* parent)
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

void AppearanceSettingsPage::load_theme_preferences()
{
    const auto read_value = [this](const QString& key) -> std::optional<std::string> {
        const auto result = preferences_.get(key.toStdString());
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
        load_color(QStringLiteral("secondary_text"), theme.secondary_text);
        load_color(QStringLiteral("divider"), theme.divider);
        load_color(QStringLiteral("hover"), theme.hover);
        load_color(QStringLiteral("selected"), theme.selected);
        if (const auto value = read_value(prefix + QStringLiteral("transparency")); value) {
            bool valid = false;
            const int transparency = QString::fromStdString(*value).toInt(&valid);
            if (valid) theme.transparency = std::clamp(transparency, 4, 20);
        } else if (const auto legacy = read_value(prefix + QStringLiteral("opacity")); legacy) {
            bool valid = false;
            const int opacity = QString::fromStdString(*legacy).toInt(&valid);
            if (valid) theme.transparency = std::clamp(100 - opacity, 4, 20);
        }
    }
}

void AppearanceSettingsPage::apply_fluent_tokens()
{
    const auto& theme = themes_[current_theme_];
    root_.setProperty("fluentThemeOverride", theme.background.lightness() >= 128
        ? fluent::FluentElement::Light : fluent::FluentElement::Dark);
    root_.update();
}
void AppearanceSettingsPage::apply_theme()
{
    const auto& theme = themes_[current_theme_];
    apply_fluent_tokens();
    QColor panel = theme.surface;
    panel.setAlpha((100 - theme.transparency) * 255 / 100);
    const QColor divider = theme.divider;
    const QColor hover = theme.hover;
    const QColor background = theme.background;
    root_.setProperty("themeSurfaceColor", theme.surface.name());
    root_.setProperty("themeTextColor", theme.text.name());
    root_.setProperty("themeAccentColor", theme.accent.name());
    root_.setProperty("themeDividerColor", theme.divider.name());
    root_.setProperty("themeHoverColor", theme.hover.name());
    root_.setStyleSheet(QStringLiteral(R"(
        QWidget#root { background: %7; color: %1; font-family: "Segoe UI"; font-size: 16px; }
        QFrame#contentSurface { background: transparent; border: none; }
        QFrame#settingsPanel { background-color: %4; color: %1; border: none; border-right: 1px solid %5; }
        QLabel#settingsHeading { color: %1; font-size: 25px; font-weight: 600; }
        QLabel#settingsSubtitle, QLabel#sectionHint { color: %6; font-size: 14px; }
        QLabel#sectionHeading { color: %1; font-size: 20px; font-weight: 600; }
        QFrame#navigationDivider, QFrame#settingDivider { background: %5; border: none; max-width: 1px; max-height: 1px; }
        QLabel#settingTitle { color: %1; font-weight: 600; }
        QLabel#settingValue, QLabel#settingsPlaceholder { color: %6; }
        QDialog { background: %4; color: %1; border: 1px solid %5; border-radius: 10px; }
        QScrollArea { background: transparent; border: none; }
        QScrollArea QWidget { background: transparent; }
        QScrollBar:vertical { width: 8px; margin: 2px 0; background: transparent; }
        QScrollBar::handle:vertical { min-height: 28px; background: %5; border-radius: 3px; }
        QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical,
        QScrollBar::add-page:vertical, QScrollBar::sub-page:vertical { height: 0; background: transparent; }
        QPushButton#gearButton { background: %8; color: white; border: none; border-radius: 24px; padding: 0; }
        QPushButton#gearButton:hover { background: %9; }
        QPushButton#gearButton:pressed { background: %10; }
        QPushButton#gearButton:focus { outline: none; }
        QPushButton#categoryTab { background: transparent; color: %1; border: 1px solid transparent; border-radius: 6px; text-align: left; padding: 0 6px; font-size: 15px; }
        QPushButton#categoryTab:hover { background: %11; }
        QPushButton#categoryTab:checked { background: %12; color: %1; }
        QPushButton#categoryTab:focus { border: 2px solid %8; }
        QPushButton#themePreset { background: transparent; color: %1; border: 1px solid transparent; border-radius: 8px; padding: 8px; text-align: left; font-size: 15px; }
        QPushButton#themePreset:hover { background: %11; }
        QPushButton#themePreset:checked { background: %12; border: 1px solid %5; }
        QPushButton#themeColorButton { background: %4; color: %1; border: 1px solid %5; border-radius: 8px; padding: 8px 10px; text-align: left; font-size: 14px; }
        QPushButton#themeColorButton:hover { background: %11; }
        QPushButton#themeColorButton:focus { border: 2px solid %8; }
    )").arg(theme.text.name(), rgba(background), rgba(divider), rgba(panel), rgba(divider), theme.secondary_text.name(), rgba(background), theme.accent.name(), theme.accent.lighter(112).name(), theme.accent.darker(112).name(), rgba(hover), rgba(theme.selected)));
    settings_button_.set_accent(theme.accent);
    settings_button_.setStyleSheet(QStringLiteral("QPushButton { background: transparent; border: none; padding: 0; }"));
    const QString button_style = QStringLiteral(R"(
        QPushButton { background-color: %5; color: %1; border: 1px solid %4;
            border-radius: 6px; padding: 6px 10px; text-align: left; }
        QPushButton:hover { background-color: %2; }
        QPushButton:checked { background-color: %3; border-color: %4; }
        QPushButton:focus { border: 2px solid %6; }
    )").arg(theme.text.name(), rgba(hover), rgba(theme.selected), rgba(divider),
        rgba(theme.surface), theme.accent.name());
    choose_image_button_->setStyleSheet(button_style);
    clear_image_button_->setStyleSheet(button_style);
    for (auto* button : preset_buttons_) if (button != nullptr) button->setStyleSheet(button_style);
    for (auto* button : color_buttons_) if (button != nullptr) button->setStyleSheet(button_style);
    settings_panel_.setStyleSheet(QStringLiteral(
        "QFrame#settingsPanel { background-color: %1; color: %2; border: none; border-right: 1px solid %3; }")
        .arg(rgba(panel), theme.text.name(), rgba(divider)));
    if (applied_background_ != theme.background || applied_accent_ != theme.accent) {
        background_canvas_.set_theme_color(theme.background, theme.accent);
        applied_background_ = theme.background;
        applied_accent_ = theme.accent;
    }
    const QColor caption_text = theme.accent.lightness() > 155
        ? QColor(QStringLiteral("#202020")) : QColor(Qt::white);
    static_cast<MainWindow*>(root_.window())->set_window_controls_theme(theme.accent, caption_text);
    update_theme_controls();
    if (theme_changed_) theme_changed_(theme.text, theme.accent, theme.hover, theme.selected, theme.divider, theme.secondary_text);
}

bool AppearanceSettingsPage::persist_background(const QString& path)
{
    return static_cast<bool>(preferences_.set("ui.background.image", path.toUtf8().toStdString()));
}

void AppearanceSettingsPage::choose_background_image()
{
    const QString source = QFileDialog::getOpenFileName(
        &settings_panel_, QStringLiteral("选择背景图片"),
        QStandardPaths::writableLocation(QStandardPaths::PicturesLocation),
        QStringLiteral("图片文件 (*.png *.jpg *.jpeg *.bmp *.webp *.gif *.tif *.tiff)"));
    if (source.isEmpty()) return;

    const auto decoded = local_team::media::decode_image(source);
    if (!decoded) {
        background_status_->setText(decoded.error());
        return;
    }
    const auto png = local_team::media::encode_png(*decoded);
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
    const QString destination = QDir(directory).filePath(
        QStringLiteral("background-%1.png").arg(QUuid::createUuid().toString(QUuid::WithoutBraces)));
    QSaveFile output(destination);
    if (!output.open(QIODevice::WriteOnly) || output.write(*png) != png->size() || !output.commit()) {
        output.cancelWriting();
        background_status_->setText(QStringLiteral("背景图片保存失败。"));
        return;
    }
    if (!persist_background(destination)) {
        QFile::remove(destination);
        background_status_->setText(QStringLiteral("图片已保存，但设置写入失败。"));
        return;
    }

    background_canvas_.set_image(*decoded);
    background_status_->setText(QFileInfo(source).fileName() + QStringLiteral(" · 已转换为 PNG"));
}

void AppearanceSettingsPage::clear_background_image()
{
    if (!persist_background(QString())) {
        background_status_->setText(QStringLiteral("背景设置写入失败。"));
        return;
    }
    background_canvas_.set_image(QImage());
    background_status_->setText(QStringLiteral("使用当前主题渐变背景"));
}

void AppearanceSettingsPage::persist_theme(const QString& key, const QString& value)
{
    (void)preferences_.set(key.toStdString(), value.toStdString());
}

void AppearanceSettingsPage::select_theme(std::size_t index)
{
    if (index >= themes_.size()) return;
    current_theme_ = index;
    persist_theme(QStringLiteral("ui.theme.active"), themes_[index].id);
    update_theme_controls();
    apply_theme();
}

void AppearanceSettingsPage::choose_theme_color(std::size_t color_index, QWidget* anchor)
{
    if (color_index >= color_buttons_.size()) return;
    auto& theme = themes_[current_theme_];
    std::array<QColor*, 8> colors{
        &theme.background, &theme.surface, &theme.accent, &theme.text,
        &theme.secondary_text, &theme.divider, &theme.hover, &theme.selected};
    const std::array<QString, 8> names{
        QStringLiteral("窗口背景"), QStringLiteral("菜单表面"),
        QStringLiteral("强调色"), QStringLiteral("主要文字"),
        QStringLiteral("次要文字"), QStringLiteral("分隔线"),
        QStringLiteral("悬停背景"), QStringLiteral("选中背景")};
    constexpr std::array keys{"background", "surface", "accent", "text",
        "secondary_text", "divider", "hover", "selected"};

    auto* dialog = new QDialog(&settings_panel_, Qt::Popup | Qt::FramelessWindowHint);
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    connect(dialog, &QObject::destroyed, this,
        [this] { save_pending_color_preference(); });
    dialog->setMinimumWidth(320);
    auto* layout = new QVBoxLayout(dialog);
    layout->setContentsMargins(16, 16, 16, 16);
    layout->setSpacing(10);
    auto* label = new QLabel(names[color_index], dialog);
    label->setObjectName(QStringLiteral("sectionHeading"));
    layout->addWidget(label);
    auto* picker = new fluent::basicinput::ColorPicker(dialog);
    picker->setAlphaEnabled(false);
    picker->setColor(*colors[color_index]);
    layout->addWidget(picker);
    connect(picker, &fluent::basicinput::ColorPicker::colorChanged, this,
        [this, color_index, keys](const QColor& color) {
            auto& active_theme = themes_[current_theme_];
            std::array<QColor*, 8> active_colors{
                &active_theme.background, &active_theme.surface, &active_theme.accent, &active_theme.text,
                &active_theme.secondary_text, &active_theme.divider, &active_theme.hover, &active_theme.selected};
            *active_colors[color_index] = color;
            pending_color_key_ = QStringLiteral("ui.theme.%1.%2")
                .arg(active_theme.id, QString::fromUtf8(keys[color_index]));
            pending_color_value_ = color.name(QColor::HexRgb);
            if (!theme_apply_timer_.isActive()) theme_apply_timer_.start();
            preference_save_timer_.start();
        });
    dialog->adjustSize();
    const QSize popup_size = dialog->sizeHint().expandedTo(dialog->minimumSize());
    const QPoint anchor_top = anchor->mapToGlobal(QPoint(0, 0));
    const QPoint anchor_bottom = anchor->mapToGlobal(QPoint(0, anchor->height()));
    const QScreen* screen = anchor->screen();
    const QRect available = screen != nullptr ? screen->availableGeometry() : root_.window()->geometry();
    int popup_x = anchor_bottom.x() - popup_size.width() + anchor->width();
    int popup_y = anchor_bottom.y() + 6;
    if (popup_y + popup_size.height() > available.bottom() - 8) {
        popup_y = anchor_top.y() - popup_size.height() - 6;
    }
    popup_x = std::clamp(popup_x, available.left() + 8,
        (std::max)(available.left() + 8, available.right() - popup_size.width() - 8));
    popup_y = std::clamp(popup_y, available.top() + 8,
        (std::max)(available.top() + 8, available.bottom() - popup_size.height() - 8));
    dialog->move(popup_x, popup_y);
    dialog->show();
}

void AppearanceSettingsPage::save_pending_color_preference()
{
    preference_save_timer_.stop();
    if (pending_color_key_.isEmpty()) return;
    persist_theme(pending_color_key_, pending_color_value_);
    pending_color_key_.clear();
    pending_color_value_.clear();
}

void AppearanceSettingsPage::update_theme_controls()
{
    for (std::size_t i = 0; i < preset_buttons_.size(); ++i) {
        if (preset_buttons_[i] != nullptr) {
            const auto& theme = themes_[i];
            preset_buttons_[i]->setText(theme.name);
            if (i == themes_.size() - 1) {
                preset_buttons_[i]->setIcon(palette_icon(theme.background, theme.surface, theme.accent, theme.text));
            }
            const QSignalBlocker blocker(preset_buttons_[i]);
            preset_buttons_[i]->setChecked(i == current_theme_);
        }
    }
    const auto& theme = themes_[current_theme_];
    if (custom_colors_section_ != nullptr) {
        custom_colors_section_->setVisible(current_theme_ == themes_.size() - 1);
    }
    if (opacity_slider_ != nullptr) {
        const QSignalBlocker blocker(opacity_slider_);
        opacity_slider_->setValue(theme.transparency);
        opacity_value_->setText(QStringLiteral("%1%").arg(theme.transparency));
    }
    const std::array<QColor, 8> colors{
        theme.background, theme.surface, theme.accent, theme.text,
        theme.secondary_text, theme.divider, theme.hover, theme.selected};
    const std::array<QString, 8> names{
        QStringLiteral("窗口背景"), QStringLiteral("菜单表面"),
        QStringLiteral("强调色"), QStringLiteral("主要文字"),
        QStringLiteral("次要文字"), QStringLiteral("分隔线"),
        QStringLiteral("悬停背景"), QStringLiteral("选中背景")};
    for (std::size_t i = 0; i < color_buttons_.size(); ++i) {
        auto* button = color_buttons_[i];
        if (button == nullptr) continue;
        QPixmap swatch(20, 20);
        swatch.fill(Qt::transparent);
        QPainter painter(&swatch);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setPen(theme.divider);
        painter.setBrush(colors[i]);
        painter.drawRoundedRect(QRectF(1, 1, 18, 18), 4, 4);
        button->setText(names[i] + QStringLiteral("  ") + colors[i].name(QColor::HexRgb).toUpper());
        button->setIcon(QIcon(swatch));
        button->setAccessibleName(names[i] + QStringLiteral("，") + colors[i].name(QColor::HexRgb).toUpper());
        button->setToolTip(QStringLiteral("调整%1色值").arg(names[i]));
    }

}


} // namespace local_team::ui
