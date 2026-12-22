#include "encounter_panel.h"

#include <algorithm>
#include <cmath>
#include <numeric>

#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QGridLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QMouseEvent>
#include <QPainter>
#include <QPushButton>
#include <QScrollArea>
#include <QTableWidget>
#include <QToolButton>

#include "controls/theme/accent_color.h"
#include "controls/theme/segmented_tabs.h"
#include "src/class/common/encounter.hpp"

#include "flow_macro.h"
#include "game_icons.h"
#include "simulation_options.h"

namespace desktop {
namespace {
using namespace rt::season50;
using rt::MaximumFlowFrame;
using rt::MaximumTargetEvents;
using rt::TargetEvent;
constexpr int fps = JX3DPS::FRAMES_PER_SECOND;

struct BuffInfo
{
    const char *name;
    int         icon;
    int         seconds;
};

constexpr std::array<BuffInfo, static_cast<size_t>(TeamEffect::Count)> buffs{
    { { "仙王蛊鼎", 2747, 30 }, { "寒啸千军", 7514, 15 }, { "圣浴明心", 7483, 8 }, { "号令三军", 7513, 60 },
     { "飘黄", 15692, 30 },    { "皎素", 17706, 10 },    { "破甲", 2987, 10 },    { "凌雪阵", 12130, 14 },
     { "蓬莱阵", 11194, 4 },   { "易筋阵", 1802, 100 },  { "撼如雷", 635, 1800 }, { "破风", 647, 14 },
     { "劲风", 650, 14 },      { "戒火", 3798, 15 },     { "朝圣", 3791, 8 },     { "振奋", 6436, 10 },
     { "疏狂", 8638, 12 },     { "酣畅淋漓", 10134, 5 }, { "激雷", 635, 6 },      { "弄梅", 7059, 6 },
     { "舍身弘法", 7509, 20 } }
};

using Range = std::pair<int, int>;

std::vector<Range> Coverage(const std::vector<TeamWindow> &windows, TeamEffect type, int duration)
{
    std::vector<Range> spans;
    for (const auto &w : windows) {
        if (!w.enabled || w.effect != type) {
            continue;
        }
        const bool continuous = w.period && w.period <= w.length;
        for (int at = w.start; at < duration; at += w.period) {
            spans.emplace_back(at, continuous ? duration : std::min(duration, at + w.length));
            if (continuous || !w.period) {
                break;
            }
        }
    }
    std::ranges::sort(spans);
    std::vector<Range> merged;
    for (auto [start, end] : spans) {
        if (!merged.empty() && start <= merged.back().second) {
            merged.back().second = std::max(merged.back().second, end);
        } else {
            merged.emplace_back(start, end);
        }
    }
    return merged;
}

Encounter EditPlan(const Config &cfg)
{
    Encounter plan = cfg.encounter;
    if (plan.targets.empty()) {
        plan.targets.push_back({ "目标 1" });
        plan.switches.push_back({ 0, 0 });
    }
    auto &first   = plan.targets[0];
    first.initial = cfg.target;
    first.events.clear();
    for (const auto &event : cfg.target_events) {
        if (event.life_basis_points || event.distance_hundredths) {
            first.events.push_back({ event.frame, event.life_basis_points, event.distance_hundredths });
        }
    }
    auto resolved = cfg;
    if (cfg.raid_full) {
        resolved.permanents.merge(FullRaidPermanents(*cfg.book));
    }
    plan.windows = RaidWindows(resolved);
    return plan;
}

// Preserve player commands and comments. Only regenerate target commands when
// the primary track was actually edited.
QString TargetSource(const QString &original, const TargetTrack &first)
{
    const auto       &t = first.initial;
    const QJsonObject values{
        { "targetLevel", t.level                    },
        { "shield",      t.shield                   },
        { "targetLife",  t.life * 100               },
        { "vulnerable",  t.vulnerable * 100. / 1024 },
        { "distance",    t.distance                 }
    };
    auto       lines = original.split('\n');
    const auto flow  = CompileFlowMacro(original);
    for (auto it = flow.nodes.crbegin(); it != flow.nodes.crend(); ++it) {
        if (it->command != "/set_target") {
            continue;
        }
        if (it->tail.trimmed().isEmpty()) {
            lines.removeAt(it->line - 1);
        } else {
            lines[it->line - 1] = it->indent + it->tail;
        }
    }
    const auto command = QStringLiteral("/set_target");
    lines.prepend(FlowNode{}.WithValues(0, command, values));
    for (const auto &e : first.events) {
        QJsonObject fields;
        if (e.life_basis_points) {
            fields.insert("targetLife", *e.life_basis_points / 100.);
        }
        if (e.distance_hundredths) {
            fields.insert("distance", *e.distance_hundredths / 100.);
        }
        lines.append(FlowNode{}.WithValues(e.frame, command, fields));
    }
    return lines.join('\n');
}

class Tracks final : public QWidget
{
public:
    explicit Tracks(bool compact, QWidget *parent) : QWidget(parent), compact_(compact)
    {
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
        setMouseTracking(true);
    }

    std::function<void()>              open;
    std::function<void(int, int, int)> moveEventAt;

    void Load(const Encounter &plan, int duration, int selected = 0)
    {
        plan_ = plan;
        std::ranges::stable_sort(plan_.switches, {}, &TargetSwitch::frame);
        duration_ = std::max(1, duration);
        selected_ = selected;
        effects_.clear();
        for (const auto &w : plan.windows) {
            if (!w.enabled || effects_.contains(w.effect)) {
                continue;
            }
            effects_.insert(w.effect, Coverage(plan.windows, w.effect, duration_));
            if (compact_ && effects_.size() == 2) {
                break;
            }
        }
        if (!compact_) {
            setFixedHeight(40 + 30 * (int(plan.targets.size()) + 2 + effects_.size()));
        }
        update();
    }

private:
    bool      compact_;
    Encounter plan_;

    struct Marker
    {
        int    index;
        QPoint point;
    };

    QVector<Marker>                      markers_;
    QMap<TeamEffect, std::vector<Range>> effects_;
    int                                  selected_ = 0, duration_ = 1, drag_ = -1, frame_ = 0;

    int left() const { return compact_ ? 89 : 130; }

    int span() const { return std::max(1, width() - left() - 58); }

    int x(int time) const { return left() + qRound(double(span()) * time / duration_); }

    void mousePressEvent(QMouseEvent *event) override
    {
        if (event->button() != Qt::LeftButton) {
            return;
        }
        if (compact_) {
            if (open) {
                open();
            }
            return;
        }
        for (const auto &m : markers_) {
            if ((event->pos() - m.point).manhattanLength() < 10) {
                drag_  = m.index;
                frame_ = plan_.targets[selected_].events[drag_].frame;
                break;
            }
        }
    }

    void mouseMoveEvent(QMouseEvent *event) override
    {
        if (drag_ < 0) {
            return;
        }
        frame_ = std::clamp(qRound(double(event->pos().x() - left()) * duration_ / span()), 1, std::max(1, duration_ - 1));
        update();
    }

    void mouseReleaseEvent(QMouseEvent *) override
    {
        if (drag_ >= 0 && moveEventAt) {
            moveEventAt(selected_, std::exchange(drag_, -1), frame_);
        }
    }

    void paintEvent(QPaintEvent *) override;
};

void Tracks::paintEvent(QPaintEvent *)
{
    if (plan_.targets.empty()) {
        return;
    }
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const QColor accent = theme::AccentColor(this), muted("#a6b0be"), rail("#29313c");
    const int    row    = compact_ ? 18 : 30;
    auto         f      = font();
    f.setPixelSize(compact_ ? 11 : 12);
    p.setFont(f);
    int y = row / 2;
    markers_.clear();
    auto track = [&](const QString &name, QColor color) {
        p.setPen(color);
        p.drawText(0, y - row / 2, left() - 6, row, Qt::AlignVCenter, p.fontMetrics().elidedText(name, Qt::ElideRight, left() - 8));
        p.fillRect(left(), y - row / 2 + 2, span(), row - 4, QColor("#10151b"));
    };
    auto lane = [&](int index, bool health, int from = 0, int until = MaximumFlowFrame) {
        const auto &t     = plan_.targets[index];
        const auto  color = index == selected_ && health ? accent : muted;
        if (!compact_) {
            track(health ? Text(t.name) : tr("距离"), color);
        }
        p.setPen(color);
        int        start = std::max(t.enter, from);
        double     value = health ? 100 * t.initial.life : t.initial.distance;
        const auto draw  = [&](int end) {
            end = std::min({ duration_, end, t.leave, until });
            if (end <= start) {
                return;
            }
            QRect area(x(start), y - row / 2 + 2, x(end) - x(start), row - 4);
            p.fillRect(area, theme::Blend(rail, color, health ? .14 : .04));
            p.fillRect(area.left(), area.top(), 2, area.height(), color);
            if (area.width() > 32) {
                p.drawText(area, Qt::AlignCenter, QString::number(value, 'g', 5) + (health ? "%" : "尺"));
            }
        };
        std::vector<size_t> order(t.events.size());
        std::iota(order.begin(), order.end(), 0);
        std::ranges::stable_sort(order, {}, [&](size_t i) { return t.events[i].frame; });
        for (const int i : order) {
            const auto &e = t.events[i];
            const auto  v = health ? e.life_basis_points : e.distance_hundredths;
            if (!v) {
                continue;
            }
            draw(e.frame);
            start = std::max({ t.enter, e.frame, from });
            value = *v / 100.;
            if (!compact_ && index == selected_ && e.frame < duration_ && e.frame >= t.enter && e.frame < t.leave) {
                markers_.append({ i, QPoint(x(e.frame), y) });
            }
        }
        draw(duration_);
        if (!compact_) {
            y += row;
        }
    };
    const auto &switches   = plan_.switches;
    const auto  eachTarget = [&](auto draw) {
        for (size_t i = 0; i < switches.size(); ++i) {
            const auto &sw = switches[i];
            const auto &t  = plan_.targets[sw.index];
            const int end = std::min({ duration_, t.leave, i + 1 < switches.size() ? switches[i + 1].frame : duration_ });
            if (end > sw.frame) {
                draw(sw.index, sw.frame, end);
            }
        }
    };
    if (!compact_ || plan_.targets.size() > 1) {
        track(tr("主目标"), accent);
        eachTarget([&](int index, int start, int end) {
            QRect box(x(start), y - row / 2 + 2, x(end) - x(start), row - 4);
            p.fillRect(box, theme::Blend(rail, accent, .2));
            p.fillRect(box.x(), box.y(), 2, box.height(), accent);
            if (box.width() > 20) {
                p.drawText(box,
                           Qt::AlignCenter,
                           p.fontMetrics().elidedText(Text(plan_.targets[index].name), Qt::ElideRight, box.width() - 4));
            }
        });
        y += row;
    }
    if (compact_) {
        track(tr("气血"), accent);
        eachTarget([&](int index, int start, int end) { lane(index, true, start, end); });
        y += row;
        if (effects_.empty() || plan_.targets.size() == 1) {
            track(tr("距离"), muted);
            eachTarget([&](int index, int start, int end) { lane(index, false, start, end); });
            y += row;
        }
    } else {
        for (int i = 0; i < int(plan_.targets.size()); ++i) {
            lane(i, true);
        }
        lane(selected_, false);
    }
    p.setPen(muted);
    for (int i = 0; i <= 5; ++i) {
        const int at = duration_ * i / 5;
        p.drawText(x(at) - 30, y - row / 2, 60, 17, Qt::AlignCenter, FlowTimeText(at));
    }
    y += 18;
    for (auto it = effects_.cbegin(); it != effects_.cend(); ++it) {
        const auto &info = buffs.at(static_cast<size_t>(it.key()));
        const int   size = row - 3;
        GameIcon(info.icon).paint(&p, 0, y - size / 2, size, size);
        p.setPen(muted);
        p.drawText(row + 3, y - row / 2, left() - row, row, Qt::AlignVCenter, Text(info.name));
        p.fillRect(left(), y - 4, span(), 8, rail);
        int active = 0;
        for (auto [a, b] : it.value()) {
            active += b - a;
            p.fillRect(x(a), y - 4, std::max(1, x(b) - x(a)), 8, accent);
            if (it.key() == TeamEffect::Drums && b > a + 480) {
                p.fillRect(x(a + 480), y - 4, x(b) - x(a + 480), 8, accent.darker(148));
            }
        }
        p.setPen(accent);
        p.drawText(width() - 54, y - row / 2, 54, row, Qt::AlignRight | Qt::AlignVCenter, QString::number(100. * active / duration_, 'f', 1) + '%');
        y += row;
    }
    for (const auto &m : markers_) {
        p.setPen(QPen(QColor("#0d1015"), 2));
        p.setBrush(accent);
        p.drawEllipse(m.point, 5, 5);
    }
    if (drag_ >= 0) {
        p.setPen(accent);
        p.drawLine(x(frame_), 0, x(frame_), height());
        p.drawText(x(frame_) + 3, 14, FlowTimeText(frame_));
    }
}

QDoubleSpinBox *Number(double value, double max, int decimals = 0)
{
    auto *box = new QDoubleSpinBox;
    box->setDecimals(decimals);
    box->setRange(0, max);
    box->setValue(value);
    box->setKeyboardTracking(false);
    box->setButtonSymbols(QAbstractSpinBox::NoButtons);
    box->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
    box->setMinimumWidth(70);
    return box;
}

QDoubleSpinBox *Seconds(int frames)
{
    auto *box = Number(double(frames) / fps, 86400, 4);
    box->setSingleStep(1. / fps);
    box->setSuffix(QObject::tr(" 秒"));
    return box;
}

QToolButton *Button(const QString &text, const char *id)
{
    auto *b = new QToolButton;
    b->setStyleSheet("QToolButton{padding:3px 5px}");
    b->setText(text);
    b->setObjectName(QString::fromLatin1(id));
    b->setCursor(Qt::PointingHandCursor);
    return b;
}

QTableWidget *Table(const QStringList &columns)
{
    auto *view = new QTableWidget(0, columns.size());
    view->setHorizontalHeaderLabels(columns);
    view->verticalHeader()->hide();
    view->verticalHeader()->setDefaultSectionSize(35);
    view->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    view->horizontalHeader()->setSectionResizeMode(columns.size() - 1, QHeaderView::Fixed);
    view->setColumnWidth(columns.size() - 1, 58);
    view->setSelectionMode(QAbstractItemView::NoSelection);
    view->setShowGrid(false);
    view->setEditTriggers(QAbstractItemView::NoEditTriggers);
    return view;
}

class EncounterDialog final : public QDialog
{
public:
    EncounterDialog(SimulationOptions *options, const Config &cfg, bool team, QWidget *parent) :
        QDialog(parent), options_(options), plan_(EditPlan(cfg)), original_(plan_), duration_(options->DurationFrames())
    {
        setWindowTitle(tr("战斗时间轴"));
        setObjectName("encounterDialog");
        resize(940, 760);
        auto *layout = new QVBoxLayout(this);
        layout->setContentsMargins(18, 14, 18, 14);
        layout->setSpacing(10);
        auto *top = new QHBoxLayout;
        top->addWidget(new QLabel(tr("战斗时长  %1").arg(FlowTimeText(duration_))));
        top->addStretch();
        top->addWidget(new QLabel(tr("开场主目标")));
        primary_ = new QComboBox;
        primary_->setObjectName("primaryTarget");
        primary_->setMinimumWidth(138);
        top->addWidget(primary_);
        layout->addLayout(top);
        auto *scroll = new QScrollArea;
        scroll->setWidgetResizable(true);
        scroll->setFrameShape(QFrame::NoFrame);
        scroll->setMinimumHeight(145);
        canvas_ = new Tracks(false, scroll);
        scroll->setWidget(canvas_);
        layout->addWidget(scroll, 1);
        tabs_ = new SegmentedTabs;
        tabs_->setMinimumHeight(320);
        layout->addWidget(tabs_, 1);
        BuildTargets();
        BuildSwitches();
        BuildTeam();
        auto *bottom = new QHBoxLayout;
        notice_      = new QLabel;
        notice_->setStyleSheet("color:#efab7e");
        notice_->setWordWrap(true);
        bottom->addWidget(notice_, 1);
        auto *buttons = new QDialogButtonBox(QDialogButtonBox::Apply | QDialogButtonBox::Cancel);
        buttons->button(QDialogButtonBox::Apply)->setObjectName("applyEncounter");
        buttons->button(QDialogButtonBox::Apply)->setText(tr("应用"));
        connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
        connect(buttons->button(QDialogButtonBox::Apply), &QPushButton::clicked, this, [this] { Save(); });
        bottom->addWidget(buttons);
        layout->addLayout(bottom);
        buttons->button(QDialogButtonBox::Cancel)->setText(tr("取消"));
        connect(primary_, &QComboBox::currentIndexChanged, this, [this](int i) {
            if (i >= 0) {
                plan_.switches.front().index = i;
                Refresh();
            }
        });
        canvas_->moveEventAt = [this](int target, int row, int frame) {
            auto &events         = plan_.targets.at(target).events;
            events.at(row).frame = frame;
            SortEvents();
            ShowEvents();
        };
        ReloadTargets();
        ShowTeam();
        tabs_->setCurrentIndex(team ? 2 : 0);
    }

private:
    SimulationOptions *options_;
    Encounter          plan_, original_;
    int                duration_, current_ = 0;
    Tracks            *canvas_;
    QTabWidget        *tabs_;
    QComboBox         *primary_, *selector_;
    QLabel            *notice_;
    QTableWidget      *events_, *switches_, *effects_;
    QLineEdit         *name_;
    QDoubleSpinBox    *maximum_, *level_, *life_, *distance_, *defense_, *vulnerable_, *enter_, *leave_;
    bool               loading_ = false;

    void Refresh()
    {
        canvas_->Load(plan_, duration_, current_);
        notice_->clear();
    }

    void FillTargets(QComboBox *box, int index)
    {
        QSignalBlocker blocker(box);
        box->clear();
        for (const auto &t : plan_.targets) {
            box->addItem(Text(t.name));
            box->setItemData(box->count() - 1, QStringLiteral("target_id=%1").arg(box->count()), Qt::ToolTipRole);
        }
        box->setCurrentIndex(index);
    }

    void ReloadTargets()
    {
        FillTargets(primary_, plan_.switches.front().index);
        FillTargets(selector_, current_);
        ShowTarget();
        ShowSwitches();
    }

    void BuildTargets()
    {
        auto *page = new QWidget;
        auto *body = new QVBoxLayout(page);
        auto *row  = new QHBoxLayout;
        selector_  = new QComboBox;
        selector_->setMinimumWidth(130);
        selector_->setObjectName("editTarget");
        row->addWidget(selector_);
        auto *add    = Button(tr("＋ 添加目标"), "addTarget");
        auto *remove = Button(tr("移除目标"), "removeTarget");
        row->addWidget(add);
        row->addWidget(remove);
        row->addStretch();
        auto *hp       = Button(tr("＋ 气血"), "addHealth");
        auto *distance = Button(tr("＋ 距离"), "addRange");
        row->addWidget(hp);
        row->addWidget(distance);
        body->addLayout(row);
        auto *grid = new QGridLayout;
        for (int i = 0; i < 5; ++i) {
            grid->setColumnStretch(i, 1);
        }
        int        pos   = 0;
        const auto field = [&](QString label, QWidget *widget, const char *id) {
            widget->setObjectName(QString::fromLatin1(id));
            grid->addWidget(new QLabel(label), pos / 5 * 2, pos % 5);
            grid->addWidget(widget, pos / 5 * 2 + 1, pos % 5);
            ++pos;
        };
        name_ = new QLineEdit;
        name_->setMaxLength(24);
        field(tr("目标名称"), name_, "targetName");
        field(tr("气血上限"), maximum_ = Number(1, 9999999999999.), "maxLife");
        field(tr("入场血量"), life_ = Number(100, 100, 2), "openingLife");
        field(tr("入场时间"), enter_ = Seconds(0), "arrival");
        field(tr("离场时间"), leave_ = Seconds(MaximumFlowFrame), "departure");
        field(tr("目标等级"), level_ = Number(54, 54), "level");
        field(tr("防御"), defense_ = Number(6592, 100000), "defense");
        field(tr("易伤"), vulnerable_ = Number(0, 976.5625, 4), "vulnerable");
        field(tr("距离"), distance_ = Number(4, 1000, 2), "openingRange");
        life_->setMinimum(1);
        maximum_->setMinimum(1);
        level_->setMinimum(50);
        life_->setSuffix("%");
        vulnerable_->setSuffix("%");
        distance_->setSuffix(tr(" 尺"));
        // Zero in the editor means “through the end”, independent of duration changes.
        leave_->setSpecialValueText(tr("战斗结束"));
        body->addLayout(grid);
        events_ = Table({ tr("事件"), tr("时间"), tr("数值"), tr("剩余气血"), {} });
        events_->setObjectName("targetEvents");
        body->addWidget(events_, 1);
        tabs_->addTab(page, tr("目标设置"));
        connect(selector_, &QComboBox::currentIndexChanged, this, [this](int i) {
            if (i >= 0) {
                current_ = i;
                ShowTarget();
            }
        });
        connect(add, &QToolButton::clicked, this, [this] {
            if (plan_.targets.size() >= MaxEncounterTargets) {
                notice_->setText(tr("最多设置 %1 个目标").arg(MaxEncounterTargets));
                return;
            }
            current_ = int(plan_.targets.size());
            int n    = current_ + 1;
            while (std::ranges::find(plan_.targets, "目标 " + std::to_string(n), &TargetTrack::name) != plan_.targets.end())
            {
                ++n;
            }
            plan_.targets.push_back({ "目标 " + std::to_string(n) });
            ReloadTargets();
            name_->setFocus();
            name_->selectAll();
        });
        connect(remove, &QToolButton::clicked, this, [this] {
            if (!current_) {
                return;
            }
            if (std::ranges::find(plan_.switches, current_, &TargetSwitch::index) != plan_.switches.end()) {
                notice_->setText(tr("请先调整主目标和对应的切换时间"));
                return;
            }
            plan_.targets.erase(plan_.targets.begin() + current_);
            for (auto &sw : plan_.switches) {
                if (sw.index > current_) {
                    --sw.index;
                }
            }
            --current_;
            ReloadTargets();
        });
        connect(name_, &QLineEdit::textEdited, this, [this](const QString &s) {
            plan_.targets[current_].name = s.trimmed().toStdString();
            selector_->setItemText(current_, s);
            primary_->setItemText(current_, s);
            ShowSwitches();
            Refresh();
        });
        for (auto *field : { maximum_, level_, life_, distance_, defense_, vulnerable_, enter_, leave_ }) {
            connect(field, &QDoubleSpinBox::valueChanged, this, [this] { UpdateTarget(); });
        }
        connect(hp, &QToolButton::clicked, this, [this] { AddEvent(true); });
        connect(distance, &QToolButton::clicked, this, [this] { AddEvent(false); });
    }

    void ShowTarget()
    {
        loading_      = true;
        const auto &t = plan_.targets[current_];
        name_->setText(Text(t.name));
        maximum_->setValue(t.max_life);
        level_->setValue(t.initial.level);
        life_->setValue(100 * t.initial.life);
        distance_->setValue(t.initial.distance);
        defense_->setValue(t.initial.shield);
        vulnerable_->setValue(t.initial.vulnerable * 100. / 1024);
        enter_->setValue(double(t.enter) / fps);
        leave_->setValue(t.leave == MaximumFlowFrame ? 0 : double(t.leave) / fps);
        findChild<QToolButton *>("removeTarget")->setEnabled(current_ != 0);
        loading_ = false;
        ShowEvents();
    }

    void UpdateTarget()
    {
        if (loading_) {
            return;
        }
        auto &t        = plan_.targets[current_];
        t.max_life     = qRound64(maximum_->value());
        t.enter        = qRound(enter_->value() * fps);
        const auto end = qRound(leave_->value() * fps);
        t.leave        = end ? end : MaximumFlowFrame;
        t.initial      = { int(level_->value()),
                           int(defense_->value()),
                           life_->value() / 100.,
                           distance_->value(),
                           qRound(vulnerable_->value() * 1024 / 100) };
        ShowEvents();
    }

    void SortEvents() { std::ranges::stable_sort(plan_.targets[current_].events, {}, &TargetEvent::frame); }

    void AddEvent(bool health)
    {
        auto &track = plan_.targets[current_];
        if (track.events.size() >= MaximumTargetEvents) {
            notice_->setText(tr("目标事件已达上限"));
            return;
        }
        auto end   = std::min(duration_, track.leave);
        int  frame = (track.enter + end) / 2;
        while (frame < end && std::ranges::find(track.events, frame, &TargetEvent::frame) != track.events.end()) {
            ++frame;
        }
        if (frame <= track.enter || frame >= end) {
            notice_->setText(tr("目标在场期间没有可用时间"));
            return;
        }
        TargetEvent event{ frame };
        if (health) {
            event.life_basis_points = 5000;
        } else {
            event.distance_hundredths = 800;
        }
        track.events.push_back(event);
        SortEvents();
        ShowEvents();
    }

    void ShowEvents()
    {
        events_->setRowCount(0);
        auto &track = plan_.targets[current_];
        for (int i = 0; i < int(track.events.size()); ++i) {
            auto &e = track.events[i];
            for (bool hp : { true, false }) {
                const auto v = hp ? e.life_basis_points : e.distance_hundredths;
                if (!v) {
                    continue;
                }
                int row = events_->rowCount();
                events_->insertRow(row);
                auto *time = Seconds(e.frame);
                time->setMinimum(1. / fps);
                auto *value = Number(*v / 100., hp ? 100 : 1000, 2);
                value->setMinimum(hp ? 1 : 0);
                value->setSuffix(hp ? tr(" %") : tr(" 尺"));
                auto *amount =
                    new QTableWidgetItem(hp ? QLocale(QLocale::English).toString(qRound64(track.max_life * value->value() / 100)) : "");
                auto *remove = Button(tr("删除"), "removeEvent");
                events_->setItem(row, 0, new QTableWidgetItem(hp ? tr("气血") : tr("距离")));
                events_->setCellWidget(row, 1, time);
                events_->setCellWidget(row, 2, value);
                events_->setItem(row, 3, amount);
                events_->setCellWidget(row, 4, remove);
                connect(time, &QDoubleSpinBox::valueChanged, this, [this, i](double seconds) {
                    plan_.targets[current_].events[i].frame = qRound(seconds * fps);
                    Refresh();
                });
                connect(value, &QDoubleSpinBox::valueChanged, this, [this, i, hp, amount](double val) {
                    auto &t     = plan_.targets[current_];
                    auto &event = t.events[i];
                    if (hp) {
                        event.life_basis_points = qRound(val * 100);
                        amount->setText(QLocale(QLocale::English).toString(qRound64(t.max_life * val / 100)));
                    } else {
                        event.distance_hundredths = qRound(val * 100);
                    }
                    Refresh();
                });
                connect(remove, &QToolButton::clicked, this, [this, i, hp] {
                    auto &list  = plan_.targets[current_].events;
                    auto &event = list[i];
                    (hp ? event.life_basis_points : event.distance_hundredths).reset();
                    if (!event.life_basis_points && !event.distance_hundredths) {
                        list.erase(list.begin() + i);
                    }
                    ShowEvents();
                });
            }
        }
        Refresh();
    }

    void BuildSwitches()
    {
        auto *page   = new QWidget;
        auto *layout = new QVBoxLayout(page);
        auto *add    = Button(tr("＋ 添加切换"), "addSwitch");
        layout->addWidget(add, 0, Qt::AlignLeft);
        switches_ = Table({ tr("切换时间"), tr("切换至"), {} });
        switches_->setObjectName("targetSwitches");
        layout->addWidget(switches_);
        tabs_->addTab(page, tr("切换目标"));
        connect(add, &QToolButton::clicked, this, [this] {
            if (plan_.targets.size() < 2) {
                notice_->setText(tr("请先在目标设置中添加目标"));
                return;
            }
            const int next = (plan_.switches.back().index + 1) % plan_.targets.size();
            if (plan_.switches.size() >= MaximumTargetEvents) {
                notice_->setText(tr("切换次数已达上限"));
                return;
            }
            auto frame = std::max(plan_.targets[next].enter, std::min(duration_ - 1, plan_.switches.back().frame + 30 * fps));
            plan_.switches.push_back({ frame, next });
            ShowSwitches();
            switches_->scrollToBottom();
            Refresh();
        });
    }

    void ShowSwitches()
    {
        switches_->setRowCount(0);
        for (int i = 1; i < int(plan_.switches.size()); ++i) {
            switches_->insertRow(i - 1);
            auto *time = Seconds(plan_.switches[i].frame);
            time->setMinimum(1. / fps);
            auto *target = new QComboBox;
            FillTargets(target, plan_.switches[i].index);
            auto *remove = Button(tr("删除"), "removeSwitch");
            switches_->setCellWidget(i - 1, 0, time);
            switches_->setCellWidget(i - 1, 1, target);
            switches_->setCellWidget(i - 1, 2, remove);
            connect(time, &QDoubleSpinBox::valueChanged, this, [this, i](double seconds) {
                plan_.switches[i].frame = qRound(seconds * fps);
                Refresh();
            });
            connect(target, &QComboBox::currentIndexChanged, this, [this, i](int n) {
                if (n >= 0) {
                    plan_.switches[i].index = n;
                    Refresh();
                }
            });
            connect(remove, &QToolButton::clicked, this, [this, i] {
                plan_.switches.erase(plan_.switches.begin() + i);
                ShowSwitches();
                Refresh();
            });
        }
    }

    void BuildTeam()
    {
        auto *page     = new QWidget;
        auto *layout   = new QVBoxLayout(page);
        auto *controls = new QHBoxLayout;
        auto *box      = new QComboBox;
        box->setObjectName("teamEffect");
        for (const auto &info : buffs) {
            box->addItem(GameIcon(info.icon), Text(info.name));
        }
        auto *add = Button(tr("＋ 添加区间"), "addWindow");
        controls->addWidget(box);
        controls->addWidget(add);
        controls->addStretch();
        controls->addWidget(new QLabel(tr("周期为 0 时仅生效一次")));
        layout->addLayout(controls);
        effects_ = Table({ tr("团队增益"), tr("首次生效"), tr("持续时间"), tr("周期"), tr("覆盖率"), {} });
        effects_->setObjectName("teamWindows");
        effects_->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Fixed);
        effects_->setColumnWidth(0, 160);
        layout->addWidget(effects_);
        tabs_->addTab(page, tr("团队增益"));
        connect(add, &QToolButton::clicked, this, [this, box] {
            if (plan_.windows.size() >= MaximumTargetEvents) {
                notice_->setText(tr("增益区间已达上限"));
                return;
            }
            const int i = box->currentIndex();
            plan_.windows.push_back({ static_cast<TeamEffect>(i), 0, buffs[i].seconds * fps, 0 });
            ShowTeam();
            effects_->scrollToBottom();
        });
    }

    void UpdateCoverage()
    {
        for (int i = 0; i < int(plan_.windows.size()); ++i) {
            const auto effect = plan_.windows[i].effect;
            int        active = 0;
            for (auto [a, b] : Coverage(plan_.windows, effect, duration_)) {
                active += b - a;
            }
            auto *item = effects_->item(i, 4);
            item->setText(QString::number(100. * active / duration_, 'f', 1) + '%');
            item->setToolTip(tr("合计覆盖 %1 秒").arg(double(active) / fps));
        }
        Refresh();
    }

    void ShowTeam()
    {
        effects_->setRowCount(0);
        for (int i = 0; i < int(plan_.windows.size()); ++i) {
            const auto &window = plan_.windows[i];
            const auto &info   = buffs.at(int(window.effect));
            effects_->insertRow(i);
            auto *check = new QCheckBox(Text(info.name));
            check->setIcon(GameIcon(info.icon));
            check->setIconSize({ 22, 22 });
            check->setChecked(window.enabled);
            effects_->setCellWidget(i, 0, check);
            connect(check, &QCheckBox::toggled, this, [this, i](bool enabled) {
                plan_.windows[i].enabled = enabled;
                UpdateCoverage();
            });
            int column = 1;
            for (auto key : { &TeamWindow::start, &TeamWindow::length, &TeamWindow::period }) {
                auto *time = Seconds(window.*key);
                if (key == &TeamWindow::length) {
                    time->setMinimum(1. / fps);
                }
                effects_->setCellWidget(i, column++, time);
                connect(time, &QDoubleSpinBox::valueChanged, this, [this, i, key](double value) {
                    plan_.windows[i].*key = qRound(value * fps);
                    UpdateCoverage();
                });
            }
            effects_->setItem(i, 4, new QTableWidgetItem);
            auto *remove = Button(tr("删除"), "deleteWindow");
            effects_->setCellWidget(i, 5, remove);
            connect(remove, &QToolButton::clicked, this, [this, i] {
                plan_.windows.erase(plan_.windows.begin() + i);
                ShowTeam();
            });
        }
        UpdateCoverage();
    }

    void Save()
    {
        if (auto *field = focusWidget()) {
            field->clearFocus();
        }
        auto saved = plan_;
        for (auto &t : saved.targets) {
            std::ranges::stable_sort(t.events, {}, &TargetEvent::frame);
        }
        std::ranges::stable_sort(saved.switches, {}, &TargetSwitch::frame);
        try {
            ValidateEncounter(saved);
            for (const auto &sw : saved.switches) {
                if (sw.frame >= duration_) {
                    throw std::invalid_argument("切换时间必须早于战斗结束时间");
                }
            }
            auto       &first  = saved.targets.front();
            const auto &before = original_.targets.front();
            QString     script = options_->FlowSource();
            if (first.initial != before.initial || first.events != before.events) {
                script = TargetSource(script, first);
            }
            auto compiled = CompileFlowMacro(script);
            if (!compiled.errors.isEmpty()) {
                notice_->setText(compiled.ErrorText());
                return;
            }
            // Store only exceptions to the current raid preset. Toggling full
            // raid continues to work after editing an unrelated target.
            const auto              old = options_->Config().encounter;
            std::vector<TeamWindow> overrides;
            for (int n = 0; n < int(TeamEffect::Count); ++n) {
                const auto effect   = static_cast<TeamEffect>(n);
                const auto matching = [effect](const auto &list) {
                    std::vector<TeamWindow> rows;
                    for (auto w : list) {
                        if (w.effect == effect) {
                            rows.push_back(w);
                        }
                    }
                    return rows;
                };
                auto rows = matching(saved.windows);
                if (rows == matching(original_.windows)) {
                    rows = matching(old.windows);
                } else if (rows.empty() && !matching(original_.windows).empty()) {
                    rows.push_back({ effect, 0, 1, 0, false });
                }
                overrides.insert(overrides.end(), rows.begin(), rows.end());
            }
            saved.windows = std::move(overrides);
            first.events.clear();
            first.initial = {};
            if (saved.targets.size() == 1 && first.name == "目标 1" && first.max_life == 10000000 && !first.enter &&
                first.leave == MaximumFlowFrame && saved.switches.size() == 1)
            {
                saved.targets.clear();
                saved.switches.clear();
            }
            options_->SetEncounter(saved, script);
            accept();
        } catch (const std::exception &e) {
            notice_->setText(QString::fromUtf8(e.what()));
        }
    }
};
} // namespace

EncounterPanel::EncounterPanel(SimulationOptions *options, QWidget *parent) : QFrame(parent), options_(options)
{
    setObjectName("encounter");
    setFixedHeight(110);
    auto *layout = new QHBoxLayout(this);
    layout->setContentsMargins(12, 6, 12, 6);
    auto *title  = new QVBoxLayout;
    auto *edit   = Button(tr("战斗时间轴"), "openEncounter");
    auto *script = Button(tr("流程宏"), "editFlowScript");
    title->addWidget(edit);
    title->addWidget(script);
    layout->addLayout(title);
    auto *tracks = new Tracks(true, this);
    tracks->setCursor(Qt::PointingHandCursor);
    tracks->open = [this] {
        Edit(false);
    };
    layout->addWidget(tracks, 1);
    auto *actions = new QVBoxLayout;
    auto *targets = Button(tr("目标设置"), "editTargets");
    auto *team    = Button(tr("团队增益"), "editTeam");
    actions->addWidget(targets);
    actions->addWidget(team);
    layout->addLayout(actions);
    connect(targets, &QToolButton::clicked, this, [this] { Edit(false); });
    connect(edit, &QToolButton::clicked, this, [this] { Edit(false); });
    connect(team, &QToolButton::clicked, this, [this] { Edit(true); });
    connect(script, &QToolButton::clicked, options, &SimulationOptions::ShowFlow);
    auto refresh = [this, options, tracks, targets, team, script] {
        try {
            const auto plan = EditPlan(options->Config());
            tracks->Load(plan, options->DurationFrames(), plan.switches.front().index);
            setFixedHeight(std::ranges::any_of(plan.windows, &TeamWindow::enabled) ? 110 : 90);
            targets->setText(tr("目标 %1").arg(plan.targets.size()));
            team->setText(tr("团队增益 %1").arg(std::ranges::count_if(plan.windows, &TeamWindow::enabled)));
            script->setText(tr("流程宏"));
        } catch (const std::exception &) {
            tracks->Load({}, 1);
            script->setText(tr("检查流程宏"));
        }
    };
    connect(options, &SimulationOptions::InputsChanged, this, refresh);
    refresh();
}

void EncounterPanel::Edit(bool team)
{
    try {
        EncounterDialog dialog(options_, options_->Config(), team, this);
        dialog.exec();
    } catch (const std::exception &) {
        options_->FocusFlowMacro();
    }
}
} // namespace desktop
