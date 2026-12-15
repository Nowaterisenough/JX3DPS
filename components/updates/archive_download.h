#pragma once

#include <QCryptographicHash>
#include <QElapsedTimer>
#include <QNetworkAccessManager>
#include <QSaveFile>

namespace updates {
// The caller selects an asset using its own trusted origin and platform policy.
class ArchiveDownload final : public QObject {
    Q_OBJECT
public:
    explicit ArchiveDownload(QNetworkAccessManager &network);
    ~ArchiveDownload() override;
    static bool matches(const QString &path, qint64 bytes, const QByteArray &sha256);
    void start(const QUrl &url, const QString &path, qint64 bytes, const QByteArray &sha256);
    void cancel();
    bool active() const { return reply_ != nullptr; }

signals:
    void progress(qint64 bytes, qint64 total, qint64 bytesPerSecond);
    void finished(const QString &error, bool cancelled);

private:
    void consume();
    QNetworkAccessManager &network_;
    QNetworkReply *reply_ = nullptr;
    QSaveFile out_;
    QCryptographicHash hash_{QCryptographicHash::Sha256};
    QElapsedTimer elapsed_;
    qint64 size_ = 0;
    QString error_;
    bool cancelled_ = false;
};
} // namespace updates
