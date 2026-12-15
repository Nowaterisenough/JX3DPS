#include "archive_download.h"
#include "github_feed.h"
#include "notes_dialog.h"
#include "update_session.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QNetworkReply>
#include <QPushButton>
#include <QCheckBox>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTextBrowser>
#include <QToolButton>
#include <QtTest>
#include <algorithm>

using namespace updates;

namespace {
// In-memory replies keep all tests independent of the network and of real update packages.
class Reply final : public QNetworkReply {
public:
    Reply(QNetworkRequest request, QByteArray body, QObject *parent) : QNetworkReply(parent), body_(std::move(body))
    {
        setRequest(request);
        setUrl(request.url());
        open(QIODevice::ReadOnly | QIODevice::Unbuffered);
        QTimer::singleShot(0, this, [this] {
            if (isFinished()) return;
            if (body_.isNull()) setError(ContentNotFoundError, "offline");
            else emit readyRead();
            if (!isFinished()) finish();
        });
    }
    void abort() override
    {
        if (isFinished()) return;
        setError(OperationCanceledError, "cancelled");
        finish();
    }
    qint64 bytesAvailable() const override { return body_.size() + QNetworkReply::bytesAvailable(); }
protected:
    qint64 readData(char *out, qint64 max) override
    {
        const auto n = qMin<qint64>(max, body_.size());
        if (!n) return -1;
        std::copy_n(body_.constData(), n, out);
        body_.remove(0, n);
        return n;
    }
private:
    void finish() { setFinished(true); emit finished(); }
    QByteArray body_;
};

class Network final : public QNetworkAccessManager {
public:
    QList<QByteArray> pending;
    QList<QUrl> urls;
protected:
    QNetworkReply *createRequest(Operation, const QNetworkRequest &request, QIODevice *) override
    {
        urls.append(request.url());
        return new Reply(request, pending.isEmpty() ? QByteArray() : pending.takeFirst(), this);
    }
};
} // namespace

class UpdateTests : public QObject {
    Q_OBJECT
private slots:
    void dateAndVersionRanges()
    {
        const auto now = QDateTime::fromString("2026-12-15T12:00:00Z", Qt::ISODate);
        QCOMPARE(GitHubFeed::cutoff("stable", now).toString(Qt::ISODate), "2026-12-11T00:00:00Z");
        QCOMPARE(GitHubFeed::cutoff("daily", now).toString(Qt::ISODate), "2026-12-14T20:00:00Z");
        QVERIFY(!GitHubFeed::cutoff("every", now).isValid());
        const History releases{{"v1.0.9", {}}, {"1.0.12", {}}, {"1.0.9", {}}, {"1.0.10", {}}, {"1.0.11-beta", {}}};
        auto range = selectRange(releases, "1.0.9", "1.0.12");
        QCOMPARE(range.size(), 2);
        QCOMPARE(range.first().version, "1.0.12");
        QCOMPARE(range.last().version, "1.0.10");
        QCOMPARE(selectRange(releases, {}, "1.0.10").size(), 1);
        QCOMPARE(selectRange(releases, {}, "1.0.10", 10).size(), 2);
        QCOMPARE(selectRange(releases, {}, "1.0.12", 1).size(), 2);
        QVERIFY(selectRange(releases, "1.0.12", "1.0.10").isEmpty());
    }

    void mergeAndEscape()
    {
        const auto r = parseMarkdown("1.0.3",
            "## CHANGELOG\n共 2 个非合并提交。 [完整差异](url)\n### Features（2）\n"
            "- **editor** · 折叠 by [@demo](url) in [`123abcd`](url)\n- 太虚剑意 <img src='x'>\n"
            "### 安装\n- 不应出现\n## 各心法批跑耗时\n- 忽略图表", {"各心法批跑耗时"});
        QCOMPARE(r.changes.size(), 2);
        QCOMPARE(r.changes.first().title, QStringLiteral("折叠"));
        QCOMPARE(r.changes.first().scope, "editor");
        History rows{r, parseMarkdown("1.0.2", "## 新功能\n- 折叠\n## Bug Fixes\n- 修复\n## 文档\n- 开发说明"),
                     parseMarkdown("1.0.1", "## 修复\n- 旧版问题")};
        const auto groups = groupChanges(parseFeed(serialize(rows)), {QStringLiteral("太虚剑意")});
        QCOMPARE(groups.size(), 3);
        QCOMPARE(groups[0].items.size(), 2);
        QVERIFY(groups[0].items.first().title.startsWith(QStringLiteral("太虚")));
        QCOMPARE(groups[0].items.last().version, "1.0.3");
        QVERIFY(groups.last().secondary);
        NotesDialog dlg({"1.0.1", "1.0.3", {}, {}, {}, {}, false});
        dlg.setHistory(rows);
        dlg.show();
        auto *text = dlg.findChild<QTextBrowser *>("releaseNotes");
        QVERIFY(text->toPlainText().contains(QStringLiteral("尚未安装")));
        QVERIFY(text->toPlainText().contains("<img src='x'>"));
        QVERIFY(!text->toHtml().contains("<img "));
        QVERIFY(!text->toPlainText().contains(QStringLiteral("开发说明")));
        dlg.findChild<QPushButton *>("notesOther")->click();
        QVERIFY(text->toPlainText().contains(QStringLiteral("开发说明")));
        dlg.setRange(10);
        QVERIFY(!text->toPlainText().contains(QStringLiteral("尚未安装")));
        QVERIFY(text->toPlainText().contains(QStringLiteral("旧版问题")));
        QVERIFY(!text->toPlainText().contains(QStringLiteral("折叠")));
        dlg.setHistory(rows, "offline", true);
        QVERIFY(dlg.findChild<QPushButton *>("notesRetry")->isVisible());
        QVERIFY(text->toPlainText().contains(QStringLiteral("旧版问题")));
    }

    void oncePerUpgrade()
    {
        QTemporaryDir temp;
        QSettings settings(temp.filePath("preferences.ini"), QSettings::IniFormat);
        const QDate day(2026, 12, 15);
        QVERIFY(!Session::start(settings, "v1.0.0", day).showOnce);
        settings.setValue("updates/confirmed", "1.0.2");
        QVERIFY(!Session::start(settings, "v1.0.2", day).showOnce);
        QCOMPARE(Session::start(settings, "1.0.2", day).after, "v1.0.0");
        settings.setValue("updates/when", "after");
        settings.setValue("updates/confirmed", "1.0.4");
        QVERIFY(Session::start(settings, "1.0.4", day).showOnce);
        QVERIFY(!Session::start(settings, "1.0.4", day).showOnce);
        settings.setValue("updates/quietDay", day);
        QVERIFY(!Session::start(settings, "1.0.5", day).showOnce);
        QVERIFY(Session::start(settings, "1.0.6", day.addDays(1)).showOnce);
        QVERIFY(!Session::start(settings, "1.0.1", day.addDays(1)).showOnce);
        settings.setValue("updates/when", "off");
        QVERIFY(!Session::start(settings, "1.0.9", day.addDays(1)).showOnce);
        const auto now = QDateTime::currentDateTimeUtc();
        QVERIFY(Session::downloadDue(now.addDays(-1), now));
        QVERIFY(!Session::downloadDue(now.addSecs(-60), now));
    }

    void feedAndFallback()
    {
        Network network;
        QTemporaryDir temp;
        auto path = temp.filePath("cache.json");
        GitHubFeed feed(network, "owner/project", path);
        network.pending << QByteArray() << QByteArray(R"([{"tag_name":"v1.0.4","prerelease":true},
            {"tag_name":"v1.0.5","draft":true},{"tag_name":"v1.0.3","body":"## Features\n- a"},
            {"tag_name":"v1.0.2","body":"## Fixes\n- b"}])");
        History rows;
        QString failure;
        int calls = 0;
        auto finished = [&](History result, QString error) { ++calls; rows = result; failure = error; };
        feed.notes("v1.0.3", finished);
        QTRY_COMPARE(calls, 1);
        QCOMPARE(rows.size(), 2);
        QCOMPARE(network.urls.first().path(), "/owner/project/releases/download/v1.0.3/changelog.json");
        QCOMPARE(network.urls.last().path(), "/repos/owner/project/releases");
        QVERIFY(failure.isEmpty());
        GitHubFeed cached(network, "owner/project", path);
        cached.notes("v1.0.3", finished);
        QCOMPARE(calls, 2);
        QCOMPARE(network.urls.size(), 2);
        cached.notes("v1.0.3", finished, true);
        QTRY_COMPARE(calls, 3);
        QVERIFY(!failure.isEmpty());
        QCOMPARE(rows.size(), 2);
        network.pending << serialize(rows);
        feed.notes("v1.0.3", finished, true);
        QTRY_COMPARE(calls, 4);
        QVERIFY(failure.isEmpty());
        QCOMPARE(network.urls.size(), 5);
    }

    void channelSelection()
    {
        Network network;
        GitHubFeed feed(network, "owner/project", {});
        network.pending << QByteArray(R"([
            {"tag_name":"1.0.12","published_at":"2020-01-01T00:00:00Z","prerelease":true},
            {"tag_name":"1.0.11","published_at":"2020-01-01T00:00:00Z","draft":true},
            {"tag_name":"1.0.15","published_at":"2099-01-01T00:00:00Z"},
            {"tag_name":"1.0.9","published_at":"2020-01-01T00:00:00Z"},
            {"tag_name":"1.0.10","published_at":"2019-01-01T00:00:00Z"}
        ])") << QByteArray("[]") << QByteArray(R"({"tag_name":"v1.0.21"})");
        int called = 0;
        QString version, error;
        auto done = [&](QJsonObject release, QString failure) {
            ++called;
            version = release.value("tag_name").toString();
            error = failure;
        };
        feed.check("stable", done);
        QTRY_COMPARE(called, 1);
        QCOMPARE(version, "1.0.10");
        feed.check("daily", done);
        QTRY_COMPARE(called, 2);
        QVERIFY(!error.isEmpty() && version.isEmpty());
        feed.check("every", done);
        QTRY_COMPARE(called, 3);
        QCOMPARE(version, "v1.0.21");
        QCOMPARE(network.urls.last().path(), "/repos/owner/project/releases/latest");
    }

    void previewAndConfirmationAreSeparate()
    {
        NotesDialog automatic({"1.0.2", "1.0.2", "1.0.1", {}, {}, {}, true});
        automatic.show();
        QVERIFY(automatic.findChild<QToolButton *>("notesRange")->isHidden());
        QSignalSpy quiet(&automatic, &NotesDialog::quietToday);
        automatic.findChild<QCheckBox *>()->click();
        QCOMPARE(quiet.size(), 1);
        NotesDialog restart({"1.0.1", "1.0.2", {}, {}, "Restart", {}, false});
        restart.show();
        auto *primary = restart.findChild<QPushButton *>("notesPrimary");
        QVERIFY(restart.findChild<QToolButton *>("notesRange")->isHidden());
        QSignalSpy accepted(&restart, &QDialog::accepted);
        restart.setActionEnabled(false);
        primary->click();
        QCOMPARE(accepted.size(), 0);
        restart.setActionEnabled(true);
        primary->click();
        QCOMPARE(accepted.size(), 1);
    }

    void verifiedArchive()
    {
        Network network;
        QTemporaryDir temp;
        const auto path = temp.filePath("file.bin");
        const auto hash = QCryptographicHash::hash("abc", QCryptographicHash::Sha256).toHex();
        ArchiveDownload job(network);
        QSignalSpy completed(&job, &ArchiveDownload::finished);
        const QUrl url("https://example.org/file");
        network.pending << "abc" << "bad" << "abcd" << "abc";
        job.start(url, path, 3, hash);
        QTRY_COMPARE(completed.size(), 1);
        QVERIFY(completed.first().first().toString().isEmpty());
        QVERIFY(ArchiveDownload::matches(path, 3, hash));
        for (int i = 2; i <= 3; ++i) {
            job.start(url, path, 3, hash);
            QTRY_COMPARE(completed.size(), i);
            QVERIFY(!completed.last().first().toString().isEmpty());
            QVERIFY(ArchiveDownload::matches(path, 3, hash));
        }
        job.start(url, path, 3, hash);
        job.cancel();
        QTRY_COMPARE(completed.size(), 4);
        QVERIFY(completed.last().last().toBool());
        QVERIFY(ArchiveDownload::matches(path, 3, hash));
    }
};

QTEST_MAIN(UpdateTests)
#include "update_tests.moc"
