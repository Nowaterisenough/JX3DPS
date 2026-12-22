#include "results_panel.h"

#include <algorithm>
#include <array>
#include <numeric>
#include <tuple>

#include <QComboBox>
#include <QFileDialog>
#include <QHeaderView>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QSaveFile>
#include <QShortcut>
#include <QSignalBlocker>
#include <QSplitter>
#include <QStyledItemDelegate>
#include <QTableWidget>
#include <QTabWidget>
#include <QTextBrowser>
#include <QVBoxLayout>

#include "controls/theme/history_chart.h"
#include "controls/theme/segmented_tabs.h"

#include "fight_flame_graph.h"
#include "game_attributes.h"
#include "runtime_catalog.h"
#include "game_icons.h"
#include "talent_panel.h"

namespace {
desktop::Specialization SchoolFor(const QJsonObject &config)
{
    const auto id = config.value("specialization");
    return id.isString() ? desktop::SchoolFromId(id.toString()) : static_cast<desktop::Specialization>(id.toInt());
}

QStringList Differences(const QJsonObject &before, const QJsonObject &after)
{
    if (before == after) return {};
    QStringList changes;
    const auto spec = SchoolFor(after);
    if (spec != SchoolFor(before)) {
        changes << QStringLiteral("心法 %1 → %2").arg(desktop::ClassName(SchoolFor(before)), desktop::ClassName(spec));
    } else {
        const auto code = desktop::Text(desktop::School(spec).code);
        const auto old = before["talents"].toObject()[code].toArray();
        const auto now = after["talents"].toObject()[code].toArray();
        const auto name = [spec](int index, const QJsonValue &id) {
            if (id.toString().isEmpty()) return QStringLiteral("未选择");
            QJsonArray tier;
            for (int i = 0; i < index; ++i) tier.append(QString{});
            tier.append(id);
            return desktop::TalentPanel::Names(spec, tier).value(0, id.toString());
        };
        for (int i = 0; i < qMax(old.size(), now.size()); ++i) {
            if (old.at(i) != now.at(i))
                changes << QStringLiteral("第%1重奇穴 %2 → %3").arg(i + 1).arg(name(i, old.at(i)), name(i, now.at(i)));
        }
    }
    const auto oldItems = before["loadout"].toObject()["items"].toObject();
    const auto newItems = after["loadout"].toObject()["items"].toObject();
    auto parts = oldItems.keys() + newItems.keys();
    parts.removeDuplicates();
    for (const auto &part : parts) {
        if (oldItems[part] != newItems[part]) {
            changes << QStringLiteral("配装 · %1").arg(part == "特殊" ? QStringLiteral("暗器") : part);
        }
    }
    if (before["flowMacro"] != after["flowMacro"]) changes << QStringLiteral("流程宏");
    const auto a = before["values"].toObject(), b = after["values"].toObject();
    auto keys = a.keys() + b.keys();
    keys.removeDuplicates();
    for (const auto &key : keys) {
        if (a.value(key) == b.value(key)) continue;
        if (key == "seed" && a["seedMode"] == "random" && b["seedMode"] == "random") continue;
        if (key.startsWith("equipment/") || key.startsWith("recipe/")) {
            changes << (b.value(key).toBool() ? QStringLiteral("启用 ") : QStringLiteral("移除 ")) + key.section('/', 2);
        } else {
            changes << desktop::FieldName(key);
        }
    }
    changes.removeDuplicates();
    return changes;
}

class NumericItem final : public QTableWidgetItem
{
public:
    using QTableWidgetItem::QTableWidgetItem;
    bool operator<(const QTableWidgetItem &other) const override
    {
        return data(Qt::UserRole).toDouble() < other.data(Qt::UserRole).toDouble();
    }
};

class DamageShareDelegate final : public QStyledItemDelegate
{
public:
    using QStyledItemDelegate::QStyledItemDelegate;

    void paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const override
    {
        QStyledItemDelegate::paint(painter, option, index);
        bool       valid = false;
        const auto SHARE = index.data().toString().remove('%').toDouble(&valid);
        if (!valid) {
            return;
        }
        const QRectF TRACK(option.rect.left() + 8, option.rect.bottom() - 5, qMax(0, option.rect.width() - 16), 3);
        painter->save();
        painter->setRenderHint(QPainter::Antialiasing);
        painter->setPen(Qt::NoPen);
        painter->setBrush(QColor(desktop::theme::Raised));
        painter->drawRoundedRect(TRACK, 1.5, 1.5);
        painter->setBrush(desktop::theme::AccentColor(option.widget));
        painter->drawRoundedRect(QRectF(TRACK.topLeft(), QSizeF(TRACK.width() * std::clamp(SHARE / 100, 0.0, 1.0), TRACK.height())), 1.5, 1.5);
        painter->restore();
    }
};

QTableWidget *Table(const QStringList &headers, const char *name, QWidget *parent)
{
    auto *table = new QTableWidget(0, headers.size(), parent);
    table->setObjectName(QString::fromLatin1(name));
    table->setHorizontalHeaderLabels(headers);
    table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table->setSelectionBehavior(QAbstractItemView::SelectRows);
    table->setSelectionMode(QAbstractItemView::SingleSelection);
    table->setAlternatingRowColors(true);
    table->setShowGrid(false);
    table->verticalHeader()->hide();
    table->verticalHeader()->setDefaultSectionSize(34);
    table->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
    table->horizontalHeader()->setMinimumSectionSize(65);
    table->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
    table->setStyleSheet(QStringLiteral("QHeaderView::section { padding: 4px 8px; }"));
    return table;
}

void Row(QTableWidget *table, int row, const QStringList &cells, bool numeric = false)
{
    for (int column = 0; column < cells.size(); ++column) {
        QTableWidgetItem *item;
        if (numeric && column != 0) {
            item = new NumericItem(cells[column]);
            item->setData(Qt::UserRole, QString(cells[column]).remove('%').toDouble());
        } else {
            item = new QTableWidgetItem(cells[column]);
        }
        if (column != 0) {
            item->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);
        }
        table->setItem(row, column, item);
    }
}

QString Number(double value)
{
    return QString::number(value, 'f', 1);
}

QString Delta(double current, double baseline)
{
    if (baseline == 0.0) {
        return QStringLiteral("--");
    }
    const auto percent = ((current / baseline) - 1) * 100;
    return (percent > 0 ? QStringLiteral("+") : QString{}) + QString::number(percent, 'f', 2) + '%';
}

constexpr std::array phaseNames{ "宏扫描与条件判断", "施放可用性检查",     "定时器队列维护与派发", "到期事件的心法逻辑",
                                 "技能施放后的效果", "状态与伤害事件记录", "时间推进与下次唤醒",   "最终伤害结算",
                                 "重置、循环及其他", "属性收益伤害重算" };
constexpr std::array phaseColors{ "#3898ab", "#df9e49", "#5685b1", "#879bb4", "#4eaa8f",
                                  "#ce90ac", "#98b8c9", "#a187c3", "#a9aaad", "#c89e63" };
static_assert(phaseNames.size() == std::tuple_size_v<decltype(FightHotspots::phaseUs)> &&
              phaseNames.size() == phaseColors.size());

double EstimatedUs(const FightHotspots &report)
{
    return std::accumulate(report.phaseUs.begin(), report.phaseUs.end(), 0.0);
}
} // namespace

class FightHotspotChart final : public QWidget
{
public:
    using QWidget::QWidget;

    void Set(const FightHotspots &current, quint64 id, const FightHotspots *baseline, quint64 baseline_id)
    {
        current_    = current;
        baseline_   = (baseline != nullptr) ? std::optional(*baseline) : std::nullopt;
        id_         = id;
        baselineId_ = baseline_id;
        setFixedHeight((baseline != nullptr) ? 72 : 40);
        update();
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter     p(this);
        const double SCALE = std::max(EstimatedUs(current_), baseline_ ? EstimatedUs(*baseline_) : 0.0);
        if (SCALE <= 0) {
            return;
        }
        const int  LABEL  = fontMetrics().horizontalAdvance(QStringLiteral("基准 #00000")) + 12;
        const int  SUFFIX = fontMetrics().horizontalAdvance(QStringLiteral("00000.0 µs")) + 12;
        const int  plot   = std::max(0, width() - LABEL - SUFFIX);
        const auto BAR    = [&](const FightHotspots &report, const QString &name, int y) {
            p.setPen(QColor(desktop::theme::Text));
            p.drawText(QRect(0, y, LABEL, 24), Qt::AlignVCenter, name);
            double x = LABEL;
            for (std::size_t i = 0; i < phaseColors.size(); ++i) {
                const auto SPAN = plot * report.phaseUs[i] / SCALE;
                p.fillRect(QRectF(x, y + 4, SPAN, 16), QColor(phaseColors[i]));
                x += SPAN;
            }
            p.drawText(QRect(qRound(x) + 5, y, SUFFIX, 24), Qt::AlignVCenter, Number(EstimatedUs(report)) + QStringLiteral(" µs"));
        };
        BAR(current_, QStringLiteral("运行 #%1").arg(id_), 4);
        if (baseline_) {
            BAR(*baseline_, QStringLiteral("基准 #%1").arg(baselineId_), 36);
        }
    }

private:
    FightHotspots                current_;
    std::optional<FightHotspots> baseline_;
    quint64                      id_ = 0, baselineId_ = 0;
};

ResultsPanel::ResultsPanel(QWidget *parent) : QWidget(parent)
{
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    m_tabs = new desktop::SegmentedTabs(this);
    m_tabs->setObjectName(QStringLiteral("resultTabs"));
    layout->addWidget(m_tabs);
    auto *history = new QWidget(m_tabs);
    history->setObjectName(QStringLiteral("resultHistoryPage"));
    auto *rows = new QVBoxLayout(history);
    rows->setContentsMargins(0, 14, 0, 0);
    rows->setSpacing(14);
    auto *actions = new QHBoxLayout;
    actions->addWidget(new QLabel(QStringLiteral("本次会话最近 50 次模拟"), history));
    actions->addStretch();
    const auto BUTTON = [&](const QString &label, const char *name, auto callback) {
        auto *item = new QPushButton(label, history);
        item->setObjectName(QString::fromLatin1(name));
        actions->addWidget(item);
        connect(item, &QPushButton::clicked, this, callback);
        return item;
    };
    m_setBaseline        = BUTTON(QStringLiteral("设为基准"), "setResultBaseline", [this] {
        if (const auto *entry = Selected(); entry && entry->result.stats.count) {
            m_baseline = *entry;
            RefreshHistory();
            ShowDetails();
        }
    });
    m_clearBaseline      = BUTTON(QStringLiteral("清除基准"), "clearResultBaseline", [this] {
        m_baseline.reset();
        RefreshHistory();
        ShowDetails();
    });
    m_useInputs          = BUTTON(QStringLiteral("恢复到工作台"), "useResultInputs", [this] {
        if (const auto *entry = Selected()) {
            emit InputsRequested(entry->source, entry->configuration);
        }
    });
    m_export             = BUTTON(QStringLiteral("导出结果"), "exportResult", [this] {
        const auto PATH =
            QFileDialog::getSaveFileName(this, QStringLiteral("导出所选模拟"), QStringLiteral("run.json"), QStringLiteral("模拟报告 (*.json)"));
        if (PATH.isEmpty()) {
            return;
        }
        QString error;
        if (!ExportSelected(PATH, error)) {
            QMessageBox::warning(this, QStringLiteral("导出结果"), error);
        }
    });
    auto *details_toggle = BUTTON(tr("查看详情"), "toggleResultDetails", [this](bool checked) {
        m_details->setVisible(checked);
        findChild<QPushButton *>("toggleResultDetails")->setText(checked ? tr("收起详情") : tr("查看详情"));
    });
    details_toggle->setCheckable(true);
    details_toggle->setToolTip(tr("查看本次运行的宏、配置差异和详细统计"));
    m_useInputs->setToolTip(tr("将本次运行的宏和配置载入工作台"));
    rows->addLayout(actions);
    m_chart = new desktop::HistoryChart(history);
    rows->addWidget(m_chart);
    auto *splitter = new QSplitter(Qt::Vertical, history);
    rows->addWidget(splitter, 1);
    m_history =
        Table({ QStringLiteral("运行"),
                QStringLiteral("状态"),
                QStringLiteral("模拟次数"),
                QStringLiteral("平均秒伤"),
                QStringLiteral("秒伤标准差"),
                QStringLiteral("相对基准"),
                QStringLiteral("耗时") },
              "resultHistory",
              splitter);
    m_details = new QTextBrowser(splitter);
    m_details->setObjectName(QStringLiteral("resultDetails"));
    m_details->hide();
    splitter->setSizes({ 360, 140 });
    connect(m_history, &QTableWidget::itemSelectionChanged, this, [this] { ShowDetails(); });
    m_chart->runSelected = [this](quint64 id) { SelectRun(id); };
    connect(m_history, &QTableWidget::cellClicked, this, [this] {
        if (m_followTrace) ShowDetails();
    });
    m_tabs->addTab(history, QStringLiteral("模拟历史"));
    auto *trace        = new QWidget(m_tabs);
    auto *trace_layout = new QVBoxLayout(trace);
    m_traceSummary     = new QLabel(trace);
    m_traceSummary->setObjectName(QStringLiteral("skillDamageSummary"));
    m_traceSummary->setWordWrap(true);
    auto *skill_tools = new QHBoxLayout;
    skill_tools->addWidget(m_traceSummary, 1);
    m_skillFilter = new QLineEdit(trace);
    m_skillFilter->setObjectName("skillFilter");
    m_skillFilter->setClearButtonEnabled(true);
    m_skillFilter->setPlaceholderText(tr("筛选技能名称"));
    m_skillFilter->setAccessibleName(tr("筛选技能名称"));
    m_skillFilter->setMaximumWidth(200);
    skill_tools->addWidget(m_skillFilter);
    trace_layout->addLayout(skill_tools);
    m_damage =
        Table({ QStringLiteral("技能"),
                QStringLiteral("事件数"),
                QStringLiteral("伤害"),
                QStringLiteral("占比"),
                QStringLiteral("秒伤"),
                QStringLiteral("平均伤害"),
                QStringLiteral("命中"),
                QStringLiteral("会心"),
                QStringLiteral("会心率 %"),
                QStringLiteral("识破"),
                QStringLiteral("未命中") },
              "skillDamage",
              trace);
    m_damage->setItemDelegateForColumn(3, new DamageShareDelegate(m_damage));
    m_damage->setHorizontalScrollMode(QAbstractItemView::ScrollPerPixel);
    m_traceSummary->setToolTip(tr("本次没有识破或未命中事件时，对应列自动收起。导出结果仍包含全部计数。"));
    m_damage->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Interactive);
    m_damage->setColumnWidth(0, 200);
    m_damage->horizontalHeader()->setSectionResizeMode(3, QHeaderView::Stretch);
    m_damage->setIconSize({24, 24});
    m_damage->horizontalHeader()->setSortIndicator(2, Qt::DescendingOrder);
    m_damage->setSortingEnabled(true);
    connect(m_skillFilter, &QLineEdit::textChanged, this, &ResultsPanel::FilterSkills);
    connect(m_damage->model(), &QAbstractItemModel::layoutChanged, this, &ResultsPanel::FilterSkills);
    m_noSkills = new QLabel(tr("没有匹配的技能，清空筛选可查看全部技能。"), trace);
    m_noSkills->setObjectName("skillFilterEmpty");
    m_noSkills->setProperty("muted", true);
    m_noSkills->setAlignment(Qt::AlignCenter);
    m_noSkills->hide();
    trace_layout->addWidget(m_noSkills, 1);
    trace_layout->addWidget(m_damage, 1);
    auto *clearFilter = new QShortcut(QKeySequence(Qt::Key_Escape), m_skillFilter);
    clearFilter->setContext(Qt::WidgetShortcut);
    connect(clearFilter, &QShortcut::activated, m_skillFilter, &QLineEdit::clear);
    m_tabs->addTab(trace, QStringLiteral("技能统计"));
    auto *gain_page   = new QWidget(m_tabs);
    auto *gain_layout = new QVBoxLayout(gain_page);
    auto *gain_note   = new QLabel;
    gain_note->setObjectName(QStringLiteral("attributeGainDescription"));
    gain_note->setWordWrap(true);
    gain_layout->addWidget(gain_note);
    m_gains =
        Table({ QStringLiteral("属性"),
                QStringLiteral("增加点数"),
                QStringLiteral("模拟次数"),
                QStringLiteral("变化后秒伤"),
                QStringLiteral("秒伤变化"),
                QStringLiteral("每点收益"),
                QStringLiteral("提升比例") },
              "attributeGainsTable",
              gain_page);
    gain_layout->addWidget(m_gains, 1);
    m_tabs->addTab(gain_page, QStringLiteral("属性收益"));
    m_hotspotPage            = new QWidget(m_tabs);
    auto *performance_layout = new QVBoxLayout(m_hotspotPage);
    m_hotspotSummary         = new QLabel(m_hotspotPage);
    m_hotspotSummary->setObjectName("hotspotSummary");
    m_hotspotSummary->setWordWrap(true);
    performance_layout->addWidget(m_hotspotSummary);
    auto *hotspot_views = m_hotspotViews = new desktop::SegmentedTabs(m_hotspotPage);
    m_flame                              = new FightFlameGraph(hotspot_views);
    hotspot_views->addTab(m_flame, tr("函数火焰图"));
    auto *phases       = new QWidget(hotspot_views);
    auto *phase_layout = new QVBoxLayout(phases);
    m_hotspotChart     = new FightHotspotChart(phases);
    m_hotspotTable = Table({ tr("阶段"), tr("估算 µs/场"), tr("占比"), tr("基准 µs/场") }, "fightHotspotTable", phases);
    phase_layout->addWidget(m_hotspotChart);
    phase_layout->addWidget(m_hotspotTable, 1);
    hotspot_views->addTab(phases, tr("阶段对比"));
    performance_layout->addWidget(hotspot_views);
    m_tabs->addTab(m_hotspotPage, tr("性能热点"));
    const QStringList SECTIONS{ "statistics", "skills", "gains", "hotspots" };
    for (int i = 0; i < SECTIONS.size(); ++i) {
        m_tabs->widget(i)->setProperty("resultSection", SECTIONS[i]);
    }
    connect(m_tabs, &QTabWidget::currentChanged, this, [this] {
        SyncRunPicker();
        emit SectionChanged();
    });
    ClearTrace(1);
    ShowDetails();
}

const ResultsPanel::Entry *ResultsPanel::Selected() const
{
    const int ROW = m_history->currentRow();
    return ROW >= 0 && ROW < m_entries.size() ? &m_entries[ROW] : nullptr;
}

void ResultsPanel::UseWorkspaceNavigation(QComboBox *runPicker)
{
    m_tabs->tabBar()->hide();
    m_runPicker = runPicker;
    connect(runPicker, &QComboBox::currentIndexChanged, this, [this](int index) {
        if (index < 0) return;
        const auto id = m_runPicker->itemData(index).toULongLong();
        if (id) SelectRun(id);
        else ShowTraceSkills();
    });
    RefreshRunPicker();
}

void ResultsPanel::SelectRun(quint64 id)
{
    // IDs stay stable when the oldest of the 50 retained runs is evicted.
    for (int row = 0; row < m_entries.size(); ++row) {
        if (m_entries[row].id != id) continue;
        {
            const QSignalBlocker block(m_history);
            m_history->selectRow(row);
            m_history->scrollToItem(m_history->item(row, 0));
        }
        ShowDetails();
        return;
    }
}

void ResultsPanel::RefreshRunPicker()
{
    if (!m_runPicker) return;
    const QSignalBlocker block(m_runPicker);
    m_runPicker->clear();
    for (auto it = m_entries.crbegin(); it != m_entries.crend(); ++it) {
        const auto &r = it->result;
        const auto spec = SchoolFor(it->configuration);
        QStringList parts{QStringLiteral("#%1  %2").arg(it->id).arg(desktop::ClassName(spec))};
        if (r.trace) parts << tr("单场");
        if (!r.gains.isEmpty()) parts << desktop::GainComparisonName(r.gainMode);
        if (r.hotspots) parts << tr("采样");
        if (!r.Complete()) parts << tr("已取消");
        if (r.stats.count) parts << tr("%1 DPS").arg(Number(r.MeanDps()));
        if (!it->profile.isEmpty()) parts << it->profile;
        const auto label = parts.join(QStringLiteral(" · "));
        m_runPicker->addItem(desktop::GameIcon(spec, desktop::Text(desktop::School(spec).name)), label, it->id);
        m_runPicker->setItemData(m_runPicker->count() - 1, label, Qt::ToolTipRole);
    }
    SyncRunPicker();
}

void ResultsPanel::SyncRunPicker()
{
    if (!m_runPicker) return;
    const QSignalBlocker block(m_runPicker);
    // Only skill statistics have a live data source. ID 0 is never a saved run.
    const bool offerTrace = CurrentSection() == "skills" && m_traceCount;
    const bool listed = m_runPicker->count() && m_runPicker->itemData(0).toULongLong() == 0;
    if (offerTrace && !listed)
        m_runPicker->insertItem(0, tr("当前调试 · %1").arg(desktop::ClassName(m_traceSchool)), quint64{0});
    if (!offerTrace && listed) m_runPicker->removeItem(0);
    const auto *entry = Selected();
    const auto id = offerTrace && m_followTrace ? 0 : entry ? entry->id : 0;
    m_runPicker->setCurrentIndex(m_runPicker->findData(id));
    m_runPicker->setToolTip(tr("在当前页面切换运行记录。\n%1").arg(m_runPicker->currentText()));
}

QString ResultsPanel::CurrentSection() const
{
    return m_tabs->currentWidget()->property("resultSection").toString();
}

QString ResultsPanel::EmptyMessage() const
{
    const auto section = CurrentSection();
    const auto *entry = Selected();
    if (section == "statistics" && m_entries.isEmpty()) return tr("在模拟工作台开始模拟，这里会保留最近 50 次运行。");
    if (section == "skills" && !m_damage->rowCount()) return tr("模拟或记录产生伤害后，这里会显示各技能的伤害占比。");
    if (section == "gains" && (!entry || entry->result.gains.isEmpty())) {
        if (std::ranges::any_of(m_entries, [](const Entry &e) { return !e.result.gains.isEmpty(); }))
            return tr("当前记录没有属性收益。请在右上角选择标有「同数值」或「同属性费用」的记录。");
        return tr("在模拟工作台勾选「自动收益」，选择比较方式后开始模拟。");
    }
    if (section == "hotspots" && (!entry || !entry->result.hotspots)) {
        if (std::ranges::any_of(m_entries, [](const Entry &e) { return e.result.hotspots.has_value(); }))
            return tr("当前记录没有性能采样。请在右上角选择标有「采样」的记录。");
        return tr("在模拟工作台勾选「性能采样」后开始模拟。");
    }
    return {};
}

bool ResultsPanel::ShowSection(const QString &id)
{
    for (int i = 0; i < m_tabs->count(); ++i) {
        if (m_tabs->widget(i)->property("resultSection").toString() == id) {
            m_tabs->setCurrentIndex(i);
            return true;
        }
    }
    return false;
}

const ResultsPanel::Entry *ResultsPanel::Baseline() const
{
    if (m_baseline) return &*m_baseline;
    for (const auto &entry : m_entries)
        if (entry.result.Complete() && entry.result.stats.count) return &entry;
    return nullptr;
}

void ResultsPanel::AddResult(const SimulationResult &result, const QString &source, const QJsonObject &configuration,
                             const QString &profile, bool keepView)
{
    const auto *selected = Selected();
    const auto previous = keepView && selected ? selected->id : 0;
    // A completed recording now has a real history ID. Do not list it twice.
    if (result.trace) m_traceCount = 0;
    if (m_entries.size() == 50) {
        m_entries.removeFirst();
    }
    m_entries.push_back({ m_nextId++, QDateTime::currentDateTimeUtc(), result, source, configuration, profile });
    RefreshHistory();
    const bool retained = previous && previous >= m_entries.first().id;
    RefreshRunPicker();
    SelectRun(retained ? previous : m_entries.last().id);
    if (!keepView) {
        if (result.hotspots) m_tabs->setCurrentWidget(m_hotspotPage);
        else if (!result.gains.isEmpty()) m_tabs->setCurrentIndex(2);
        else if (result.skillsCollected && result.stats.count) m_tabs->setCurrentIndex(1);
        else m_tabs->setCurrentIndex(0);
    }
}

void ResultsPanel::RefreshHistory()
{
    QVector<desktop::HistoryChart::Point> points;
    const auto *baseline = Baseline();
    const QSignalBlocker block(m_history);
    m_history->setUpdatesEnabled(false);
    m_history->setRowCount(m_entries.size());
    for (int row = 0; row < m_entries.size(); ++row) {
        const auto &entry    = m_entries[row];
        const auto &r        = entry.result;
        const bool  HAS_DATA = r.stats.count > 0;
        if (HAS_DATA && r.Complete()) {
            points.push_back({ entry.id, r.MeanDps() });
        }
        const auto spec = SchoolFor(entry.configuration);
        auto LABEL = QStringLiteral("#%1  %2").arg(entry.id).arg(desktop::ClassName(spec));
        if (!entry.profile.isEmpty()) LABEL += " · " + entry.profile;
        if (baseline && baseline->id == entry.id) LABEL += m_baseline ? tr("（基准）") : tr("（首轮基准）");
        QStringList changes;
        if (baseline && baseline->id != entry.id) {
            if (entry.source != baseline->source) changes << tr("循环宏");
            changes << Differences(baseline->configuration, entry.configuration);
            if (!changes.isEmpty()) LABEL += "  ·  " + changes.first() + (changes.size() > 1 ? tr(" 等 %1 项").arg(changes.size()) : QString{});
        }
        Row(m_history,
            row,
            { LABEL,
              r.Complete() ? (r.trace ? QStringLiteral("单次记录") : QStringLiteral("已完成")) : QStringLiteral("已取消"),
              QStringLiteral("%1/%2").arg(r.stats.count).arg(r.options.iterations),
              HAS_DATA ? Number(r.MeanDps()) : QStringLiteral("--"),
              HAS_DATA ? Number(r.stats.PopulationDeviation() / r.FightSeconds()) : QStringLiteral("--"),
              HAS_DATA && baseline ? Delta(r.MeanDps(), baseline->result.MeanDps()) : QStringLiteral("--"),
              FormatElapsed(r.elapsedSeconds) });
        auto *name = m_history->item(row, 0);
        name->setIcon(desktop::GameIcon(spec, desktop::ClassName(spec)));
        name->setToolTip(LABEL + (changes.isEmpty() ? QString{} : "\n" + changes.join(" · ")));
    }
    m_history->setUpdatesEnabled(true);
    m_chart->SetPoints(std::move(points));
    m_chart->SetReference(m_baseline ? std::optional<double>(m_baseline->result.MeanDps()) : std::nullopt);
}

void ResultsPanel::ShowDetails()
{
    const auto *entry        = Selected();
    m_followTrace = false;
    SyncRunPicker();
    const bool  HAS_HOTSPOTS = (entry != nullptr) && entry->result.hotspots.has_value();
    m_hotspotPage->layout()->setAlignment(HAS_HOTSPOTS ? Qt::Alignment{} : Qt::AlignTop);
    m_hotspotViews->setVisible(HAS_HOTSPOTS);
    if (!HAS_HOTSPOTS) {
        m_hotspotSummary->setText(tr("当前记录没有性能数据。请在模拟工作台开启「性能采样」后开始模拟。"));
    }
    if ((entry != nullptr) && entry->result.hotspots) {
        const auto &report = *entry->result.hotspots;
        m_flame->SetReport(report, entry->id);
        const FightHotspots *baseline_report = nullptr;
        quint64              baseline_id     = 0;
        if (m_baseline && m_baseline->id != entry->id && m_baseline->result.hotspots) {
            baseline_report = &m_baseline->result.hotspots.value();
            baseline_id     = m_baseline->id;
        }
        m_hotspotChart->Set(report, entry->id, baseline_report, baseline_id);
        m_hotspotChart->setVisible(report.samplePoints > 0);
        m_hotspotTable->setVisible(report.samplePoints > 0);
        const auto TOTAL = EstimatedUs(report);
        const auto SAMPLED_WORKERS =
            std::count_if(report.workers.begin(), report.workers.end(), [](const auto &w) { return w.samplePoints > 0; });
        m_hotspotSummary->setText(tr("整批实采 · %1 场实际战斗 · 命中 %2/%3 个工作线程 · %4 个样本\n"
                                     "整批用时 %5 秒 · 线程累计 %6 秒（含被调度等待） · 阶段表按实际战斗数折算")
                                      .arg(report.fights)
                                      .arg(SAMPLED_WORKERS)
                                      .arg(report.workers.size())
                                      .arg(report.samplePoints)
                                      .arg(entry->result.elapsedSeconds, 0, 'f', 3)
                                      .arg(report.workerMs / 1000, 0, 'f', 3));
        if (report.samplePoints == 0u) {
            m_hotspotSummary->setText(tr("本批执行时间短于采样间隔，未命中函数。增加模拟次数可获得更多样本。"));
        }
        m_hotspotTable->setRowCount(phaseNames.size());
        m_hotspotTable->setColumnHidden(3, baseline_report == nullptr);
        for (std::size_t i = 0; i < phaseNames.size(); ++i) {
            Row(m_hotspotTable,
                i,
                { QString::fromUtf8(phaseNames[i]),
                  Number(report.phaseUs[i]),
                  Number(TOTAL > 0 ? 100 * report.phaseUs[i] / TOTAL : 0) + '%',
                  (baseline_report != nullptr) ? Number(baseline_report->phaseUs[i]) : QString{} });
            m_hotspotTable->item(i, 0)->setData(Qt::DecorationRole, QColor(phaseColors[i]));
        }
    }
    m_setBaseline->setEnabled((entry != nullptr) && (entry->result.stats.count != 0u));
    m_clearBaseline->setVisible(m_baseline.has_value());
    m_setBaseline->setVisible(!m_baseline || !entry || m_baseline->id != entry->id);
    m_useInputs->setEnabled((entry != nullptr) && m_inputsEnabled);
    m_export->setEnabled(entry != nullptr);
    m_gains->setRowCount(0);
    auto *gain_note = findChild<QLabel *>(QStringLiteral("attributeGainDescription"));
    const bool has_gains = entry && !entry->result.gains.isEmpty();
    m_gains->setVisible(has_gains);
    if (!has_gains) gain_note->setText(tr("当前记录没有属性收益。请在模拟工作台开启「自动收益」，选择同数值或同费用后开始模拟。"));
    if (entry == nullptr) {
        m_details->setPlainText(QStringLiteral("运行批量模拟或单次记录，查看统计及本次使用的宏与配置。"));
        return;
    }
    const auto &r = entry->result;
    if (has_gains) gain_note->setText(QStringLiteral("%1的增量见表格。会心、加速和影响配装触发的破防变化会重新模拟循环，"
                                      "其他属性按基准战斗记录重算。重跑使用相同宏与%2，差值可能含模拟波动。取消时保留完整计算的项目。")
                           .arg(desktop::GainComparisonName(r.gainMode),
                                r.options.random_seed ? QStringLiteral("随机种子配置") : QStringLiteral("种子")));
    m_chart->SetSelectedRun(entry->id);
    const auto specialization = SchoolFor(entry->configuration);
    m_skillSchool = specialization;
    ShowResultSkills(r);
    if (has_gains) desktop::FillGameGainTable(m_gains, r, specialization, true);
    QString text =
        desktop::ClassName(specialization) + QStringLiteral(" | ") +
        QStringLiteral("模拟 #%1 | %2 | 时长 %3 秒 | 种子 %4 | 线程 %5\n")
            .arg(entry->id)
            .arg(entry->time.toLocalTime().toString(Qt::ISODate))
            .arg(r.FightSeconds())
            .arg(r.options.random_seed ? QStringLiteral("随机") : QString::number(r.options.seed))
            .arg(r.options.workers);
    if (r.stats.count != 0u) {
        text += QStringLiteral("平均秒伤 %1 | 最低 %2 | 最高 %3 | 总体标准差 %4\n校验值 %5 | 每秒 %6 次\n")
                    .arg(Number(r.MeanDps()),
                         Number(r.stats.min_damage / r.FightSeconds()),
                         Number(r.stats.max_damage / r.FightSeconds()),
                         Number(r.stats.PopulationDeviation() / r.FightSeconds()))
                    .arg(r.stats.checksum)
                    .arg(Number(r.elapsedSeconds > 0 ? r.stats.count / r.elapsedSeconds : 0));
    } else {
        text += QStringLiteral("没有已完成的模拟，暂无秒伤统计。\n");
    }
    if (r.gainsRequested) {
        text += QStringLiteral("属性收益 · %1，已完成 %2 / %3 项（下列统计为基准战斗）。\n%4\n")
                    .arg(desktop::GainComparisonName(r.gainMode))
                    .arg(r.ActiveGainsCompleted())
                    .arg(desktop::ActiveGainCount)
                    .arg(desktop::GainComparisonDescription(r.gainMode));
    }
    if (!r.Complete()) {
        text += QStringLiteral("模拟未全部完成；统计仅包含已完成的战斗。\n");
    }
    if (const auto *base = Baseline(); base && r.stats.count) {
        text += QStringLiteral("基准 #%1 · 秒伤变化 %2（%3）\n")
                    .arg(base->id)
                    .arg(Number(r.MeanDps() - base->result.MeanDps()), Delta(r.MeanDps(), base->result.MeanDps()));
        auto changes = Differences(base->configuration, entry->configuration);
        if (entry->source != base->source) changes.prepend(tr("循环宏"));
        if (r.options.duration != base->result.options.duration && !changes.contains(tr("战斗时长"))) changes << tr("战斗时长");
        if (r.options.iterations != base->result.options.iterations && !changes.contains(tr("模拟次数"))) changes << tr("实际模拟次数");
        text += changes.isEmpty() ? QStringLiteral("配置与基准相同。\n")
                                  : QStringLiteral("变更配置：%1\n").arg(changes.join(QStringLiteral(", ")));
        text += QStringLiteral("此处比较模拟均值，不代表统计显著性检验。\n");
    }
    text += QStringLiteral("\n开始模拟时的宏：\n%1").arg(entry->source);
    m_details->setPlainText(text);
    emit ContentChanged();
}

void ResultsPanel::SetInputsEnabled(bool enabled)
{
    m_inputsEnabled = enabled;
    m_useInputs->setEnabled(enabled && (Selected() != nullptr));
}

void ResultsPanel::ShowSkillStatistics()
{
    m_tabs->setCurrentIndex(1);
}

bool ResultsPanel::ExportSelected(const QString &path, QString &error) const
{
    error.clear();
    const auto *entry = Selected();
    if (entry == nullptr) {
        error = QStringLiteral("请先选择一条模拟结果。");
        return false;
    }
    const auto &r = entry->result;
    QJsonObject stats{
        { "completed",          QString::number(r.stats.count)                                                    },
        { "requested",          QString::number(r.options.iterations)                                             },
        { "checksum",           QString::number(r.stats.checksum)                                                 },
        { "elapsedSeconds",     r.elapsedSeconds                                                                  },
        { "complete",           r.Complete()                                                                      },
        { "trace",              r.trace                                                                           },
        { "gainsRequested",     r.gainsRequested                                                                  },
        { "gainComparisonMode", r.gainMode == desktop::GainComparisonMode::SAME_COST ? "same_cost" : "same_value" },
        { "gainBudgetModel",    "cangsheng50_sixth_grade_stone"                                                           },
        { "durationFrames",     r.options.duration                                                                },
        { "seed",               QString::number(r.options.seed)                                                   },
        { "randomSeed",         r.options.random_seed                                                             },
        { "workers",            static_cast<int>(r.options.workers)                                               }
    };
    if (r.stats.count != 0u) {
        stats.insert("meanDamage", r.stats.mean_damage);
        stats.insert("m2Damage", r.stats.m2_damage);
        stats.insert("minDamage", QString::number(r.stats.min_damage));
        stats.insert("maxDamage", QString::number(r.stats.max_damage));
        stats.insert("meanDps", r.MeanDps());
        stats.insert("populationDpsDeviation", r.stats.PopulationDeviation() / r.FightSeconds());
    }
    QJsonArray gains;
    for (const auto &gain : r.gains) {
        gains.append(QJsonObject{
            { "attribute",  gain.attribute                       },
            { "increment",  gain.increment                       },
            { "count",      QString::number(gain.stats.count)    },
            { "meanDamage", gain.stats.mean_damage               },
            { "checksum",   QString::number(gain.stats.checksum) }
        });
    }
    QJsonArray skills;
    for (const auto &skill : r.skills) {
        skills.append(QJsonObject{
            { "skill",    skill.skill                     },
            { "name",     skill.name                      },
            { "damage",   QString::number(skill.damage)   },
            { "count",    QString::number(skill.count)    },
            { "hit",      QString::number(skill.hit)      },
            { "critical", QString::number(skill.critical) },
            { "insight",  QString::number(skill.insight)  },
            { "miss",     QString::number(skill.miss)     }
        });
    }
    QJsonObject report{
        { "skills",          skills                            },
        { "skillsCollected", r.skillsCollected                 },
        { "gains",           gains                             },
        { "format",          "jx3dps.desktop.run"              },
        { "version",         2                                 },
        { "id",              QString::number(entry->id)        },
        { "time",            entry->time.toString(Qt::ISODate) },
        { "macro",           entry->source                     },
        { "configuration",   entry->configuration              },
        { "result",          stats                             }
    };
    if (r.hotspots) {
        const auto &timing = *r.hotspots;
        QJsonArray  phases;
        for (std::size_t i = 0; i < phaseNames.size(); ++i) {
            phases.append(QJsonObject{
                { "stage",               QString::fromUtf8(phaseNames[i]) },
                { "estimatedUsPerFight", timing.phaseUs[i]                }
            });
        }
        QJsonArray calls;
        for (const auto &call : timing.calls) {
            calls.append(QJsonObject{
                { "function",         call.function          },
                { "parent",           qint64(call.parent)    },
                { "inclusiveSamples", qint64(call.inclusive) },
                { "selfSamples",      qint64(call.self)      }
            });
        }
        QJsonArray workers;
        for (const auto &w : timing.workers) {
            workers.append(QJsonObject{
                { "fights",       qint64(w.fights)       },
                { "samplePoints", qint64(w.samplePoints) }
            });
        }
        report.insert("fightHotspots",
                      QJsonObject{
                          { "scope",        "batchWorkers"              },
                          { "fights",       qint64(timing.fights)       },
                          { "workerMs",     timing.workerMs             },
                          { "wallSeconds",  r.elapsedSeconds            },
                          { "workers",      workers                     },
                          { "samplePoints", qint64(timing.samplePoints) },
                          { "stages",       phases                      },
                          { "callTree",     calls                       }
        });
    }
    const auto BYTES = QJsonDocument(report).toJson();
    QSaveFile  file(path);
    if (!file.open(QIODevice::WriteOnly) || file.write(BYTES) != BYTES.size() || !file.commit()) {
        error = file.errorString();
        return false;
    }
    return true;
}

void ResultsPanel::ClearTrace(double seconds, desktop::Specialization spec, bool follow)
{
    m_traceSchool = spec;
    m_skills.clear();
    m_traceDamage  = 0;
    m_traceCount   = 0;
    m_traceSeconds = seconds > 0 ? seconds : 1;
    const bool wasLive = m_followTrace;
    m_followTrace = follow;
    if (!follow && Selected()) {
        if (wasLive) {
            m_skillSchool = SchoolFor(Selected()->configuration);
            ShowResultSkills(Selected()->result);
        }
    } else {
        m_skillFilter->clear();
        m_damage->setRowCount(0);
        m_traceSummary->setText(tr("模拟完成后可查看技能统计，调试期间会持续更新当前战斗。"));
    }
    SyncRunPicker();
    emit ContentChanged();
}

void ResultsPanel::AppendTrace(const CombatEvents &events)
{
    if (events.isEmpty()) {
        return;
    }
    for (const auto &event : events) {
        auto &skill   = m_skills[event.skill];
        skill.skill   = event.skill;
        skill.name    = event.name;
        skill.damage += event.damage;
        ++skill.count;
        if (event.outcome == 0) {
            ++skill.hit;
        } else if (event.outcome == 1) {
            ++skill.critical;
        } else if (event.outcome == 4) {
            ++skill.insight;
        } else {
            ++skill.miss;
        }
        m_traceDamage += event.damage;
        ++m_traceCount;
    }
    if (std::cmp_equal(m_traceCount, events.size())) SyncRunPicker();
    if (m_followTrace) ShowTraceSkills();
}

void ResultsPanel::ShowTraceSkills()
{
    if (!m_followTrace) {
        m_followTrace = true;
        SyncRunPicker();
    }
    m_skillSchool = m_traceSchool;
    RenderSkills(m_skills.values(), static_cast<double>(m_traceDamage), m_traceSeconds);
    emit ContentChanged();
    m_traceSummary->setText(
        QStringLiteral("当前记录 / 调试：%1 条事件 | 总伤害 %2 | 秒伤按配置的 %3 "
                       "秒战斗计算。\n计数包含持续伤害跳数，会心率包含全部命中结果；调试过程中持续累积。")
            .arg(m_traceCount)
            .arg(m_traceDamage)
            .arg(m_traceSeconds));
}

void ResultsPanel::RenderSkills(QVector<Skill> skills, double totalDamage, double total_seconds)
{
    std::sort(skills.begin(), skills.end(), [](const Skill &a, const Skill &b) {
        return a.damage != b.damage ? a.damage > b.damage : a.skill < b.skill;
    });
    m_damage->setUpdatesEnabled(false);
    m_damage->setSortingEnabled(false);
    m_damage->setRowCount(skills.size());
    // Check the whole run before filtering. Changing the filter must not move columns around.
    const bool insight = std::ranges::any_of(skills, [](const Skill &skill) { return skill.insight != 0; });
    const bool miss = std::ranges::any_of(skills, [](const Skill &skill) { return skill.miss != 0; });
    m_damage->setColumnHidden(9, !insight);
    m_damage->setColumnHidden(10, !miss);
    const int sorted = m_damage->horizontalHeader()->sortIndicatorSection();
    if ((sorted == 9 && !insight) || (sorted == 10 && !miss))
        m_damage->horizontalHeader()->setSortIndicator(2, Qt::DescendingOrder);
    for (int row = 0; row < skills.size(); ++row) {
        const auto &skill = skills[row];
        Row(m_damage,
            row,
            { skill.name,
              QString::number(skill.count),
              QString::number(skill.damage),
              Number((totalDamage != 0.0) ? skill.damage * 100.0 / totalDamage : 0) + '%',
              Number(total_seconds > 0 ? skill.damage / total_seconds : 0),
              Number(skill.damage / static_cast<double>(skill.count)),
              QString::number(skill.hit),
              QString::number(skill.critical),
              Number(skill.critical * 100.0 / skill.count) + '%',
              QString::number(skill.insight),
              QString::number(skill.miss) }, true);
        auto *label = m_damage->item(row, 0);
        label->setIcon(desktop::SkillDamageIcon(m_skillSchool, skill.name, m_damage, m_damage->iconSize().width()));
        label->setToolTip(skill.name);
    }
    m_damage->setSortingEnabled(true);
    FilterSkills();
    m_damage->setUpdatesEnabled(true);
}

void ResultsPanel::FilterSkills()
{
    const auto query = m_skillFilter->text().trimmed();
    int matches = 0;
    for (int row = 0; row < m_damage->rowCount(); ++row) {
        const auto *item = m_damage->item(row, 0);
        const bool match = item && item->text().contains(query, Qt::CaseInsensitive);
        m_damage->setRowHidden(row, !match);
        matches += match;
    }
    const bool empty = !query.isEmpty() && m_damage->rowCount() && !matches;
    m_noSkills->setVisible(empty);
    m_damage->setVisible(!empty);
}

void ResultsPanel::ShowResultSkills(const SimulationResult &result)
{
    double  damage = 0;
    quint64 events = 0;
    for (const auto &skill : result.skills) {
        damage += static_cast<double>(skill.damage);
        events += skill.count;
    }
    RenderSkills(result.skills, damage, result.stats.count * result.FightSeconds());
    m_traceSummary->setText(
        result.skillsCollected
            ? QStringLiteral(
                  "所选模拟：%1 场已完成战斗 · %2 条伤害事件 · 平均秒伤 %3\n"
                  "事件数、伤害和命中结果为整批合计；技能秒伤按已完成场次及战斗时长取平均，持续伤害按跳数计数。")
                  .arg(result.stats.count)
                  .arg(events)
                  .arg(Number(result.MeanDps()))
            : QStringLiteral("此历史结果没有技能统计，请重新模拟。"));
}
