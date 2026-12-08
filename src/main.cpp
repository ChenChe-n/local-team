#include <QApplication>
#include <QByteArray>
#include <QDir>
#include <QMessageBox>
#include <QStandardPaths>
#include <QString>

#include <filesystem>
#include <utility>

#include "config/config_store.hpp"
#include "ui/main_window.hpp"

int main(int argc, char* argv[])
{
    QApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("CFS"));
    app.setApplicationVersion(QStringLiteral(CFS_VERSION));
    app.setOrganizationName(QStringLiteral("CFS"));

    const QString data_directory = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
    const QString database_file = QDir(data_directory).filePath(QStringLiteral("cfs.sqlite3"));
    const QString cache_path = QStandardPaths::writableLocation(QStandardPaths::CacheLocation);
    const QByteArray database_file_utf8 = database_file.toUtf8();
    auto store_result = cfs::config::Store::open(std::filesystem::u8path(database_file_utf8.constData()));
    if (!store_result) {
        QMessageBox::critical(
            nullptr,
            QStringLiteral("CFS"),
            QStringLiteral("无法打开本地配置数据库：%1")
                .arg(QString::fromUtf8(store_result.error().message.c_str())));
        return 1;
    }
    [[maybe_unused]] auto config_store = std::move(*store_result);

    cfs::ui::MainWindow window(cache_path, app.applicationVersion(), *config_store);
    window.show();

    return app.exec();
}
