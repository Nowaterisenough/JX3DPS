#include "archive_download.h"

#include <QFile>
#include <QNetworkReply>

namespace updates {
ArchiveDownload::ArchiveDownload(QNetworkAccessManager &network) : network_(network) {}

ArchiveDownload::~ArchiveDownload()
{
    if (reply_) {
        disconnect(reply_, nullptr, this, nullptr);
        reply_->abort();
        reply_->deleteLater();
    }
}

bool ArchiveDownload::matches(const QString &path, qint64 bytes, const QByteArray &sha256)
{
    QFile file(path);
    if (bytes <= 0 || !file.open(QIODevice::ReadOnly) || file.size() != bytes) return false;
    QCryptographicHash hash(QCryptographicHash::Sha256);
    return hash.addData(&file) && hash.result().toHex() == sha256;
}

void ArchiveDownload::start(const QUrl &url, const QString &path, qint64 bytes, const QByteArray &sha256)
{
    if (active()) return;
    if (url.scheme() != "https" || url.host().isEmpty() || bytes <= 0 || sha256.size() != 64) {
        emit finished(QStringLiteral("更新包信息不完整"), false);
        return;
    }
    out_.setFileName(path);
    if (!out_.open(QIODevice::WriteOnly)) {
        emit finished(out_.errorString(), false);
        return;
    }
    error_.clear();
    cancelled_ = false;
    size_ = bytes;
    hash_.reset();
    elapsed_.start();
    QNetworkRequest request(url);
    request.setTransferTimeout(45000);
    request.setRawHeader("User-Agent", "Desktop-Release-Updater");
    reply_ = network_.get(request);
    reply_->setReadBufferSize(1024 * 1024);
    connect(reply_, &QIODevice::readyRead, this, &ArchiveDownload::consume);
    connect(reply_, &QNetworkReply::finished, this, [this, sha256] {
        if (reply_->error() == QNetworkReply::NoError) consume();
        else if (!cancelled_ && error_.isEmpty()) error_ = reply_->errorString();
        if (error_.isEmpty() && !cancelled_ && (out_.pos() != size_ || hash_.result().toHex() != sha256))
            error_ = QStringLiteral("更新包大小或 SHA-256 校验失败");
        if (cancelled_ || !error_.isEmpty()) out_.cancelWriting();
        if (!out_.commit() && error_.isEmpty() && !cancelled_) error_ = out_.errorString();
        reply_->deleteLater();
        reply_ = nullptr;
        emit finished(error_, cancelled_);
    });
}

void ArchiveDownload::consume()
{
    if (!error_.isEmpty() || cancelled_) return;
    const auto data = reply_->readAll();
    if (data.isEmpty()) return;
    if (data.size() > size_ - out_.pos() || out_.write(data) != data.size()) {
        error_ = QStringLiteral("更新包大小异常或写入失败");
        if (!reply_->isFinished()) reply_->abort();
        return;
    }
    hash_.addData(data);
    emit progress(out_.pos(), size_, out_.pos() * 1000 / qMax<qint64>(1, elapsed_.elapsed()));
}

void ArchiveDownload::cancel()
{
    if (reply_ && !reply_->isFinished()) {
        cancelled_ = true;
        reply_->abort();
    }
}
} // namespace updates
