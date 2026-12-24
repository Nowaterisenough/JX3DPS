#include <QJsonDocument>
#include "workbench.h"
#include "overview.h"
#include "raid/raid_page.h"
#include "encounter_panel.h"
#include "release_updater.h"

#include <algorithm>
#include <ranges>
#include <string_view>

#include <QCryptographicHash>
#include <QAbstractSpinBox>
#include <QAction>
#include <QApplication>
#include <QClipboard>
#include <QCloseEvent>
#include <QComboBox>
#include <QDialog>
#include <QDesktopServices>
#include <QUrl>
#include <QElapsedTimer>
#include <QFileDialog>
#include <QFileInfo>
#include <QGridLayout>
#include <QGroupBox>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMessageBox>
#include <QPainter>
#include <QPointer>
#include <QProgressBar>
#include <QPushButton>
#include <QRegularExpression>
#include <QSaveFile>
#include <QScrollArea>
#include <QSettings>
#include <QShortcut>
#include <QSignalBlocker>
#include <QSortFilterProxyModel>
#include <QSplitter>
#include <QStackedWidget>
#include <QStyle>
#include <QTableWidget>
#include <QTabWidget>
#include <QTextBlock>
#include <QTextBrowser>
#include <QTimer>
#include <QToolBar>
#include <QToolButton>
#include <QVBoxLayout>
#include <QWidgetAction>

#include "code_editor/code_editor.h"
#include "code_editor/debug_toolbar.h"
#include "code_editor/simulation_toolbar.h"
#include "controls/player_state_panel/player_state_panel.h"
#include "controls/theme/header_group_box.h"
#include "controls/theme/text_combo_box.h"
#include "controls/theme/magpie_shell.h"
#include "controls/theme/magpie_check_button.h"
#include "controls/theme/segmented_tabs.h"
#include "controls/theme/workbench_theme.h"
#include "controls/timeline/timeline.h"

#include "batch_worker.h"
#include "application_log.h"
#include "combat_event_model.h"
#include "buff_panel.h"
#include "debug_session.h"
#include "diagnostics.h"
#include "game_attributes.h"
#include "game_icons.h"
#include "history_panel.h"
#include "macro_editor.h"
#include "macro_search_bar.h"
#include "macro_trace_panel.h"
#include "resources.h"
#include "results_panel.h"
#include "simulation_options.h"

namespace rt = JX3DPS::runtime;

namespace {
QString Name(std::string_view text)
{
    return QString::fromUtf8(text.data(), static_cast<int>(text.size()));
}

QTableWidget *Table(const QStringList &headers, QWidget *parent)
{
    auto *table = new QTableWidget(0, headers.size(), parent);
    table->setHorizontalHeaderLabels(headers);
    table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table->setSelectionBehavior(QAbstractItemView::SelectRows);
    table->setAlternatingRowColors(true);
    table->setShowGrid(false);
    table->verticalHeader()->hide();
    table->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
    table->horizontalHeader()->setStretchLastSection(true);
    return table;
}

QString MacroHelp(desktop::Specialization specialization)
{
    const auto CATALOG = desktop::Describe(specialization);
    const auto defaultSource = desktop::DefaultMacro(specialization);
    QString example;
    for (const auto &line : defaultSource.split('\n')) {
        if (line.startsWith("/cast ")) example = line.section(' ', -1);
    }
    QString html = QStringLiteral(
        "<h2>宏与断点调试</h2><p>/cast 每轮尝试施放；/fcast 允许打断引导；"
        "/scast 与 /sfcast 每场只成功执行一次，成功前会阻止后续行。</p>"
        "<p>条件支持 &amp;（且）、|（或）、&lt;、&lt;=、=、!=、&gt;、&gt;=。以 # 开头的整行为注释。</p>"
        "<p>buff:玄门 与 buff:玄门&gt;0 等价。nobuff 表示不存在，tbuff / tnobuff 查询目标。"
        "bufftime、tbufftime 与 skill_cd 使用秒；调试器展示参与计算的帧数（每秒 16 帧）。</p>"
        "<p>qidian（气点）、energy（能量）、rage（怒气）使用整数；life、mana、tlife 使用 0 至 1 的比例。"
        "skill_energy 查询充能，last_skill 查询上次技能。</p>"
        "<p>在「战斗时间轴」安排转火。target_id 按目标列表从 1 开始编号。"
        "<code>/switch [target_id=2] 小怪</code> 在切到第二个目标后改用「小怪」宏段。"
        "切换宏段本身不会切换目标，tlife 和 tbuff 查询当前主目标。</p>"
        "<h3>操作</h3><p>点击行号设置断点，再开启“断点调试”。拖动浮窗左侧手柄可移动，双击手柄回到顶部中央。</p>"
        "<p>F5 运行到断点或结束，F6 暂停。可直接按 F10 执行一行、F11 执行一个条件或动作、Shift+F11 执行本轮。"
        "%1 重新调试并在首条宏前暂停，Shift+F5 停止并关闭浮窗。调试期间宏与配置锁定。</p>"
        "<p>Ctrl+Space 打开补全，回车或 Tab 插入；Ctrl+F 查找，Ctrl+H 替换，F3 / Shift+F3 定位。"
        "调试期间仍可查找。</p><p>单次记录与调试使用所选随机种子的第一场战斗；批量模拟保留汇总结果。</p>"
        "<h3>起手与常规循环</h3><p>用 <code>macro 名称</code> 分段，每场从第一段开始。"
        "<code>/switch 名称</code> 立即切换到目标宏，保留资源、冷却和增益。也可写成 "
        "<code>/switch [tlife&lt;0.5] 斩杀</code>。未切换时只重复当前段。宏名不可重复或包含空格。</p>"
        "<pre>macro 起手\n/use 风·灭虚\n/switch 常规循环\n\nmacro 常规循环\n/cast %2</pre>"
        "<p>编辑时可用宏名下拉框定位代码，不改变起始宏。点宏名左侧的箭头可折叠或展开一段，"
        "「编辑」菜单可折叠或展开全部。查找或调试到隐藏行时会自动展开。</p>"
        "<p>调试时底部显示实际切换路径，末尾高亮的是当前宏。悬停查看切换帧和来源行。"
        "/scast 和 /sfcast 在同一场里切回原宏时不会重置。</p>"
        "<h3>主动装备</h3><p>输入 /use 和空格，选择腰坠特效名或本心法的橙武名。支持与 /cast 相同的条件，"
        "例如 <code>/use [tlife&lt;0.5] 风·灭虚</code>。穿上对应的特效腰坠或橙武即可使用，卸下后自动跳过该行。</p>")
        .arg(QKeySequence(DebugToolbar::RestartKey).toString(QKeySequence::NativeText), example.toHtmlEscaped());
    html.prepend(QStringLiteral("<p><b>%1 · 苍生铸世 50 级</b></p>").arg(desktop::ClassName(specialization)));
    for (const auto &item : CATALOG.items) {
        html += QStringLiteral("<p><code>/use %1</code>　调息 %2 秒</p>")
                    .arg(Name(item.name).toHtmlEscaped()).arg(JX3DPS::FramesToSeconds(CATALOG.skills[item.slot].cooldown));
    }
    html += QStringLiteral("<h3>当前心法技能（中文名 / 拼音别名）</h3><table>");
    html += QStringLiteral("<tr><th>招式</th><th>宏名称</th></tr>");

    for (const auto slot : CATALOG.castable) {
        if (!CATALOG.ItemName(slot).empty()) continue;
        html += QStringLiteral("<tr><td>%1</td><td>%2</td></tr>").arg(Name(CATALOG.skills[slot].name), Name(CATALOG.skillAliases[slot]));
    }
    html += QStringLiteral("</table><h3>增益名称（可用于宏）</h3><table>");
    for (std::size_t slot = 0; slot < CATALOG.buffs.size(); ++slot) {
        html += QStringLiteral("<tr><td>%1</td><td>%2</td></tr>").arg(Name(CATALOG.buffs[slot].name), Name(CATALOG.buffAliases[slot]));
    }
    html += QStringLiteral("</table><h3>当前心法默认宏</h3><pre>") +
            desktop::Text(desktop::School(specialization).default_macro).toHtmlEscaped() + QStringLiteral("</pre>");
    return html;
}
} // namespace

struct Workbench::Impl
{
    Workbench              *window;
    desktop::ReleaseUpdater updater;
    desktop::MagpieShell   *shell;
    desktop::RaidPage      *raidPage = nullptr;
    QWidget                *homePage;
    QWidget                *homeEditor;
    QScrollArea            *configurationScroll;
    QGridLayout            *body;
    QWidget                *runControls;
    desktop::ResultOverview *outputPanel;
    QWidget                *comparison;
    QFrame                 *skillCard;
    QFrame                 *encounter;
    desktop::SkillBreakdown *breakdown;
    QToolBar               *traceTools;
    QLabel                 *traceHint;
    QWidget                *statusBar;
    QWidget                *runBar;
    QWidget                *settingsPage;
    QWidget                *aboutPage;
    QLabel                 *emptyReport;
    CodeEditor             *editor;
    rt::MacroProgram        checkedMacro;
    QString                 accentSheet;
    QPointer<QWidget>       focusedControl;
    QMetaObject::Connection focusObserver;
    QToolButton            *recordButton;
    QComboBox              *macroNavigator;
    MacroPathLabel         *macroPath;
    MacroSearchBar         *search;
    SimulationOptions      *options;
    SimulationToolbar      *simToolbar;
    QToolButton            *debugToggle;
    QToolButton            *focusEditor;
    DebugToolbar           *debugToolbar;
    DebugSession           *debugSession;
    Timeline               *timeline;
    HistoryPanel           *history;
    PlayerStatePanel       *statePanel;
    QTextBrowser           *inspector;
    QTextBrowser           *help;
    QListWidget            *breakpointList;
    QTabWidget             *debugTabs;
    QSplitter              *macroSplit;
    QLabel                 *debugPosition;
    desktop::Specialization documentClass = desktop::Specialization::TAI_XU;

    struct Draft
    {
        QString    text, path;
        bool       modified = false;
        QList<int> breakpoints;
    };

    std::vector<std::optional<Draft>> drafts = std::vector<std::optional<Draft>>(desktop::rt::season50::Books().size());
    QTableView                         *eventsTable;
    QTableWidget                       *problems;
    ResultsPanel                       *results;
    QComboBox                          *runPicker;
    QLabel                             *runPickerLabel;
    BuffPanel                          *buffs;
    MacroTracePanel                    *macroSteps;
    QTabWidget                         *views;
    QDialog                            *analysisDialog;
    QWidget                            *editorPage;
    QLabel                             *macroStatus;
    QStringList                         macroItems;
    bool                                checkingMacro = false;
    bool                                staleResult = false;
    bool                                hasBatchResult = false;
    QJsonObject                         lastInputs;
    QString                             lastMacro;
    QDialog                            *helpDialog;
    QLabel                             *result;
    QToolButton                        *documentLabel;
    QProgressBar                       *progress;
    QPushButton                        *cancel;
    QTimer                             *progressTimer;
    QTimer                              noticeTimer;
    enum class Status { Notice, Activity, Error, MacroError, FlowError, SeedError };
    Status                              statusKind = Status::Notice;
    QPointer<BatchWorker>               batch;
    QAction                            *traceAction;
    QAction                            *hotspotAction;
    QAction                            *exportAction;
    QAction                            *openAction;
    QAction                            *newAction;
    QAction                            *completeAction;
    CombatEventModel                    eventModel;
    QSortFilterProxyModel               filteredEvents;
    QComboBox                          *targetPicker;
    QAction                            *targetPickerAction;
    const CombatEvents                 &events = eventModel.Events();
    QHash<int, QPixmap>                 skillIcons;
    QString                             filePath;
    rt::BatchOptions                    activeOptions;
    QElapsedTimer                       elapsed;
    bool                                cancelling = false;
    bool                                closing    = false;
    bool                                recordedFight = false;

    explicit Impl(Workbench *host) : window(host), updater(host)
    {
        auto *central = window->ContentWidget();
        central->setObjectName(QStringLiteral("workbenchContent"));
        auto *root = new QVBoxLayout(central);
        root->setContentsMargins(0, 0, 0, 0);
        root->setSpacing(0);
        shell = new desktop::MagpieShell(central);
        window->SetupDefaultTitleBar(shell->navigation);
        auto *badge = new QToolButton(shell->navigation);
        badge->setObjectName("updateBadge");
        badge->setStyleSheet(QStringLiteral("QToolButton { background:#323347; border:none; color:#b8c2ff; font-weight:600; }"
                                            "QToolButton:hover { background:#40435a; }"));
        badge->hide();
        if (!window->findChild<QWidget *>("windowTitleBar")) {
            auto *name = new QLabel(QStringLiteral("JX3DPS"));
            name->setStyleSheet("font-size:19px; font-weight:700; padding-left:18px;");
            shell->navigation->left->addWidget(name);
        }
        shell->navigation->left->addWidget(badge, 0, Qt::AlignVCenter);
        shell->navigation->left->addSpacing(12);
        window->AddIgnoreWidget(badge);
        QObject::connect(badge, &QToolButton::clicked, &updater, [this] {
            if (updater.state() == desktop::ReleaseUpdater::State::Downloading || updater.workActive())
                updater.ShowNotes();
            else updater.Act();
        });
        QObject::connect(&updater, &desktop::ReleaseUpdater::changed, badge, [this, badge] {
            using State = desktop::ReleaseUpdater::State;
            badge->setVisible(updater.hasUpdate() && updater.state() != State::Checking &&
                              updater.state() != State::Installing && QSettings().value("updates/badge", true).toBool());
            badge->setToolTip(updater.status());
            badge->setText(updater.state() == State::Ready ? QStringLiteral("更新就绪") :
                           updater.state() == State::Downloading ? QStringLiteral("下载中") : QStringLiteral("更新"));
        });
        root->addWidget(shell);
        homePage = new QWidget(central);
        homePage->setObjectName(QStringLiteral("simulationPage"));
        body = new QGridLayout(homePage);
        body->setContentsMargins(0, 0, 0, 0);
        body->setSpacing(12);
        body->setColumnStretch(0, 23);
        body->setColumnStretch(1, 41);
        body->setColumnStretch(2, 36);
        body->setRowStretch(1, 53);
        body->setRowStretch(2, 47);
        shell->pages->addWidget(homePage);
        configurationScroll = new QScrollArea(homePage);
        configurationScroll->setObjectName(QStringLiteral("configurationScroll"));
        configurationScroll->setFrameShape(QFrame::NoFrame);
        configurationScroll->setWidgetResizable(true);
        configurationScroll->setMinimumWidth(276);
        configurationScroll->setMaximumWidth(362);
        options = new SimulationOptions;
        configurationScroll->setWidget(options);
        comparison = options->TakeComparison(homePage);
        body->addWidget(configurationScroll, 0, 0, 3, 1);
        body->addWidget(comparison, 1, 1);
        auto *run_bar = runBar = new QFrame;
        run_bar->setObjectName("runBar");
        auto *bar = new QHBoxLayout(run_bar);
        bar->setContentsMargins(0, 0, 0, 0);
        options->AttachRunBar(run_bar);
        runControls = new QWidget(run_bar);
        runControls->setObjectName("runControls");
        auto *run_controls = new QHBoxLayout(runControls);
        run_controls->setContentsMargins(0, 0, 0, 0);
        run_controls->setSpacing(8);
        bar->addWidget(runControls);
        debugPosition = new QLabel(run_bar);
        debugPosition->setObjectName("debugPosition");
        debugPosition->setStyleSheet(QStringLiteral("color: #82c8ff; font-size: 13px;"));
        bar->addWidget(debugPosition, 0, Qt::AlignRight);
        run_bar->setFixedHeight(42);

        options->setObjectName(QStringLiteral("simulationOptions"));
        options->setStyleSheet(QStringLiteral("QWidget { font-size: 13px; }"
                                              "QWidget#simulationOptions { background: transparent; }"
                                              "QComboBox, QSpinBox, QDoubleSpinBox, QLineEdit { min-height: 20px; padding: 1px 6px; }"
                                              "QLineEdit { placeholder-text-color: #56565f; }"));
        auto configuration_font = options->font();
        configuration_font.setPixelSize(13);
        configuration_font.setWeight(QFont::Normal);
        options->setFont(configuration_font);
        options->setMinimumSize(250, 0);
        options->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Ignored);
        homeEditor = new QWidget(homePage);
        homeEditor->setMinimumWidth(280);
        auto *home_editor_layout = new QVBoxLayout(homeEditor);
        home_editor_layout->setContentsMargins(0, 0, 0, 0);
        body->addWidget(homeEditor, 2, 1);
        auto action = [&](const QString &label, const char *name, const QKeySequence &shortcut, auto callback) {
            auto *item = new QAction(label, window);
            item->setObjectName(QString::fromLatin1(name));
            item->setShortcut(shortcut);
            window->addAction(item);
            QObject::connect(item, &QAction::triggered, window, callback);
            return item;
        };
        newAction  = action(QStringLiteral("新建"), "newMacro", QKeySequence::New, [this] { NewMacro(); });
        openAction = action(QStringLiteral("打开"), "openMacro", QKeySequence::Open, [this] { OpenMacro(); });
        auto *save = action(QStringLiteral("保存"), "saveMacro", QKeySequence::Save, [this] { SaveMacro(false); });
        auto *save_as = action(QStringLiteral("另存为"), "saveMacroAs", QKeySequence::SaveAs, [this] { SaveMacro(true); });
        auto *check = action(QStringLiteral("检查宏"), "checkMacro", QKeySequence(Qt::CTRL | Qt::Key_Return), [this] {
            CheckMacro();
        });
        traceAction = action(QStringLiteral("单场运行"), "singleTrace", {}, [this] { StartBatch(true); });
        exportAction = action(QStringLiteral("导出伤害 CSV"), "exportTrace", {}, [this] { ExportTrace(); });
        exportAction->setEnabled(false);
        auto *clear_breakpoints =
            action(QStringLiteral("清除断点"), "clearBreakpoints", {}, [this] { editor->ClearAllBreakpoints(); });

        using desktop::card::Symbol;
        editorPage = new QGroupBox;
        editorPage->setObjectName("macroPanel");
        editorPage->setAccessibleName(tr("循环宏"));
        desktop::card::SetFont(editorPage);
        auto *editor_layout = new QVBoxLayout(editorPage);
        editor_layout->setContentsMargins(0, 0, 0, 0);
        editor_layout->setSpacing(0);
        auto *heading = new QFrame(editorPage);
        heading->setObjectName("groupHeaderActions");
        heading->setFixedHeight(43);
        heading->setStyleSheet("QFrame#groupHeaderActions{border:0;border-bottom:1px solid #2a2f36;}");
        auto *macro_header = new QHBoxLayout(heading);
        macro_header->setContentsMargins(18, 0, 12, 0);
        macro_header->setSpacing(0);
        desktop::card::Title(macro_header, Symbol::Terminal, tr("循环宏"));
        editor_layout->addWidget(heading);
        const auto iconButton = [](QWidget *parent, const char *name, const QString &label, Symbol symbol) {
            auto *button = new QToolButton(parent);
            button->setObjectName(name);
            button->setProperty("cardAction", true);
            button->setAccessibleName(label);
            button->setToolTip(label);
            button->setIcon(desktop::card::Icon(symbol));
            button->setIconSize({17, 17});
            button->setFixedSize(32, 28);
            return button;
        };
        auto *restore = iconButton(heading, "restoreMacro", tr("恢复默认宏"), Symbol::Reset);
        QObject::connect(restore, &QToolButton::clicked, newAction, &QAction::trigger);
        QObject::connect(newAction, &QAction::enabledChanged, restore, &QWidget::setEnabled);
        auto *copy = iconButton(heading, "copyMacro", tr("复制宏"), Symbol::Copy);
        QObject::connect(copy, &QToolButton::clicked, window, [this, copy] {
            QApplication::clipboard()->setText(editor->toPlainText());
            copy->setIcon(desktop::card::Icon(Symbol::Check, desktop::theme::AccentColor(copy)));
            QTimer::singleShot(1100, copy, [copy] { copy->setIcon(desktop::card::Icon(Symbol::Copy)); });
        });
        focusEditor = iconButton(heading, "focusMacro", tr("专注编辑"), Symbol::Expand);
        focusEditor->setCheckable(true);
        QObject::connect(focusEditor, &QToolButton::toggled, window, [this](bool focus) {
            LayoutEditor(focus || simToolbar->IsDebugModeEnabled());
            focusEditor->setIcon(desktop::card::Icon(focus ? Symbol::Collapse : Symbol::Expand));
            focusEditor->setToolTip(focus ? tr("退出专注编辑") : tr("专注编辑"));
            focusEditor->setAccessibleName(focusEditor->toolTip());
            editor->setFocus();
            UpdateControls();
        });
        home_editor_layout->addWidget(editorPage, 1);
        outputPanel = new desktop::ResultOverview(homePage);
        body->addWidget(outputPanel, 1, 2);
        auto *document_info = new QFrame(editorPage);
        document_info->setObjectName("macroFooter");
        document_info->setFixedHeight(32);
        document_info->setStyleSheet("QFrame#macroFooter{border:0;border-top:1px solid #2a2f36;}");
        auto *document_info_layout = new QHBoxLayout(document_info);
        document_info_layout->setContentsMargins(17, 0, 17, 0);
        document_info_layout->setSpacing(5);
        documentLabel = new QToolButton(document_info);
        documentLabel->setObjectName("macroFiles");
        documentLabel->setProperty("cardAction", true);
        documentLabel->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
        documentLabel->setIconSize({14, 14});
        documentLabel->setPopupMode(QToolButton::InstantPopup);
        documentLabel->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Fixed);
        auto *file_menu = new QMenu(documentLabel);
        file_menu->addActions({newAction, openAction, save, save_as});
        documentLabel->setMenu(file_menu);
        document_info_layout->addWidget(documentLabel);
        auto *more = iconButton(document_info, "macroMore", tr("编辑与检查"), Symbol::More);
        more->setPopupMode(QToolButton::InstantPopup);
        auto *menu = new QMenu(more);
        more->setMenu(menu);
        menu->addAction(check);
        menu->addSeparator();
        auto *open_help = iconButton(document_info, "openMacroHelp", tr("宏语法"), Symbol::Help);
        for (auto *button : {more, open_help}) {
            button->setIconSize({15, 15});
            button->setFixedSize(23, 23);
        }
        macroNavigator = new desktop::TextComboBox(document_info);
        macroNavigator->setObjectName(QStringLiteral("macroNavigator"));
        macroNavigator->setAccessibleName(QStringLiteral("当前宏"));
        macroNavigator->setToolTip(QStringLiteral("跳到宏定义。每场仍从第一段开始，战斗中用 /switch 切换。"));
        macroNavigator->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
        macroNavigator->setFixedWidth(150);
        macroNavigator->hide();
        document_info_layout->addWidget(macroNavigator);
        macroPath = new MacroPathLabel(document_info);
        macroPath->hide();
        document_info_layout->addWidget(macroPath, 1);
        auto *macro_editor = new MacroEditor(editorPage);
        macro_editor->itemEnabled = [this](const QString &name) { return options->IsItemEnabled(name); };
        editor             = macro_editor;
        QObject::connect(macro_editor, &MacroEditor::SectionsChanged, window, [this](const auto &sections, bool opener) {
            macroNavigator->clear();
            if (opener) macroNavigator->addItem(QStringLiteral("起始段"), 1);
            for (auto it = sections.cbegin(); it != sections.cend(); ++it) {
                macroNavigator->addItem(it.value(), it.key());
                macroNavigator->setItemData(macroNavigator->count() - 1, it.value(), Qt::ToolTipRole);
            }
            UpdateMacroHeader();
            SelectMacroAt(editor->isReadOnly() ? editor->GetCurrentDebugLine() : editor->textCursor().blockNumber() + 1);
        });
        QObject::connect(macroNavigator, &QComboBox::activated, editor, [this](int index) {
            const auto block = editor->document()->findBlockByNumber(macroNavigator->itemData(index).toInt() - 1);
            if (!block.isValid() || editor->isReadOnly()) return;
            if (editor->IsFolded(block.blockNumber() + 1)) editor->ToggleFold(block.blockNumber() + 1);
            editor->setTextCursor(QTextCursor(block));
            editor->centerCursor();
            editor->setFocus();
        });
        QObject::connect(editor, &QPlainTextEdit::cursorPositionChanged, editor, [this] {
            if (!editor->isReadOnly()) SelectMacroAt(editor->textCursor().blockNumber() + 1);
        });
        editor->setObjectName(QStringLiteral("macroEditor"));
        auto codeFont = Resources::MonoFont();
#if defined(Q_OS_MACOS)
        codeFont.setFamilies({"Menlo", "Monaco", "PingFang SC"});
#else
        codeFont.setFamilies({"Consolas", "Monaco", "Microsoft YaHei"});
#endif
        codeFont.setPixelSize(13);
        editor->setFont(codeFont);
        editor->document()->setDefaultFont(codeFont);
        editor->SetCurrentLineColor(QColor("#182029"));
        editor->setStyleSheet("QPlainTextEdit#macroEditor {background:#12161b; border:0; padding:3px 0 0; border-radius:0; color:#edf1f6;}");
        editor->SetSyntaxType(CodeEditor::J_X3_MACRO);
        search = new MacroSearchBar(editor, editorPage);
        editor_layout->addWidget(search);
        macroSplit = new QSplitter(Qt::Vertical, editorPage);
        macroSplit->setObjectName(QStringLiteral("macroDebugSplitter"));
        macroSplit->setChildrenCollapsible(false);
        editor->setMinimumHeight(95);
        macroSplit->addWidget(editor);
        editor_layout->addWidget(macroSplit, 1);
        auto *find     = action(QStringLiteral("查找"), "findMacro", QKeySequence::Find, [this] {
            // A visible filter belongs to the current page. Never move away from it to search a hidden macro.
            for (auto *name : {"searchSettings", "searchAbout", "skillFilter", "buffFilter"}) {
                auto *field = window->findChild<QLineEdit *>(QString::fromLatin1(name));
                if (!field || !field->isVisible()) continue;
                field->setFocus(Qt::ShortcutFocusReason);
                field->selectAll();
                return;
            }
            ShowEditor();
            search->Open();
        });
        auto *replace  = action(QStringLiteral("替换"), "replaceMacro", QKeySequence(Qt::CTRL | Qt::Key_H), [this] {
            ShowEditor();
            search->Open(true);
        });
        completeAction = action(QStringLiteral("代码补全"), "completeMacro", {}, [this, macro_editor] {
            ShowEditor();
            macro_editor->setFocus();
            macro_editor->Complete();
        });
        menu->addActions({ find, replace, completeAction });
        auto *collapseMacros = menu->addAction(QStringLiteral("折叠所有宏"));
        auto *expandMacros = menu->addAction(QStringLiteral("展开所有宏"));
        collapseMacros->setObjectName(QStringLiteral("collapseMacros"));
        expandMacros->setObjectName(QStringLiteral("expandMacros"));
        QObject::connect(collapseMacros, &QAction::triggered, editor, [this] { editor->SetAllFolded(true); });
        QObject::connect(expandMacros, &QAction::triggered, editor, [this] { editor->SetAllFolded(false); });
        QObject::connect(menu, &QMenu::aboutToShow, editor, [this, collapseMacros, expandMacros] {
            collapseMacros->setVisible(editor->HasFoldRegions());
            expandMacros->setVisible(editor->HasFoldRegions());
        });
        auto *convertItems = menu->addAction(QStringLiteral("将旧装备指令改为 /use"));
        convertItems->setObjectName(QStringLiteral("convertItemCommands"));
        QObject::connect(convertItems, &QAction::triggered, macro_editor, &MacroEditor::ConvertItemCommands);
        QObject::connect(menu, &QMenu::aboutToShow, macro_editor, [convertItems, macro_editor] {
            convertItems->setEnabled(!macro_editor->isReadOnly());
        });
        helpDialog = new QDialog(window);
        helpDialog->setObjectName(QStringLiteral("macroHelpDialog"));
        helpDialog->setModal(false);
        helpDialog->setWindowTitle(QStringLiteral("宏语法与调试帮助"));
        helpDialog->resize(760, 620);
        auto *help_layout = new QVBoxLayout(helpDialog);
        help              = new QTextBrowser(helpDialog);
        help->setObjectName(QStringLiteral("macroHelpBrowser"));
        help_layout->addWidget(help);
        QObject::connect(open_help, &QToolButton::clicked, window, [this] { ShowMacroHelp(); });
        problems = Table({ QStringLiteral("宏行"), QStringLiteral("说明") }, editorPage);
        problems->setObjectName(QStringLiteral("macroProblems"));
        problems->setMaximumHeight(135);
        problems->hide();
        editor_layout->addWidget(problems);
        macroStatus = new QLabel(document_info);
        macroStatus->setObjectName("macroStatus");
        macroStatus->setTextFormat(Qt::PlainText);
        macroStatus->setStyleSheet("color:#ef978f;font-size:12px;");
        macroStatus->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
        document_info_layout->addWidget(macroStatus, 1);
        document_info_layout->addStretch();
        document_info_layout->addWidget(open_help);
        document_info_layout->addWidget(more);
        auto *lines = new QLabel;
        lines->setObjectName("macroLineCount");
        lines->setProperty("cardHint", true);
        document_info_layout->addWidget(lines);
        const auto updateLines = [lines](int n) { lines->setText(tr("%1 行").arg(n)); };
        QObject::connect(editor, &QPlainTextEdit::blockCountChanged, lines, updateLines);
        updateLines(editor->blockCount());
        editor_layout->addWidget(document_info);

        simToolbar = new SimulationToolbar(runControls);
        simToolbar->setObjectName(QStringLiteral("simulationToolbar"));
        simToolbar->setMinimumWidth(108);
        simToolbar->setMaximumWidth(140);
        debugToggle = simToolbar->findChild<QToolButton *>(QStringLiteral("debugButton"));
        debugToggle->setText(tr("调试"));
        debugToggle->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
        debugToggle->setIconSize({16,16});
        debugToggle->setFixedSize(63, 28);
        macro_header->addWidget(debugToggle);
        macro_header->addSpacing(6);
        macro_header->addWidget(restore);
        macro_header->addWidget(copy);
        macro_header->addWidget(focusEditor);
        // One command strip for both the normal and the focused editor.
        auto *auto_gain = new desktop::MagpieCheckButton;
        auto_gain->setObjectName("calculateInlineGains");
        auto_gain->setDefaultAction(options->GainsAction());
        auto_gain->setAccessibleName(QStringLiteral("模拟时自动计算属性收益"));

        hotspotAction = new QAction(QStringLiteral("性能采样"), window);
        hotspotAction->setObjectName(QStringLiteral("collectFightHotspots"));
        hotspotAction->setCheckable(true);
        hotspotAction->setToolTip(QStringLiteral("模拟时采集线程调用栈和阶段耗时，在结果分析中查看性能热点。"));
        auto *hotspot_button = new desktop::MagpieCheckButton;
        hotspot_button->setObjectName("samplePerformance");
        hotspot_button->setDefaultAction(hotspotAction);
        auto *runMenu = new QMenu(runControls);
        runMenu->setObjectName("executionOptions");
        for (auto *button : {auto_gain, hotspot_button}) {
            auto *option = new QWidgetAction(runMenu);
            option->setDefaultWidget(button);
            runMenu->addAction(option);
        }
        options->SetRunMenu(runMenu);
        auto *record = recordButton = new QToolButton;
        record->setObjectName("singleTraceButton");
        record->setDefaultAction(traceAction);
        record->setToolTip(QStringLiteral("只运行一场并打开战斗回放，保留工作台上次批跑的秒伤和收益。"));
        run_controls->addWidget(record);
        run_controls->addWidget(simToolbar);

        skillCard = new QFrame(homePage);
        skillCard->setObjectName("skillCard");
        body->addWidget(skillCard, 2, 2);
        desktop::card::SetFont(skillCard);
        auto *skillLayout = new QVBoxLayout(skillCard);
        skillLayout->setContentsMargins(18, 0, 18, 9);
        skillLayout->setSpacing(0);
        auto *skillTitle = new QHBoxLayout;
        skillTitle->setSpacing(0);
        desktop::card::Title(skillTitle, desktop::card::Symbol::Pie, tr("技能伤害"));
        auto *all = new QToolButton;
        all->setProperty("cardAction", true);
        all->setIcon(desktop::card::Icon(desktop::card::Symbol::Arrow));
        all->setIconSize({14, 14});
        all->setLayoutDirection(Qt::RightToLeft);
        all->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
        all->setText(tr("查看全部"));
        all->setFixedSize(72, 28);
        skillTitle->addWidget(all);
        skillTitle->addStrut(48);
        skillLayout->addLayout(skillTitle);
        breakdown = new desktop::SkillBreakdown(skillCard);
        skillLayout->addWidget(breakdown, 1);
        QObject::connect(all, &QToolButton::clicked, window, [this] { Navigate("skills"); });
        encounter = new desktop::EncounterPanel(options, homePage);
        body->addWidget(encounter, 0, 1, 1, 2);

        analysisDialog = new QDialog(window);
        analysisDialog->setWindowFlags(Qt::Widget);
        analysisDialog->setObjectName(QStringLiteral("resultAnalysis"));
        analysisDialog->setWindowTitle(QStringLiteral("结果分析"));
        shell->pages->addWidget(analysisDialog);
        auto *analysis_layout = new QVBoxLayout(analysisDialog);
        analysis_layout->setContentsMargins(0, 0, 0, 0);
        analysis_layout->setSpacing(0);
        emptyReport = new QLabel(analysisDialog);
        emptyReport->setObjectName("emptyReport");
        emptyReport->setAlignment(Qt::AlignCenter);
        emptyReport->setWordWrap(true);
        emptyReport->setProperty("muted", true);
        analysis_layout->addWidget(emptyReport, 1);
        traceTools = new QToolBar;
        traceTools->setObjectName("replayTools");
        traceHint = new QLabel;
        traceHint->setObjectName("traceSummary");
        traceHint->setProperty("muted", true);
        traceHint->setContentsMargins(0, 0, 10, 0);
        traceTools->addWidget(traceHint);
        targetPicker = new desktop::TextComboBox;
        targetPicker->setObjectName("damageTargetPicker");
        targetPicker->setAccessibleName(QStringLiteral("按伤害目标筛选"));
        targetPicker->setToolTip(QStringLiteral("按实际命中的目标筛选。导出范围跟随筛选。"));
        targetPicker->setFixedWidth(154);
        targetPicker->addItem(QStringLiteral("全部目标"));
        targetPickerAction = traceTools->addWidget(targetPicker);
        targetPickerAction->setVisible(false);
        traceTools->addAction(exportAction);
        shell->headerLayout->addWidget(traceTools);
        views = new desktop::SegmentedTabs(analysisDialog);
        views->setObjectName(QStringLiteral("analysisViews"));
        analysis_layout->addWidget(views, 1);
        auto *timeline_page = new QWidget(views);
        timeline_page->setObjectName(QStringLiteral("timelinePage"));
        auto *timeline_layout = new QVBoxLayout(timeline_page);
        timeline_layout->setContentsMargins(0, 0, 0, 0);
        auto *timeline_tools = new QToolBar(timeline_page);
        timeline_layout->addWidget(timeline_tools);
        auto *timeline_scroll = new QScrollArea(timeline_page);
        timeline_scroll->setObjectName(QStringLiteral("timelineScroll"));
        timeline_scroll->setWidgetResizable(true);
        timeline_scroll->setFrameShape(QFrame::NoFrame);
        timeline = new Timeline;
        timeline->setObjectName(QStringLiteral("combatTimeline"));
        timeline->setMinimumHeight(210);
        timeline_scroll->setWidget(timeline);
        auto *timeline_split = new QSplitter(Qt::Horizontal);
        timeline_split->setChildrenCollapsible(false);
        timeline_split->addWidget(timeline_scroll);
        history = new HistoryPanel;
        timeline_split->addWidget(history);
        timeline_split->setStretchFactor(0, 1);
        timeline_split->setSizes({ 900, 290 });
        timeline_layout->addWidget(timeline_split, 1);
        QObject::connect(timeline, &Timeline::CursorTimeChanged, history, &HistoryPanel::Inspect);
        timeline_tools->addSeparator();
        timeline_tools->addWidget(new QLabel(QStringLiteral("点击密集区放大 · 点击图标查看同帧伤害 · 拖动平移")));
        QObject::connect(timeline_tools->addAction(QStringLiteral("放大")), &QAction::triggered, timeline, &Timeline::ZoomIn);
        QObject::connect(timeline_tools->addAction(QStringLiteral("缩小")), &QAction::triggered, timeline, &Timeline::ZoomOut);
        QObject::connect(timeline_tools->addAction(QStringLiteral("适应全程")), &QAction::triggered, timeline, &Timeline::ResetZoom);
        eventsTable = new QTableView(views);
        eventsTable->setObjectName(QStringLiteral("damageEvents"));
        filteredEvents.setSourceModel(&eventModel);
        filteredEvents.setFilterKeyColumn(CombatEventModel::TargetColumn);
        eventsTable->setModel(&filteredEvents);
        eventsTable->hideColumn(CombatEventModel::TargetColumn);
        eventsTable->horizontalHeader()->moveSection(CombatEventModel::TargetColumn, 3);
        QObject::connect(targetPicker, &QComboBox::currentIndexChanged, window, [this](int index) {
            const auto name = targetPicker->itemData(index).toString();
            filteredEvents.setFilterRegularExpression(name.isEmpty() ? QString{} :
                QRegularExpression::anchoredPattern(QRegularExpression::escape(name)));
            UpdateReport();
        });
        eventsTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
        eventsTable->setSelectionBehavior(QAbstractItemView::SelectRows);
        eventsTable->setAlternatingRowColors(true);
        eventsTable->setShowGrid(false);
        eventsTable->verticalHeader()->hide();
        eventsTable->verticalHeader()->setDefaultSectionSize(31);
        eventsTable->horizontalHeader()->setDefaultSectionSize(114);
        eventsTable->horizontalHeader()->setSectionResizeMode(2, QHeaderView::Stretch);
        eventsTable->setColumnWidth(3, 146);
        views->addTab(timeline_page, QStringLiteral("时间轴"));
        views->addTab(eventsTable, QStringLiteral("伤害事件"));
        results = new ResultsPanel(views);
        views->addTab(results, QStringLiteral("模拟统计"));
        buffs = new BuffPanel(views);
        views->addTab(buffs, QStringLiteral("增益分析"));
        views->tabBar()->hide();
        runPicker = new desktop::TextComboBox;
        runPicker->setObjectName("resultRunPicker");
        runPicker->setAccessibleName(QStringLiteral("查看运行记录"));
        runPicker->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
        runPicker->setFixedWidth(350);
        runPicker->setCursor(Qt::PointingHandCursor);
        runPickerLabel = new QLabel(QStringLiteral("查看记录"));
        runPickerLabel->setProperty("muted", true);
        runPickerLabel->setBuddy(runPicker);
        runPickerLabel->hide();
        runPicker->hide();
        shell->headerLayout->addWidget(runPickerLabel);
        shell->headerLayout->addWidget(runPicker);
        results->UseWorkspaceNavigation(runPicker);
        views->setCurrentWidget(results);

        debugSession = new DebugSession(window);
        debugToolbar = new DebugToolbar(window);
        debugToolbar->setObjectName(QStringLiteral("macroDebugToolbar"));
        debugToolbar->SetAnchorWidget(run_bar);
        const auto DEBUG_ACTION =
            [&](const QString &text, const char *name, QStyle::StandardPixmap icon, const QString &tip, auto callback) {
                auto *item = action(text, name, {}, callback);
                item->setIcon(window->style()->standardIcon(icon));
                item->setToolTip(tip);
            };
        DEBUG_ACTION(QStringLiteral("开始调试"), "debugStart", QStyle::SP_MediaPlay, QStringLiteral("开始调试，在首条宏前暂停"), [this] {
            StartDebug();
        });
        DEBUG_ACTION(QStringLiteral("继续"), "debugContinue", QStyle::SP_MediaPlay, QStringLiteral("继续至断点或结束（F5）"), [this] {
            ContinueDebug();
        });
        DEBUG_ACTION(QStringLiteral("暂停"), "debugPause", QStyle::SP_MediaPause, QStringLiteral("暂停（F6）"), [this] {
            debugSession->Pause();
        });
        DEBUG_ACTION(QStringLiteral("执行一行"), "debugStepOver", QStyle::SP_MediaSkipForward, QStringLiteral("执行一行（F10）"), [this] {
            Step(1);
        });
        DEBUG_ACTION(QStringLiteral("条件 / 动作"), "debugStepInto", QStyle::SP_ArrowDown, QStringLiteral("执行一个条件或动作（F11）"), [this] {
            Step(0);
        });
        DEBUG_ACTION(QStringLiteral("执行本轮"), "debugStepOut", QStyle::SP_MediaSeekForward, QStringLiteral("执行本轮宏（Shift+F11）"), [this] {
            Step(2);
        });
        DEBUG_ACTION(QStringLiteral("重新调试"), "debugRestart", QStyle::SP_BrowserReload, QStringLiteral("重新调试当前宏"), [this] {
            StartDebug();
        });
        DEBUG_ACTION(QStringLiteral("停止"), "debugStop", QStyle::SP_MediaStop, QStringLiteral("停止调试（Shift+F5）"), [this] {
            debugToggle->setChecked(false);
        });
        debugTabs = new desktop::SegmentedTabs(macroSplit);
        debugTabs->setObjectName(QStringLiteral("debugTabs"));
        debugTabs->setMinimumHeight(300);
        macroSplit->addWidget(debugTabs);
        macroSplit->setStretchFactor(0, 3);
        macroSplit->setStretchFactor(1, 2);
        macroSplit->setSizes({ 400, 270 });
        inspector = new QTextBrowser(debugTabs);
        inspector->setObjectName(QStringLiteral("debugInspector"));
        inspector->setPlaceholderText(QStringLiteral("用浮窗或 F10 逐行执行，F11 查看单个条件或动作。"));
        debugTabs->addTab(inspector, QStringLiteral("运行状态"));
        macroSteps = new MacroTracePanel(debugTabs);
        debugTabs->addTab(macroSteps, QStringLiteral("执行轨迹"));
        auto *player_page = new QScrollArea(debugTabs);
        player_page->setFrameShape(QFrame::NoFrame);
        player_page->setWidgetResizable(true);
        statePanel = new PlayerStatePanel;
        player_page->setWidget(statePanel);
        debugTabs->addTab(player_page, QStringLiteral("玩家与目标"));
        auto *breakpoint_page   = new QWidget(debugTabs);
        auto *breakpoint_layout = new QVBoxLayout(breakpoint_page);
        breakpointList          = new QListWidget(breakpoint_page);
        breakpointList->setObjectName(QStringLiteral("breakpointList"));
        breakpoint_layout->addWidget(breakpointList);
        auto *clear_button = new QToolButton(breakpoint_page);
        clear_button->setDefaultAction(clear_breakpoints);
        breakpoint_layout->addWidget(clear_button);
        debugTabs->addTab(breakpoint_page, QStringLiteral("断点"));
        const auto UPDATE_BREAKPOINTS = [this] {
            breakpointList->clear();
            auto lines = editor->GetBreakpoints().values();
            std::sort(lines.begin(), lines.end());
            for (const int LINE : lines) {
                auto *item = new QListWidgetItem(
                    QStringLiteral("第 %1 行 · %2").arg(LINE).arg(editor->document()->findBlockByNumber(LINE - 1).text()),
                    breakpointList);
                item->setData(Qt::UserRole, LINE);
            }
        };
        QObject::connect(editor, &CodeEditor::BreakpointAdded, window, UPDATE_BREAKPOINTS);
        QObject::connect(editor, &CodeEditor::BreakpointRemoved, window, UPDATE_BREAKPOINTS);
        QObject::connect(breakpointList, &QListWidget::itemActivated, window, [this](QListWidgetItem *item) {
            const int line = item->data(Qt::UserRole).toInt();
            editor->RevealLine(line);
            editor->setTextCursor(QTextCursor(editor->document()->findBlockByNumber(line - 1)));
            editor->centerCursor();
        });
        QObject::connect(macroSteps, &MacroTracePanel::SourceRequested, window, [this](const QString &source, int line) {
            if (editor->toPlainText() != source) {
                ShowStatus(QStringLiteral("此记录属于先前的宏；修改后无法定位原代码，请重新调试当前宏。"), Status::Error);
                return;
            }
            const auto BLOCK = editor->document()->findBlockByNumber(line - 1);
            if (!BLOCK.isValid()) {
                return;
            }
            ShowEditor();
            editor->RevealLine(line);
            editor->setTextCursor(QTextCursor(BLOCK));
            editor->centerCursor();
            editor->setFocus();
        });
        QObject::connect(buffs, &BuffPanel::CoverageChanged, timeline, [this] {
            timeline->SetBuffs(buffs->TimelineBuffs());
        });
        QObject::connect(buffs, &BuffPanel::DamageRequested, window, [this](quint32 sequence) {
            const auto hit = std::lower_bound(events.cbegin(), events.cend(), sequence, [](const CombatEvent &event, quint32 value) {
                return event.sequence < value;
            });
            if (hit == events.cend()) {
                ShowStatus(QStringLiteral("此增益变化后尚未记录伤害事件。"));
                return;
            }
            const int ROW = static_cast<int>(hit - events.cbegin());
            targetPicker->setCurrentIndex(0);
            ShowAnalysis(eventsTable);
            eventsTable->selectRow(ROW);
            eventsTable->scrollTo(filteredEvents.index(ROW, 0));
        });
        QObject::connect(analysisDialog, &QDialog::finished, window, [this] { ShowEditor(); });

        result = new QLabel(central);
        result->setTextFormat(Qt::PlainText);
        result->setObjectName(QStringLiteral("simulationResult"));
        result->setWordWrap(false);
        result->setFixedHeight(26);
        result->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
        result->setTextInteractionFlags(Qt::TextSelectableByMouse);
        result->setStyleSheet(QStringLiteral("color: #92929d; font-size: 12px; padding: 3px;"));
        // A running batch uses the space of the disabled toolbar. On other pages the
        // same controls float over the workspace, never participating in its size hint.
        statusBar = new QFrame(shell->pages);
        statusBar->setObjectName(QStringLiteral("workspaceStatus"));
        auto *status = new QHBoxLayout(statusBar);
        statusBar->setStyleSheet(QStringLiteral(
            "QFrame#workspaceStatus { background: #232327; border: 1px solid #414149; border-radius: 10px; }"));
        status->setContentsMargins(12, 4, 10, 4);
        status->setSpacing(12);
        status->addWidget(result, 1);
        progress = new QProgressBar(central);
        progress->setObjectName(QStringLiteral("batchProgress"));
        progress->setRange(0, 1000);
        progress->setValue(0);
        progress->setFixedWidth(190);
        progress->setFixedHeight(18);
        progress->hide();
        cancel = new QPushButton(QStringLiteral("取消模拟"), central);
        cancel->setObjectName(QStringLiteral("cancelBatch"));
        cancel->setEnabled(false);
        cancel->hide();
        status->addWidget(progress);
        status->addWidget(cancel);
        statusBar->hide();
        noticeTimer.setSingleShot(true);
        QObject::connect(&noticeTimer, &QTimer::timeout, window, [this] { ShowStatus({}); });
        progressTimer = new QTimer(window);
        progressTimer->setInterval(250);
        QObject::connect(progressTimer, &QTimer::timeout, window, [this] { UpdateProgress(); });
        QObject::connect(cancel, &QPushButton::clicked, window, [this] { CancelBatch(); });
        QObject::connect(simToolbar, &SimulationToolbar::StartSimulationClicked, window, [this] {
            if (batch) {
                return;
            }
            if (simToolbar->IsDebugModeEnabled()) {
                StartDebug();
            } else {
                StartBatch(false);
            }
        });
        QObject::connect(simToolbar, &SimulationToolbar::DebugModeToggled, window, [this](bool enabled) {
            if (enabled) {
                ShowEditor();
            } else {
                debugSession->Stop();
            }
            UpdateControls();
        });
        QObject::connect(editor, &CodeEditor::BreakpointAdded, debugSession, &DebugSession::AddBreakpoint);
        QObject::connect(editor, &CodeEditor::BreakpointRemoved, debugSession, &DebugSession::RemoveBreakpoint);
        QObject::connect(debugSession, &DebugSession::LineChanged, editor, &CodeEditor::SetCurrentDebugLine);
        QObject::connect(debugSession, &DebugSession::StateChanged, window, [this](DebugSession::State state) {
            if (state == DebugSession::STOPPED) {
                statePanel->Clear();
                inspector->clear();
                macroPath->SetPath({}, 0);
                UpdateMacroHeader();
                if (statusKind == Status::Activity) ShowStatus({});
            } else if (state == DebugSession::RUNNING || state == DebugSession::PAUSED) {
                ShowStatus(state == DebugSession::RUNNING ? QStringLiteral("调试运行中") : QStringLiteral("调试已暂停"), Status::Activity);
            }
            UpdateControls();
        });
        QObject::connect(debugSession, &DebugSession::DebugInfoUpdated, window, [this](const DebugSession::DebugInfo &info) {
            const PlayerStatePanel::PlayerState STATE{
                info.lifePercent, info.manaPercent,       info.qidian,       info.rage,           info.energy,
                info.targetId,    info.targetLifePercent, info.currentFrame, info.currentSeconds, info.currentMacro,
                info.currentSkill
            };
            statePanel->UpdateState(STATE);
            macroPath->SetPath(info.macroPath, info.switchCount);
            UpdateMacroHeader();
            if (info.lineNumber > 0) SelectMacroAt(info.lineNumber);
            QString html;
            const auto section = [&](const QString &title, const QString &body) {
                if (body.isEmpty()) return;
                html += QStringLiteral("<p style='margin: 0 0 8px 0'><b style='color:%1'>%2</b><br>%3</p>")
                            .arg(desktop::theme::AccentColor(inspector).name(), title.toHtmlEscaped(),
                                 body.toHtmlEscaped().replace('\n', QStringLiteral("<br>")));
            };
            section(QStringLiteral("下一阶段"), info.condition.isEmpty() ? info.phase : info.condition);
            section(QStringLiteral("上一步执行结果"), info.lastStep.isEmpty() ? QStringLiteral("尚未执行。") : info.lastStep);
            section(QStringLiteral("资源与目标"), info.details.mid(0, info.firstBuff).join('\n'));
            section(QStringLiteral("当前增益"), info.details.mid(info.firstBuff, info.firstCooldown - info.firstBuff).join('\n'));
            section(QStringLiteral("调息与充能"), info.details.mid(info.firstCooldown).join('\n'));
            inspector->setHtml(html);
            UpdateDebugPosition();
            progress->setValue(static_cast<int>(static_cast<qint64>(info.currentFrame) * 1000 / activeOptions.duration));
            buffs->Observe(info.currentFrame);
        });
        QObject::connect(debugSession, &DebugSession::DamageEventsAvailable, window, [this](const CombatEvents &hits) {
            AppendEvents(hits);
        });
        QObject::connect(debugSession, &DebugSession::BuffEventsAvailable, buffs, &BuffPanel::Append);
        QObject::connect(debugSession, &DebugSession::HistoryAvailable, window,
                         [this](const desktop::HistoryChunk &chunk) { AppendHistory(chunk); });
        QObject::connect(debugSession, &DebugSession::MacroStepsAvailable, macroSteps, &MacroTracePanel::Append);
        QObject::connect(debugSession, &DebugSession::ErrorOccurred, window, [this](const QString &message) {
            Error(message);
        });
        QObject::connect(debugSession, &DebugSession::ExecutionFinished, window, [this] {
            ShowStatus(QStringLiteral("调试完成 · 已记录 %1 条伤害事件").arg(events.size()), Status::Activity);
            result->setToolTip(QStringLiteral("总伤害 %1 · 秒伤 %2")
                                   .arg(debugSession->TotalDamage())
                                   .arg(debugSession->TotalDamage() / JX3DPS::FramesToSeconds(activeOptions.duration), 0, 'f', 1));
        });
        QObject::connect(debugToolbar, &DebugToolbar::ContinueClicked, window, [this] { ContinueDebug(); });
        QObject::connect(debugToolbar, &DebugToolbar::PauseClicked, debugSession, &DebugSession::Pause);
        QObject::connect(debugToolbar, &DebugToolbar::StepIntoClicked, window, [this] { Step(0); });
        QObject::connect(debugToolbar, &DebugToolbar::StepOverClicked, window, [this] { Step(1); });
        QObject::connect(debugToolbar, &DebugToolbar::StepOutClicked, window, [this] { Step(2); });
        QObject::connect(debugToolbar, &DebugToolbar::RestartClicked, window, [this] { StartDebug(); });
        QObject::connect(debugToolbar, &DebugToolbar::StopClicked, window, [this] { debugToggle->setChecked(false); });

        const auto shortcut = [this](const QKeySequence &key, auto callback) {
            auto *item = new QShortcut(key, window);
            QObject::connect(item, &QShortcut::activated, window, callback);
        };
        shortcut(QKeySequence(Qt::Key_F5), [this] {
            if (raidPage && shell->pages->currentWidget() == raidPage) {
                raidPage->Run();
                return;
            }
            if (simToolbar->IsDebugModeEnabled() || debugSession->GetState() == DebugSession::PAUSED ||
                debugSession->GetState() == DebugSession::RUNNING)
            {
                ShowEditor();
                ContinueDebug();
            } else {
                simToolbar->findChild<QToolButton *>("startButton")->click();
            }
        });
        shortcut(QKeySequence(Qt::Key_F6), [this] { debugSession->Pause(); });
        shortcut(QKeySequence(Qt::Key_F10), [this] { Step(1); });
        shortcut(QKeySequence(Qt::Key_F11), [this] { Step(0); });
        shortcut(QKeySequence(Qt::SHIFT | Qt::Key_F11), [this] { Step(2); });
        shortcut(QKeySequence(Qt::SHIFT | Qt::Key_F5), [this] {
            if (RaidActive()) {
                raidPage->Cancel();
                return;
            }
            if (batch) {
                CancelBatch();
            } else {
                debugToggle->setChecked(false);
            }
        });
        shortcut(QKeySequence(DebugToolbar::RestartKey), [this] {
            if (!batch && simToolbar->IsDebugModeEnabled()) {
                StartDebug();
            }
        });
        const auto editorShortcut = [&](const QKeySequence &key, auto callback) {
            auto *item = new QShortcut(key, editorPage);
            item->setContext(Qt::WidgetWithChildrenShortcut);
            QObject::connect(item, &QShortcut::activated, window, callback);
        };
        editorShortcut(QKeySequence(Qt::Key_F3), [this] { search->Find(); });
        editorShortcut(QKeySequence(Qt::SHIFT | Qt::Key_F3), [this] { search->Find(true); });
        editorShortcut(QKeySequence(Qt::Key_F8), [this] { NextProblem(false); });
        editorShortcut(QKeySequence(Qt::SHIFT | Qt::Key_F8), [this] { NextProblem(true); });

        QObject::connect(editor, &QPlainTextEdit::textChanged, window, [this] {
            if (checkingMacro) return;
            checkingMacro = true;
            problems->setEnabled(false);
            UpdateMacroStatus();
        });
        QObject::connect(editor, &CodeEditor::SyntaxErrorsChanged, window, [this](int) { ShowProblems(); });
        editor->SetSyntaxValidator([this, convertItems](const QString &source) {
            const auto BYTES    = source.toUtf8();
            const auto catalog  = desktop::Describe(options->Specialization());
            auto [compiled, diagnostics] = rt::MacroCompiler::Compile(
                std::string_view(BYTES.constData(), BYTES.size()), rt::CatalogMacroOptions(catalog, false));
            checkedMacro = std::move(compiled.program);
            macroItems.clear();
            bool legacy = false;
            for (const auto &line : checkedMacro.lines) {
                const auto item = catalog.ItemName(line.action_slot);
                if (item.empty()) continue;
                legacy |= line.command == rt::Command::CAST;
                const auto name = desktop::Text(item);
                if (!macroItems.contains(name)) macroItems.append(name);
            }
            convertItems->setVisible(legacy);
            QList<SyntaxError> errors;
            const auto LINES = diagnostics.empty() ? QStringList{} : source.split('\n');
            for (const auto &error : diagnostics) {
                const int LINE = static_cast<int>(error.line);
                const int LENGTH = LINE > 0 && LINE <= LINES.size() ? std::max(1, static_cast<int>(LINES[LINE - 1].size())) : 1;
                errors.append(SyntaxError(LINE, 0, LENGTH, SyntaxError::SYNTAX_ERROR, desktop::Diagnostic(Name(error.message))));
            }
            return errors;
        });
        problems->setSelectionMode(QAbstractItemView::SingleSelection);
        problems->setAccessibleName(QStringLiteral("宏错误列表"));
        problems->setToolTip(QStringLiteral("单击或按回车定位 · F8 下一处 · Shift+F8 上一处"));
        const auto locate = [this](int row, int) { LocateProblem(row); };
        QObject::connect(problems, &QTableWidget::cellClicked, window, locate);
        QObject::connect(problems, &QTableWidget::cellActivated, window, locate);
        QObject::connect(timeline, &Timeline::EventClicked, window, [this](int index, const Timeline::EventItem &) {
            if (index < 0 || index >= eventModel.rowCount()) return;
            // Timeline indices refer to the full, chronologically ordered log.
            targetPicker->setCurrentIndex(0);
            ShowAnalysis(eventsTable);
            int first = index, last = index;
            while (first > 0 && events[first - 1].frame == events[index].frame) --first;
            while (last + 1 < events.size() && events[last + 1].frame == events[index].frame) ++last;
            eventsTable->setCurrentIndex(filteredEvents.index(index, 0));
            eventsTable->selectionModel()->select(QItemSelection(filteredEvents.index(first, 0), filteredEvents.index(last, 5)),
                                                 QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
            eventsTable->scrollTo(filteredEvents.index(first, 0), QAbstractItemView::PositionAtCenter);
        });
        QObject::connect(editor->document(), &QTextDocument::modificationChanged, window, [this] { UpdateTitle(); });
        QObject::connect(editor->document(), &QTextDocument::contentsChanged, window, [this] { CheckResultInputs(); });
        QObject::connect(options, &SimulationOptions::ProfileNotice, window, [this](const QString &message) {
            if (statusKind == Status::Notice) ShowStatus(message);
        });
        QObject::connect(options, &SimulationOptions::InputsChanged, window, [this] {
            CheckResultInputs();
            UpdateMacroStatus();
            if (statusKind == Status::SeedError && options->SeedError().isEmpty()) ShowStatus({});
            if (statusKind == Status::FlowError) {
                QString error;
                if (options->CheckFlowMacro(error)) ShowStatus({});
                else ShowStatus(error, Status::FlowError);
            }
        });
        QObject::connect(results, &ResultsPanel::InputsRequested, window, [this](const QString &source, const QJsonObject &configuration) {
            if (batch || editor->isReadOnly() || !CanRestoreMacro(configuration, source)) {
                return;
            }
            QString error;
            if (!options->RestoreSnapshot(configuration, error)) {
                Error(error);
                return;
            }
            debugSession->Stop();
            // A matching macro needs no replacement. Keep the undo stack, file and breakpoints.
            if (editor->toPlainText() != source) {
                filePath.clear();
                editor->ClearAllBreakpoints();
                editor->setPlainText(source);
                editor->document()->setModified(true);
                UpdateTitle();
            }
            ShowEditor();
            ShowStatus(QStringLiteral("已恢复所选模拟的宏与配置。"));
        });

        documentClass = options->Specialization();
        macro_editor->SetSpecialization(documentClass);
        QObject::connect(options, &SimulationOptions::SpecializationChanged, window, [this, macro_editor] {
            drafts[static_cast<int>(documentClass)] =
                Draft{ editor->toPlainText(), filePath, editor->document()->isModified(), editor->GetBreakpoints().values() };
            documentClass     = options->Specialization();
            const auto &draft = drafts[static_cast<int>(documentClass)];
            debugSession->Stop();
            editor->ClearAllBreakpoints();
            editor->setPlainText(draft ? draft->text : desktop::DefaultMacro(documentClass));
            filePath = draft ? draft->path : QString{};
            editor->document()->setModified(draft && draft->modified);
            if (draft) {
                for (const int LINE : draft->breakpoints) {
                    editor->SetBreakpoint(LINE, true);
                }
            }
            macro_editor->SetSpecialization(documentClass);
            if (helpDialog->isVisible()) help->setHtml(MacroHelp(documentClass));
            else help->clear();
            ClearEvents();
            lastInputs = {};
            hasBatchResult = false;
            lastMacro.clear();
            SetStale(false);
            outputPanel->Clear();
            breakdown->SetResult({}, documentClass);
            options->ClearAttributeGains();
            ShowStatus({});
            UpdateTitle();
            QMetaObject::invokeMethod(editor, "CheckSyntax", Qt::DirectConnection);
        });
        const QSettings SETTINGS;
        const bool      RESTORE_DRAFTS = SETTINGS.value(QStringLiteral("workspace/restoreDrafts"), true).toBool();
        for (int i = 0; RESTORE_DRAFTS && i < static_cast<int>(drafts.size()); ++i) {
            const auto spec = static_cast<desktop::Specialization>(i);
            QString    key  = QStringLiteral("macro/season50/%1/").arg(desktop::Text(desktop::School(spec).code));
            if (!SETTINGS.contains(key + "draft")) {
                if (i > 1) {
                    continue;
                }
                key = QStringLiteral("macro/class%1/").arg(i);
                if (!SETTINGS.contains(key + "draft")) {
                    continue;
                }
                const auto source = SETTINGS.value(key + "draft").toString().toStdString();
                if (!desktop::rt::MacroCompiler::Compile(source, desktop::MacroOptions(spec)).second.empty()) {
                    continue;
                }
            }
            Draft draft{ SETTINGS.value(key + "draft").toString(),
                         SETTINGS.value(key + "file").toString(),
                         SETTINGS.value(key + "modified").toBool(),
                         {} };
            for (const auto &line : SETTINGS.value(key + "breakpoints").toList()) {
                draft.breakpoints << line.toInt();
            }
            // Early 50-level builds saved untouched factory macros as ordinary drafts.
            if (!draft.modified && draft.path.isEmpty() && draft.breakpoints.empty()) {
                const auto digest = QCryptographicHash::hash(draft.text.toUtf8(), QCryptographicHash::Sha256).toHex();
                if (SETTINGS.value(key + "factoryDefault").toBool() ||
                    digest.toStdString() == desktop::School(spec).saved.macro_digest) continue;
            }
            drafts[i] = draft;
        }
        const auto &current = drafts.at(static_cast<int>(documentClass));
        filePath            = current ? current->path : QString{};
        editor->setPlainText(current ? current->text : desktop::DefaultMacro(documentClass));
        editor->document()->setModified(current && current->modified);
        if (current) {
            for (int line : current->breakpoints) {
                if (line > 0 && line <= editor->blockCount()) {
                    editor->SetBreakpoint(line, true);
                }
            }
        }
        auto editor_font = editor->font();
        editor_font.setPixelSize(std::clamp(SETTINGS.value(QStringLiteral("appearance/editorSize"), 13).toInt(), 12, 20));
        editor->setFont(editor_font);
        settingsPage = BuildSettingsPage(false);
        aboutPage    = BuildSettingsPage(true);
        shell->pages->addWidget(settingsPage);
        shell->pages->addWidget(aboutPage);
        QObject::connect(options, &SimulationOptions::SpecializationChanged, window, [this] {
            ApplySpecializationTheme();
            updater.SetInterests({desktop::ClassName(documentClass), desktop::Text(desktop::School(documentClass).code)});
        });
        shell->navigate = [this](const QString &page) {
            Navigate(page);
        };
        const auto SYNC_ANALYSIS_NAVIGATION = [this] {
            if (shell->pages->currentWidget() != analysisDialog) {
                return;
            }
            shell->Select(AnalysisSection());
            UpdateReport();
        };
        QObject::connect(views, &QTabWidget::currentChanged, window, SYNC_ANALYSIS_NAVIGATION);
        QObject::connect(results, &ResultsPanel::SectionChanged, window, SYNC_ANALYSIS_NAVIGATION);
        QObject::connect(results, &ResultsPanel::ContentChanged, window, [this] {
            if (views->currentWidget() == results) UpdateReport();
        });
        focusObserver = QObject::connect(qApp, &QApplication::focusChanged, window, [this](QWidget *, QWidget *current) {
            UpdateFocusAccent(current);
        });
        ApplySpecializationTheme();
        updater.SetInterests({desktop::ClassName(documentClass), desktop::Text(desktop::School(documentClass).code)});
        Navigate(QStringLiteral("simulation"));
        UpdateTitle();
        UpdateControls();
    }

    ~Impl()
    {
        shell->pages->removeEventFilter(window);
        QObject::disconnect(focusObserver);
        // The highlighter can still signal document changes while Qt destroys
        // child widgets, after the workbench's Impl has gone away.
        QObject::disconnect(editor, nullptr, window, nullptr);
        QObject::disconnect(editor->document(), nullptr, window, nullptr);
        QObject::disconnect(editor->document(), nullptr, options, nullptr);
        QObject::disconnect(options, nullptr, window, nullptr);
        if (batch) {
            batch->RequestCancel();
            batch->wait();
        }
    }

    void UpdateFocusAccent(QWidget *current)
    {
        // Only the focused control needs the school-specific outline. Leave custom styles untouched.
        if (focusedControl && focusedControl->styleSheet() == accentSheet) focusedControl->setStyleSheet({});
        focusedControl.clear();
        if (!current || !current->styleSheet().isEmpty()) return;
        if (!qobject_cast<QLineEdit *>(current) && !qobject_cast<QComboBox *>(current) &&
            !qobject_cast<QAbstractSpinBox *>(current) && !qobject_cast<QPushButton *>(current) &&
            !qobject_cast<QToolButton *>(current)) return;
        for (auto *parent = current; parent; parent = parent->parentWidget()) {
            if (parent != window) continue;
            focusedControl = current;
            current->setStyleSheet(accentSheet);
            break;
        }
    }

    void ApplySpecializationTheme()
    {
        const auto *choice = options->findChild<QComboBox *>(QStringLiteral("specialization"));
        const auto  IMAGE  = choice->itemIcon(choice->currentIndex()).pixmap(QSize(64, 64), 1.0).toImage();
        const auto  accent = desktop::theme::IconAccent(IMAGE);
        if (window->property("workbenchAccent").value<QColor>() == accent) {
            return;
        }
        simToolbar->SetAccentColor(accent);
        if (accentSheet.isEmpty()) window->setStyleSheet(desktop::theme::WorkbenchStyleSheet());
        window->setProperty("workbenchAccent", accent);
        accentSheet = desktop::theme::AccentStyleSheet(accent);
        progress->setStyleSheet(accentSheet);
        focusEditor->setStyleSheet(accentSheet);
        recordButton->setStyleSheet(accentSheet);
        options->findChild<QLabel *>("selectedSpecializationName")->setStyleSheet(
            QStringLiteral("color:%1;font-weight:600;font-size:16px").arg(accent.name()));
        QPixmap debugIcon(32,32);
        debugIcon.fill(Qt::transparent);
        QPainter ink(&debugIcon);
        ink.scale(2,2);
        ink.setRenderHint(QPainter::Antialiasing);
        ink.setPen(QPen(accent,1.4,Qt::SolidLine,Qt::RoundCap));
        ink.drawRoundedRect(QRectF(4,4,8,10),4,4);
        ink.drawLine(5,1,7,4);
        ink.drawLine(11,1,9,4);
        ink.drawLine(4,7,12,7);
        for (int y : {5,9,13}) {
            ink.drawLine(1,y,4,y);
            ink.drawLine(12,y,15,y);
        }
        ink.end();
        debugToggle->setIcon(QIcon(debugIcon));
        debugToggle->setStyleSheet(QStringLiteral("QToolButton{color:%1;background:%2;font-family:'Inter','Arial','PingFang SC','Microsoft YaHei';font-size:12px;padding:0 5px;border:0;} QToolButton:hover{background:#2b343f;}").arg(accent.name(),desktop::theme::Blend(QColor("#15191e"),accent,.12).name()));
        if (!problems->rowCount()) documentLabel->setIcon(desktop::card::Icon(desktop::card::Symbol::Check, accent));
        if (focusedControl) focusedControl->setStyleSheet(accentSheet);

        // Native dialogs and item popups do not inherit the window's palette through QSS.
        const auto applyPalette = [&](QWidget *widget) {
            auto colors = widget->palette();
            colors.setColor(QPalette::Accent, accent);
            colors.setColor(QPalette::Link, accent);
            widget->setPalette(colors);
        };
        applyPalette(window);
        for (auto *widget : window->findChildren<QWidget *>()) {
            if (widget->isWindow() || qobject_cast<QAbstractItemView *>(widget)) applyPalette(widget);
        }
    }

    QWidget *BuildSettingsPage(bool about)
    {
        auto *scroll = new QScrollArea;
        scroll->setFrameShape(QFrame::NoFrame);
        scroll->setWidgetResizable(true);
        auto *page = new QWidget;
        page->setObjectName(about ? QStringLiteral("aboutPage") : QStringLiteral("settingsPage"));
        auto *layout = new QVBoxLayout(page);
        layout->setContentsMargins(0, 0, 8, 0);
        layout->setSpacing(18);
        auto *search_settings = new QLineEdit;
        search_settings->setObjectName(about ? QStringLiteral("searchAbout") : QStringLiteral("searchSettings"));
        search_settings->setPlaceholderText(QStringLiteral("查找设置"));
        search_settings->setClearButtonEnabled(true);
        search_settings->setFixedWidth(200);
        search_settings->setAccessibleName(QStringLiteral("查找设置"));
        shell->headerLayout->addWidget(search_settings);
        search_settings->hide();
        auto *card = new QFrame;
        card->setProperty("settingsCard", true);
        auto *rows = new QVBoxLayout(card);
        rows->setContentsMargins(1, 1, 1, 1);
        rows->setSpacing(0);
        const auto ADD = [rows](const QString &title, const QString &description, QWidget *control) {
            auto *row = new QFrame;
            row->setProperty("settingsRow", true);
            row->setProperty("searchText", title + ' ' + description);
            row->setMinimumHeight(description.isEmpty() ? 54 : 67);
            auto *content = new QHBoxLayout(row);
            content->setContentsMargins(15, 14, 15, 14);
            content->setSpacing(20);
            auto *labels = new QVBoxLayout;
            labels->setSpacing(3);
            auto *name = new QLabel(title);
            name->setProperty("cardTitle", true);
            labels->addWidget(name);
            QLabel *note = nullptr;
            if (!description.isEmpty()) {
                note = new QLabel(description);
                note->setProperty("muted", true);
                note->setWordWrap(true);
                labels->addWidget(note);
            }
            content->addLayout(labels, 1);
            control->setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Preferred);
            content->addWidget(control);
            if (control->accessibleName().isEmpty()) control->setAccessibleName(title);
            rows->addWidget(row);
            return note;
        };
        const auto value = [](const QString &text) {
            auto *label = new QLabel(text);
            label->setProperty("muted", true);
            label->setTextInteractionFlags(Qt::TextSelectableByMouse);
            return label;
        };
        const auto TOGGLE = [this](const char *name, const char *key, bool fallback, std::function<void(bool)> changed = {}) {
            auto *control = new desktop::ToggleSwitch;
            control->setObjectName(QString::fromLatin1(name));
            control->setChecked(QSettings().value(QString::fromLatin1(key), fallback).toBool());
            QObject::connect(control, &QAbstractButton::toggled, window, [key = QString::fromLatin1(key), changed](bool enabled) {
                QSettings().setValue(key, enabled);
                if (changed) {
                    changed(enabled);
                }
            });
            return control;
        };
        if (about) {
            using State = desktop::ReleaseUpdater::State;
            const auto refresh = [this](bool) { updater.RefreshSettings(); };
            const auto choice = [this](const char *id, const char *key, const QStringList &names,
                                       const QStringList &values, const QString &fallback, bool channel = false) {
                auto *combo = new desktop::TextComboBox;
                combo->setObjectName(QString::fromLatin1(id));
                for (int i = 0; i < names.size(); ++i) combo->addItem(names[i], values[i]);
                combo->setCurrentIndex(qMax(0, combo->findData(QSettings().value(key, fallback).toString())));
                QObject::connect(combo, &QComboBox::currentIndexChanged, window, [this, combo, key, channel] {
                    QSettings().setValue(key, combo->currentData());
                    updater.RefreshSettings(channel);
                });
                return combo;
            };
            auto *actions = new QWidget;
            auto *buttons = new QHBoxLayout(actions);
            buttons->setContentsMargins(0, 0, 0, 0);
            buttons->setSpacing(6);
            auto *check = new QToolButton;
            check->setObjectName(QStringLiteral("checkForUpdates"));
            auto *action = new QPushButton;
            action->setObjectName("updateAction");
            buttons->addWidget(check);
            buttons->addWidget(action);
            QObject::connect(check, &QToolButton::clicked, &updater, [this] { updater.Check(true); });
            QObject::connect(action, &QPushButton::clicked, &updater, &desktop::ReleaseUpdater::Act);
            const auto current = QStringLiteral("当前版本 %1").arg(updater.Version());
            auto *version = ADD(QStringLiteral("软件更新"), current, actions);
            version->setObjectName("updateStatus");
            version->setTextFormat(Qt::PlainText);
            auto *notes = new QToolButton;
            notes->setObjectName("showReleaseNotes");
            notes->setText(QStringLiteral("打开"));
            notes->setAccessibleName(QStringLiteral("查看更新内容"));
            QObject::connect(notes, &QToolButton::clicked, &updater, &desktop::ReleaseUpdater::ShowNotes);
            ADD(QStringLiteral("更新内容"), QStringLiteral("上次更新以来的改动、历史版本和性能对比"), notes);
            ADD(QStringLiteral("何时显示更新内容"), QStringLiteral("关闭后仍可在这里查看"),
                choice("showNotesWhen", "updates/when", {"更新前", "更新后", "关闭"}, {"before", "after", "off"}, "before"));
            ADD(QStringLiteral("更新按钮"), QStringLiteral("发现新版本时在顶栏显示"),
                TOGGLE("showUpdateBadge", "updates/badge", true, refresh));
            auto *automatic = TOGGLE("autoCheckUpdates", "updates/autoCheck", true, refresh);
            ADD(QStringLiteral("自动检查更新"), QStringLiteral("启动后及指定间隔检查新版本"), automatic);
            auto *interval = choice("checkInterval", "updates/interval", {"30 分钟", "1 小时", "6 小时", "24 小时"},
                                    {"30", "60", "360", "1440"}, "360");
            ADD(QStringLiteral("检查间隔"), {}, interval);
            auto *channel = choice("updateChannel", "updates/channel", {"每个版本", "每日版", "稳定版"},
                                   {"every", "daily", "stable"}, "every", true);
            ADD(QStringLiteral("更新渠道"), QStringLiteral("仅使用正式发布。每日版每天选取一次，稳定版每周选取已发布至少三天的版本"), channel);
            auto *download = TOGGLE("autoDownloadUpdate", "updates/autoDownload", false, refresh);
            ADD(QStringLiteral("自动下载更新"), QStringLiteral("后台每 24 小时最多下载一次，模拟和调试结束后手动确认重启"), download);
            const auto sync = [this, check, action, version, current, automatic, interval, channel, download, notes] {
                const auto state = updater.state();
                const bool transfer = state == State::Downloading || state == State::Installing;
                const bool checking = state == State::Checking;
                const bool waiting = state == State::Ready && updater.workActive();
                QString text = current;
                if (!updater.status().isEmpty()) text += QStringLiteral(" · ") + updater.status();
                version->setText(text);
                check->setEnabled(!checking && !transfer);
                check->setText(checking ? QStringLiteral("检查中…") : QStringLiteral("检查更新"));
                action->setVisible(updater.hasUpdate() && !checking);
                action->setText(updater.actionText());
                action->setEnabled(!waiting && state != State::Installing);
                notes->setEnabled(state != State::Installing);
                interval->setEnabled(automatic->isChecked());
                download->setEnabled(automatic->isChecked());
                channel->setEnabled(!transfer);
            };
            QObject::connect(&updater, &desktop::ReleaseUpdater::changed, window, sync);
            sync();
            ADD(QStringLiteral("Qt 版本"), QStringLiteral("原生 Qt Widgets 界面，不嵌入网页"), value(QString::fromLatin1(qVersion())));
            ADD(QStringLiteral("支持心法"),
                QStringLiteral("独立保存心法配置与循环宏草稿"),
                value(QStringLiteral("%1 个旗舰心法").arg(desktop::rt::season50::Books().size())));
            ADD(QStringLiteral("模拟引擎"),
                QStringLiteral("本地多线程计算；随机种子、战斗记录与断点调试可复现"),
                value(QStringLiteral("本地运行")));
            ADD(QStringLiteral("规则与数据"),
                QStringLiteral("当前心法的可选奇穴、秘籍及装备效果参与逐帧战斗模拟。"),
                value(QStringLiteral("苍生铸世 · 50级")));
            auto *copy = new QToolButton;
            copy->setObjectName(QStringLiteral("copySettingsLocation"));
            copy->setText(QStringLiteral("复制位置"));
            copy->setToolTip(QSettings().fileName());
            QObject::connect(copy, &QToolButton::clicked, window, [this] {
                QApplication::clipboard()->setText(QSettings().fileName());
                ShowStatus(QStringLiteral("已复制设置存储位置。"));
            });
            ADD(QStringLiteral("配置存储"), QStringLiteral("宏草稿、窗口设置与模拟配置通过 QSettings 保存在本机"), copy);
            auto *logs = new QPushButton(QStringLiteral("打开日志目录"));
            logs->setObjectName(QStringLiteral("openLogDirectory"));
            logs->setToolTip(desktop::ApplicationLog::Directory());
            QObject::connect(logs, &QPushButton::clicked, window, [this] {
                const auto path = desktop::ApplicationLog::Directory();
                if (path.isEmpty() || !QDesktopServices::openUrl(QUrl::fromLocalFile(path)))
                    ShowStatus(QStringLiteral("无法打开日志目录 %1").arg(path), Status::Error);
            });
            ADD(QStringLiteral("程序日志"), QStringLiteral("BqLog · 本机保存，最多 14 天或 50 MiB"), logs);
        } else {
            auto *remember = TOGGLE("rememberGeometry", "workspace/rememberGeometry", true);
            remember->setAccessibleName(QStringLiteral("记住窗口尺寸"));
            ADD(QStringLiteral("记住窗口尺寸"), QStringLiteral("下次启动时恢复窗口的大小与位置"), remember);
            auto *drafts = TOGGLE("restoreDrafts", "workspace/restoreDrafts", true);
            drafts->setAccessibleName(QStringLiteral("恢复宏草稿"));
            ADD(QStringLiteral("恢复宏草稿"), QStringLiteral("启动时恢复各心法的宏、断点和未保存内容；关闭后使用默认宏"), drafts);
            auto *status = TOGGLE("showStatus", "appearance/showStatus", true, [this](bool) { UpdateStatusVisibility(); });
            status->setAccessibleName(QStringLiteral("运行状态栏"));
            ADD(QStringLiteral("运行状态栏"), QStringLiteral("底部短暂显示操作提示，空闲时收起。运行进度、取消按钮和错误始终可见。"), status);
            auto *size = new desktop::TextComboBox;
            size->setObjectName(QStringLiteral("editorFontSize"));
            for (const int PIXELS : { 12, 13, 14, 16, 18, 20 }) {
                size->addItem(QStringLiteral("%1 px").arg(PIXELS), PIXELS);
            }
            size->setCurrentIndex(size->findData(editor->font().pixelSize()));
            QObject::connect(size, &QComboBox::currentIndexChanged, window, [this, size] {
                auto font = editor->font();
                font.setPixelSize(size->currentData().toInt());
                editor->setFont(font);
                QSettings().setValue(QStringLiteral("appearance/editorSize"), size->currentData());
            });
            ADD(QStringLiteral("编辑器字号"), QStringLiteral("仅调整循环宏编辑器，不改变界面布局与系统缩放"), size);
        }
        if (rows->count() != 0) {
            rows->itemAt(rows->count() - 1)->widget()->setProperty("settingsLastRow", true);
        }
        layout->addWidget(card);
        auto *empty = new QLabel(QStringLiteral("没有匹配的设置"));
        empty->setProperty("muted", true);
        empty->hide();
        layout->addWidget(empty);
        layout->addStretch();
        QObject::connect(search_settings, &QLineEdit::textChanged, page, [rows, card, empty](const QString &text) {
            int found = 0;
            for (int i = 0; i < rows->count(); ++i) {
                auto *row = rows->itemAt(i)->widget();
                const bool MATCHES = row->property("searchText").toString().contains(text.trimmed(), Qt::CaseInsensitive);
                row->setVisible(MATCHES);
                found += MATCHES;
            }
            card->setVisible(found > 0);
            empty->setVisible(found == 0);
        });
        scroll->setWidget(page);
        return scroll;
    }

    bool RaidActive() const { return raidPage && raidPage->Running(); }

    void OpenRaid()
    {
        if (!raidPage) {
            raidPage = new desktop::RaidPage(shell->pages);
            shell->pages->addWidget(raidPage);
            raidPage->readSolo = [this](int id) {
                auto p=JX3DPS::raid::FromSolo(options->MemberConfig(),editor->toPlainText().toStdString(),id);
                p["loadout"]=JX3DPS::raid::Json::parse(QJsonDocument(options->MemberLoadout()).toJson(QJsonDocument::Compact).toStdString());
                p["talentIds"]=JX3DPS::raid::Json::parse(QJsonDocument(options->MemberTalents()).toJson(QJsonDocument::Compact).toStdString());
                return p;
            };
            QObject::connect(raidPage, &desktop::RaidPage::RunningChanged, window, [this] { UpdateControls(); });
        }
        shell->pages->setCurrentWidget(raidPage);
        UpdateControls();
        raidPage->Activate();
    }

    void Navigate(const QString &page)
    {
        shell->Select(page);
        window->findChild<QLineEdit *>(QStringLiteral("searchSettings"))->setVisible(page == "general");
        window->findChild<QLineEdit *>(QStringLiteral("searchAbout"))->setVisible(page == "about");
        if (page == "raid") {
            OpenRaid();
            return;
        }
        if (page == "general" || page == "about") {
            shell->pages->setCurrentWidget(page == "general" ? settingsPage : aboutPage);
        } else if (results->ShowSection(page)) {
            ShowAnalysis(results);
            return;
        } else if (page == "timeline" || page == "events" || page == "buffs") {
            ShowAnalysis(page == "events"  ? static_cast<QWidget *>(eventsTable)
                         : page == "buffs" ? buffs
                                           : views->widget(0));
            return;
        } else {
            shell->pages->setCurrentWidget(homePage);
        }
        UpdateControls();
    }

    QString AnalysisSection() const
    {
        if (views->currentWidget() == results) {
            return results->CurrentSection();
        }
        if (views->currentWidget() == eventsTable) {
            return QStringLiteral("events");
        }
        return views->currentWidget() == buffs ? QStringLiteral("buffs") : QStringLiteral("timeline");
    }

    void ShowAnalysis(QWidget *page)
    {
        window->findChild<QLineEdit *>(QStringLiteral("searchSettings"))->hide();
        window->findChild<QLineEdit *>(QStringLiteral("searchAbout"))->hide();
        views->setCurrentWidget(page);
        shell->Select(AnalysisSection());
        shell->pages->setCurrentWidget(analysisDialog);
        analysisDialog->show();
        UpdateControls();
    }

    void ShowEditor()
    {
        if (shell->pages->currentWidget() != homePage) {
            Navigate(QStringLiteral("simulation"));
        }
    }

    void ShowMacroHelp()
    {
        if (help->document()->isEmpty()) help->setHtml(MacroHelp(documentClass));
        helpDialog->show();
        helpDialog->raise();
        helpDialog->activateWindow();
    }

    void UpdateStatusVisibility()
    {
        const bool feedback = !result->text().isEmpty() &&
            (statusKind != Status::Notice || QSettings().value(QStringLiteral("appearance/showStatus"), true).toBool());
        const bool visible = !progress->isHidden() || feedback;
        statusBar->setVisible(visible);
        if (visible) PositionStatus();
    }

    void PositionStatus()
    {
        if (statusBar->isHidden()) return;
        const auto area = shell->pages->rect();
        const bool inlineRun = batch && shell->pages->currentWidget() == homePage;
        statusBar->setAttribute(Qt::WA_TransparentForMouseEvents, !batch);
        if (inlineRun && runBar->isVisible()) {
            progress->setFixedWidth(qMax(80, runBar->width()-cancel->sizeHint().width()-52));
            result->hide();
            statusBar->setGeometry(QRect(runBar->mapTo(shell->pages, QPoint()),runBar->size()));
        } else {
            result->show();
            progress->setFixedWidth(190);
            const int controls = (progress->isHidden() ? 0 : progress->width() + 12) +
                                 (cancel->isHidden() ? 0 : cancel->sizeHint().width() + 12);
            const int w = std::min(area.width(), batch ? 820 : result->sizeHint().width() + controls + 32);
            const int h = batch ? 44 : 36;
            statusBar->setGeometry((area.width() - w) / 2, area.height() - h - 4, w, h);
        }
        statusBar->raise();
    }

    void ShowStatus(const QString &message, Status kind = Status::Notice)
    {
        noticeTimer.stop();
        if (statusKind != kind) {
            const auto color = kind == Status::Notice || kind == Status::Activity ? desktop::theme::Muted : desktop::theme::Error;
            result->setStyleSheet(QStringLiteral("color: %1; font-size: 12px; padding: 3px;").arg(color));
        }
        statusKind = kind;
        result->setText(message);
        result->setToolTip(message);
        if (kind == Status::Notice && !message.isEmpty()) noticeTimer.start(3500);
        UpdateStatusVisibility();
    }

    void SetStale(bool stale)
    {
        staleResult = stale;
        simToolbar->SetStale(stale);
        outputPanel->SetStale(stale);
    }

    void CheckResultInputs()
    {
        if (lastInputs.isEmpty()) return;
        const bool sameMacro = editor->document()->characterCount() - 1 == lastMacro.size() &&
                               editor->toPlainText() == lastMacro;
        options->SetGainMacroMatches(sameMacro);
        const bool stale = !sameMacro || lastInputs != options->Snapshot();
        if (stale == staleResult) return;
        SetStale(stale);
    }

    void UpdateOutput(const SimulationResult &stats)
    {
        SetStale(false);
        outputPanel->SetResult(stats, documentClass, FormatElapsed(stats.elapsedSeconds));
        breakdown->SetResult(stats, documentClass);
        CheckResultInputs();
    }

    void Error(const QString &message)
    {
        ShowStatus(message, Status::Error);
        QMessageBox::critical(window, QStringLiteral("JX3DPS"), message);
    }

    void UpdateTitle()
    {
        const bool isDefault = filePath.isEmpty() && !editor->document()->isModified() &&
                               editor->toPlainText() == desktop::DefaultMacro(documentClass);
        auto name = filePath.isEmpty() ? (isDefault ? tr("默认宏") : tr("未命名宏")) : QFileInfo(filePath).fileName();
        if (editor->document()->isModified()) name += " *";
        documentLabel->setText(documentLabel->fontMetrics().elidedText(name, Qt::ElideMiddle, 115));
        documentLabel->setAccessibleName(tr("宏文件 · %1").arg(name));
        documentLabel->setToolTip((filePath.isEmpty() ? name : filePath) + tr("\n新建、打开或保存宏") + '\n' + macroStatus->toolTip());
        window->setWindowTitle(QStringLiteral("JX3DPS"));
    }

    void LayoutEditor(bool focused)
    {
        if (focused == configurationScroll->isHidden()) return;
        for (QWidget *panel : QList<QWidget *>{configurationScroll, comparison, outputPanel, skillCard, encounter})
            panel->setVisible(!focused);
        body->removeWidget(homeEditor);
        if (focused) {
            body->addWidget(homeEditor, 0, 0, 3, 3);
            static_cast<QVBoxLayout *>(homeEditor->layout())->insertWidget(0, runBar);
            runBar->show();
        } else {
            options->AttachRunBar(runBar);
            runBar->show();
            body->addWidget(homeEditor, 2, 1);
        }
    }

    void UpdateControls()
    {
        const auto STATE     = debugSession->GetState();
        const bool DEBUGGING = STATE == DebugSession::RUNNING || STATE == DebugSession::PAUSED;
        const bool raidBusy = RaidActive();
        if (raidPage) raidPage->SetSoloActive(batch || DEBUGGING);
        updater.SetWorkActive(batch || DEBUGGING || raidBusy);
        editor->setReadOnly(DEBUGGING);
        macroNavigator->setEnabled(!DEBUGGING);
        if (!DEBUGGING) SelectMacroAt(editor->textCursor().blockNumber() + 1);
        completeAction->setEnabled(!DEBUGGING);
        options->SetInputsEnabled(!batch && !DEBUGGING);
        encounter->setEnabled(!batch && !DEBUGGING);
        results->SetInputsEnabled(!batch && !DEBUGGING);
        newAction->setEnabled(!DEBUGGING);
        openAction->setEnabled(!DEBUGGING);
        simToolbar->setEnabled(!batch && !raidBusy);
        simToolbar->findChild<QToolButton *>(QStringLiteral("startButton"))->setEnabled(!batch && !DEBUGGING);
        traceAction->setEnabled(!batch && !DEBUGGING && !raidBusy);
        hotspotAction->setEnabled(!batch && !DEBUGGING);
        cancel->setEnabled(batch && !cancelling);
        cancel->setVisible(batch != nullptr);
        progress->setVisible(batch || DEBUGGING);
        UpdateStatusVisibility();
        shell->engineStatus->setText(QStringLiteral("<span style='color:#6fd99b'>●</span> &nbsp;本地引擎 · %1")
                                         .arg(raidBusy    ? QStringLiteral("团队计算中")
                                              : batch     ? QStringLiteral("计算中")
                                              : DEBUGGING ? QStringLiteral("调试中")
                                                          : QStringLiteral("就绪")));
        exportAction->setEnabled(filteredEvents.rowCount() > 0);
        const bool DEBUG_MODE = simToolbar->IsDebugModeEnabled();
        runControls->setVisible(!DEBUG_MODE);
        LayoutEditor(DEBUG_MODE || focusEditor->isChecked());
        UpdateReport();
        debugToggle->setEnabled(!batch);
        const bool OPENING_DETAILS = DEBUG_MODE && debugTabs->isHidden();
        debugTabs->setVisible(DEBUG_MODE);
        if (OPENING_DETAILS) {
            macroSplit->setSizes({ qMax(150, macroSplit->height() - 315), 315 });
        }
        debugPosition->setVisible(DEBUG_MODE);
        UpdateDebugPosition();
        window->findChild<QAction *>(QStringLiteral("debugStart"))->setVisible(STATE == DebugSession::STOPPED);
        window->findChild<QAction *>(QStringLiteral("debugRestart"))->setVisible(STATE != DebugSession::STOPPED);
        window->findChild<QAction *>(QStringLiteral("debugContinue"))->setEnabled(!batch && STATE == DebugSession::PAUSED);
        window->findChild<QAction *>(QStringLiteral("debugPause"))->setEnabled(!batch && STATE == DebugSession::RUNNING);
        for (const auto *name : { "debugStepOver", "debugStepInto", "debugStepOut" }) {
            window->findChild<QAction *>(QString::fromLatin1(name))->setEnabled(!batch && DEBUG_MODE &&
                (STATE == DebugSession::STOPPED || STATE == DebugSession::PAUSED));
        }
        window->findChild<QAction *>(QStringLiteral("debugStop"))->setEnabled(!batch && DEBUG_MODE);
        debugToolbar->SetDebugState(STATE == DebugSession::RUNNING    ? DebugToolbar::RUNNING
                                    : STATE == DebugSession::PAUSED   ? DebugToolbar::PAUSED
                                    : STATE == DebugSession::FINISHED ? DebugToolbar::FINISHED
                                                                      : DebugToolbar::STOPPED);
        if (DEBUG_MODE && !batch && shell->pages->currentWidget() == homePage) {
            debugToolbar->ShowFloating();
        } else {
            debugToolbar->HideFloating();
        }
    }

    void UpdateDebugPosition()
    {
        const auto STATE = debugSession->GetState();
        if (STATE == DebugSession::STOPPED) {
            debugPosition->setText(QStringLiteral("F5 运行至断点  ·  F10 单步  ·  F11 进入"));
            return;
        }
        const auto INFO  = debugSession->GetDebugInfo();
        const auto LABEL = STATE == DebugSession::PAUSED    ? QStringLiteral("已暂停")
                           : STATE == DebugSession::RUNNING ? QStringLiteral("运行中")
                                                            : QStringLiteral("已完成");
        debugPosition->setText(QStringLiteral("%1 · 第 %2 帧 · %3 秒%4")
                                   .arg(LABEL)
                                   .arg(INFO.currentFrame)
                                   .arg(INFO.currentSeconds, 0, 'f', 2)
                                   .arg(INFO.lineNumber > 0 ? QStringLiteral(" · 第 %1 行").arg(INFO.lineNumber) : QString{}));
    }

    void UpdateMacroHeader()
    {
        const bool path = !macroPath->text().isEmpty();
        documentLabel->setVisible(!path);
        macroNavigator->setVisible(!path && macroNavigator->count() > 0);
        macroPath->setVisible(path);
    }

    void SelectMacroAt(int line)
    {
        if (!macroNavigator->count()) return;
        const auto indices = std::views::iota(0, macroNavigator->count());
        const auto next = std::ranges::upper_bound(indices, line, {}, [this](int index) {
            return macroNavigator->itemData(index).toInt();
        });
        macroNavigator->setCurrentIndex(std::max(0, int(next - indices.begin()) - 1));
    }

    void UpdateMacroStatus()
    {
        if (checkingMacro) {
            macroStatus->setText(QStringLiteral("正在检查宏…"));
            macroStatus->setToolTip({});
            return;
        }
        const auto count = problems->rowCount();
        macroStatus->setVisible(count > 0);
        documentLabel->setIcon(desktop::card::Icon(count ? desktop::card::Symbol::Edit : desktop::card::Symbol::Check,
            count ? QColor(desktop::theme::Error) : desktop::theme::AccentColor(documentLabel)));
        if (count) {
            macroStatus->setText(QStringLiteral("宏有 %1 处错误 · F8 下一处 · Shift+F8 上一处").arg(count));
            macroStatus->setToolTip(problems->item(0, 1)->text());
            UpdateTitle();
            return;
        }
        QStringList parts{ QStringLiteral("语法检查通过") };
        for (const auto &item : macroItems) {
            parts << (options->IsItemEnabled(item) ? QStringLiteral("%1 已启用") : QStringLiteral("%1 未启用")).arg(item);
        }
        const auto hint = QStringLiteral("点击行号设置断点 · %1 补全")
                              .arg(QKeySequence(Qt::CTRL | Qt::Key_Space).toString(QKeySequence::NativeText));
        if (macroItems.isEmpty()) parts << hint;
        macroStatus->setText(parts.join(QStringLiteral(" · ")));
        macroStatus->setToolTip(parts.join(QStringLiteral(" · ")) + (macroItems.isEmpty() ? QString{} : '\n' + hint));
        UpdateTitle();
    }

    void LocateProblem(int row)
    {
        if (row < 0 || row >= problems->rowCount() || checkingMacro) return;
        const int line = problems->item(row, 0)->text().toInt();
        const auto block = editor->document()->findBlockByNumber(line - 1);
        if (!block.isValid()) return;
        problems->show();
        problems->setCurrentCell(row, 0);
        problems->scrollToItem(problems->item(row, 0));
        editor->RevealLine(line);
        editor->setTextCursor(QTextCursor(block));
        editor->centerCursor();
        editor->setFocus(Qt::ShortcutFocusReason);
    }

    void NextProblem(bool backwards)
    {
        if (checkingMacro) QMetaObject::invokeMethod(editor, "CheckSyntax", Qt::DirectConnection);
        const int count = problems->rowCount();
        if (!count) return;
        const int line = editor->textCursor().blockNumber() + 1;
        for (int i = 0; i < count; ++i) {
            const int row = backwards ? count - 1 - i : i;
            const int target = problems->item(row, 0)->text().toInt();
            if (backwards ? target < line : target > line) {
                LocateProblem(row);
                return;
            }
        }
        LocateProblem(backwards ? count - 1 : 0);
    }

    void ShowProblems()
    {
        checkingMacro = false;
        problems->setEnabled(true);
        const auto ERRORS = editor->GetSyntaxErrors();
        problems->setRowCount(ERRORS.size());
        for (int row = 0; row < ERRORS.size(); ++row) {
            problems->setItem(row, 0, new QTableWidgetItem(QString::number(ERRORS[row].line)));
            problems->setItem(row, 1, new QTableWidgetItem(ERRORS[row].message));
        }
        UpdateMacroStatus();
        if (ERRORS.isEmpty()) {
            problems->hide();
            if (statusKind == Status::MacroError) ShowStatus({});
        } else if (!problems->isHidden()) {
            ShowStatus(QStringLiteral("宏有 %1 处错误，点击诊断可定位对应行。").arg(ERRORS.size()), Status::MacroError);
        }
    }

    bool CheckMacro()
    {
        // Force validation immediately, including edits still awaiting the debounce timer.
        QMetaObject::invokeMethod(editor, "CheckSyntax", Qt::DirectConnection);
        if (problems->rowCount() != 0) {
            ShowEditor();
            LocateProblem(0);
            ShowStatus(QStringLiteral("宏有 %1 处错误，点击诊断可定位对应行。").arg(problems->rowCount()), Status::MacroError);
            return false;
        }
        QString flow_error;
        if (!options->CheckFlowMacro(flow_error)) {
            Navigate(QStringLiteral("simulation"));
            focusEditor->setChecked(false);
            options->FocusFlowMacro();
            ShowStatus(flow_error, Status::FlowError);
            return false;
        }
        ShowStatus(QStringLiteral("宏检查通过。"));
        return true;
    }

    void UpdateReport()
    {
        const bool active = shell->pages->currentWidget() == analysisDialog;
        const bool replay = views->currentWidget() != results;
        const bool recorded = !events.isEmpty() || !history->History().Empty();
        const bool showPicker = active && !replay && results->CurrentSection() != "statistics" && runPicker->count();
        runPickerLabel->setVisible(showPicker);
        runPicker->setVisible(showPicker);
        traceTools->setVisible(active && replay && recorded);
        if (!active) return;

        exportAction->setVisible(views->currentWidget() == eventsTable);
        targetPickerAction->setVisible(views->currentWidget() == eventsTable && targetPicker->count() > 2);
        const auto visibleHits = views->currentWidget() == eventsTable ? filteredEvents.rowCount() : events.size();
        exportAction->setEnabled(visibleHits > 0);
        QString message;
        if (!replay) {
            message = results->EmptyMessage();
        } else if (!recorded) {
            message = batch && batch->IsRecording() ? QStringLiteral("正在准备战斗记录…")
                      : batch ? QStringLiteral("当前批量模拟只保留汇总数据。结束后点击「单场运行」查看回放。")
                              : QStringLiteral("在模拟工作台点击「单场运行」，即可查看时间轴、逐击伤害和增益。");
        } else {
            traceHint->setText(QStringLiteral("%1 · %2 · %3 条伤害事件")
                                   .arg(desktop::ClassName(documentClass),
                                        recordedFight ? QStringLiteral("单场记录") : QStringLiteral("调试记录"))
                                   .arg(visibleHits));
        }
        emptyReport->setText(message);
        emptyReport->setVisible(!message.isEmpty());
        views->setVisible(message.isEmpty());
    }

    void AppendHistory(const desktop::HistoryChunk &chunk)
    {
        const bool first = history->History().Empty();
        history->Append(chunk);
        if (chunk.initial) {
            const QSignalBlocker block(targetPicker);
            targetPicker->clear();
            targetPicker->addItem(QStringLiteral("全部目标"));
            for (const auto &name : chunk.targetNames)
                targetPicker->addItem(QStringLiteral("#%1 · %2").arg(targetPicker->count()).arg(name), name);
            filteredEvents.setFilterRegularExpression(QString{});
            eventsTable->setColumnHidden(CombatEventModel::TargetColumn, chunk.targetNames.isEmpty());
        }
        if (first) UpdateReport();
    }

    void ClearEvents(bool followTrace = false)
    {
        recordedFight = false;
        targetPicker->setCurrentIndex(0);
        eventModel.Clear();
        skillIcons.clear();
        history->Clear();
        timeline->Clear();
        timeline->SetTimeRange(0, static_cast<int>(((static_cast<qint64>(activeOptions.duration) * 1000) + 15) / 16));
        buffs->Reset(activeOptions.duration, documentClass);
        macroSteps->Reset();
        results->ClearTrace(JX3DPS::FramesToSeconds(activeOptions.duration), documentClass, followTrace);
        exportAction->setEnabled(false);
        UpdateReport();
    }

    void AppendEvents(const CombatEvents &hits)
    {
        eventModel.Append(hits);
        QVector<Timeline::EventItem> items;
        items.reserve(hits.size());
        const auto school = desktop::ClassName(documentClass);
        for (const auto &hit : hits) {
            Timeline::EventItem event{};
            event.timestamp  = hit.frame * 62.5;
            event.name       = hit.target.isEmpty() ? hit.name : hit.name + " · " + hit.target;
            event.damage     = hit.damage;
            event.rollResult = hit.outcome == 1 ? 2 : hit.outcome == 0 ? 1 : hit.outcome == 4 ? 3 : 0;
            event.color      = QColor::fromHsv(((hit.skill * 37) + 190) % 360, 140, 210);
            event.macroName  = school;
            event.macroColor = QColor(100, 180, 150);
            auto icon = skillIcons.constFind(hit.skill);
            if (icon == skillIcons.cend()) icon = skillIcons.insert(hit.skill, desktop::GameIcon(documentClass, hit.name).pixmap(40, 40));
            event.icon = *icon;
            items.push_back(std::move(event));
        }
        timeline->AppendEvents(items);
        results->AppendTrace(hits);
        UpdateReport();
        exportAction->setEnabled(filteredEvents.rowCount() > 0);
    }

    bool CheckRunInputs()
    {
        if (!CheckMacro()) return false;
        const auto error = options->SeedError();
        if (error.isEmpty()) return true;
        ShowEditor();
        focusEditor->setChecked(false);
        options->FocusSeed();
        ShowStatus(error, Status::SeedError);
        return false;
    }

    void StartBatch(bool trace)
    {
        if (RaidActive()) return;
        if (batch || debugSession->GetState() == DebugSession::RUNNING || debugSession->GetState() == DebugSession::PAUSED)
        {
            return;
        }
        if (!CheckRunInputs()) return;
        try {
            const bool GAINS = !trace && options->AutoCalculateGains();
            // A one-fight inspection goes into replay and history. Keep the batch DPS and gains together.
            const bool keepBatch = trace && hasBatchResult;
            auto       run   = options->Batch();
            if (trace) {
                run.iterations = 1;
                run.workers    = 1;
            }
            // CheckMacro just compiled this document synchronously, including pending edits.
            auto program = std::move(checkedMacro);
            auto config = options->ActiveConfig();
            const auto inputs = options->Snapshot();
            auto       snapshot = inputs;
            auto       values   = snapshot.value("values").toObject();
            values.insert("iterations", static_cast<int>(run.iterations));
            values.insert("workers", static_cast<int>(run.workers));
            values.insert("seconds", JX3DPS::FramesToSeconds(run.duration));
            snapshot.insert("values", values);
            debugSession->Stop();
            activeOptions = run;
            // Batch runs preserve a recorded fight. Debug traces belong to
            // their session and must not be mistaken for a recorded fight.
            if (trace || !recordedFight) ClearEvents(trace);
            if (trace) ShowAnalysis(views->widget(0));
            cancelling = false;
            progress->setValue(0);
            progress->setFormat(QStringLiteral("%p%"));
            batch        = new BatchWorker(std::move(program),
                                           run,
                                           std::move(config),
                                           window,
                                           trace,
                                           GAINS,
                                           options->GainMode(),
                                           hotspotAction->isChecked());
            qInfo().noquote() << "Simulation started" << desktop::ClassName(documentClass)
                              << "frames" << run.duration << "iterations" << run.iterations << "workers" << run.workers
                              << "trace" << trace << "gains" << GAINS;
            auto *worker = batch.data();
            QObject::connect(worker,
                             &BatchWorker::StatisticsReady,
                             window,
                             [this, source = editor->toPlainText(), inputs, snapshot, trace, keepBatch,
                              profile = options->ProfileName()](const SimulationResult &stats) {
                                 const bool reading = shell->pages->currentWidget() == analysisDialog &&
                                                      views->currentWidget() == results;
                                 results->AddResult(stats, source, snapshot, profile, reading);
                                 qInfo().noquote() << (stats.Complete() ? "Simulation finished" : "Simulation cancelled")
                                                   << "completed" << stats.stats.count << "elapsed" << FormatElapsed(stats.elapsedSeconds);
                                 if (statusKind == Status::Activity) {
                                     if (!stats.Complete()) ShowStatus(QStringLiteral("模拟已取消"));
                                     else if (reading) ShowStatus(QStringLiteral("新结果已加入模拟历史，保留当前查看位置。"));
                                     else ShowStatus({});
                                 }
                                 if (keepBatch) return;
                                 if (lastMacro != source) options->ClearAttributeGains();
                                 lastMacro = source;
                                 lastInputs = inputs;
                                 hasBatchResult = !trace && stats.stats.count > 0;
                                 UpdateOutput(stats);
                                 if (inputs == options->Snapshot()) options->SetAttributeGainResult(stats);
                                 else options->ClearAttributeGains();
                                 if (!trace && stats.hotspots && !staleResult && shell->pages->currentWidget() == homePage) {
                                     ShowAnalysis(results);
                                 }
                             });
            QObject::connect(worker, &BatchWorker::ResultReady, window, [this, keepBatch](const QString &text) {
                progressTimer->stop();
                progress->setValue(static_cast<int>(batch->Completed() * 1000 / batch->Requested()));
                if (!keepBatch) outputPanel->AppendDetails(text);
            });
            QObject::connect(worker, &BatchWorker::Failed, window, [this](const QString &message) {
                qWarning().noquote() << "Simulation failed" << message;
                progressTimer->stop();
                ShowStatus(QStringLiteral("模拟失败：%1").arg(message), Status::Error);
            });
            QObject::connect(worker, &BatchWorker::TraceReady, window, [this](const CombatEvents &hits) {
                AppendEvents(hits);
                timeline->SetTimeRange(0, static_cast<int>(((static_cast<qint64>(activeOptions.duration) * 1000) + 15) / 16));
            });
            QObject::connect(worker, &BatchWorker::BuffTraceReady, window, [this](const BuffEvents &events) {
                buffs->Append(events);
                buffs->Observe(activeOptions.duration);
            });
            QObject::connect(worker, &BatchWorker::HistoryReady, window, [this](const desktop::HistoryChunk &chunk) {
                recordedFight = chunk.finished;
                AppendHistory(chunk);
            });
            QObject::connect(worker, &QThread::finished, window, [this, worker] {
                batch = nullptr;
                progressTimer->stop();
                worker->deleteLater();
                UpdateControls();
                if (closing) {
                    window->close();
                }
            });
            elapsed.start();
            const auto jobs = worker->Requested();
            const auto threads = std::min<std::uint64_t>(run.iterations, run.workers);
            progress->setToolTip(GAINS ? QStringLiteral("含基准和收益重跑，每组 %1 场，共 %2 场。").arg(run.iterations).arg(jobs)
                                       : QStringLiteral("共 %1 场战斗").arg(jobs));
            ShowStatus(GAINS ? QStringLiteral("正在计算属性收益 · 每组 %1 场，共 %2 场 · %3 个线程")
                                   .arg(run.iterations).arg(jobs).arg(threads)
                             : QStringLiteral("正在准备 %1 场模拟 · %2 个线程").arg(jobs).arg(threads),
                       Status::Activity);
            UpdateControls();
            progressTimer->start();
            worker->start();
        } catch (const std::exception &error) {
            Error(desktop::Diagnostic(QString::fromUtf8(error.what())));
        }
    }

    void UpdateProgress()
    {
        if (!batch) {
            return;
        }
        const auto COMPLETED = batch->Completed();
        const auto requested = batch->Requested();
        progress->setValue(static_cast<int>(COMPLETED * 1000 / requested));
        const auto SECONDS = elapsed.elapsed() / 1000.0;
        const auto RATE    = SECONDS > 0 ? COMPLETED / SECONDS : 0;
        const auto ETA = RATE > 0 ? QString::number((requested - COMPLETED) / RATE, 'f', 1) : QStringLiteral("--");
        ShowStatus(QStringLiteral("%1 %2 / %3 场 | 每秒 %4 场 | 已用 %5 秒 | 剩余 %6 秒")
                            .arg(cancelling ? QStringLiteral("当前战斗完成后取消：") : QStringLiteral("运行中"))
                            .arg(COMPLETED)
                            .arg(requested)
                            .arg(RATE, 0, 'f', 0)
                            .arg(SECONDS, 0, 'f', 1)
                            .arg(ETA), Status::Activity);
    }

    void CancelBatch()
    {
        if (!batch || cancelling) {
            return;
        }
        cancelling = true;
        batch->RequestCancel();
        cancel->setEnabled(false);
        UpdateProgress();
    }

    bool StartDebug()
    {
        if (RaidActive()) return false;
        if (batch || !CheckRunInputs()) {
            return false;
        }
        try {
            debugToggle->setChecked(true);
            ShowEditor();
            activeOptions = options->Batch();
            debugSession->Stop();
            ClearEvents(true);
            debugSession->SetSimulationOptions(options->ActiveConfig(),
                                                activeOptions.duration,
                                                activeOptions.random_seed ? rt::RandomSeed() : activeOptions.seed);
            progress->setValue(0);
            progress->setFormat(QStringLiteral("调试 %p%"));
            progress->setToolTip(QStringLiteral("按当前战斗帧显示调试进度"));
            macroSteps->Reset(editor->toPlainText());
            debugSession->Start(editor->toPlainText());
            return debugSession->GetState() == DebugSession::PAUSED;
        } catch (const std::exception &error) {
            Error(desktop::Diagnostic(QString::fromUtf8(error.what())));
            return false;
        }
    }

    void ContinueDebug()
    {
        if (batch || !simToolbar->IsDebugModeEnabled()) {
            return;
        }
        ShowEditor();
        if (debugSession->GetState() == DebugSession::STOPPED || debugSession->GetState() == DebugSession::FINISHED) {
            if (!StartDebug()) {
                return;
            }
        }
        debugSession->Continue();
    }

    void Step(int mode)
    {
        if (RaidActive() || (raidPage && shell->pages->currentWidget() == raidPage)) return;
        const auto state = debugSession->GetState();
        if (batch || !simToolbar->IsDebugModeEnabled() ||
            (state != DebugSession::STOPPED && state != DebugSession::PAUSED)) return;
        ShowEditor();
        if (state == DebugSession::STOPPED) {
            if (!StartDebug()) {
                return;
            }
        }
        if (mode == 0) {
            debugSession->StepInto();
        } else if (mode == 1) {
            debugSession->StepOver();
        } else {
            debugSession->StepOut();
        }
    }

    bool WriteMacro(const QString &source, QString &path, bool save_as)
    {
        if (save_as || path.isEmpty()) {
            path = QFileDialog::getSaveFileName(window, QStringLiteral("保存宏"), path, QStringLiteral("宏文件 (*.txt);;所有文件 (*)"));
        }
        if (path.isEmpty()) {
            return false;
        }
        QSaveFile  file(path);
        const auto BYTES = source.toUtf8();
        if (!file.open(QIODevice::WriteOnly) || file.write(BYTES) != BYTES.size() || !file.commit()) {
            Error(QStringLiteral("无法保存宏：%1").arg(file.errorString()));
            return false;
        }
        return true;
    }

    bool SaveMacro(bool save_as)
    {
        auto path = filePath;
        if (!WriteMacro(editor->toPlainText(), path, save_as)) return false;
        filePath = path;
        editor->document()->setModified(false);
        UpdateTitle();
        SaveDraft();
        return true;
    }

    bool CanRestoreMacro(const QJsonObject &configuration, const QString &source)
    {
        // Switching schools automatically stores the outgoing draft. Only the destination
        // document is at risk, and the user can still cancel before any inputs change.
        const auto code = configuration.value("specialization").toString();
        if (code == desktop::Text(desktop::School(documentClass).code))
            return editor->toPlainText() == source || ReplaceDraft();
        const auto index = options->findChild<QComboBox *>("specialization")->findData(code);
        if (index < 0) return true; // Let RestoreSnapshot report invalid configurations.
        auto &draft = drafts.at(index);
        if (!draft || !draft->modified || draft->text == source) return true;
        const auto choice = QMessageBox::question(
            window, QStringLiteral("恢复历史配置"),
            QStringLiteral("恢复会替换「%1」尚未保存的宏。要先保存这份宏吗？")
                .arg(desktop::ClassName(static_cast<desktop::Specialization>(index))),
            QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel, QMessageBox::Cancel);
        if (choice != QMessageBox::Save) return choice == QMessageBox::Discard;
        auto path = draft->path;
        if (!WriteMacro(draft->text, path, false)) return false;
        draft->path = path;
        draft->modified = false;
        return true;
    }

    bool ReplaceDraft()
    {
        if (!editor->document()->isModified()) {
            return true;
        }
        const auto CHOICE =
            QMessageBox::question(window,
                                  QStringLiteral("宏尚未保存"),
                                  QStringLiteral("替换前是否保存当前宏？"),
                                  QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel,
                                  QMessageBox::Save);
        if (CHOICE == QMessageBox::Save) {
            return SaveMacro(false);
        }
        return CHOICE == QMessageBox::Discard;
    }

    void NewMacro()
    {
        if (!ReplaceDraft()) {
            return;
        }
        debugSession->Stop();
        filePath.clear();
        editor->ClearAllBreakpoints();
        editor->setPlainText(desktop::DefaultMacro(documentClass));
        editor->document()->setModified(false);
        ShowEditor();
        UpdateTitle();
    }

    void OpenMacro()
    {
        if (!ReplaceDraft()) {
            return;
        }
        const auto PATH =
            QFileDialog::getOpenFileName(window, QStringLiteral("打开宏"), filePath, QStringLiteral("宏文件 (*.txt);;所有文件 (*)"));
        if (PATH.isEmpty()) {
            return;
        }
        QFile file(PATH);
        if (!file.open(QIODevice::ReadOnly)) {
            Error(file.errorString());
            return;
        }
        auto bytes = file.readAll();
        if (file.error() != QFileDevice::NoError) {
            Error(file.errorString());
            return;
        }
        if (bytes.startsWith("\xef\xbb\xbf")) {
            bytes.remove(0, 3);
        }
        debugSession->Stop();
        filePath = PATH;
        editor->ClearAllBreakpoints();
        editor->setPlainText(QString::fromUtf8(bytes));
        editor->document()->setModified(false);
        ShowEditor();
        UpdateTitle();
    }

    void ExportTrace()
    {
        const auto PATH =
            QFileDialog::getSaveFileName(window, QStringLiteral("导出伤害记录"), QStringLiteral("trace.csv"), QStringLiteral("表格文件 (*.csv)"));
        if (PATH.isEmpty()) {
            return;
        }
        QSaveFile file(PATH);
        if (!file.open(QIODevice::WriteOnly)) {
            Error(file.errorString());
            return;
        }
        const auto &targets = history->History().TargetNames();
        bool valid = file.write(targets.isEmpty() ? "frame,seconds,skill,damage,outcome,sequence\n"
                                                  : "frame,seconds,skill,damage,outcome,sequence,target\n") > 0;
        for (int i = 0; i < filteredEvents.rowCount(); ++i) {
            const auto &event = events.at(filteredEvents.mapToSource(filteredEvents.index(i, 0)).row());
            auto skill = event.name;
            skill.replace('"', QStringLiteral("\"\""));
            auto row = QStringLiteral("%1,%2,\"%3\",%4,%5,%6")
                           .arg(event.frame)
                           .arg(JX3DPS::FramesToSeconds(event.frame), 0, 'f', 4)
                           .arg(skill)
                           .arg(event.damage)
                           .arg(event.outcome)
                           .arg(event.sequence)
                           .toUtf8();
            if (!targets.isEmpty()) {
                const auto name = QString(event.target).replace('"', QStringLiteral("\"\""));
                row += QStringLiteral(",\"#%1 · %2\"").arg(targets.indexOf(event.target) + 1).arg(name).toUtf8();
            }
            row += '\n';
            valid = valid && file.write(row) == row.size();
        }
        if (!valid || !file.commit()) {
            Error(QStringLiteral("无法导出记录：%1").arg(file.errorString()));
        }
    }

    void SaveDraft()
    {
        QSettings settings;
        if (settings.value(QStringLiteral("workspace/rememberGeometry"), true).toBool()) {
            settings.setValue(QStringLiteral("window/geometry"), window->saveGeometry());
        }
        drafts[static_cast<int>(documentClass)] =
            Draft{ editor->toPlainText(), filePath, editor->document()->isModified(), editor->GetBreakpoints().values() };
        for (int i = 0; i < static_cast<int>(drafts.size()); ++i) {
            const auto &saved = drafts[i];
            if (saved.has_value()) {
                const auto KEY = QStringLiteral("macro/season50/%1/")
                                     .arg(desktop::Text(desktop::School(static_cast<desktop::Specialization>(i)).code));
                const auto &draft = *saved;
                settings.setValue(KEY + "draft", draft.text);
                settings.setValue(KEY + "factoryDefault", draft.text == desktop::DefaultMacro(static_cast<desktop::Specialization>(i)));
                settings.setValue(KEY + "file", draft.path);
                settings.setValue(KEY + "modified", draft.modified);
                QVariantList lines;
                for (const int LINE : draft.breakpoints) {
                    lines << LINE;
                }
                settings.setValue(KEY + "breakpoints", lines);
            }
        }
        options->SaveSettings();
    }
};

Workbench::Workbench(QWidget *parent) : Frameless(parent)
{
    setWindowIcon(desktop::LineIcon(desktop::ShellIcon::TERMINAL));
    resize(1440, 900);
    setMinimumSize(1120, 768);
    d = std::make_unique<Impl>(this);
    d->shell->pages->installEventFilter(this);
    const QSettings SETTINGS;
    if (SETTINGS.value(QStringLiteral("workspace/rememberGeometry"), true).toBool() &&
        SETTINGS.contains(QStringLiteral("window/geometry")))
    {
        restoreGeometry(SETTINGS.value(QStringLiteral("window/geometry")).toByteArray());
    }
}

Workbench::~Workbench() = default;

bool Workbench::eventFilter(QObject *watched, QEvent *event)
{
    if (d && watched == d->shell->pages && event->type() == QEvent::Resize) d->PositionStatus();
    return Frameless::eventFilter(watched, event);
}

void Workbench::StartUpdateChecks() { d->updater.StartAutomaticChecks(); }

void Workbench::closeEvent(QCloseEvent *event)
{
    if (d->raidPage) d->raidPage->Cancel();
    d->analysisDialog->close();
    d->helpDialog->close();
    d->options->CloseAuxiliaryWindows();
    d->SaveDraft();
    d->debugSession->Stop();
    if (d->batch) {
        d->closing = true;
        d->CancelBatch();
        event->ignore();
    } else {
        d->debugToolbar->HideFloating();
        Frameless::closeEvent(event);
    }
}
