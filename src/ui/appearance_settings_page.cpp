#include "appearance_settings_page.hpp"

#include "background_canvas.hpp"
#include "floating_gear_button.hpp"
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
#include <QUuid>

#include <algorithm>
#include <array>
#include <cmath>
#include <optional>
#include <string>
#include <utility>

#ifdef Q_OS_WIN
#include <windows.h>
#endif

namespace local_team::ui {
namespace {

[[nodiscard]] QString rgba(const QColor& color)
{
    return QStringLiteral("rgba(%1, %2, %3, %4)")
        .arg(color.red()).arg(color.green()).arg(color.blue()).arg(color.alpha());
}

[[nodiscard]] double linear_channel(int channel)
{
    const double value = static_cast<double>(channel) / 255.0;
    return value <= 0.04045 ? value / 12.92 : std::pow((value + 0.055) / 1.055, 2.4);
}

[[nodiscard]] double contrast_ratio(const QColor& first, const QColor& second)
{
    const auto luminance = [](const QColor& color) {
        return 0.2126 * linear_channel(color.red()) +
            0.7152 * linear_channel(color.green()) +
            0.0722 * linear_channel(color.blue());
    };
    const double first_luminance = luminance(first);
    const double second_luminance = luminance(second);
    return ((std::max)(first_luminance, second_luminance) + 0.05) /
        ((std::min)(first_luminance, second_luminance) + 0.05);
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

AppearanceSettingsPage::AppearanceSettingsPage(settings::PreferencesService& preferences,
    BackgroundCanvas& background_canvas, FloatingGearButton& settings_button,
    QWidget& root, QFrame& settings_panel,
    std::function<void(const QColor&, const QColor&, const QColor&, const QColor&, const QColor&, const QColor&)> theme_changed, QObject* parent)
    : QObject(parent), preferences_(preferences), background_canvas_(background_canvas),
      settings_button_(settings_button), root_(root), settings_panel_(settings_panel),
      theme_changed_(std::move(theme_changed)),
      themes_{{
          {QStringLiteral("light"), QStringLiteral("浅色"), QStringLiteral("明亮清爽，使用 Fluent 中性色与品牌蓝。"), QColor(QStringLiteral("#F5F5F5")), QColor(QStringLiteral("#FFFFFF")), QColor(QStringLiteral("#0F6CBD")), QColor(QStringLiteral("#242424")), QColor(QStringLiteral("#424242")), QColor(QStringLiteral("#D1D1D1")), QColor(QStringLiteral("#F0F0F0")), QColor(QStringLiteral("#EBF3FC")), 14},
          {QStringLiteral("dark"), QStringLiteral("深色"), QStringLiteral("柔和耐看，采用深色中性层级。"), QColor(QStringLiteral("#1F1F1F")), QColor(QStringLiteral("#292929")), QColor(QStringLiteral("#479EF5")), QColor(QStringLiteral("#FFFFFF")), QColor(QStringLiteral("#D6D6D6")), QColor(QStringLiteral("#484848")), QColor(QStringLiteral("#333333")), QColor(QStringLiteral("#1F3A4D")), 14},
          {QStringLiteral("midnight"), QStringLiteral("午夜蓝"), QStringLiteral("低亮度蓝灰层级，适合暗光环境。"), QColor(QStringLiteral("#111827")), QColor(QStringLiteral("#19263A")), QColor(QStringLiteral("#79C8FF")), QColor(QStringLiteral("#F2F5FA")), QColor(QStringLiteral("#C0CAD8")), QColor(QStringLiteral("#39485F")), QColor(QStringLiteral("#22334B")), QColor(QStringLiteral("#284663")), 14},
          {QStringLiteral("forest"), QStringLiteral("森林绿"), QStringLiteral("低饱和绿灰层级，强调色用于交互。"), QColor(QStringLiteral("#142019")), QColor(QStringLiteral("#203127")), QColor(QStringLiteral("#68D391")), QColor(QStringLiteral("#E8F3EB")), QColor(QStringLiteral("#C0D0C5")), QColor(QStringLiteral("#405448")), QColor(QStringLiteral("#2A3D31")), QColor(QStringLiteral("#31513A")), 14}
      }}
{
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
    auto* section_hint = new QLabel(QStringLiteral("选择预设，再分别调整背景、文字、边框与交互状态颜色。"), page);
    section_hint->setObjectName(QStringLiteral("sectionHint"));
    section_hint->setWordWrap(true);
    layout->addWidget(section_hint);

    auto* image_actions = new QWidget(page);
    auto* image_actions_layout = new QHBoxLayout(image_actions);
    image_actions_layout->setContentsMargins(0, 10, 0, 2);
    image_actions_layout->setSpacing(8);
    choose_image_button_ = new QPushButton(QStringLiteral("选择图片…"), image_actions);
    choose_image_button_->setObjectName(QStringLiteral("themeColorButton"));
    clear_image_button_ = new QPushButton(QStringLiteral("使用棋盘格"), image_actions);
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

    auto* colors_heading = new QLabel(QStringLiteral("颜色选项"), page);
    colors_heading->setObjectName(QStringLiteral("sectionHeading"));
    layout->addWidget(colors_heading);
    auto* colors_hint = new QLabel(QStringLiteral("八个语义颜色分别控制界面层级和交互状态。"), page);
    colors_hint->setObjectName(QStringLiteral("sectionHint"));
    colors_hint->setWordWrap(true);
    layout->addWidget(colors_hint);

    const std::array<QString, 8> color_names{
        QStringLiteral("窗口背景"), QStringLiteral("菜单表面"),
        QStringLiteral("强调色"), QStringLiteral("主要文字"),
        QStringLiteral("次要文字"), QStringLiteral("分隔线"),
        QStringLiteral("悬停背景"), QStringLiteral("选中背景")};
    auto* color_grid = new QGridLayout;
    color_grid->setContentsMargins(0, 10, 0, 4);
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
    layout->addLayout(color_grid);
    contrast_status_ = new QLabel(page);
    contrast_status_->setObjectName(QStringLiteral("contrastStatus"));
    contrast_status_->setWordWrap(true);
    contrast_status_->setAccessibleName(QStringLiteral("文字对比度提示"));
    layout->addWidget(contrast_status_);
    layout->addStretch();
    const auto saved_background = preferences_.get("ui.background.image");
    if (saved_background && *saved_background) {
        const QString path = QString::fromUtf8((**saved_background).c_str());
        const auto image = local_team::media::decode_image(path);
        if (image) {
            background_canvas_.set_image(*image);
            background_status_->setText(QFileInfo(path).fileName());
        } else {
            background_status_->setText(QStringLiteral("背景图片不可用；使用主题棋盘格。"));
        }
    } else {
        background_status_->setText(QStringLiteral("使用当前主题色生成的棋盘格"));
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
    root_.setProperty("fluentThemeOverride", theme.id == QStringLiteral("light")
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
    QColor background = theme.background;
    background.setAlpha(218);
#ifdef Q_OS_WIN
    (void)enable_acrylic(reinterpret_cast<HWND>(root_.window()->winId()), panel);
#endif
    root_.setStyleSheet(QStringLiteral(R"(
        QWidget#root { background: %7; color: %1; font-family: "Segoe UI"; font-size: 15px; }
        QFrame#contentSurface { background: transparent; border: none; }
        QFrame#settingsPanel { background-color: %4; color: %1; border: none; border-right: 1px solid %5; }
        QLabel#settingsHeading { color: %1; font-size: 23px; font-weight: 600; }
        QLabel#settingsSubtitle, QLabel#sectionHint { color: %6; }
        QLabel#sectionHeading { color: %1; font-size: 18px; font-weight: 600; }
        QLabel#contrastStatus { color: %6; font-size: 13px; }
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
        QPushButton#categoryTab { background: transparent; color: %1; border: 1px solid transparent; border-radius: 6px; text-align: left; padding: 0 12px; }
        QPushButton#categoryTab:hover { background: %11; }
        QPushButton#categoryTab:checked { background: %12; color: %1; }
        QPushButton#categoryTab:focus { border: 2px solid %8; }
        QPushButton#themePreset { background: transparent; color: %1; border: 1px solid transparent; border-radius: 8px; padding: 8px; text-align: left; }
        QPushButton#themePreset:hover { background: %11; }
        QPushButton#themePreset:checked { background: %12; border: 1px solid %5; }
        QPushButton#themePreset:focus { border: 2px solid %8; }
        QPushButton#themeColorButton { background: %4; color: %1; border: 1px solid %5; border-radius: 8px; padding: 8px 10px; text-align: left; }
        QPushButton#themeColorButton:hover { background: %11; }
        QPushButton#themeColorButton:focus { border: 2px solid %8; }
    )").arg(theme.text.name(), rgba(background), rgba(divider), rgba(panel), rgba(divider), theme.secondary_text.name(), rgba(background), theme.accent.name(), theme.accent.lighter(112).name(), theme.accent.darker(112).name(), rgba(hover), rgba(theme.selected)));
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
        settings_button_.set_appearance(
            QPixmap::fromImage(source_icon), theme.accent);
    } else {
        settings_button_.set_appearance({}, theme.accent);
    }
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
    background_canvas_.set_theme_color(theme.background);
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
    background_status_->setText(QStringLiteral("使用当前主题色生成的棋盘格"));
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
            persist_theme(QStringLiteral("ui.theme.%1.%2").arg(active_theme.id, QString::fromUtf8(keys[color_index])),
                color.name(QColor::HexRgb));
            apply_theme();
        });
    const QPoint anchor_bottom = anchor->mapToGlobal(QPoint(0, anchor->height()));
    dialog->move(anchor_bottom.x() - dialog->sizeHint().width() + anchor->width(), anchor_bottom.y() + 4);
    dialog->show();
}

void AppearanceSettingsPage::update_theme_controls()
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
    if (contrast_status_ != nullptr) {
        const double primary_ratio = contrast_ratio(theme.text, theme.surface);
        const double secondary_ratio = contrast_ratio(theme.secondary_text, theme.surface);
        const bool readable = primary_ratio >= 4.5 && secondary_ratio >= 4.5;
        contrast_status_->setText(QStringLiteral("文字与面板表面对比度：主要 %1:1 · 次要 %2:1 · %3")
            .arg(primary_ratio, 0, 'f', 1).arg(secondary_ratio, 0, 'f', 1)
            .arg(readable ? QStringLiteral("达到 4.5:1 建议值") : QStringLiteral("低于 4.5:1，建议调整文字或面板颜色")));
        contrast_status_->setStyleSheet(QStringLiteral("color: %1;")
            .arg(readable ? theme.secondary_text.name() : QStringLiteral("#D83B01")));
    }
}


} // namespace local_team::ui
