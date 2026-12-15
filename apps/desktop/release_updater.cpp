#include "release_updater.h"
#include "portable_update.h"

#include <QApplication>
#include <QDesktopServices>
#include <QDir>
#include <QEventLoop>
#include <QFile>
#include <QJsonArray>
#include <QJsonObject>
#include <QLockFile>
#include <QMessageBox>
#include <QProcess>
#include <QProgressDialog>
#include <QRegularExpression>
#include <QSettings>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTimer>
#include <utility>

namespace desktop {
namespace {
const QString repository = QStringLiteral("Nowaterisenough/JX3DPS");
const QString releases = "https://github.com/" + repository + "/releases";

const QStringList reportHeadings{QStringLiteral("各构建版本性能对照"), QStringLiteral("各心法批跑耗时")};

QString CacheDir()
{
    return QStandardPaths::writableLocation(QStandardPaths::CacheLocation) + "/updates";
}

bool RunStep(const QString &program, const QStringList &args, QProgressDialog &progress, QString &error, QByteArray *output = nullptr)
{
    QProcess process;
    QEventLoop loop;
    QTimer timeout;
    timeout.setSingleShot(true);
    QObject::connect(&timeout, &QTimer::timeout, &process, &QProcess::kill);
    QObject::connect(&progress, &QProgressDialog::canceled, &process, &QProcess::kill);
    QObject::connect(&process, &QProcess::finished, &loop, &QEventLoop::quit);
    QObject::connect(&process, &QProcess::errorOccurred, &loop, [&](QProcess::ProcessError e) {
        if (e == QProcess::FailedToStart) loop.quit();
    });
    process.start(program, args);
    timeout.start(180000);
    if (process.state() != QProcess::NotRunning) loop.exec();
    if (progress.wasCanceled()) return false;
    if (process.error() == QProcess::FailedToStart || process.exitStatus() != QProcess::NormalExit || process.exitCode() != 0) {
        error = QStringLiteral("无法准备新版：%1").arg(process.readAllStandardError().trimmed().left(500));
        if (process.error() == QProcess::FailedToStart) error += process.errorString();
        return false;
    }
    if (output) *output = process.readAllStandardOutput().trimmed();
    return true;
}

bool PrepareUpdate(const DesktopRelease &release, const QString &archive, QWidget *parent,
                   const QString &payload, QString &error)
{
    QProgressDialog progress(QStringLiteral("正在解压已校验的更新包…"), QStringLiteral("取消"), 0, 0, parent);
    progress.setWindowTitle(QStringLiteral("软件更新"));
    progress.setWindowModality(Qt::WindowModal);
    progress.setMinimumDuration(0);
    progress.show();
#ifdef Q_OS_MACOS
    const QString tool = QStringLiteral("/usr/bin/ditto");
    const QStringList args{"-x", "-k", archive, payload};
#else
#ifdef Q_OS_WIN
    const QString tool = QDir(qEnvironmentVariable("SystemRoot")).filePath("System32/tar.exe");
#else
    const QString tool = QStringLiteral("/usr/bin/tar");
#endif
    const QStringList args{"-xf", archive, "-C", payload};
#endif
    if (!RunStep(tool, args, progress, error)) return false;
    progress.setLabelText(QStringLiteral("正在验证新版能否启动…"));
    QByteArray identity;
    if (!RunStep(PortableExecutable(payload), {"--update-identity"}, progress, error, &identity)) return false;
    if (identity != (release.tag + " " + ReleaseUpdater::BuildId()).toLatin1()) {
        error = QStringLiteral("压缩包中的版本或平台与发布信息不一致。"); return false;
    }
    return true;
}
} // namespace

QString ReleaseUpdater::Version() { return QStringLiteral(JX3DPS_RELEASE_TAG); }
QString ReleaseUpdater::BuildId() { return QStringLiteral(JX3DPS_BUILD_ID); }

QVersionNumber ReleaseUpdater::NumericVersion(QString tag)
{
    return updates::numeric(tag);
}

DesktopRelease ReleaseUpdater::ReadRelease(const QJsonObject &json, const QString &build)
{
    DesktopRelease release;
    const auto tag = json.value("tag_name").toString();
    if (json.value("draft").toBool() || json.value("prerelease").toBool() || NumericVersion(tag).isNull()) return release;
    release.tag = tag;
    release.notes = json.value("body").toString().trimmed();
    for (const auto &heading : reportHeadings)
        release.notes = release.notes.section("\n## " + heading, 0, 0).trimmed();
    const QString ext = build.startsWith("linux-") ? "tar.gz" : "zip";
    const QRegularExpression namePattern("^JX3DPS-" + QRegularExpression::escape(build) + "-[0-9]+(?:\\.[0-9]+)+\\." + QRegularExpression::escape(ext) + "$");
    static const QRegularExpression digestPattern("^sha256:[a-fA-F0-9]{64}$");
    for (const auto &entry : json.value("assets").toArray()) {
        const auto asset = entry.toObject();
        const auto name = asset.value("name").toString();
        const auto digest = asset.value("digest").toString();
        const QUrl url(asset.value("browser_download_url").toString());
        if (!namePattern.match(name).hasMatch() || url != QUrl(releases + "/download/" + tag + '/' + name) ||
            !digestPattern.match(digest).hasMatch() || asset.value("size").toInteger() <= 0 ||
            asset.value("size").toInteger() > 1024LL * 1024 * 1024) continue;
        release.package = url;
        release.sha256 = digest.mid(7).toLatin1().toLower();
        release.bytes = asset.value("size").toInteger();
        break;
    }
    return release;
}

ReleaseUpdater::ReleaseUpdater(QWidget *window)
    : QObject(window), window_(window),
      feed_(network_, repository, CacheDir() + "/changelog.json", reportHeadings),
      download_(network_)
{
    channel_ = QSettings().value("updates/channel", "every").toString();
    connect(&clock_, &QTimer::timeout, this, [this] { Check(false); });
    connect(&download_, &updates::ArchiveDownload::progress, this, [this](qint64 bytes, qint64 total, qint64 rate) {
        const auto locale = QLocale();
        SetState(State::Downloading, QStringLiteral("正在下载 %1 · %2% · %3 / %4 · %5/s")
            .arg(release_.tag).arg(bytes * 100 / total).arg(locale.formattedDataSize(bytes),
                locale.formattedDataSize(total), locale.formattedDataSize(rate)));
    });
    connect(&download_, &updates::ArchiveDownload::finished, this, [this](const QString &error, bool cancelled) {
        if (cancelled) {
            QSettings().setValue("updates/cancelled", release_.tag);
            SetState(State::Available, QStringLiteral("已取消下载 · %1").arg(release_.tag));
        } else if (!error.isEmpty()) {
            SetState(State::Error, QStringLiteral("更新失败 · %1").arg(error));
        } else {
            QSettings s;
            s.setValue("updates/fetchedAt", QDateTime::currentDateTimeUtc());
            s.remove("updates/cancelled");
            SetState(State::Ready, QStringLiteral("%1 已下载并通过校验").arg(release_.tag));
        }
    });
}

void ReleaseUpdater::SetState(State state, const QString &status)
{
    state_ = state;
    status_ = status;
    emit changed();
}

QString ReleaseUpdater::actionText() const
{
    switch (state_) {
    case State::Checking: return QStringLiteral("检查中…");
    case State::Downloading: return QStringLiteral("取消下载");
    case State::Installing: return QStringLiteral("正在准备…");
    case State::Ready: return workActive_ ? QStringLiteral("等待模拟或调试结束") : QStringLiteral("重启以更新");
    case State::Available: return Packaged() ? QStringLiteral("下载更新") : QStringLiteral("查看发布页");
    case State::Error: return QStringLiteral("重试");
    default: return QStringLiteral("检查更新");
    }
}

void ReleaseUpdater::StartAutomaticChecks()
{
    if (started_) return;
    started_ = true;
    QSettings s;
    session_ = updates::Session::start(s, Version(), QDate::currentDate());
    RefreshSettings();
    QTimer::singleShot(2000, this, [this] {
        if (clock_.isActive()) Check(false);
        if (session_.showOnce && !workActive_ && !QApplication::activeModalWidget() && !dialog_)
            ShowDialog(Mode::Automatic);
    });
}

void ReleaseUpdater::RefreshSettings(bool channelChanged)
{
    QSettings s;
    if (started_ && s.value("updates/autoCheck", true).toBool()) {
        const int minutes = s.value("updates/interval", 360).toInt();
        clock_.start(qBound(30, minutes, 1440) * 60000);
    } else clock_.stop();
    if (channelChanged) {
        ++checkGeneration_;
        channel_ = s.value("updates/channel", "every").toString();
        manual_ = false;
        release_ = {};
        SetState(State::Idle, QStringLiteral("已切换更新渠道"));
        if (clock_.isActive()) Check(false);
    } else if (clock_.isActive() && state_ == State::Available && Packaged() && s.value("updates/autoDownload", false).toBool() &&
               s.value("updates/cancelled").toString() != release_.tag &&
               updates::Session::downloadDue(s.value("updates/fetchedAt").toDateTime(), QDateTime::currentDateTimeUtc())) {
        Download();
    }
    emit changed();
}

bool ReleaseUpdater::Packaged() const
{
    return !release_.package.isEmpty() &&
           QFileInfo(PortableExecutable(PortableRoot().absolutePath())) == QFileInfo(QCoreApplication::applicationFilePath());
}

QString ReleaseUpdater::ArchivePath() const
{
    return CacheDir() + "/" + BuildId() + ".archive";
}

void ReleaseUpdater::Check(bool manual)
{
    if (state_ == State::Downloading || state_ == State::Installing || dialog_) return;
    const bool ready = state_ == State::Ready;
    if (!manual && ready && QSettings().value("updates/fetchedAt").toDateTime().addDays(3) > QDateTime::currentDateTimeUtc())
        return;
    manual_ |= manual;
    if (state_ == State::Checking) return;
    SetState(State::Checking, QStringLiteral("正在检查更新…"));
    const auto generation = ++checkGeneration_;
    feed_.check(channel_, [this, generation, ready](const QJsonObject &json, QString error) {
        if (generation != checkGeneration_) return;
        const bool show = std::exchange(manual_, false);
        const auto candidate = ReadRelease(json, BuildId());
        if (!error.isEmpty() || candidate.tag.isEmpty()) {
            if (error.isEmpty()) error = QStringLiteral("未找到正式版本");
            SetState(ready ? State::Ready : hasUpdate() ? State::Available : State::Error, QStringLiteral("检查失败 · %1").arg(error));
            return;
        }
        if (NumericVersion(candidate.tag) <= NumericVersion(Version())) {
            release_ = {};
            SetState(State::Idle, QStringLiteral("已是当前渠道最新版本"));
            return;
        }
        release_ = candidate;
        if (Packaged() && updates::ArchiveDownload::matches(ArchivePath(), release_.bytes, release_.sha256)) {
            SetState(State::Ready, QStringLiteral("%1 已下载并通过校验").arg(release_.tag));
        } else {
            SetState(State::Available, QStringLiteral("发现新版本 %1").arg(release_.tag));
        }
        // A manual check never starts a download or restart on its own. If the
        // user turned the preview off, leave the explicit action in the row.
        if (show) {
            if (QSettings().value("updates/when", "before").toString() == "before") Act();
        } else if (clock_.isActive()) RefreshSettings();
    });
}

void ReleaseUpdater::SetWorkActive(bool active)
{
    if (workActive_ == active) return;
    workActive_ = active;
    if (dialog_ && mode_ == Mode::Restart)
        dialog_->setActionEnabled(!active, active ? QStringLiteral("模拟或调试结束后可重启") : QString{});
    emit changed();
}

void ReleaseUpdater::Act()
{
    if (dialog_) { dialog_->raise(); return; }
    if (state_ == State::Downloading) { download_.cancel(); return; }
    if (state_ == State::Ready) {
        if (workActive_) return;
        if (QSettings().value("updates/when", "before").toString() == "before")
            ShowDialog(Mode::Restart);
        else if (QMessageBox::question(window_, QStringLiteral("重启以更新"),
                     QStringLiteral("安装 %1 并重新启动工作台？").arg(release_.tag),
                     QMessageBox::Yes | QMessageBox::Cancel, QMessageBox::Cancel) == QMessageBox::Yes)
            Install();
        return;
    }
    if (state_ == State::Available || (state_ == State::Error && hasUpdate())) {
        if (QSettings().value("updates/when", "before").toString() == "before") ShowDialog(Mode::Offer);
        else if (Packaged()) Download();
        else QDesktopServices::openUrl(feed_.page(release_.tag));
        return;
    }
    Check(true);
}

void ReleaseUpdater::ShowNotes()
{
    ShowDialog(Mode::Browse);
}

void ReleaseUpdater::ShowDialog(Mode mode)
{
    if (dialog_) { dialog_->raise(); return; }
    mode_ = mode;
    notesTarget_ = hasUpdate() && mode != Mode::Automatic ? release_.tag : Version();
    updates::NotesDialog::Options o;
    o.current = Version();
    o.target = notesTarget_;
    o.after = session_.after;
    o.automatic = mode == Mode::Automatic;
    o.interests = interests_;
    o.details = QStringLiteral("性能对比");
    if (mode == Mode::Restart) o.action = QStringLiteral("重启以更新");
    if (mode == Mode::Offer) o.action = Packaged() ? QStringLiteral("下载更新包") : QStringLiteral("查看发布页");
    auto *dialog = new updates::NotesDialog(o, window_);
    dialog_ = dialog;
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    connect(dialog, &updates::NotesDialog::retryRequested, this, [this] { LoadNotes(true); });
    connect(dialog, &updates::NotesDialog::detailsRequested, this, [this](const QString &tag) {
        auto url = feed_.page(tag);
        url.setFragment(QStringLiteral("各心法批跑耗时"));
        QDesktopServices::openUrl(url);
    });
    connect(dialog, &updates::NotesDialog::quietToday, this, [](bool quiet) {
        if (quiet) QSettings().setValue("updates/quietDay", QDate::currentDate());
        else QSettings().remove("updates/quietDay");
    });
    connect(dialog, &QDialog::finished, this, [this, mode](int result) {
        dialog_.clear();
        if (result != QDialog::Accepted || release_.tag != notesTarget_) return;
        if (mode == Mode::Restart) Install();
        if (mode == Mode::Offer) {
            if (Packaged()) Download();
            else QDesktopServices::openUrl(feed_.page(release_.tag));
        }
    });
    if (!o.automatic) dialog->open();
    LoadNotes(false);
}

void ReleaseUpdater::LoadNotes(bool refresh)
{
    const QPointer<updates::NotesDialog> target = dialog_;
    updates::History fallback;
    if (release_.tag == notesTarget_ && !release_.notes.isEmpty())
        fallback.append(updates::parseMarkdown(release_.tag, release_.notes, reportHeadings));
    target->setHistory(fallback + feed_.cached(), QStringLiteral("正在读取更新内容…"));
    feed_.notes(notesTarget_, [this, target, fallback](updates::History history, QString error) {
        if (!target || target != dialog_) return;
        if (!fallback.isEmpty() && (history.isEmpty() || history.first().version != notesTarget_))
            history.prepend(fallback.first());
        if (mode_ == Mode::Automatic && !target->isVisible()) {
            const auto list = updates::selectRange(history, session_.after, Version());
            if (list.isEmpty() || updates::groupChanges(list).isEmpty() || workActive_ || QApplication::activeModalWidget() ||
                QSettings().value("updates/when", "before").toString() == "off") {
                target->reject();
                return;
            }
            target->open();
        }
        const bool failed = !error.isEmpty();
        if (failed && !history.isEmpty()) error = QStringLiteral("历史记录获取失败，显示已有内容 · ") + error;
        target->setHistory(history, error, failed);
    }, refresh);
}

void ReleaseUpdater::Download()
{
    if (!Packaged() || download_.active()) return;
    if (!QDir().mkpath(CacheDir())) {
        SetState(State::Error, QStringLiteral("无法创建更新缓存目录"));
        return;
    }
    SetState(State::Downloading, QStringLiteral("正在下载 %1…").arg(release_.tag));
    download_.start(release_.package, ArchivePath(), release_.bytes, release_.sha256);
}

void ReleaseUpdater::Install()
{
    if (workActive_ || state_ != State::Ready || !Packaged()) return;
    if (!updates::ArchiveDownload::matches(ArchivePath(), release_.bytes, release_.sha256)) {
        SetState(State::Error, QStringLiteral("更新包已变化，请重新下载"));
        return;
    }
    const auto root = PortableRoot();
    QLockFile lock(root.filePath(".jx3dps-update.lock"));
    if (!lock.tryLock()) {
        SetState(State::Ready, QStringLiteral("请确认程序目录可写，且其他工作台没有正在更新"));
        return;
    }
    QTemporaryDir stage(root.filePath(".jx3dps-update-XXXXXX"));
    if (!stage.isValid() || !QDir(stage.path()).mkdir("payload")) {
        SetState(State::Ready, QStringLiteral("无法在程序目录创建临时文件夹"));
        return;
    }
    SetState(State::Installing, QStringLiteral("正在验证新版程序…"));
    const QString payload = stage.filePath("payload");
    QString error;
    if (!PrepareUpdate(release_, ArchivePath(), window_, payload, error) || workActive_) {
        SetState(State::Ready, error.isEmpty() ? QStringLiteral("安装已暂停，可稍后重试") : error);
        return;
    }
    if (!QProcess::startDetached(PortableExecutable(payload), {"--replace-portable", QCoreApplication::applicationFilePath(),
                                                              QString::number(QCoreApplication::applicationPid())}, stage.path())) {
        SetState(State::Ready, QStringLiteral("无法启动新版程序，可稍后重试"));
        return;
    }
    stage.setAutoRemove(false);
    QSettings().setValue("updates/confirmed", release_.tag);
    QFile::remove(ArchivePath());
    window_->close();
}
} // namespace desktop
