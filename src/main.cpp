#include <QApplication>
#include <QByteArray>
#include <QDir>
#include <QMessageBox>
#include <QStandardPaths>
#include <QString>

#include <filesystem>
#include <utility>

#include "config/config_store.hpp"
#include "settings/preferences_service.hpp"
#include "ui/main_window.hpp"

int main(int argc, char* argv[])
{
    QApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("Local Team"));
    app.setApplicationVersion(QStringLiteral(LOCAL_TEAM_VERSION));
    app.setOrganizationName(QStringLiteral("Local Team"));

    const QString data_directory = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
    const QString database_file = QDir(data_directory).filePath(QStringLiteral("local-team.sqlite3"));
    const QString cache_path = QStandardPaths::writableLocation(QStandardPaths::CacheLocation);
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

    local_team::ui::MainWindow window(cache_path, app.applicationVersion(), preferences);
    window.show();

    return app.exec();
}
