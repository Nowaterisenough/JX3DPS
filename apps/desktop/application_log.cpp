#include <bq_log/bq_log.h>

#include "application_log.h"

#include <QCoreApplication>
#include <QDebug>
#include <QDir>
#include <QStandardPaths>

namespace desktop {
namespace {
bq::log &Logger()
{
    static auto logger = bq::log::create_log("jx3dps_desktop", R"(
log.thread_mode=async
log.recovery=false
appenders_config.desktop.type=text_file
appenders_config.desktop.time_zone=localtime
appenders_config.desktop.levels=[all]
appenders_config.desktop.base_dir_type=1
appenders_config.desktop.file_name=workbench
appenders_config.desktop.max_file_size=5242880
appenders_config.desktop.capacity_limit=52428800
appenders_config.desktop.expire_time_days=14
)");
    return logger;
}

void WriteMessage(QtMsgType type, const QMessageLogContext &context, const QString &message)
{
    auto &log = Logger();
    const auto bytes = message.toUtf8();
    const auto *category = context.category ? context.category : "default";
    switch (type) {
        case QtDebugMsg: log.debug("[{}] {}", category, bytes.constData()); break;
        case QtInfoMsg: log.info("[{}] {}", category, bytes.constData()); break;
        case QtWarningMsg: log.warning("[{}] {}", category, bytes.constData()); break;
        case QtCriticalMsg: log.error("[{}] {}", category, bytes.constData()); break;
        case QtFatalMsg:
            log.fatal("[{}] {}", category, bytes.constData());
            log.force_flush();
            break;
    }
}
} // namespace

QString ApplicationLog::Directory()
{
    const auto base = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
    return base.isEmpty() ? QString{} : QDir(base).filePath("logs");
}

ApplicationLog::ApplicationLog(const QString &directory)
{
    if (directory.isEmpty() || !QDir().mkpath(directory)) {
        qWarning("Cannot create desktop log directory");
        return;
    }
    bq::log::reset_base_dir(1, QDir(directory).absolutePath().toUtf8().constData());
    if (!Logger().is_valid()) {
        qWarning("Cannot start BqLog");
        return;
    }
    previous_ = qInstallMessageHandler(WriteMessage);
    installed_ = true;
    qInfo().noquote() << "JX3DPS" << QCoreApplication::applicationVersion() << "started";
}

ApplicationLog::~ApplicationLog()
{
    if (!installed_) return;
    qInstallMessageHandler(previous_);
    Logger().info("JX3DPS stopped");
    Logger().force_flush();
}
} // namespace desktop
