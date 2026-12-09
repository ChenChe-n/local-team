#include <QApplication>
#include <QByteArray>
#include <QDir>
#include <QMessageBox>
#include <QStandardPaths>
#include <QStringList>

#include <expected>
#include <filesystem>
#include <utility>

#include "config/config_store.hpp"
#include "settings/preferences_service.hpp"
#include "network/friends_service.hpp"
#include "network/public_server_service.hpp"
#include "ui/main_window.hpp"

namespace {

[[nodiscard]] std::expected<QString, QString> profile_name_from_arguments(const QStringList& arguments)
{
    QString profile_name = QStringLiteral("main");
    bool user_option_seen = false;
    for (qsizetype index = 1; index < arguments.size(); ++index) {
        const QString& argument = arguments[index];
        if (argument != QStringLiteral("-u") && argument != QStringLiteral("-user")) {
            return std::unexpected(QStringLiteral("未知参数：%1").arg(argument));
        }
        if (user_option_seen || index + 1 >= arguments.size()) {
            return std::unexpected(QStringLiteral("用法：Local Team [-u|-user <用户名>]"));
        }
        user_option_seen = true;
        profile_name = arguments[++index].trimmed().normalized(QString::NormalizationForm_C);
    }

    if (profile_name.isEmpty() || profile_name.size() > 64) {
        return std::unexpected(QStringLiteral("用户名长度须为 1 至 64 个字符"));
    }
    if (profile_name.startsWith(QLatin1Char('-')) || profile_name.endsWith(QLatin1Char('.'))) {
        return std::unexpected(QStringLiteral("用户名格式无效"));
    }
    for (const QChar character : profile_name) {
        if (!character.isLetterOrNumber() && character != QLatin1Char('_') &&
            character != QLatin1Char('-') && character != QLatin1Char('.') &&
            character != QLatin1Char(' ')) {
            return std::unexpected(QStringLiteral("用户名包含不支持的字符"));
        }
    }

    const QString device_name = profile_name.section(QLatin1Char('.'), 0, 0).toUpper();
    if (device_name == QStringLiteral("CON") || device_name == QStringLiteral("PRN") ||
        device_name == QStringLiteral("AUX") || device_name == QStringLiteral("NUL") ||
        (device_name.size() == 4 &&
            (device_name.startsWith(QStringLiteral("COM")) || device_name.startsWith(QStringLiteral("LPT"))) &&
            device_name.back().isDigit() && device_name.back().digitValue() >= 1 &&
            device_name.back().digitValue() <= 9)) {
        return std::unexpected(QStringLiteral("此用户名不能用作文件夹名称"));
    }
    return profile_name;
}

} // namespace

int main(int argc, char* argv[])
{
    QApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("Local Team"));
    app.setApplicationVersion(QStringLiteral(LOCAL_TEAM_VERSION));
    app.setOrganizationName(QStringLiteral("Local Team"));

    const auto profile_name = profile_name_from_arguments(app.arguments());
    if (!profile_name) {
        QMessageBox::critical(nullptr, QStringLiteral("Local Team"), profile_name.error());
        return 2;
    }

    const QString data_root = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
    const QString profile_directory = QDir(data_root).filePath(*profile_name);
    const QString cache_path = QDir(profile_directory).filePath(QStringLiteral("cache"));
    if (!QDir().mkpath(profile_directory) || !QDir().mkpath(cache_path)) {
        QMessageBox::critical(nullptr, QStringLiteral("Local Team"),
            QStringLiteral("无法创建账号数据目录"));
        return 1;
    }

    const QString database_file = QDir(profile_directory).filePath(QStringLiteral("local-team.sqlite3"));
    const QByteArray database_file_utf8 = database_file.toUtf8();
    auto store_result = local_team::config::Store::open(
        std::filesystem::u8path(database_file_utf8.constData()));
    if (!store_result) {
        QMessageBox::critical(nullptr, QStringLiteral("Local Team"),
            QStringLiteral("无法打开本地配置数据库：%1")
                .arg(QString::fromUtf8(store_result.error().message.c_str())));
        return 1;
    }
    auto config_store = std::move(*store_result);
    local_team::settings::PreferencesService preferences(*config_store);
    local_team::network::FriendsService friends(preferences, *config_store);
    local_team::network::PublicServerService public_server(preferences, friends);

    local_team::ui::MainWindow window(profile_directory, cache_path,
        app.applicationVersion(), preferences, friends);
    (void)public_server.start();
    window.show();

    return app.exec();
}
