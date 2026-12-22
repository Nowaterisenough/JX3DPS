#include "macro_editor.h"
#include "game_icons.h"

#include <algorithm>
#include <string_view>

#include <QAbstractItemView>
#include <QCompleter>
#include <QInputMethodEvent>
#include <QKeyEvent>
#include <QLayout>
#include <QPlainTextDocumentLayout>
#include <QRegularExpression>
#include <QScrollBar>
#include <QStandardItemModel>
#include <QTextBlock>


namespace {
// Add leading to each visible source line without changing the document,
// undo stack, breakpoints or the mapping from cursor positions to line numbers.
class MacroLayout final : public QPlainTextDocumentLayout
{
public:
    explicit MacroLayout(MacroEditor *editor) : QPlainTextDocumentLayout(editor->document()), editor_(editor) {}

    QRectF blockBoundingRect(const QTextBlock &block) const override
    {
        auto bounds = QPlainTextDocumentLayout::blockBoundingRect(block);
        // The final paragraph already includes the document's bottom margin.
        if (block.isVisible() && block.next().isValid() && bounds.height() > 0) {
            const int pitch = std::clamp((editor_->viewport()->height() - 3) / 9, 19, 26);
            bounds.setHeight(std::max(bounds.height(), double(pitch)));
        }
        return bounds;
    }

private:
    MacroEditor *editor_;
};

enum class Scope
{
    NONE,
    COMMAND,
    CONDITION,
    SKILL,
    ACTION_REFERENCE,
    ITEM,
    SWITCH_TARGET,
    BUFF
};

struct Context
{
    Scope   scope = Scope::NONE;
    int     begin = 0, end = 0;
    QString prefix;
};

const QStringList Commands{ "/cast", "/fcast", "/scast", "/sfcast", "/use", "/switch" };
const QStringList BuffConditions{ "buff", "nobuff", "tbuff", "tnobuff", "bufftime", "tbufftime" };
const QStringList SkillConditions{ "cd", "skill_cd", "skill_notin_cd", "skill_energy", "last_skill", "notlast_skill" };

Context CompletionContext(const QString &text, int cursor)
{
    const auto RANGE = [&](Scope scope, int begin, int end) {
        while (begin < end && text[begin].isSpace()) {
            ++begin;
        }
        while (end > begin && text[end - 1].isSpace()) {
            --end;
        }
        if (cursor < begin || cursor > end) {
            return Context{};
        }
        return Context{ scope, begin, end, text.mid(begin, cursor - begin) };
    };
    int start = 0;
    while (start < text.size() && text[start].isSpace()) {
        ++start;
    }
    if (cursor < start || text.mid(start).startsWith('#') || text.mid(start).startsWith("//")) {
        return {};
    }
    int command_end = start;
    while (command_end < text.size() && !text[command_end].isSpace()) {
        ++command_end;
    }
    if (cursor <= command_end) {
        return RANGE(Scope::COMMAND, start, command_end);
    }
    const auto command = text.mid(start, command_end - start);
    if (!Commands.contains(command)) {
        return {};
    }
    int body = command_end;
    while (body < text.size() && text[body].isSpace()) {
        ++body;
    }
    if (body < text.size() && text[body] == '[') {
        const int CLOSE = text.indexOf(']', body);
        if (CLOSE < 0 || cursor <= CLOSE) {
            if (cursor <= body) {
                return {};
            }
            int begin = body + 1;
            for (int i = begin; i < cursor; ++i) {
                if (text[i] == '&' || text[i] == '|') {
                    begin = i + 1;
                }
            }
            int end = CLOSE < 0 ? static_cast<int>(text.size()) : CLOSE;
            for (int i = cursor; i < end; ++i) {
                if (text[i] == '&' || text[i] == '|') {
                    end = i;
                    break;
                }
            }
            int comparison = end;
            for (int i = begin; i < end; ++i) {
                if (QStringLiteral("<>=!").contains(text[i])) {
                    comparison = i;
                    break;
                }
            }
            int colon = text.indexOf(':', begin);
            if (colon < 0 || colon >= comparison) {
                colon = -1;
            }
            if (colon >= 0 && cursor > colon) {
                const auto KIND = text.mid(begin, colon - begin).trimmed();
                return RANGE(BuffConditions.contains(KIND)    ? Scope::BUFF
                             : SkillConditions.contains(KIND) ? Scope::ACTION_REFERENCE
                                                              : Scope::NONE,
                             colon + 1,
                             comparison);
            }
            auto context = RANGE(Scope::CONDITION, begin, colon >= 0 ? colon : comparison);
            // Include an existing colon when completing the condition keyword.
            if (colon >= 0) {
                context.end = colon + 1;
            }
            return context;
        }
        body = CLOSE + 1;
    }
    return RANGE(command == "/use" ? Scope::ITEM : command == "/switch" ? Scope::SWITCH_TARGET : Scope::SKILL,
                 body, static_cast<int>(text.size()));
}

QString Name(std::string_view text)
{
    return QString::fromUtf8(text.data(), static_cast<int>(text.size()));
}
} // namespace

MacroEditor::MacroEditor(QWidget *parent) : CodeEditor(parent)
{
    // One source line is always one visual line, including restored drafts and long URLs.
    setLineWrapMode(QPlainTextEdit::NoWrap);
    document()->setDocumentLayout(new MacroLayout(this));
    setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    horizontalScrollBar()->setObjectName(QStringLiteral("macroHorizontalScroll"));
    horizontalScrollBar()->setAccessibleName(tr("横向滚动循环宏"));
    m_completer  = new QCompleter(this);
    m_candidates = new QStandardItemModel(this);
    SetSyntaxType(CodeEditor::J_X3_MACRO);
    m_completer->setObjectName(QStringLiteral("macroCompleter"));
    m_completer->setWidget(this);
    m_completer->setModel(m_candidates);
    m_completer->setCompletionRole(Qt::UserRole);
    m_completer->setCompletionMode(QCompleter::UnfilteredPopupCompletion);
    m_completer->setMaxVisibleItems(8);
    m_completer->popup()->setFont(font());
    m_completer->popup()->setStyleSheet(QStringLiteral(
        "QAbstractItemView { background: #20252b; color: #d4d4d4; border: 1px solid #48515e; padding: 0; }"
        "QAbstractItemView::item { padding: 4px 8px; }"
        "QAbstractItemView::item:selected { background: #264f78; color: white; }"));
    connect(m_completer, QOverload<const QModelIndex &>::of(&QCompleter::activated), this, &MacroEditor::InsertCompletion);
    connect(this, &QPlainTextEdit::cursorPositionChanged, this, [this] {
        if (textCursor().position() != m_position) {
            m_completer->popup()->hide();
        }
    });
    connect(this, &QPlainTextEdit::textChanged, m_completer->popup(), &QWidget::hide);
    connect(document(), &QTextDocument::contentsChange, this, &MacroEditor::UpdateSections);
}

void MacroEditor::UpdateSections(int position, int removed, int added)
{
    if (!removed && !added) return;
    const auto headerName = [](const QString &text) -> QString {
        if (!QStringView(text).trimmed().startsWith(u"macro")) return {};
        static const QRegularExpression header(QStringLiteral(R"(^\s*macro[ \t]+([^\s\[\]]+)\s*$)"));
        return header.match(text).captured(1);
    };

    // In-place edits inside a body cannot move the other sections. The only special case is
    // a single blank body line, which has no fold arrow until it contains text.
    const auto block = document()->findBlock(position);
    if (blockCount() == m_blockCount && block.isValid() && position + added < block.position() + block.length()) {
        const int line = block.blockNumber() + 1;
        if (!m_sections.contains(line) && headerName(block.text()).isEmpty() &&
            (m_sections.isEmpty() || line > m_sections.firstKey())) {
            if (m_sections.contains(line - 1) && (line == blockCount() || m_sections.contains(line + 1)))
                SetFoldHeaders(m_sections.keys());
            return;
        }
    }

    m_blockCount = blockCount();
    QMap<int, QString> sections;
    bool opener = false;
    for (auto current = document()->begin(); current.isValid(); current = current.next()) {
        const auto text = current.text();
        const auto name = headerName(text);
        if (!name.isEmpty()) sections.insert(current.blockNumber() + 1, name);
        else if (sections.isEmpty() && QStringView(text).trimmed().startsWith(u'/')) opener = true;
    }
    // Replaced blocks can have identical line numbers but different fold anchors.
    SetFoldHeaders(sections.keys());
    opener = opener && !sections.isEmpty();
    if (sections == m_sections && opener == m_hasOpener) return;
    m_sections = std::move(sections);
    m_hasOpener = opener;
    emit SectionsChanged(m_sections, m_hasOpener);
}

void MacroEditor::SetSpecialization(desktop::Specialization specialization)
{
    m_specialization = specialization;
    m_completer->popup()->hide();
    m_candidates->clear();
}

void MacroEditor::Complete()
{
    if ((parentWidget() != nullptr) && (parentWidget()->layout() != nullptr)) {
        parentWidget()->layout()->activate();
    }
    UpdateCompletion(true);
}

void MacroEditor::ConvertItemCommands()
{
    if (isReadOnly()) return;
    const auto catalog = desktop::Describe(m_specialization);
    const auto [macro, errors] = desktop::rt::MacroCompiler::Compile(toPlainText().toStdString(),
                                                                    desktop::rt::CatalogMacroOptions(catalog));
    if (!errors.empty()) return;
    // Edit only the two tokens, so line numbers, conditions and breakpoints survive.
    QTextCursor edit(document());
    edit.beginEditBlock();
    for (size_t i = 0; i < macro.source.size(); ++i) {
        const auto &line = macro.program.lines[i];
        const auto item = catalog.ItemName(line.action_slot);
        if (line.command != desktop::rt::Command::CAST || item.empty()) continue;
        const auto &source = macro.source[i];
        const auto block = document()->findBlockByNumber(static_cast<int>(source.line) - 1);
        const auto text = block.text();
        const auto old = Name(source.action);
        const int command = block.position() + text.indexOf("/cast");
        const int action = block.position() + text.lastIndexOf(old);
        edit.setPosition(action);
        edit.setPosition(action + old.size(), QTextCursor::KeepAnchor);
        edit.insertText(Name(item));
        edit.setPosition(command);
        edit.setPosition(command + 5, QTextCursor::KeepAnchor);
        edit.insertText(QStringLiteral("/use"));
    }
    edit.endEditBlock();
}

QString MacroEditor::ItemDescription(desktop::rt::Slot slot) const
{
    const auto &school = desktop::School(m_specialization);
    const auto name = Name(school.Catalog().ItemName(slot));
    const auto kind = school.actions[slot].choice == desktop::rt::season50::WindPendant ? tr("腰坠特效") : tr("橙武");
    auto text = tr("%1 · 调息 %2 秒").arg(kind).arg(JX3DPS::FramesToSeconds(school.skills[slot].cooldown));
    if (itemEnabled) text += itemEnabled(name) ? tr(" · 已启用") : tr(" · 未启用，模拟时跳过");
    return text;
}

void MacroEditor::UpdateCompletion(bool requested)
{
    m_completer->popup()->hide();
    if (isReadOnly() || textCursor().hasSelection()) {
        return;
    }
    const auto CURSOR  = textCursor();
    const auto context = CompletionContext(CURSOR.block().text(), CURSOR.positionInBlock());
    if (context.scope == Scope::NONE || (!requested && context.prefix.isEmpty() &&
        context.scope != Scope::ITEM && context.scope != Scope::SWITCH_TARGET)) {
        return;
    }
    m_candidates->clear();
    const auto ADD = [&](const QString &insertion, const QString &description) {
        if (!insertion.startsWith(context.prefix, Qt::CaseInsensitive)) {
            return;
        }
        auto *item = new QStandardItem(insertion + QStringLiteral("    ") + description);
        item->setData(insertion, Qt::UserRole);
        item->setToolTip(description);
        m_candidates->appendRow(item);
    };
    const auto CATALOG = desktop::Describe(m_specialization);
    if (context.scope == Scope::COMMAND) {
        ADD("/cast", "每轮尝试施放");
        ADD("/use", "使用腰坠特效或当前心法的橙武");
        ADD("/fcast", "允许打断引导");
        ADD("/scast", "每场只执行一次；成功前阻止后续行");
        ADD("/sfcast", "每场只执行一次；允许打断引导");
        ADD("macro", "定义命名宏，例如 macro 起手");
        ADD("/switch", "切换到本文件中的另一个宏");
    } else if (context.scope == Scope::CONDITION) {
        for (const auto &resource : CATALOG.resources) {
            if (!resource.name.empty()) {
                ADD(desktop::Text(resource.name), QStringLiteral("当前心法资源"));
            }
        }
        for (const auto &kind : BuffConditions) {
            ADD(kind + ':',
                kind.endsWith("time")     ? "剩余秒数，例如 bufftime:增益名>1.5"
                : kind.contains("nobuff") ? "增益不存在，不带比较符"
                                          : "增益层数；buff:增益名 等价于 buff:增益名>0");
        }
        for (const auto &kind : SkillConditions) {
            ADD(kind + ':',
                kind.endsWith("last_skill") ? "上一技能名称，不带比较符"
                : kind == "skill_energy"    ? "技能充能，例如 skill_energy:紫气东来>0"
                                            : "剩余冷却秒数");
        }
        for (const auto &kind : { "qidian", "energy", "rage" }) {
            ADD(kind, "资源数量，需要比较符");
        }
        for (const auto &kind : { "life", "mana", "tlife" }) {
            ADD(kind, "0 至 1 的比例，需要比较符");
        }
        ADD("target_id", "当前主目标编号，从 1 开始。例如 target_id=2");
    } else if (context.scope == Scope::SWITCH_TARGET) {
        QString current;
        const auto next = m_sections.upperBound(CURSOR.blockNumber() + 1);
        if (next != m_sections.cbegin()) current = std::prev(next).value();
        for (auto it = m_sections.cbegin(); it != m_sections.cend(); ++it)
            if (it.value() != current) ADD(it.value(), tr("切换宏 · 第 %1 行").arg(it.key()));
    } else if (context.scope == Scope::ITEM) {
        for (const auto &item : CATALOG.items) ADD(Name(item.name), ItemDescription(item.slot));
    } else if (context.scope == Scope::SKILL || context.scope == Scope::ACTION_REFERENCE) {
        for (const auto SKILL : CATALOG.castable) {
            if (const auto item = CATALOG.ItemName(SKILL); !item.empty()) {
                if (context.scope == Scope::ACTION_REFERENCE) ADD(Name(item), ItemDescription(SKILL));
                continue;
            }
            ADD(Name(CATALOG.skills[SKILL].name), Name(CATALOG.skillAliases[SKILL]));
            if (CATALOG.skillAliases[SKILL] != CATALOG.skills[SKILL].name) ADD(Name(CATALOG.skillAliases[SKILL]), Name(CATALOG.skills[SKILL].name));
        }
    } else {
        for (std::size_t buff = 0; buff < CATALOG.buffs.size(); ++buff) {
            ADD(Name(CATALOG.buffs[buff].name), Name(CATALOG.buffAliases[buff]));
            if (CATALOG.buffAliases[buff] != CATALOG.buffs[buff].name) ADD(Name(CATALOG.buffAliases[buff]), Name(CATALOG.buffs[buff].name));
        }
    }
    if (m_candidates->rowCount() == 0) {
        return;
    }
    if (!requested && m_candidates->rowCount() == 1 && m_candidates->item(0)->data(Qt::UserRole).toString() == context.prefix)
    {
        return;
    }
    m_revision = document()->revision();
    m_position = CURSOR.position();
    m_begin    = CURSOR.block().position() + context.begin;
    m_end      = CURSOR.block().position() + context.end;
    m_completer->setCompletionPrefix({});
    auto rect = cursorRect();
    rect.translate(viewport()->pos());
    rect.setWidth(std::min(720, std::max(320, m_completer->popup()->sizeHintForColumn(0) + 24)));
    m_completer->complete(rect);
    m_completer->popup()->setCurrentIndex(m_completer->completionModel()->index(0, 0));
}

void MacroEditor::InsertCompletion(const QModelIndex &index)
{
    const auto INSERTION = index.data(Qt::UserRole).toString();
    if (isReadOnly() || INSERTION.isEmpty() || document()->revision() != m_revision || textCursor().position() != m_position)
    {
        return;
    }
    auto cursor = textCursor();
    cursor.beginEditBlock();
    cursor.setPosition(m_begin);
    cursor.setPosition(m_end, QTextCursor::KeepAnchor);
    cursor.insertText(INSERTION);
    cursor.endEditBlock();
    setTextCursor(cursor);
    m_completer->popup()->hide();
}

void MacroEditor::keyPressEvent(QKeyEvent *event)
{
    if (m_completer->popup()->isVisible()) {
        switch (event->key()) {
            case Qt::Key_Enter:
            case Qt::Key_Return:
            case Qt::Key_Tab:
                InsertCompletion(m_completer->popup()->currentIndex());
                event->accept();
                return;
            case Qt::Key_Escape:
                m_completer->popup()->hide();
                event->accept();
                return;
            case Qt::Key_Backtab: event->ignore(); return;
            default: break;
        }
    }
    if (event->key() == Qt::Key_Space && event->modifiers() == Qt::ControlModifier) {
        Complete();
        event->accept();
        return;
    }
    CodeEditor::keyPressEvent(event);
    if (!isReadOnly() && !(event->modifiers() & (Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier)) &&
        (!event->text().isEmpty() || event->key() == Qt::Key_Backspace))
    {
        UpdateCompletion(false);
    }
}

void MacroEditor::inputMethodEvent(QInputMethodEvent *event)
{
    CodeEditor::inputMethodEvent(event);
    if (!event->commitString().isEmpty()) {
        UpdateCompletion(false);
    } else {
        m_completer->popup()->hide();
    }
}

QString MacroEditor::TokenHelp(const QTextCursor &cursor) const
{
    const auto line = cursor.block().text();
    const auto token = CompletionContext(line, cursor.positionInBlock());
    if (token.scope != Scope::SKILL && token.scope != Scope::BUFF && token.scope != Scope::ITEM &&
        token.scope != Scope::ACTION_REFERENCE) return {};
    const auto value = line.mid(token.begin, token.end - token.begin);
    const auto catalog = desktop::Describe(m_specialization);
    const auto names = desktop::MacroOptions(m_specialization);
    const auto utf8 = value.toStdString();
    if (token.scope == Scope::BUFF) {
        const auto slot = names.resolve_buff(utf8);
        if (slot == desktop::rt::INVALID_SLOT) return {};
        const auto &buff = catalog.buffs[slot];
        return tr("%1 · 增益上限 %2 层").arg(Name(buff.name)).arg(buff.max_stacks);
    }
    const auto slot = token.scope == Scope::ITEM ? names.resolve_item(utf8) : names.resolve_skill(utf8);
    if (slot == desktop::rt::INVALID_SLOT) return {};
    if (const auto item = catalog.ItemName(slot); !item.empty()) {
        return tr("/use %1 · %2").arg(Name(item), ItemDescription(slot));
    }
    const auto &skill = catalog.skills[slot];
    const auto name = Name(skill.name);
    auto text = tr("%1 · 基础调息 %2 秒 · 公共调息 %3 秒")
        .arg(name).arg(JX3DPS::FramesToSeconds(skill.cooldown)).arg(JX3DPS::FramesToSeconds(skill.gcd));
    const auto description = desktop::GameDescription(m_specialization, name);
    if (!description.isEmpty()) text += '\n' + description;
    return text;
}

bool MacroEditor::event(QEvent *event)
{
    if ((m_completer != nullptr) && (event->type() == QEvent::ReadOnlyChange || event->type() == QEvent::Hide ||
                                     event->type() == QEvent::Move || event->type() == QEvent::Resize))
    {
        m_completer->popup()->hide();
    }
    return CodeEditor::event(event);
}
