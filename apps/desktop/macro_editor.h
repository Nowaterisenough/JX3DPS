#ifndef DESKTOP_MACRO_EDITOR_H
#define DESKTOP_MACRO_EDITOR_H

#include <QMap>

#include "controls/code_editor/code_editor.h"

#include "runtime_catalog.h"

class QCompleter;
class QStandardItemModel;

class MacroEditor : public CodeEditor
{
    Q_OBJECT

public:
    explicit MacroEditor(QWidget *parent = nullptr);
    void Complete();
    void ConvertItemCommands();
    void SetSpecialization(desktop::Specialization specialization);
    std::function<bool(const QString &)> itemEnabled;

signals:
    void SectionsChanged(const QMap<int, QString> &sections, bool hasOpener);

protected:
    void keyPressEvent(QKeyEvent *event) override;
    void inputMethodEvent(QInputMethodEvent *event) override;
    bool event(QEvent *event) override;
    QString TokenHelp(const QTextCursor &cursor) const override;

private:
    desktop::Specialization m_specialization = desktop::Specialization::TAI_XU;
    QCompleter             *m_completer      = nullptr;
    QStandardItemModel     *m_candidates;
    QMap<int, QString>      m_sections;
    int                     m_blockCount = 1;
    bool                    m_hasOpener = false;
    void                    UpdateSections(int position, int removed, int added);
    int                     m_revision = -1, m_position = -1, m_begin = 0, m_end = 0;
    void                    UpdateCompletion(bool requested);
    void                    InsertCompletion(const QModelIndex &index);
    QString                 ItemDescription(desktop::rt::Slot slot) const;
};

#endif
