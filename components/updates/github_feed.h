#pragma once

#include "release_notes.h"
#include <QDateTime>
#include <QNetworkAccessManager>
#include <functional>

namespace updates {
// The repository, cache location and project-specific report headings belong to the host.
// Only check() returns release metadata. The notes feed never controls an executable URL.
class GitHubFeed final : public QObject {
public:
    using CheckResult = std::function<void(QJsonObject, QString)>;
    using NotesResult = std::function<void(History, QString)>;
    GitHubFeed(QNetworkAccessManager &network, QString repository, QString cacheFile,
               QStringList stopHeadings = {});
    QUrl page(const QString &tag = {}) const;
    void check(const QString &channel, CheckResult done);
    void notes(const QString &target, NotesResult done, bool refresh = false);
    History cached() const { return cached_; }
    static QDateTime cutoff(const QString &channel, QDateTime now);
private:
    using Response = std::function<void(QByteArray, QString)>;
    void get(const QUrl &url, int limit, Response done);
    void remember(const History &items);
    void historyPage(int page, const QString &target, int generation, History items, NotesResult done);
    QNetworkAccessManager &network_;
    QString repository_, cacheFile_;
    QStringList stopHeadings_;
    History cached_;
    int generation_ = 0;
};
} // namespace updates
