#pragma once

#include "release_notes.h"
#include <QDialog>

class QCheckBox;
class QLabel;
class QPushButton;
class QTextBrowser;
class QToolButton;

namespace updates {
class NotesDialog final : public QDialog {
    Q_OBJECT
public:
    struct Options {
        QString current, target, after;
        QStringList interests;
        QString action; // Empty for read-only browsing.
        QString details;
        bool automatic = false;
    };
    explicit NotesDialog(Options options, QWidget *parent = nullptr);
    void setHistory(History history, const QString &message = {}, bool retry = false);
    void setRange(int before);
    void setActionEnabled(bool enabled, const QString &reason = {});

signals:
    void retryRequested();
    void detailsRequested(const QString &version);
    void quietToday(bool enabled);

protected:
    void mousePressEvent(QMouseEvent *event) override;

private:
    void render();
    Options options_;
    History history_;
    int before_ = 0;
    QString shownVersion_;
    QLabel *heading_, *message_;
    QTextBrowser *browser_;
    QToolButton *picker_;
    QPushButton *retry_, *expand_, *primary_;
};
} // namespace updates
