#include "account_settings_page.hpp"

#include "../media/image_file.hpp"
#include "../settings/preferences_service.hpp"

#include <openssl/bio.h>
#include <openssl/buffer.h>
#include <openssl/crypto.h>
#include <openssl/evp.h>
#include <openssl/pem.h>
#include <openssl/rsa.h>

#include <QApplication>
#include <QByteArray>
#include <QClipboard>
#include <QColor>
#include <QDialog>
#include <QIcon>
#include <QJsonDocument>
#include <QJsonObject>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFont>
#include <QHBoxLayout>
#include <QImage>
#include <QLabel>
#include <QLineEdit>
#include <QPainter>
#include <QPainterPath>
#include <QPixmap>
#include <QPushButton>
#include <QSaveFile>
#include <QStandardPaths>
#include <QUuid>
#include <QVBoxLayout>

#include <array>
#include <expected>
#include <memory>
#include <string>
#include <string_view>
#include <utility>

#ifdef Q_OS_WIN
#include <windows.h>
#include <wincrypt.h>
#endif

namespace local_team::ui {
namespace {

using BioPtr = std::unique_ptr<BIO, decltype(&BIO_free)>;
using KeyContextPtr = std::unique_ptr<EVP_PKEY_CTX, decltype(&EVP_PKEY_CTX_free)>;
using KeyPtr = std::unique_ptr<EVP_PKEY, decltype(&EVP_PKEY_free)>;

struct ProtectedKeyPair final {
    QString public_key;
    QByteArray protected_private_key;
    QString account_id;
    QString public_key_base64;
};

[[nodiscard]] std::expected<QByteArray, QString> bio_contents(BIO* bio)
{
    char* data = nullptr;
    const long size = BIO_get_mem_data(bio, &data);
    if (size <= 0 || data == nullptr) {
        return std::unexpected(QStringLiteral("密钥导出失败"));
    }
    return QByteArray(data, static_cast<qsizetype>(size));
}

void cleanse_bio(BIO* bio)
{
    BUF_MEM* buffer = nullptr;
    if (bio != nullptr && BIO_get_mem_ptr(bio, &buffer) > 0 && buffer != nullptr && buffer->data != nullptr) {
        OPENSSL_cleanse(buffer->data, buffer->length);
    }
}

[[nodiscard]] std::expected<QByteArray, QString> protect_private_key(QByteArray& private_key)
{
#ifdef Q_OS_WIN
    if (private_key.isEmpty() || private_key.size() > static_cast<qsizetype>(MAXDWORD)) {
        return std::unexpected(QStringLiteral("私钥无效"));
    }
    DATA_BLOB input{};
    input.cbData = static_cast<DWORD>(private_key.size());
    input.pbData = reinterpret_cast<BYTE*>(private_key.data());
    DATA_BLOB output{};
    if (CryptProtectData(&input, L"Local Team RSA-4096 private key", nullptr, nullptr, nullptr,
            CRYPTPROTECT_UI_FORBIDDEN, &output) == 0) {
        return std::unexpected(QStringLiteral("私钥安全保存失败"));
    }
    QByteArray protected_data(reinterpret_cast<const char*>(output.pbData),
        static_cast<qsizetype>(output.cbData));
    SecureZeroMemory(output.pbData, output.cbData);
    LocalFree(output.pbData);
    return protected_data;
#else
    Q_UNUSED(private_key);
    return std::unexpected(QStringLiteral("当前系统不支持安全存储"));
#endif
}

struct PublicIdentity final {
    QString account_id;
    QString public_key_base64;
};

[[nodiscard]] std::expected<PublicIdentity, QString> identify_public_key(const QString& public_key)
{
    const QByteArray pem = public_key.toUtf8();
    BioPtr bio(BIO_new_mem_buf(pem.constData(), pem.size()), BIO_free);
    if (!bio) return std::unexpected(QStringLiteral("公钥不可用"));
    KeyPtr key(PEM_read_bio_PUBKEY(bio.get(), nullptr, nullptr, nullptr), EVP_PKEY_free);
    if (!key) return std::unexpected(QStringLiteral("公钥不可用"));

    const int der_size = i2d_PUBKEY(key.get(), nullptr);
    if (der_size <= 0) return std::unexpected(QStringLiteral("公钥不可用"));
    QByteArray der(der_size, Qt::Uninitialized);
    unsigned char* der_data = reinterpret_cast<unsigned char*>(der.data());
    if (i2d_PUBKEY(key.get(), &der_data) != der_size) {
        return std::unexpected(QStringLiteral("公钥不可用"));
    }

    std::array<unsigned char, EVP_MAX_MD_SIZE> digest{};
    unsigned int digest_size = 0;
    if (EVP_Digest(der.constData(), static_cast<std::size_t>(der.size()), digest.data(),
            &digest_size, EVP_sha256(), nullptr) != 1) {
        return std::unexpected(QStringLiteral("公钥不可用"));
    }
    const QString account_id = QString::fromLatin1(QByteArray(
        reinterpret_cast<const char*>(digest.data()), static_cast<qsizetype>(digest_size)).toBase64());
    const QString public_key_base64 = QString::fromLatin1(der.toBase64());
    return PublicIdentity{account_id, public_key_base64};
}

[[nodiscard]] QString confirmation_style(QWidget* parent)
{
    QWidget* root = parent->window()->findChild<QWidget*>(QStringLiteral("root"));
    const auto theme_color = [root](const char* property, const QColor& fallback) {
        if (root == nullptr) return fallback;
        const QColor color(root->property(property).toString());
        return color.isValid() ? color : fallback;
    };
    const QColor surface = theme_color("themeSurfaceColor", QColor("#F3F3F3"));
    const QColor text = theme_color("themeTextColor", QColor("#202020"));
    const QColor accent = theme_color("themeAccentColor", QColor("#0F6CBD"));
    const QColor border = theme_color("themeDividerColor", QColor("#D1D1D1"));
    const QColor hover = theme_color("themeHoverColor", QColor("#E8E8E8"));
    const QColor accent_text = accent.lightness() > 155 ? QColor("#202020") : QColor(Qt::white);
    return QStringLiteral(R"(
        QDialog { background: %1; color: %2; }
        QLabel#confirmationMessage { color: %2; background: transparent; font-size: 14px; }
        QPushButton {
            min-width: 76px; padding: 6px 12px; color: %2;
            background: %1; border: 1px solid %3; border-radius: 6px;
        }
        QPushButton:hover { background: %4; }
        QPushButton#confirmButton {
            color: %5; background: %6; border-color: %6;
        }
        QPushButton#confirmButton:hover { background: %7; }
        QPushButton:focus { outline: none; }
    )").arg(surface.name(), text.name(), border.name(), hover.name(),
        accent_text.name(), accent.name(), accent.darker(112).name());
}

[[nodiscard]] bool confirm_reset_step(QWidget* parent, const QString& title,
    const QString& message, const QString& confirm_text)
{
    QDialog dialog(parent);
    dialog.setWindowTitle(title);
    dialog.setMinimumWidth(360);
    dialog.setStyleSheet(confirmation_style(parent));

    auto* layout = new QVBoxLayout(&dialog);
    layout->setContentsMargins(20, 18, 20, 16);
    layout->setSpacing(20);
    auto* message_label = new QLabel(message, &dialog);
    message_label->setObjectName(QStringLiteral("confirmationMessage"));
    message_label->setWordWrap(true);
    layout->addWidget(message_label);

    auto* actions = new QHBoxLayout;
    actions->addStretch();
    auto* cancel_button = new QPushButton(QStringLiteral("取消"), &dialog);
    auto* confirm_button = new QPushButton(confirm_text, &dialog);
    confirm_button->setObjectName(QStringLiteral("confirmButton"));
    cancel_button->setAutoDefault(false);
    confirm_button->setAutoDefault(false);
    actions->addWidget(cancel_button);
    actions->addWidget(confirm_button);
    layout->addLayout(actions);

    QObject::connect(cancel_button, &QPushButton::clicked, &dialog, &QDialog::reject);
    QObject::connect(confirm_button, &QPushButton::clicked, &dialog, &QDialog::accept);
    return dialog.exec() == QDialog::Accepted;
}

[[nodiscard]] std::expected<ProtectedKeyPair, QString> create_key_pair()
{
    KeyContextPtr context(EVP_PKEY_CTX_new_id(EVP_PKEY_RSA, nullptr), EVP_PKEY_CTX_free);
    if (!context || EVP_PKEY_keygen_init(context.get()) <= 0 ||
        EVP_PKEY_CTX_set_rsa_keygen_bits(context.get(), 4096) <= 0) {
        return std::unexpected(QStringLiteral("密钥初始化失败"));
    }

    EVP_PKEY* raw_key = nullptr;
    if (EVP_PKEY_keygen(context.get(), &raw_key) <= 0 || raw_key == nullptr) {
        return std::unexpected(QStringLiteral("密钥生成失败"));
    }
    KeyPtr key(raw_key, EVP_PKEY_free);

    BioPtr private_bio(BIO_new(BIO_s_mem()), BIO_free);
    BioPtr public_bio(BIO_new(BIO_s_mem()), BIO_free);
    if (!private_bio || !public_bio) {
        return std::unexpected(QStringLiteral("密钥导出失败"));
    }
    if (PEM_write_bio_PrivateKey(private_bio.get(), key.get(), nullptr, nullptr, 0, nullptr, nullptr) != 1) {
        cleanse_bio(private_bio.get());
        return std::unexpected(QStringLiteral("密钥导出失败"));
    }
    if (PEM_write_bio_PUBKEY(public_bio.get(), key.get()) != 1) {
        cleanse_bio(private_bio.get());
        return std::unexpected(QStringLiteral("密钥导出失败"));
    }

    auto private_key = bio_contents(private_bio.get());
    cleanse_bio(private_bio.get());
    auto public_key = bio_contents(public_bio.get());
    if (!private_key || !public_key) {
        if (private_key && !private_key->isEmpty()) OPENSSL_cleanse(private_key->data(), static_cast<std::size_t>(private_key->size()));
        return std::unexpected(QStringLiteral("密钥读取失败"));
    }

    auto protected_private_key = protect_private_key(*private_key);
    OPENSSL_cleanse(private_key->data(), static_cast<std::size_t>(private_key->size()));
    if (!protected_private_key) return std::unexpected(protected_private_key.error());

    const QString public_key_text = QString::fromUtf8(public_key->constData(), public_key->size());
    const auto identity = identify_public_key(public_key_text);
    if (!identity) return std::unexpected(identity.error());
    return ProtectedKeyPair{public_key_text, std::move(*protected_private_key),
        identity->account_id, identity->public_key_base64};
}

[[nodiscard]] std::expected<void, QString> persist_key_pair(
    settings::PreferencesService& preferences, const ProtectedKeyPair& keys)
{
    QJsonObject object;
    object.insert(QStringLiteral("algorithm"), QStringLiteral("RSA-4096"));
    object.insert(QStringLiteral("publicKey"), keys.public_key);
    object.insert(QStringLiteral("protectedPrivateKey"), QString::fromLatin1(keys.protected_private_key.toBase64()));
    const QByteArray json = QJsonDocument(object).toJson(QJsonDocument::Compact);
    const auto result = preferences.set("account.keypair", std::string_view(json.constData(), static_cast<std::size_t>(json.size())));
    if (!result) return std::unexpected(QStringLiteral("密钥保存失败"));
    return {};
}


} // namespace

AccountSettingsPage::AccountSettingsPage(settings::PreferencesService& preferences, QWidget* parent)
    : QWidget(parent), preferences_(preferences)
{
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 4, 4, 4);
    layout->setSpacing(12);

    auto* avatar_row = new QHBoxLayout;
    avatar_button_ = new QPushButton(this);
    avatar_button_->setObjectName(QStringLiteral("accountAvatar"));
    avatar_button_->setFixedSize(128, 128);
    avatar_button_->setIconSize(QSize(128, 128));
    avatar_button_->setToolTip(QStringLiteral("更换头像"));
    avatar_button_->setAccessibleName(QStringLiteral("更换头像"));
    avatar_button_->setStyleSheet(QStringLiteral(
        "QPushButton#accountAvatar { background: #E8E8E8; border: 1px solid #C8C8C8; border-radius: 64px; padding: 0; }"
        "QPushButton#accountAvatar:hover { border-color: #0F6CBD; }"));
    avatar_button_->setText(QStringLiteral("+"));
    avatar_button_->setFont(QFont(QStringLiteral("Segoe UI"), 28));
    avatar_row->addWidget(avatar_button_);
    avatar_row->addStretch();
    layout->addLayout(avatar_row);
    connect(avatar_button_, &QPushButton::clicked, this, &AccountSettingsPage::choose_avatar);

    auto* nickname_row = new QHBoxLayout;
    auto* nickname_label = new QLabel(QStringLiteral("昵称"), this);
    nickname_label->setObjectName(QStringLiteral("settingTitle"));
    nickname_button_ = new QPushButton(QStringLiteral("未设置"), this);
    nickname_button_->setObjectName(QStringLiteral("accountNickname"));
    nickname_button_->setFlat(true);
    nickname_button_->setCursor(Qt::PointingHandCursor);
    nickname_button_->setStyleSheet(QStringLiteral("text-align: left; padding: 4px 0; border: none;"));
    nickname_editor_ = new QLineEdit(this);
    nickname_editor_->setMaxLength(32);
    nickname_editor_->setPlaceholderText(QStringLiteral("输入昵称"));
    nickname_editor_->hide();
    nickname_row->addWidget(nickname_label);
    nickname_row->addWidget(nickname_button_, 1);
    nickname_row->addWidget(nickname_editor_, 1);
    layout->addLayout(nickname_row);
    connect(nickname_button_, &QPushButton::clicked, this, &AccountSettingsPage::begin_nickname_edit);
    connect(nickname_editor_, &QLineEdit::editingFinished, this, &AccountSettingsPage::save_nickname);

    auto* account_heading = new QLabel(QStringLiteral("账号 ID"), this);
    account_heading->setObjectName(QStringLiteral("settingTitle"));
    layout->addWidget(account_heading);
    account_id_label_ = new QLabel(this);
    account_id_label_->setObjectName(QStringLiteral("accountId"));
    account_id_label_->setTextInteractionFlags(Qt::TextSelectableByMouse);
    account_id_label_->setWordWrap(true);
    account_id_label_->setFont(QFont(QStringLiteral("Consolas"), 10));
    layout->addWidget(account_id_label_);

    auto* actions = new QHBoxLayout;
    copy_public_key_button_ = new QPushButton(QStringLiteral("复制公钥"), this);
    reset_identity_button_ = new QPushButton(QStringLiteral("重置账号"), this);
    actions->addWidget(copy_public_key_button_);
    actions->addWidget(reset_identity_button_);
    actions->addStretch();
    layout->addLayout(actions);
    connect(copy_public_key_button_, &QPushButton::clicked, this, &AccountSettingsPage::copy_public_key);
    connect(reset_identity_button_, &QPushButton::clicked, this, &AccountSettingsPage::confirm_reset_identity);

    status_label_ = new QLabel(this);
    status_label_->setObjectName(QStringLiteral("settingValue"));
    status_label_->setWordWrap(true);
    layout->addWidget(status_label_);
    layout->addStretch();
}

void AccountSettingsPage::initialize()
{
    if (initialized_) return;
    initialized_ = true;

    const auto nickname = preferences_.get("account.nickname");
    if (nickname && *nickname && !(**nickname).empty()) {
        nickname_button_->setText(QString::fromUtf8((**nickname).c_str()));
    }

    const auto avatar = preferences_.get("account.avatar");
    if (avatar && *avatar && !(**avatar).empty()) {
        avatar_path_ = QString::fromUtf8((**avatar).c_str());
        update_avatar(avatar_path_);
    }

    const auto identity = preferences_.get("account.keypair");
    if (!identity) {
        set_status(QStringLiteral("无法读取账号密钥"));
        return;
    }
    if (*identity && !(**identity).empty()) {
        const QByteArray json((**identity).data(), static_cast<qsizetype>((**identity).size()));
        const auto document = QJsonDocument::fromJson(json);
        const auto object = document.object();
        const QString public_key = object.value(QStringLiteral("publicKey")).toString();
        const QByteArray protected_key = QByteArray::fromBase64(
            object.value(QStringLiteral("protectedPrivateKey")).toString().toLatin1());
        if (document.isObject() && !public_key.isEmpty() && !protected_key.isEmpty()) {
            const auto identity = identify_public_key(public_key);
            if (identity) {
                account_id_label_->setText(identity->account_id);
                public_key_base64_ = identity->public_key_base64;
                return;
            }
        }
        set_status(QStringLiteral("ID 不可用"));
        return;
    }

    set_status(QStringLiteral("生成中…"));
    const auto keys = create_key_pair();
    if (!keys) {
        set_status(keys.error());
        return;
    }
    if (const auto saved = persist_key_pair(preferences_, *keys); !saved) {
        set_status(saved.error());
        return;
    }
    account_id_label_->setText(keys->account_id);
    public_key_base64_ = keys->public_key_base64;
    status_label_->clear();
}

void AccountSettingsPage::choose_avatar()
{
    const QString source = QFileDialog::getOpenFileName(this, QStringLiteral("选择头像"),
        QStandardPaths::writableLocation(QStandardPaths::PicturesLocation),
        QStringLiteral("图片文件 (*.png *.jpg *.jpeg *.bmp *.webp *.gif *.tif *.tiff)"));
    if (source.isEmpty()) return;

    const auto decoded = media::decode_image(source);
    if (!decoded) {
        set_status(decoded.error());
        return;
    }
    const QImage scaled = decoded->scaled(QSize(128, 128), Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation);
    const QRect crop((scaled.width() - 128) / 2, (scaled.height() - 128) / 2, 128, 128);
    const QImage avatar = scaled.copy(crop).convertToFormat(QImage::Format_RGBA8888);
    const auto png = media::encode_png(avatar);
    if (!png) {
        set_status(png.error());
        return;
    }

    const QString directory = QDir(QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation))
        .filePath(QStringLiteral("account/avatars"));
    if (!QDir().mkpath(directory)) {
        set_status(QStringLiteral("无法保存头像"));
        return;
    }
    const QString destination = QDir(directory).filePath(
        QStringLiteral("avatar-%1.png").arg(QUuid::createUuid().toString(QUuid::WithoutBraces)));
    QSaveFile output(destination);
    if (!output.open(QIODevice::WriteOnly) || output.write(*png) != png->size() || !output.commit()) {
        output.cancelWriting();
        set_status(QStringLiteral("保存失败"));
        return;
    }

    const auto saved = preferences_.set("account.avatar", destination.toUtf8().toStdString());
    if (!saved) {
        QFile::remove(destination);
        set_status(QStringLiteral("保存失败"));
        return;
    }
    avatar_path_ = destination;
    update_avatar(avatar_path_);
    set_status(QStringLiteral("已保存"));
}

void AccountSettingsPage::begin_nickname_edit()
{
    nickname_editor_->setText(nickname_button_->text() == QStringLiteral("未设置")
        ? QString() : nickname_button_->text());
    nickname_button_->hide();
    nickname_editor_->show();
    nickname_editor_->setFocus(Qt::OtherFocusReason);
    nickname_editor_->selectAll();
}

void AccountSettingsPage::save_nickname()
{
    if (!nickname_editor_->isVisible()) return;
    const QString nickname = nickname_editor_->text().trimmed();
    const auto saved = preferences_.set("account.nickname", nickname.toUtf8().toStdString());
    if (!saved) {
        set_status(QStringLiteral("保存失败"));
    } else {
        nickname_button_->setText(nickname.isEmpty() ? QStringLiteral("未设置") : nickname);
        set_status(QStringLiteral("已保存"));
    }
    nickname_editor_->hide();
    nickname_button_->show();
}

void AccountSettingsPage::copy_public_key()
{
    if (public_key_base64_.isEmpty()) {
        set_status(QStringLiteral("公钥不可用"));
        return;
    }
    QApplication::clipboard()->setText(public_key_base64_);
    set_status(QStringLiteral("已复制"));
}

void AccountSettingsPage::confirm_reset_identity()
{
    if (!confirm_reset_step(this, QStringLiteral("重置账号"),
            QStringLiteral("旧账号 ID 将失效，好友列表保留。"), QStringLiteral("继续"))) {
        return;
    }
    if (!confirm_reset_step(this, QStringLiteral("确认重置"),
            QStringLiteral("生成新的账号密钥？"), QStringLiteral("重置"))) {
        return;
    }

    set_status(QStringLiteral("生成中…"));
    const auto keys = create_key_pair();
    if (!keys) {
        set_status(keys.error());
        return;
    }
    if (const auto saved = persist_key_pair(preferences_, *keys); !saved) {
        set_status(saved.error());
        return;
    }
    account_id_label_->setText(keys->account_id);
    public_key_base64_ = keys->public_key_base64;
    set_status(QStringLiteral("已重置"));
}

void AccountSettingsPage::set_status(QString message)
{
    status_label_->setText(std::move(message));
}

void AccountSettingsPage::update_avatar(const QString& path)
{
    const auto image = media::decode_image(path);
    if (!image) {
        set_status(QStringLiteral("头像不可用"));
        return;
    }
    QPixmap pixmap(128, 128);
    pixmap.fill(Qt::transparent);
    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing);
    QPainterPath clip;
    clip.addEllipse(QRectF(0, 0, 128, 128));
    painter.setClipPath(clip);
    painter.drawImage(QRect(0, 0, 128, 128), *image);
    avatar_button_->setIcon(QIcon(pixmap));
    avatar_button_->setText(QString());
}

} // namespace local_team::ui
