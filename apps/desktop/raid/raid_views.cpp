#include <algorithm>
#include <bit>
#include <cmath>
#include <numeric>

#include <QDialogButtonBox>
#include <QGridLayout>
#include <QScrollBar>
#include <QSignalBlocker>

#include "raid_widgets.h"

namespace desktop {
using namespace raid_ui;

namespace {
QFrame *panel(QString title, QTableWidget *view, QString description = {})
{
    auto *q = card();
    auto *v = column(q, 14, 8);
    v->addWidget(label(title, 15, "#edf2f8", 600));
    v->addWidget(view, 1);
    if (!description.isEmpty()) {
        v->addWidget(label(description, 12, "#94a7bb"));
    }
    return q;
}

const char *logKey(int index)
{
    return index == 0 ? "casts" : index == 1 ? "emissions" : "events";
}

int timeAt(const J &x, int mode)
{
    return x[mode == 1 ? 2 : 0];
}

const J &findMember(const J &result, int id)
{
    for (auto &m : result["members"]) {
        if (m[0] == id) {
            return m;
        }
    }
    throw std::out_of_range("找不到该输出成员");
}

auto dialogStyle()
{
    return QStringLiteral("QDialog{background:#151a21;} QDialog QPushButton{min-height:29px;padding:0 14px;}");
}
} // namespace

void RaidPage::Impl::stopPlay()
{
    play.stop();
    host->findChild<QPushButton *>("raidPlay")->setText("播放");
}

void RaidPage::Impl::reports()
{
    auto *analysis = new QWidget;
    auto *a        = new QHBoxLayout(analysis);
    a->setContentsMargins(0, 0, 0, 0);
    a->setSpacing(12);
    rank = table({ "成员", "小队", "无团辅", "模拟秒伤", "团辅收益", "提升" });
    rank->setObjectName("raidRanking");
    sources = table({ "增益", "来源", "触发 / 场", "平均覆盖", "收益" });
    sources->setObjectName("raidSources");
    a->addWidget(panel("成员收益", rank, "双击成员查看技能明细"), 11);
    a->addWidget(panel("增益来源", sources, "同名增益按受益人合并，点击查看来源与逐条复算。"), 10);
    QObject::connect(rank, &QTableWidget::cellDoubleClicked, host, [this](int i, int) {
        skillDetails(rank->item(i, 0)->data(Qt::UserRole).toInt());
    });
    QObject::connect(sources, &QTableWidget::cellClicked, host, [this](int i, int c) {
        const auto t = tracks[i];
        if (c == 4) {
            schedule(result["rounds"], t.who, t.key);
        } else {
            effectDetails(t.who, t.key);
        }
    });
    pages->addWidget(analysis);
    auto *replay     = new QWidget;
    auto *v          = column(replay, 0, 12);
    auto *plotCard   = card();
    auto *plotLayout = column(plotCard, 15, 8);
    auto *h          = line(plotLayout);
    h->addWidget(label("首场团队秒伤", 15, "#e4eaf2", 600));
    h->addStretch();
    playStamp = label("", 13, "#b7c8d8");
    h->addWidget(playStamp);
    auto *toggle = button("播放", "raidPlay", [this] {
        if (play.isActive()) {
            stopPlay();
        } else if (ready()) {
            if (frame->value() == frame->maximum()) {
                frame->setValue(0);
            }
            play.start(62);
            host->findChild<QPushButton *>("raidPlay")->setText("暂停");
        }
    });
    toggle->setFixedWidth(72);
    h->addWidget(toggle);
    replayChart = new Plot;
    plotLayout->addWidget(replayChart, 1);
    frame = new QSlider(Qt::Horizontal);
    frame->setObjectName("raidCursor");
    frame->setPageStep(16);
    plotLayout->addWidget(frame);
    v->addWidget(plotCard, 4);
    auto *lower = line(v, 12);
    v->setStretch(1, 7);
    auto *logs   = card();
    auto *list   = column(logs);
    auto *filter = line(list);
    logType      = new QComboBox;
    logType->addItems({ "技能施放", "增益触发", "伤害事件" });
    replayMember = new QComboBox;
    filter->addWidget(logType);
    filter->addWidget(replayMember);
    filter->addStretch();
    filter->addWidget(button("上一帧", "raidLink", [this] { frame->setValue(frame->value() - 1); }));
    filter->addWidget(button("下一帧", "raidLink", [this] { frame->setValue(frame->value() + 1); }));
    records = table({ "时间", "成员", "招式", "宏行", "帧号" });
    records->setObjectName("raidEvents");
    list->addWidget(records, 1);
    activeEffects = table({ "生效增益", "施放者", "剩余时间" });
    lower->addWidget(logs, 6);
    lower->addWidget(panel("生效中的增益", activeEffects), 4);
    replayChart->seek = [this](int t) {
        frame->setValue(t);
    };
    QObject::connect(&play, &QTimer::timeout, host, [this] {
        if (frame->value() == frame->maximum()) {
            stopPlay();
        } else {
            frame->setValue(frame->value() + 1);
        }
    });
    QObject::connect(frame, &QSlider::valueChanged, host, [this](int t) { seek(t); });
    QObject::connect(records, &QTableWidget::cellClicked, host, [this](int i, int) {
        stopPlay();
        frame->setValue(records->item(i, 0)->data(Qt::UserRole).toInt());
    });
    for (auto *filter : { replayMember, logType }) {
        QObject::connect(filter, &QComboBox::currentIndexChanged, host, [this] { replayRows(); });
    }
    pages->addWidget(replay);
    auto *support  = new QWidget;
    auto *sv       = column(support, 0, 12);
    auto *rc       = card();
    auto *chartBox = column(rc);
    auto *sh       = line(chartBox);
    supportMember  = new QComboBox;
    supportMember->setObjectName("raidSupportMember");
    sh->addWidget(supportMember);
    balance = label("", 13, "#64dbc1", 500);
    sh->addWidget(balance, 1);
    sh->addWidget(button("心法配置", "raidLink", [this] {
        if (supportMember->count() && !task) {
            edit(supportMember->currentData().toInt());
        }
    }));
    resources = new Plot;
    chartBox->addWidget(resources, 1);
    at = new QSlider(Qt::Horizontal);
    chartBox->addWidget(at);
    sv->addWidget(rc, 4);
    auto *pair = line(sv, 12);
    sv->setStretch(1, 7);
    cooldowns = table({ "技能", "配置调息", "施放次数", "剩余 / 充能" });
    actions   = table({ "时间", "招式", "宏行", "资源一", "资源二" });
    pair->addWidget(panel("技能调息", cooldowns, "调息按技能、奇穴与秘籍配置计算，部分基础值待实测。"));
    pair->addWidget(panel("首场施放", actions, "点击记录定位，拖动曲线逐帧查看。"));
    resources->seek = [this](int t) {
        at->setValue(t);
    };
    QObject::connect(at, &QSlider::valueChanged, host, [this](int t) { resourceFrame(t); });
    QObject::connect(supportMember, &QComboBox::currentIndexChanged, host, [this] { resourceRows(); });
    QObject::connect(actions, &QTableWidget::cellClicked, host, [this](int i, int) {
        at->setValue(actions->item(i, 0)->data(Qt::UserRole).toInt());
    });
    pages->addWidget(support);
}

void RaidPage::Impl::refreshReports()
{
    stopPlay();
    rank->setRowCount(0);
    sources->setRowCount(0);
    QSignalBlocker b1(replayMember), b2(supportMember), b3(frame), b4(at);
    replayMember->clear();
    replayMember->addItem("全团成员", 0);
    supportMember->clear();
    QVector<int> ids;
    for (int i = 0; i < 25; ++i) {
        auto &m       = person(i);
        int   id      = m["id"];
        auto  caption = QString("%1 · %2").arg(i + 1).arg(name(m));
        replayMember->addItem(face(m), caption, id);
        if (output(m)) {
            ids.append(id);
        } else {
            supportMember->addItem(face(m), caption, i);
        }
    }
    if (ready()) {
        std::stable_sort(ids.begin(), ids.end(), [this](int i, int j) { return dps[i] > dps[j]; });
        for (int id : ids) {
            row(rank,
                { name(member(id)),
                  group(index(id)),
                  num(base[id]),
                  num(dps[id]),
                  diff(dps[id] - base[id]),
                  base[id] > 0 ? num((dps[id] / base[id] - 1) * 100, 2) + "%" : "—" },
                face(member(id)),
                id);
            rank->item(rank->rowCount() - 1, 4)->setForeground(QColor(dps[id] >= base[id] ? "#61dbbb" : "#ef9489"));
        }
        for (auto &t : tracks) {
            row(sources,
                { t.title,
                  t.from,
                  num(double(t.count) / result["rounds"].get<int>(), 1),
                  rule(t.key).value("instant", false) ? QStringLiteral("瞬时") : num(t.average, 1) + "%",
                  "复算" },
                GameIcon(rule(t.key)["pic"].get<int>()));
            sources->item(sources->rowCount() - 1, 4)->setForeground(QColor("#61dbbb"));
        }
    }
    int time = std::min(64, ticks() - 1);
    frame->setRange(0, ticks() - 1);
    frame->setValue(time);
    at->setRange(0, ticks() - 1);
    at->setValue(time);
    replayChart->setData(series, ticks());
    replayRows();
    resourceRows();
}

void RaidPage::Impl::replayRows()
{
    records->setRowCount(0);
    activeEffects->setRowCount(0);
    playStamp->clear();
    eventOrder.clear();
    if (!ready()) {
        return;
    }
    int mode = logType->currentIndex(), id = replayMember->currentData().toInt();
    records->setHorizontalHeaderLabels(
        { "时间",
          "成员",
          mode == 1 ? "增益" : "招式",
          mode == 2   ? "会心"
          : mode == 1 ? "触发来源"
                      : "宏行",
          mode == 2   ? "伤害"
          : mode == 1 ? "时长 / 回复"
                      : "帧号" });
    auto &events = result["first"][logKey(mode)];
    for (int i = 0; i < int(events.size()); i++) {
        if (!id || events[i][mode == 1 ? 0 : 1] == id) {
            eventOrder.push_back(i);
        }
    }
    if (mode == 2) {
        std::stable_sort(eventOrder.begin(), eventOrder.end(), [&](int x, int y) { return events[x][0] < events[y][0]; });
    }
    seek(frame->value());
}

void RaidPage::Impl::seek(int t)
{
    if (!ready()) {
        return;
    }
    replayChart->cursor(t);
    playStamp->setText(stamp(t) + "   ·   第 " + QString::number(t) + " 帧");
    int        mode   = logType->currentIndex();
    auto      &events = result["first"][logKey(mode)];
    const auto start  = std::lower_bound(eventOrder.begin(), eventOrder.end(), t, [&](int i, int time) {
        return timeAt(events[i], mode) < time;
    });
    int        offset = std::max(0, int(start - eventOrder.begin()) - 2);
    records->setUpdatesEnabled(false);
    records->setRowCount(0);
    for (int i = offset; i < std::min(int(eventOrder.size()), offset + 48); i++) {
        auto &e     = events[eventOrder[i]];
        int   when  = timeAt(e, mode);
        int   id    = e[mode == 1 ? 0 : 1];
        auto  skill = mode == 1 ? str(rule(e[1])["name"]) : str(e[mode == 2 ? 2 : 3]);
        auto  detail =
            mode == 2 ? (e[4] == 1 ? QString("会心") : QString("—")) : QString::number(e[mode == 1 ? 5 : 2].get<int>());
        if (mode == 1) {
            if (e[8] == 0) {
                detail = e[5] == 0 ? str(e[6]) : "第 " + detail + " 行";
            } else {
                const auto cause = rule(e[1]).value("trigger", "");
                detail           = name(member(e[8])) + " · " + (cause == "crit" ? QStringLiteral("会心") : str(e[6]));
            }
        }
        auto amount = mode == 2   ? num(e[3].get<double>())
                      : mode == 1 ? num((e[3].get<int>() - when) / 16., 2) + " 秒"
                                  : QString::number(when);
        if (mode == 1 && rule(e[1]).value("instant", false)) {
            amount = "回复 " + num(e[7]);
        }
        row(records, { stamp(when), name(member(id)), skill, detail, amount }, face(member(id)), when);
        if (when == t) {
            for (int c = 0; c < 5; c++) {
                records->item(i - offset, c)->setBackground(QColor("#1b3c38"));
            }
        }
    }
    records->verticalScrollBar()->setValue(0);
    records->setUpdatesEnabled(true);
    activeEffects->setRowCount(0);
    int focus = replayMember->currentData().toInt();
    for (auto &track : tracks) {
        int         last  = 0;
        const auto &spans = focus ? track.recipients[focus] : track.spans;
        for (auto [l, r] : spans) {
            if (l <= t && t < r) {
                last = r;
            }
        }
        if (last > t) {
            row(activeEffects,
                { track.title, track.from, num((last - t) / 16., 2) + " 秒" },
                GameIcon(rule(track.key)["pic"].get<int>()));
        }
    }
}

void RaidPage::Impl::resourceRows()
{
    actions->setRowCount(0);
    cooldowns->setRowCount(0);
    balance->clear();
    resources->setData({}, ticks());
    if (!ready() || !supportMember->count()) {
        balance->setText(supportMember->count() ? "等待运行" : "阵容中没有坦克或治疗");
        return;
    }
    auto &p     = person(supportMember->currentData().toInt());
    auto &rec   = result["first"]["support"].at(std::to_string(p["id"].get<int>()));
    auto &names = rec["names"];
    actions->setHorizontalHeaderLabels(
        { "时间", "招式", "宏行", names.size() > 0 ? str(names[0]) : "帧号", names.size() > 1 ? str(names[1]) : "—" });
    QVector<double> v(ticks()), w;
    if (names.size() > 1) {
        w.resize(ticks());
    }
    int  cursor = 0;
    auto fill   = [&](int end) {
        for (; cursor < end; ++cursor) {
            if (!names.empty()) {
                v[cursor] = cursor ? v[cursor - 1] : rec["initial"][0].get<double>();
            }
            if (names.size() > 1) {
                w[cursor] = cursor ? w[cursor - 1] : rec["initial"][1].get<double>();
            }
        }
    };
    for (auto &e : rec["log"]) {
        int f = e[0];
        if (e[1] == "resource") {
            fill(f + 1);
            v[f] = e[2];
            if (names.size() > 1) {
                w[f] = e[3];
            }
        }
        if (e[1] == "cast") {
            row(actions,
                { stamp(f), str(e[2]), num(e[3]), num(names.size() ? e[4].get<int>() : f), names.size() > 1 ? num(e[5]) : "—" },
                {},
                f);
        }
    }
    if (names.empty()) {
        balance->setText("首场增益覆盖");
        for (auto &e : result["first"]["emissions"]) {
            if (e[0] == p["id"]) {
                for (int i = e[2]; i < e[3]; i++) {
                    v[i] = 1.;
                }
            }
        }
    } else {
        fill(ticks());
    }
    resources->setData(std::move(v), ticks(), std::move(w));
    resourceFrame(at->value());
}

void RaidPage::Impl::resourceFrame(int t)
{
    if (!ready() || !supportMember->count()) {
        return;
    }
    resources->cursor(t);
    auto               &p      = person(supportMember->currentData().toInt());
    int                 id     = p["id"];
    auto               &rec    = result["first"]["support"].at(std::to_string(id));
    auto               &names  = rec["names"];
    auto                values = rec["initial"];
    QHash<QString, int> cd, charges, counts, preparing;
    int                 gcd = 0;
    for (auto &e : rec["log"]) {
        if (e[1] == "cast") {
            ++counts[str(e[2])];
        }
        if (e[0] > t) {
            continue;
        }
        if (e[1] == "prepare") {
            preparing[str(e[2])] = e[3];
        }
        if (e[1] == "cd") {
            cd[str(e[2])] = e[3];
        }
        if (e[1] == "gcd" && e[2] == 0) {
            gcd = e[3];
        }
        if (e[1] == "charge") {
            charges[str(e[2])] = e[3];
        }
        if (e[1] == "resource") {
            for (int k = 0; k < int(names.size()); ++k) {
                values[k] = e[k + 2];
            }
        }
    }
    QStringList parts{ stamp(t) };
    for (int k = 0; k < int(names.size()); k++) {
        parts << str(names[k]) + " " + num(values[k]) + " / " + num(rec["caps"][k]);
    }
    if (gcd > t) {
        parts << "公共调息 " + num((gcd - t) / 16., 2) + " 秒";
    }
    balance->setText(parts.join("    "));
    cooldowns->setRowCount(0);
    for (auto &s : rec["skills"]) {
        QString n        = str(s[0]);
        int     duration = s[1], q = s[4], left = std::max(0, cd[n] - t);
        row(cooldowns,
            { n,
              duration >= 28800 ? "每场一次"
              : duration <= 1   ? "无"
                                : num(duration / 16., 2) + " 秒",
              QString::number(counts[n]),
              preparing[n] > t ? (s[5] > 1 ? "引导中 " : "运功中 ") + num((preparing[n] - t) / 16., 2) + " 秒"
              : left           ? duration >= 28800 ? "已使用" : num(left / 16., 2) + " 秒"
              : q > 1          ? QString("%1 / %2").arg(charges.value(n, q)).arg(q)
                               : QString("已就绪") });
    }
    int current = -1;
    for (int i = 0; i < actions->rowCount(); ++i) {
        if (actions->item(i, 0)->data(Qt::UserRole).toInt() <= t) {
            current = i;
        }
    }
    if (current >= 0) {
        actions->selectRow(current);
        actions->scrollToItem(actions->item(current, 0), QAbstractItemView::PositionAtCenter);
    } else {
        actions->clearSelection();
    }
}

void RaidPage::Impl::skillDetails(int id)
{
    if (!ready()) {
        return;
    }
    QDialog dlg(host);
    dlg.setStyleSheet(dialogStyle());
    dlg.setWindowTitle(name(member(id)) + " · 技能统计");
    auto *v    = column(&dlg);
    auto *view = table({ "技能", "秒伤", "占比", "场均命中", "会心率" });
    v->addWidget(view);
    auto            &m = findMember(result, id);
    int              n = result["rounds"];
    QVector<QString> names;
    for (auto &[s, value] : m[3].items()) {
        names.append(QString::fromStdString(s));
    }
    std::sort(names.begin(), names.end(), [&](auto a, auto b) {
        return m[3][a.toStdString()][0] > m[3][b.toStdString()][0];
    });
    for (auto &s : names) {
        auto &t = m[3][s.toStdString()];
        row(view,
            { s,
              num(t[0].get<double>() * 16 / n / ticks(), 1),
              num(100. * t[0].get<double>() / std::max(1., m[1].get<double>()), 2) + "%",
              num(t[1].get<double>() / n, 1),
              num(100. * t[2].get<double>() / t[1].get<double>(), 2) + "%" },
            GameIcon(SchoolFromId(str(member(id)["code"])), s));
    }
    dlg.resize(780, 550);
    dlg.exec();
}

void RaidPage::Impl::sharedDetails(int key)
{
    QDialog dlg(host);
    dlg.setObjectName("raidSharedEffect");
    dlg.setStyleSheet(dialogStyle());
    dlg.setWindowTitle(str(rule(key)["name"]) + " · 来源");
    auto *v    = column(&dlg, 18, 10);
    auto *head = line(v);
    head->addWidget(label(str(rule(key)["name"]), 16, "#edf2f7", 600));
    head->addStretch();
    const auto all =
        std::find_if(tracks.cbegin(), tracks.cend(), [&](auto &t) { return t.key == key && t.who == raid::AllProviders; });
    if (all == tracks.cend()) {
        return;
    }
    head->addWidget(label("合并覆盖  " + num(all->average, 1) + "%", 16, "#69dec0", 600));
    v->addWidget(label("每人每帧只计一次，其他来源可补足空档。", 12, "#a4b5c6"));
    auto *list = table({ "位置", "施放者", "小队", "生效 / 场", "来源覆盖", "操作" });
    list->setObjectName("raidContributors");
    int count = 0;
    for (const auto &one : bySource) {
        if (one.key != key) {
            continue;
        }
        const int who = one.who;
        const int pos = index(who);
        row(list,
            { QString::number(pos + 1),
              name(member(who)),
              group(pos),
              num(double(one.count) / result["rounds"].get<int>(), 1),
              num(one.average, 1) + "%",
              "单独复算" },
            {},
            who);
        list->item(count, 1)->setIcon(face(member(who)));
        list->item(count, 5)->setForeground(QColor("#69dec0"));
        for (int c = 0; c < 6; ++c) {
            list->item(count, c)->setTextAlignment(Qt::AlignCenter);
        }
        ++count;
    }
    v->addWidget(list, 1);
    auto *actions = line(v);
    actions->addWidget(label("点击施放者查看首场记录", 12, "#a4b5c6"));
    actions->addStretch();
    actions->addWidget(button("移除全部来源复算", "raidRemoveAll", [&] {
        dlg.accept();
        schedule(result["rounds"], raid::AllProviders, key);
    }));
    QObject::connect(list, &QTableWidget::cellClicked, &dlg, [&](int i, int col) {
        const auto who = list->item(i, 0)->data(Qt::UserRole).toInt();
        dlg.accept();
        if (col == 5) {
            schedule(result["rounds"], who, key);
        } else {
            effectDetails(who, key);
        }
    });
    dlg.resize(705, 183 + std::min(count, 10) * 34);
    dlg.exec();
}

void RaidPage::Impl::effectDetails(int id, int k)
{
    if (!ready()) {
        return;
    }
    QDialog dlg(host);
    dlg.setStyleSheet(dialogStyle());
    if (id == raid::AllProviders) {
        sharedDetails(k);
        return;
    }
    dlg.setWindowTitle(name(member(id)) + " · " + str(rule(k)["name"]));
    auto       *v        = column(&dlg);
    const auto &r        = rule(k);
    const auto  scope    = r.value("scope", "");
    const bool  instant  = r.value("instant", false);
    const auto  trigger  = r.value("trigger", "");
    const bool  reactive = trigger == "crit" || trigger == "incoming" || trigger == "hit";
    const bool  lottery  = scope == "raid6";
    const bool  charge   = r.value("charge", false);
    const bool  poison   = r["k"] == "zhonghe";
    if (r["form"] == true) {
        auto *head = line(v);
        head->addWidget(label(str(r["name"]) + "  ·  " + str(r["skill"]), 15, "#edf2f7", 600));
        head->addStretch();
        const auto badge = poison ? QStringLiteral("本队 · 附伤估算") : effectScope(r);
        head->addWidget(label(badge, 13, lottery || poison ? "#efca87" : "#69dec0", 500));
    }
    auto *desc = label(lottery ? "坦克和治疗占用名额。抽中的内功成员会心提高 10%，持续 5 秒。" : str(r["kindText"]), 13, "#afbdce");
    desc->setWordWrap(true);
    v->addWidget(desc);
    if (r.contains("icd")) {
        int blocked = 0;
        for (const auto &item : result["first"]["timerBlocks"]) {
            if (item[0] == id && item[1] == k) {
                blocked = item[2];
            }
        }
        auto *cooldown = label(QString("首场调息拦截  %1 次").arg(num(blocked)), 12, "#a4b5c6");
        cooldown->setToolTip("计时依据 · " + str(r["timerSource"]));
        v->addWidget(cooldown);
    }
    auto *view =
        table({ "首场生效",
                instant ? "回复量" : "结束",
                "触发来源",
                reactive ? "触发成员" : "宏行",
                lottery  ? "抽中位置"
                : charge ? "消耗招式"
                         : "输出人数",
                lottery              ? "内功输出人数"
                : instant            ? "累计回复"
                : r["k"] == "ytcrit" ? "攻击增幅"
                                     : "层数" });
    if (lottery || charge) {
        view->horizontalHeader()->setSectionResizeMode(4, QHeaderView::Fixed);
        view->setColumnWidth(4, lottery ? 195 : 155);
    }
    view->setColumnHidden(4, instant);
    view->setColumnHidden(5, charge && !poison);
    if (poison) {
        view->setHorizontalHeaderLabels({ "首场生效", "结束", "受益成员", "档位", "消耗招式", "附加伤害" });
    }
    v->addWidget(view, 1);
    int restored = 0;
    for (auto &e : result["first"]["emissions"]) {
        if (e[0] == id && e[1] == k) {
            int count = 0;
            for (auto &m : team["party"]) {
                if (output(m) && (e[4].get<int>() & (1 << (m["id"].get<int>() - 1)))) {
                    ++count;
                }
            }
            QString affected = num(count), people;
            if (lottery && e.size() > 9) {
                QStringList ids, names;
                for (int i = 0; i < 25; ++i) {
                    const int who = person(i)["id"];
                    if ((1 << (who - 1)) & e[9].get<int>()) {
                        ids << QString::number(i + 1);
                        names << group(i) + " · " + name(person(i));
                    }
                }
                affected = ids.join(" / ");
                people   = names.join("\n");
            } else if (charge) {
                affected = e.size() > 9 && e[9] != "" ? str(e[9]) : QStringLiteral("未消耗");
            }
            if (instant) {
                restored += e[7].get<int>();
            }
            auto actual = e[8].get<int>();
            row(view,
                { stamp(e[2]),
                  instant ? "+" + num(e[7]) : stamp(e[3]),
                  poison ? name(member(1 + std::countr_zero(e[4].get<unsigned>()))) : str(e[6]),
                  poison     ? num(e[10])
                  : reactive ? name(member(actual ? actual : id))
                             : num(e[5]),
                  affected,
                  poison    ? num(e[11])
                  : lottery ? num(count)
                  : instant ? num(restored)
                            : num(e[7]) + (r["k"] == "ytcrit" ? "%" : "") },
                {},
                e[2]);
            for (int column = 0; column < 6; ++column) {
                view->item(view->rowCount() - 1, column)->setTextAlignment(Qt::AlignCenter);
            }
            if (lottery) {
                view->item(view->rowCount() - 1, 4)->setToolTip(people);
            }
        }
    }
    if (!view->rowCount()) {
        v->addWidget(label(trigger == "incoming" ? "首场未触发，可在团队参数中配置首领事件" : "首场未触发", 12, "#a3b0bf"));
    }
    auto *recipients = table({ "输出成员", "小队", "首场覆盖时长", "覆盖率", "间隔拦截" });
    recipients->setColumnHidden(4, r["form"] == true);
    v->addWidget(recipients, 1);
    recipients->setVisible(!instant);
    for (const auto &track : bySource) {
        if (track.key == k && track.who == id) {
            for (int i = 0; i < 25; ++i) {
                auto &dest = person(i);
                if (!output(dest) || (scope == "party" && i / 5 != index(id) / 5) ||
                    (scope == "self" && dest["id"] != id) || !raid::MatchesSchool(r, role(dest)))
                {
                    continue;
                }
                int who = dest["id"], duration = track.covered(who), locked = 0;
                for (const auto &entry : result["first"]["locked"]) {
                    if (entry[0] == id && entry[1] == k && (entry[3].get<int>() & (1 << (who - 1)))) {
                        ++locked;
                    }
                }
                row(recipients,
                    { name(dest), group(i), num(duration / 16., 2) + " 秒", num(duration * 100. / ticks(), 1) + "%", QString::number(locked) },
                    face(dest));
            }
        }
    }
    auto *bottom = line(v);
    if (!reactive) {
        bottom->addWidget(button("定位宏行", "raidLink", [&] {
            dlg.accept();
            macros(index(id), view->currentRow() < 0 ? 0 : view->item(view->currentRow(), 3)->text().toInt());
        }));
    }
    bottom->addStretch();
    bottom->addWidget(button("移除增益复算", "raidCompare", [&] {
        dlg.accept();
        schedule(result["rounds"], id, k);
    }));
    QObject::connect(view, &QTableWidget::cellDoubleClicked, &dlg, [&](int i, int) {
        int t = view->item(i, 0)->data(Qt::UserRole).toInt();
        dlg.accept();
        tabs->setCurrentIndex(2);
        logType->setCurrentIndex(1);
        frame->setValue(t);
    });
    dlg.resize(lottery ? 820 : 740, 575);
    dlg.exec();
}

void RaidPage::Impl::impact(const Job &j)
{
    QDialog dlg(host);
    dlg.setStyleSheet(dialogStyle());
    const bool  whole         = j.key == raid::ExcludeFormation;
    const bool  formationOnly = whole || (j.omit != raid::AllProviders && rule(j.key)["form"] == true);
    const bool  all           = j.omit == raid::AllProviders;
    const int   party         = all ? 0 : index(j.omit) / 5;
    const auto *source        = all ? nullptr : &member(j.omit);
    const auto  effect        = whole ? str(formationInfo(*source)["name"]) : str(rule(j.key)["name"]);
    dlg.setObjectName("raidImpact");
    dlg.setWindowTitle(whole ? "阵法收益" : "增益收益");
    auto      *v        = column(&dlg, 18, 12);
    auto      *view     = table({ "成员", "小队", "当前秒伤", "移除后", "净收益" });
    const auto gainText = [](double amount) {
        return (amount >= .05 ? "+" : "") + num(std::abs(amount) < .05 ? 0. : amount, 1);
    };
    std::array<double, 26> after{};
    double                 total = 0;
    for (auto &m : j.result["members"]) {
        const int id  = m[0];
        after[id]     = m[1].get<double>() * 16 / ticks() / j.count;
        total        += after[id];
    }
    // Keep the owner's party together. A teammate's macro may indirectly
    // change another party's damage, so retain those rows as well.
    for (int offset = 0; offset < 25; ++offset) {
        const int    pos  = (party * 5 + offset) % 25;
        const auto  &m    = person(pos);
        const int    id   = m["id"];
        const double gain = dps[id] - after[id];
        if (!output(m) || (formationOnly && offset >= 5 && std::abs(gain) < 0.000001)) {
            continue;
        }
        row(view, { name(m), group(pos), num(dps[id], 1), num(after[id], 1), gainText(gain) }, face(m));
        for (int c = 1; c < 5; ++c) {
            view->item(view->rowCount() - 1, c)->setTextAlignment(Qt::AlignCenter);
        }
        if (std::abs(gain) >= .05) {
            view->item(view->rowCount() - 1, 4)->setForeground(QColor(gain > 0 ? "#69e0c3" : "#ee9895"));
        }
    }
    auto *head = line(v);
    head->addWidget(label(all ? effect : group(index(j.omit)) + " · " + effect, 16, "#e6edf4", 600));
    head->addStretch();
    head->addWidget(label("团队秒伤 " + gainText(sum - total), 16, sum >= total ? "#69e0c3" : "#ee9895", 600));
    v->addWidget(label(QString("%1 · %2 场同种子对照").arg(all ? QStringLiteral("全部来源") : name(*source), num(j.count)), 12, "#a7b6c7"));
    if (!view->rowCount()) {
        delete view;
        v->addWidget(label("本队没有输出成员，团队秒伤不变。"));
        dlg.resize(530, 145);
    } else {
        v->addWidget(view, 1);
        dlg.resize(660, 150 + std::min(12, view->rowCount()) * 34);
    }
    dlg.exec();
}
} // namespace desktop
