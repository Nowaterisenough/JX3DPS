#pragma once

#include "archive_download.h"
#include "github_feed.h"
#include "notes_dialog.h"
#include "update_session.h"

#include <QPointer>
#include <QTimer>

namespace desktop {
struct DesktopRelease {
    QString tag, notes;
    QUrl package;
    QByteArray sha256;
    qint64 bytes = 0;
};

class ReleaseUpdater final : public QObject {
    Q_OBJECT
public:
    enum class State { Idle, Checking, Available, Downloading, Ready, Installing, Error };
    explicit ReleaseUpdater(QWidget *window);
    static QString Version();
    static QString BuildId();
    static QVersionNumber NumericVersion(QString tag);
    static DesktopRelease ReadRelease(const QJsonObject &json, const QString &build);
    void StartAutomaticChecks();
    void RefreshSettings(bool channelChanged = false);
    void Check(bool manual);
    void ShowNotes();
    void Act();
    void SetWorkActive(bool active);
    void SetInterests(const QStringList &words) { interests_ = words; }
    State state() const { return state_; }
    bool hasUpdate() const { return !release_.tag.isEmpty(); }
    bool workActive() const { return workActive_; }
    QString status() const { return status_; }
    QString actionText() const;

signals:
    void changed();

private:
    enum class Mode { Browse, Automatic, Offer, Restart };
    void ShowDialog(Mode mode);
    void LoadNotes(bool refresh);
    void Download();
    void Install();
    void SetState(State state, const QString &status);
    bool Packaged() const;
    QString ArchivePath() const;
    QWidget *window_;
    QNetworkAccessManager network_;
    updates::GitHubFeed feed_;
    updates::ArchiveDownload download_;
    updates::Session session_;
    QTimer clock_;
    DesktopRelease release_;
    QPointer<updates::NotesDialog> dialog_;
    Mode mode_ = Mode::Browse;
    QString channel_, status_, notesTarget_;
    QStringList interests_;
    State state_ = State::Idle;
    int checkGeneration_ = 0;
    bool manual_ = false, workActive_ = false, started_ = false;
};
} // namespace desktop
