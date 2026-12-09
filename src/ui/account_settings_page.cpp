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
#include <QIcon>
#include <QJsonDocument>
#include <QJsonObject>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QHBoxLayout>
#include <QImage>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPainter>
#include <QPainterPath>
#include <QPlainTextEdit>
#include <QPixmap>
#include <QPushButton>
#include <QSaveFile>
#include <QStandardPaths>
#include <QUuid>
#include <QVBoxLayout>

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
};

[[nodiscard]] std::expected<QByteArray, QString> bio_contents(BIO* bio)
{
    char* data = nullptr;
    const long size = BIO_get_mem_data(bio, &data);
    if (size <= 0 || data == nullptr) {
        return std::unexpected(QStringLiteral("无法导出账号密钥。"));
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
        return std::unexpected(QStringLiteral("私钥数据无效。"));
    }
    DATA_BLOB input{};
    input.cbData = static_cast<DWORD>(private_key.size());
    input.pbData = reinterpret_cast<BYTE*>(private_key.data());
    DATA_BLOB output{};
    if (CryptProtectData(&input, L"Local Team RSA-4096 private key", nullptr, nullptr, nullptr,
            CRYPTPROTECT_UI_FORBIDDEN, &output) == 0) {
        return std::unexpected(QStringLiteral("Windows 无法安全保存私钥（错误 %1）。").arg(GetLastError()));
    }
    QByteArray protected_data(reinterpret_cast<const char*>(output.pbData),
        static_cast<qsizetype>(output.cbData));
    SecureZeroMemory(output.pbData, output.cbData);
    LocalFree(output.pbData);
    return protected_data;
#else
    Q_UNUSED(private_key);
    return std::unexpected(QStringLiteral("此系统暂不支持安全保存账号私钥。"));
#endif
}

[[nodiscard]] std::expected<ProtectedKeyPair, QString> create_key_pair()
{
    KeyContextPtr context(EVP_PKEY_CTX_new_id(EVP_PKEY_RSA, nullptr), EVP_PKEY_CTX_free);
    if (!context || EVP_PKEY_keygen_init(context.get()) <= 0 ||
        EVP_PKEY_CTX_set_rsa_keygen_bits(context.get(), 4096) <= 0) {
        return std::unexpected(QStringLiteral("无法初始化 RSA-4096 密钥生成。"));
    }

    EVP_PKEY* raw_key = nullptr;
    if (EVP_PKEY_keygen(context.get(), &raw_key) <= 0 || raw_key == nullptr) {
        return std::unexpected(QStringLiteral("RSA-4096 密钥生成失败。"));
    }
    KeyPtr key(raw_key, EVP_PKEY_free);

    BioPtr private_bio(BIO_new(BIO_s_mem()), BIO_free);
    BioPtr public_bio(BIO_new(BIO_s_mem()), BIO_free);
    if (!private_bio || !public_bio) {
        return std::unexpected(QStringLiteral("无法创建密钥导出缓冲区。"));
    }
    if (PEM_write_bio_PrivateKey(private_bio.get(), key.get(), nullptr, nullptr, 0, nullptr, nullptr) != 1) {
        cleanse_bio(private_bio.get());
        return std::unexpected(QStringLiteral("无法导出 RSA-4096 私钥。"));
    }
    if (PEM_write_bio_PUBKEY(public_bio.get(), key.get()) != 1) {
        cleanse_bio(private_bio.get());
        return std::unexpected(QStringLiteral("无法导出 RSA-4096 公钥。"));
    }

    auto private_key = bio_contents(private_bio.get());
    cleanse_bio(private_bio.get());
    auto public_key = bio_contents(public_bio.get());
    if (!private_key || !public_key) {
        if (private_key && !private_key->isEmpty()) OPENSSL_cleanse(private_key->data(), static_cast<std::size_t>(private_key->size()));
        return std::unexpected(QStringLiteral("无法读取 RSA-4096 密钥。"));
    }

    auto protected_private_key = protect_private_key(*private_key);
    OPENSSL_cleanse(private_key->data(), static_cast<std::size_t>(private_key->size()));
    if (!protected_private_key) return std::unexpected(protected_private_key.error());

    return ProtectedKeyPair{
        QString::fromUtf8(public_key->constData(), public_key->size()),
        std::move(*protected_private_key)};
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
    if (!result) return std::unexpected(QStringLiteral("账号密钥保存失败。"));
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
    auto* avatar_hint = new QLabel(QStringLiteral("点击更换头像"), this);
    avatar_hint->setObjectName(QStringLiteral("settingValue"));
    avatar_row->addWidget(avatar_button_);
    avatar_row->addSpacing(12);
    avatar_row->addWidget(avatar_hint, 1, Qt::AlignVCenter);
    avatar_row->addStretch();
    layout->addLayout(avatar_row);
    connect(avatar_button_, &QPushButton::clicked, this, &AccountSettingsPage::choose_avatar);

    auto* nickname_row = new QHBoxLayout;
    auto* nickname_label = new QLabel(QStringLiteral("昵称"), this);
    nickname_label->setObjectName(QStringLiteral("settingTitle"));
    nickname_button_ = new QPushButton(QStringLiteral("设置昵称"), this);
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

    auto* account_heading = new QLabel(QStringLiteral("账号 ID · RSA-4096"), this);
    account_heading->setObjectName(QStringLiteral("settingTitle"));
    layout->addWidget(account_heading);
    public_key_view_ = new QPlainTextEdit(this);
    public_key_view_->setObjectName(QStringLiteral("accountPublicKey"));
    public_key_view_->setReadOnly(true);
    public_key_view_->setLineWrapMode(QPlainTextEdit::WidgetWidth);
    public_key_view_->setFixedHeight(128);
    public_key_view_->setPlaceholderText(QStringLiteral("首次打开时生成账号密钥"));
    layout->addWidget(public_key_view_);

    auto* actions = new QHBoxLayout;
    copy_key_button_ = new QPushButton(QStringLiteral("复制公钥"), this);
    reset_identity_button_ = new QPushButton(QStringLiteral("重置账号"), this);
    actions->addWidget(copy_key_button_);
    actions->addWidget(reset_identity_button_);
    actions->addStretch();
    layout->addLayout(actions);
    connect(copy_key_button_, &QPushButton::clicked, this, &AccountSettingsPage::copy_public_key);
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
        set_status(QStringLiteral("无法读取账号密钥设置。"));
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
            public_key_view_->setPlainText(public_key);
            return;
        }
        set_status(QStringLiteral("账号密钥数据无法读取；请重置账号以生成新密钥。"));
        return;
    }

    set_status(QStringLiteral("正在生成 RSA-4096 账号密钥…"));
    const auto keys = create_key_pair();
    if (!keys) {
        set_status(keys.error());
        return;
    }
    if (const auto saved = persist_key_pair(preferences_, *keys); !saved) {
        set_status(saved.error());
        return;
    }
    public_key_view_->setPlainText(keys->public_key);
    set_status(QStringLiteral("账号密钥已创建并安全保存。"));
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
        set_status(QStringLiteral("无法创建头像目录。"));
        return;
    }
    const QString destination = QDir(directory).filePath(
        QStringLiteral("avatar-%1.png").arg(QUuid::createUuid().toString(QUuid::WithoutBraces)));
    QSaveFile output(destination);
    if (!output.open(QIODevice::WriteOnly) || output.write(*png) != png->size() || !output.commit()) {
        output.cancelWriting();
        set_status(QStringLiteral("头像保存失败。"));
        return;
    }

    const auto saved = preferences_.set("account.avatar", destination.toUtf8().toStdString());
    if (!saved) {
        QFile::remove(destination);
        set_status(QStringLiteral("头像设置保存失败。"));
        return;
    }
    avatar_path_ = destination;
    update_avatar(avatar_path_);
    set_status(QStringLiteral("头像已保存为 128×128 PNG。"));
}

void AccountSettingsPage::begin_nickname_edit()
{
    nickname_editor_->setText(nickname_button_->text() == QStringLiteral("设置昵称")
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
        set_status(QStringLiteral("昵称保存失败。"));
    } else {
        nickname_button_->setText(nickname.isEmpty() ? QStringLiteral("设置昵称") : nickname);
        set_status(QStringLiteral("昵称已保存。"));
    }
    nickname_editor_->hide();
    nickname_button_->show();
}

void AccountSettingsPage::copy_public_key()
{
    const QString public_key = public_key_view_->toPlainText();
    if (public_key.isEmpty()) {
        set_status(QStringLiteral("账号公钥尚未生成。"));
        return;
    }
    QApplication::clipboard()->setText(public_key);
    set_status(QStringLiteral("公钥已复制到剪贴板。"));
}

void AccountSettingsPage::confirm_reset_identity()
{
    const auto first = QMessageBox::warning(this, QStringLiteral("重置账号"),
        QStringLiteral("重置后会生成新的公钥，当前账号 ID 将无法恢复。是否继续？"),
        QMessageBox::Yes | QMessageBox::Cancel, QMessageBox::Cancel);
    if (first != QMessageBox::Yes) return;

    const auto second = QMessageBox::warning(this, QStringLiteral("最后确认"),
        QStringLiteral("这会立即替换当前密钥并使旧账号失效。确认生成新密钥？"),
        QMessageBox::Yes | QMessageBox::Cancel, QMessageBox::Cancel);
    if (second != QMessageBox::Yes) return;

    set_status(QStringLiteral("正在生成新的 RSA-4096 密钥…"));
    const auto keys = create_key_pair();
    if (!keys) {
        set_status(keys.error());
        return;
    }
    if (const auto saved = persist_key_pair(preferences_, *keys); !saved) {
        set_status(saved.error());
        return;
    }
    public_key_view_->setPlainText(keys->public_key);
    set_status(QStringLiteral("账号密钥已重置。"));
}

void AccountSettingsPage::set_status(QString message)
{
    status_label_->setText(std::move(message));
}

void AccountSettingsPage::update_avatar(const QString& path)
{
    const auto image = media::decode_image(path);
    if (!image) {
        set_status(QStringLiteral("头像文件不可用。"));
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
}

} // namespace local_team::ui
