#include <QCoreApplication>
#include <QDebug>
#include <QDir>
#include <QFile>
#include <QTemporaryDir>

#include <thread>

#include "application_log.h"

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    QTemporaryDir temp;
    if (!temp.isValid()) return 1;
    const QDir dir(temp.filePath(QStringLiteral("日志 with spaces")));
    {
        desktop::ApplicationLog log(dir.absolutePath());
        qInfo().noquote() << QStringLiteral("模拟完成 {42}");
        std::thread worker([] { qWarning("worker warning"); });
        worker.join();
        qCritical("test error");
    }
    QByteArray output;
    for (const auto &name : dir.entryList({"*.log"}, QDir::Files)) {
        QFile file(dir.filePath(name));
        if (!file.open(QIODevice::ReadOnly)) return 2;
        output += file.readAll();
    }
    if (!output.contains(QStringLiteral("模拟完成 {42}").toUtf8()) || !output.contains("worker warning") ||
        !output.contains("test error") || !output.contains("JX3DPS stopped")) {
        qWarning() << "Missing BqLog entries" << output;
        return 3;
    }
    return 0;
}
