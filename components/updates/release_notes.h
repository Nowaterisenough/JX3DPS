#pragma once

#include <QJsonObject>
#include <QStringList>
#include <QVersionNumber>

namespace updates {
struct Change {
    QString type, scope, title;
    bool breaking = false;
};
struct Release {
    QString version;
    QList<Change> changes;
};
using History = QList<Release>;

struct Item {
    QString title, version;
};
struct Section {
    QString name;
    QList<Item> items;
    bool secondary = false;
};

QVersionNumber numeric(const QString &tag);
QString displayVersion(const QString &tag);
QByteArray serialize(const History &history);
History parseFeed(const QByteArray &bytes);
Release parseMarkdown(const QString &version, const QString &body, const QStringList &stopHeadings = {});

// before == 0 selects (after, through], or just through on first run.
// Otherwise take through and up to 'before' older releases, not consecutive version numbers.
History selectRange(History releases, const QString &after, const QString &through, int before = 0);
QList<Section> groupChanges(const History &newestFirst, const QStringList &interests = {});
} // namespace updates
