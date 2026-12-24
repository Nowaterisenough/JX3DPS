#include <algorithm>
#include <cmath>
#include <numeric>

#include <QApplication>
#include <QDrag>
#include <QDragEnterEvent>
#include <QGridLayout>
#include <QMimeData>
#include <QSettings>
#include <QToolTip>

#include "raid_widgets.h"

namespace desktop::raid_ui {
void State::update()
{
    tracks.clear();
    bySource.clear();
    dps  = {};
    base = {};
    sum = solo = 0;
    for (int i = 0; i < 25; ++i) {
        positions[person(i)["id"].get<int>()] = i;
    }
    if (!ready()) {
        return;
    }
    const double seconds = result["seconds"].get<double>() * result["rounds"].get<int>();
    for (auto &m : result["members"]) {
        int id  = m[0];
        sum += dps[id]  = m[1].get<double>() / seconds;
        solo += base[id] = m[2].get<double>() / seconds;
    }
    auto request = raid::Request(team);
    for (auto &a : request["party"]) {
        int id = a["id"];
        for (auto &effect : a["out"]) {
            int   k = effect[0];
            Track t{ id, k, str(rule(k)["name"]), name(member(id)) };
            for (auto &v : result["coverage"]) {
                if (v[0] == id && v[1] == k) {
                    t.average = 100 * v[2].get<double>() / (16 * seconds * std::max(1, effect[3].get<int>()));
                    t.count   = v[3].get<qint64>();
                }
            }
            const auto &meta    = rule(k);
            const bool  instant = meta.value("instant", false);
            if (meta.value("trigger", "") == "incoming" && !t.count && team.value("mechanics", J::array()).empty()) {
                continue;
            }
            auto append = [](Track::Ranges &spans, int l, int r) {
                if (l >= r) {
                    return;
                }
                if (!spans.empty() && l <= spans.back().second) {
                    spans.back().second = std::max(spans.back().second, r);
                } else {
                    spans.append({ l, r });
                }
            };
            const bool  prayer = meta["k"] == "normal" || meta["k"] == "sheng";
            const bool  field  = meta.value("nativePriority", false);
            const auto &events = result["first"][prayer ? "effectivePrayers" : field ? "effectiveFields" : "emissions"];
            for (const auto &e : events) {
                if (e[0] != id || e[1] != k) {
                    continue;
                }
                if (instant) {
                    append(t.spans, e[2], e[2].get<int>() + 1);
                }
                for (int who = 1; who <= 25; ++who) {
                    if (e[4].get<int>() & (1 << (who - 1))) {
                        append(t.recipients[who], e[2], e[3]);
                    }
                }
            }
            Track::Ranges ranges;
            for (int who = 1; who <= 25; ++who) {
                auto &dest = t.recipients[who];
                if (output(member(who))) {
                    ranges += dest;
                }
            }
            std::sort(ranges.begin(), ranges.end());
            for (auto [l, r] : ranges) {
                append(t.spans, l, r);
            }
            bySource.append(std::move(t));
        }
    }
    // Keep raw publishers for drill-down, but only one lane per shared
    // effect. The backend computes the same union for every batch iteration.
    auto unite = [](Track::Ranges &ranges) {
        std::sort(ranges.begin(), ranges.end());
        Track::Ranges merged;
        for (auto [l, r] : ranges) {
            if (merged.empty() || l > merged.back().second) {
                merged.append({ l, r });
            } else {
                merged.back().second = std::max(r, merged.back().second);
            }
        }
        ranges = std::move(merged);
    };
    for (const auto &v : result["coverage"]) {
        if (v[0] != 0) {
            continue;
        }
        const int key = v[1];
        Track     all{ raid::AllProviders, key, str(rule(key)["name"]), {} };
        all.average = 100 * v[2].get<double>() / (16 * seconds * std::max(1, v[4].get<int>()));
        all.count   = v[3];
        int sources = 0;
        for (const auto &t : bySource) {
            if (t.key != key) {
                continue;
            }
            if (t.count) {
                ++sources;
            }
            all.spans += t.spans;
            for (int id = 1; id <= 25; ++id) {
                all.recipients[id] += t.recipients[id];
            }
        }
        all.from = sources ? QString("%1 人施放").arg(sources) : QStringLiteral("未触发");
        unite(all.spans);
        for (auto &spans : all.recipients) {
            unite(spans);
        }
        tracks.append(std::move(all));
    }
    for (const auto &t : bySource) {
        if (std::ranges::none_of(tracks, [&](const auto &v) { return v.who == raid::AllProviders && v.key == t.key; }))
        {
            tracks.append(t);
        }
    }
    std::stable_sort(tracks.begin(), tracks.end(), [](auto &a, auto &b) { return a.key < b.key; });
}

Seat::Seat(State &s, int i) : model(s), pos(i)
{
    setObjectName("raidSeat" + QString::number(i + 1));
    setCursor(Qt::PointingHandCursor);
    setAcceptDrops(true);
    setMouseTracking(true);
    setFocusPolicy(Qt::StrongFocus);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    connect(&anim, &QVariantAnimation::valueChanged, this, [this] { update(); });
    connect(this, &QAbstractButton::pressed, this, [this] { motion::Animate(anim, 1., .96, 90); });
    connect(this, &QAbstractButton::released, this, [this] { animate(); });
}

void Seat::animate()
{
    motion::Animate(anim, .96, 1., 190);
}

void Seat::enterEvent(QEnterEvent *)
{
    hover = true;
    update();
}

void Seat::leaveEvent(QEvent *)
{
    hover = false;
    update();
}

void Seat::mousePressEvent(QMouseEvent *e)
{
    press = e->pos();
    QAbstractButton::mousePressEvent(e);
}

void Seat::mouseMoveEvent(QMouseEvent *e)
{
    if (!dragging && (e->buttons() & Qt::LeftButton) && (press - e->pos()).manhattanLength() >= QApplication::startDragDistance())
    {
        dragging = true;
        setDown(false);
        QDrag drag(this);
        auto *mime = new QMimeData;
        mime->setData("application/x-jx3-team-slot", QByteArray::number(pos));
        drag.setMimeData(mime);
        drag.setPixmap(grab());
        drag.setHotSpot(press);
        drag.exec(Qt::MoveAction);
        dragging = false;
        animate();
    }
}

void Seat::dragEnterEvent(QDragEnterEvent *e)
{
    if (e->source() != this && e->source() && e->source()->parent() == parent() && e->mimeData()->hasFormat("application/x-jx3-team-slot"))
    {
        drop = true;
        e->acceptProposedAction();
        update();
    }
}

void Seat::dragLeaveEvent(QDragLeaveEvent *)
{
    drop = false;
    update();
}

void Seat::dropEvent(QDropEvent *e)
{
    drop  = false;
    int i = e->mimeData()->data("application/x-jx3-team-slot").toInt();
    if (i >= 0 && i < 25 && i != pos && swap) {
        e->acceptProposedAction();
        swap(i, pos);
    }
    update();
}

static void fontSize(QPainter &p, int n, QFont::Weight weight = QFont::Normal)
{
    auto f = p.font();
    f.setPixelSize(n);
    f.setWeight(weight);
    p.setFont(f);
}

void Seat::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    auto      &m        = model.person(pos);
    const bool selected = model.selected == pos;
    int        id       = m["id"];
    if (anim.state() == QVariantAnimation::Running) {
        double v = anim.currentValue().toDouble();
        p.translate(rect().center());
        p.scale(v, v);
        p.translate(-rect().center());
    }
    p.setBrush(QColor(drop ? "#255648" : selected ? "#173831" : hover ? "#222e38" : "#1c222a"));
    p.setPen(QColor(selected || drop ? "#4dc7ad" : hover || hasFocus() ? "#476476" : "#2c3440"));
    p.drawRoundedRect(QRectF(rect()).adjusted(.5, .5, -.5, -.5), 8, 8);
    int size = std::clamp(std::min(height() - 13, width() / 5), 26, 38);
    int x = width() > 155 ? 13 : 8, y = (height() - size) / 2;
    p.save();
    QPainterPath clip;
    clip.addEllipse(QRect(x, y, size, size));
    p.setClipPath(clip);
    face(m).paint(&p, QRect(x, y, size, size));
    p.restore();
    p.setBrush(Qt::NoBrush);
    p.setPen(QColor("#536374"));
    p.drawEllipse(QRect(x, y, size, size));
    if (model.team["leaders"][pos / 5] == id) {
        p.save();
        p.translate(x + size - 4, y + size - 4);
        p.setPen(QPen(QColor("#141b21"), 1.3));
        p.setBrush(QColor(model.team["shared"] == true ? "#efca87" : "#8493a4"));
        p.drawEllipse(QPointF(), 8.1, 8.1);
        p.setPen(Qt::NoPen);
        p.setBrush(QColor("#2c2419"));
        p.drawPolygon(QPolygonF{
            { -4.8, -2.7 },
            { -2,   -.5  },
            { 0,    -4   },
            { 2,    -.5  },
            { 4.8,  -2.7 },
            { 3.6,  2.2  },
            { -3.6, 2.2  }
        });
        p.drawRoundedRect(QRectF(-3.5, 3, 7, 1), .5, .5);
        p.restore();
    }
    x          += size + 10;
    int center  = height() / 2;
    int w       = width() - x - 7;
    p.setPen(QColor("#edf2f7"));
    fontSize(p, width() < 145 ? 12 : 14, QFont::Medium);
    p.drawText(QRect(x, center - 20, w, 21), Qt::AlignVCenter, p.fontMetrics().elidedText(name(m), Qt::ElideRight, w));
    auto isTank = role(m)["role"] == "tank";
    p.setPen(QColor(output(m) ? "#9dadc1" : isTank ? "#91b9ff" : "#64d8bc"));
    fontSize(p, 12);
    auto sub = output(m) ? (model.ready() ? num(model.dps[id]) + " DPS" : str(role(m)["sect"]) + " · " + str(role(m)["kind"]))
                         : (isTank ? QStringLiteral("坦克") : QStringLiteral("治疗"));
    if (m["name"] != "") {
        sub = str(role(m)["name"]);
    }
    p.drawText(QRect(x, center, w, 20), Qt::AlignVCenter, p.fontMetrics().elidedText(sub, Qt::ElideRight, w));
}

Lanes::Lanes(State &m) : model(m)
{
    setCursor(Qt::PointingHandCursor);
    setMouseTracking(true);
    connect(&reveal, &QVariantAnimation::valueChanged, this, [this] { update(); });
}

void Lanes::sync()
{
    setMinimumHeight(std::max(90, 30 + int(model.tracks.size()) * 34));
    motion::Animate(reveal, 0., 1., 340);
    update();
}

void Lanes::mousePressEvent(QMouseEvent *e)
{
    int i = (e->pos().y() - 30) / 34;
    if (e->pos().y() >= 30 && i >= 0 && i < model.tracks.size() && clicked) {
        clicked(i);
    }
}

void Lanes::mouseMoveEvent(QMouseEvent *e)
{
    int i = (e->pos().y() - 30) / 34;
    if (i >= 0 && i < model.tracks.size()) {
        auto &t = model.tracks[i];
        QToolTip::showText(e->globalPosition().toPoint(),
                           t.from + " · " + str(rule(t.key)["skill"]) + "    " + str(rule(t.key)["kindText"]) +
                               (t.who == raid::AllProviders ? "\n同名效果只计一次。点击查看各来源。" : ""),
                           this);
    }
}

void Lanes::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    if (!model.ready() || model.tracks.empty()) {
        p.setPen(QColor("#91a0af"));
        p.drawText(rect(), Qt::AlignCenter, model.ready() ? "团队增益已关闭" : "运行后显示首场增益");
        return;
    }
    int x = 233, w = width() - x - 86;
    fontSize(p, 11);
    p.setPen(QColor("#90a1b4"));
    p.drawText(5, 18, "增益");
    p.drawText(118, 18, "来源");
    p.drawText(width() - 65, 18, "平均覆盖");
    for (int i = 0; i <= 5; i++) {
        int left = x + w * i / 5;
        p.setPen(QColor("#8998ac"));
        p.drawText(QRect(left - 25, 0, 50, 28), Qt::AlignCenter, stamp(model.ticks() * i / 5).left(5));
        p.setPen(QColor("#303947"));
        p.drawLine(left, 30, left, height());
    }
    static const char *const colors[] = { "#52cbb3", "#71a6ef", "#aaa1eb", "#e0b474", "#df8fa5", "#73c9df" };
    const auto progress = reveal.state() == QVariantAnimation::Running ? reveal.currentValue().toDouble() : 1.;
    for (int i = 0; i < model.tracks.size(); i++) {
        int   y = 30 + i * 34;
        auto &t = model.tracks[i];
        GameIcon(rule(t.key)["pic"].get<int>()).paint(&p, QRect(5, y + 6, 22, 22));
        p.setPen(QColor("#d6dfe9"));
        fontSize(p, 12);
        p.drawText(35, y + 22, p.fontMetrics().elidedText(t.title, Qt::ElideRight, 80));
        p.drawText(QRect(width() - 70, y, 68, 34),
                   Qt::AlignRight | Qt::AlignVCenter,
                   rule(t.key).value("instant", false) ? QStringLiteral("瞬时") : num(t.average, 1) + "%");
        p.setPen(QColor("#9eacbf"));
        p.drawText(118, y + 22, p.fontMetrics().elidedText(t.from, Qt::ElideRight, 98));
        QColor c(colors[i % 6]);
        p.setPen(Qt::NoPen);
        p.setBrush(c.darker(134));
        for (auto [l, r] : t.spans) {
            double pos = x + w * double(l) / model.ticks();
            p.drawRoundedRect(QRectF(pos, y + 10, std::max(1., progress * w * (r - l) / model.ticks()), 13), 3, 3);
            p.fillRect(QRectF(pos, y + 10, 2, 13), c);
        }
    }
}

Plot::Plot(QWidget *w) : QWidget(w)
{
    setMinimumHeight(70);
    setMouseTracking(true);
    connect(&reveal, &QVariantAnimation::valueChanged, this, [this] { update(); });
}

void Plot::setData(QVector<double> v, int ticks, QVector<double> second)
{
    end    = ticks;
    values = std::move(v);
    other  = std::move(second);
    motion::Animate(reveal, 0., 1., 360);
    update();
}

void Plot::mousePressEvent(QMouseEvent *e)
{
    if (seek && end) {
        seek(std::clamp(int(e->position().x() * end / width()), 0, end - 1));
    }
}

void Plot::mouseMoveEvent(QMouseEvent *e)
{
    if (e->buttons() & Qt::LeftButton) {
        mousePressEvent(e);
    } else if (!values.empty()) {
        int i = std::clamp(int(e->position().x() * values.size() / width()), 0, int(values.size() - 1));
        QToolTip::showText(e->globalPosition().toPoint(), stamp(i * end / values.size()) + "   " + num(values[i], 1), this);
    }
}

void Plot::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    int h = height() - 23;
    fontSize(p, 10);
    for (int i = 0; i < 4; ++i) {
        p.setPen(QPen(QColor("#33404a"), .7, Qt::DashLine));
        p.drawLine(0, 5 + (h - 5) * i / 3, width(), 5 + (h - 5) * i / 3);
    }
    if (values.empty()) {
        return;
    }
    const auto draw = [&](const QVector<double> &points, QColor c) {
        double       peak = std::max(1., *std::max_element(points.begin(), points.end()));
        double       lo   = std::min(0., *std::min_element(points.begin(), points.end()));
        QPainterPath path;
        for (int i = 0; i < points.size(); i++) {
            QPointF xy(i * double(width()) / std::max(1, int(points.size()) - 1), h - (points[i] - lo) * (h - 6) / (peak - lo));
            if (!i) {
                path.moveTo(xy);
            } else if (points.size() <= 120) {
                auto a      = path.currentPosition();
                auto middle = (a.x() + xy.x()) / 2;
                path.cubicTo(QPointF(middle, a.y()), QPointF(middle, xy.y()), xy);
            } else {
                path.lineTo(xy);
            }
        }
        p.save();
        if (reveal.state() == QVariantAnimation::Running) {
            p.setClipRect(0, 0, int(width() * reveal.currentValue().toDouble()), height());
        }
        p.setPen(QPen(c, 1.8));
        p.drawPath(path);
        path.lineTo(width(), h);
        path.lineTo(0, h);
        QLinearGradient brush(0, 0, 0, h);
        c.setAlpha(72);
        brush.setColorAt(0, c);
        c.setAlpha(1);
        brush.setColorAt(1, c);
        p.fillPath(path, brush);
        p.restore();
    };
    draw(values, QColor("#52dfc1"));
    if (!other.empty()) {
        draw(other, QColor("#77afff"));
    }
    p.setPen(QColor("#8998ac"));
    for (int i = 0; i <= 4; i++) {
        int x = std::clamp(width() * i / 4 - 17, 0, width() - 36);
        p.drawText(QRect(x, h + 3, 36, 19), Qt::AlignCenter, stamp(end * i / 4).left(5));
    }
    if (frame >= 0 && end) {
        p.setPen(QColor("#e4bc7f"));
        int x = width() * frame / end;
        p.drawLine(x, 0, x, h);
    }
}
} // namespace desktop::raid_ui

namespace desktop {
using namespace raid_ui;

namespace {
class Identity final : public QWidget
{
    QPixmap peaks{ ":/desktop/team/peak.png" };

    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setRenderHints(QPainter::SmoothPixmapTransform | QPainter::Antialiasing);
        QPainterPath clip;
        clip.addRoundedRect(QRect(0, 0, width(), height() + 12), 11, 11);
        p.setClipPath(clip);
        auto scaled = peaks.scaled(size() * devicePixelRatioF(), Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation);
        scaled.setDevicePixelRatio(devicePixelRatioF());
        p.drawPixmap(QPointF(0, (height() - scaled.deviceIndependentSize().height()) * .38), scaled);
        QLinearGradient wash(0, 0, width(), 0);
        wash.setColorAt(0, QColor("#101e29"));
        wash.setColorAt(.37, QColor(14, 33, 45, 228));
        wash.setColorAt(1, QColor(16, 36, 50, 80));
        p.fillRect(rect(), wash);
    }
};

QSpinBox *input(QString id, int max, int initial, QString suffix)
{
    auto *b = new QSpinBox;
    b->setObjectName(id);
    b->setRange(1, max);
    b->setValue(initial);
    b->setSuffix(suffix);
    b->setGroupSeparatorShown(true);
    b->setAlignment(Qt::AlignCenter);
    b->setFixedWidth(max > 1000 ? 110 : 100);
    b->setKeyboardTracking(false);
    return b;
}
} // namespace

RaidPage::Impl::Impl(RaidPage *owner) : host(owner)
{
    host->setObjectName("raidPage");
    host->setProperty("workbenchAccent", QColor("#59dfc0"));
    host->setStyleSheet(QStringLiteral(R"(
 QWidget#raidPage { background:#0d1015; }
 QFrame#raidCard {border:1px solid #29313c;background:#151a21;border-radius:12px;}
 QWidget#raidPage QLabel, QWidget#raidPage QPushButton,QWidget#raidPage QTableWidget, QWidget#raidPage QSpinBox {font-family:Inter,"PingFang SC","Microsoft YaHei";font-size:13px;}
 QWidget#raidPage QPushButton{min-height:29px;padding:1px 11px;font-weight:500;color:#d8e2ec;border:1px solid #323c49;background:#202730;border-radius:7px;}
 QWidget#raidPage QPushButton:hover{background:#2a3743;border-color:#516478;}
 QWidget#raidPage QPushButton:pressed{background:#151e26;}
 QWidget#raidPage QPushButton:disabled{color:#657382;}
 QWidget#raidPage QPushButton#raidRun{background:#59dfc0;color:#08271e;font-weight:600;border-color:#78efd4;}
 QWidget#raidPage QPushButton#raidRun:hover{background:#80efd4;}
 QWidget#raidPage QPushButton#raidRun:disabled{background:#29433f;color:#89aaa4;border-color:#365751;}
 QWidget#raidPage QPushButton#raidLink{border:none;background:transparent;padding:0 3px;color:#99acbd;font-size:12px;}
 QWidget#raidPage QPushButton#raidLink:hover{color:#69e9cb;}
 QWidget#raidPage QPushButton[raidFormation="true"]{min-height:23px;padding:0 8px;border-radius:6px;font-size:12px;color:#edcc94;background:#28251f;border:1px solid #41372a;}
 QWidget#raidPage QPushButton[raidFormation="true"]:hover, QWidget#raidPage QPushButton[raidFormation="true"]:focus{color:#ffe2ae;background:#3a3124;border-color:#987843;}
 QWidget#raidPage QPushButton[raidFormation="true"]:pressed{background:#201e1b;}
 QWidget#raidPage QPushButton[raidFormation="true"][muted="true"]{color:#95a4b6;background:#202730;border-color:#323c49;}
 QWidget#raidPage QScrollArea,QWidget#raidPage QScrollArea>QWidget>QWidget,QWidget#raidPage QListWidget,QWidget#raidPage QTableWidget {border:none;background:transparent;}
 QWidget#raidPage QListWidget::item{border:0;padding:4px 0;color:#c9d8e7;}
 QWidget#raidPage QListWidget::item:hover{background:#28323e;border-radius:5px;}
 QWidget#raidPage QSlider::groove:horizontal{height:5px;background:#343f4c;border-radius:2px;}
 QWidget#raidPage QSlider::handle:horizontal{width:12px;margin:-4px 0;border-radius:6px;background:#62dbc1;}
 QWidget#raidPage QSlider::sub-page:horizontal{background:#349985;border-radius:2px;}
 QWidget#raidPage QProgressBar{border-radius:6px;background:#182632;color:#e9f5ff;text-align:center;}
 QWidget#raidPage QProgressBar::chunk{background:#23574d;}
 )"));
    auto *root = column(host, 0, 10);
    auto *top  = line(root, 7);
    tabs       = new SegmentedTabBar;
    tabs->SetCardStyle(34, 20, 13);
    for (auto text : { "团队编排", "增益分析", "战斗回放", "技能与资源" }) {
        tabs->addTab(text);
    }
    tabs->setObjectName("raidTabs");
    top->addWidget(tabs);
    top->addStretch();
    bar          = new QWidget;
    auto *config = new QHBoxLayout(bar);
    config->setContentsMargins(0, 0, 0, 0);
    config->setSpacing(7);
    params = button("", "raidSettings", [this] { setParameters(); });
    params->setToolTip("战斗参数与首领阶段");
    rounds = input("raidRounds", raid::MaxRounds, team["count"], " 场");
    threads =
        input("raidWorkers", std::clamp(QThread::idealThreadCount(), 1, 128), std::clamp(QThread::idealThreadCount(), 1, 128), " 线程");
    single = button("单场运行", "raidSingle", [this] { host->Run(true); });
    run    = button("批量运行  F5", "raidRun", [this] { host->Run(); });
    QObject::connect(rounds, &QSpinBox::valueChanged, host, [this](int n) { team["count"] = n; });
    for (QWidget *w : QList<QWidget *>{ params, rounds, threads, single, run }) {
        config->addWidget(w);
    }
    top->addWidget(bar);
    progressBar    = new QWidget;
    auto *activity = new QHBoxLayout(progressBar);
    activity->setContentsMargins(0, 0, 0, 0);
    progress = new QProgressBar;
    progress->setFixedSize(230, 26);
    progress->setObjectName("raidProgress");
    running = label("", 12);
    running->setFixedWidth(189);
    cancel = button("取消运行", "raidCancel", [this] { host->Cancel(); });
    cancel->setFixedWidth(100);
    activity->addWidget(progress);
    activity->addWidget(running);
    activity->addWidget(cancel);
    top->addWidget(progressBar);
    progressBar->hide();
    auto *rowTop = line(root);
    plans        = button("", "raidSchemes", [this] { planMenu(); });
    rowTop->addWidget(plans);
    rowTop->addWidget(button("撤销", "raidUndo", [this] {
        if (task || undo.empty()) {
            return;
        }
        team = std::move(undo.back());
        undo.pop_back();
        result = nullptr;
        draw();
    }));
    status = label("", 12, "#95a4b5");
    status->setObjectName("raidStatus");
    status->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    rowTop->addWidget(status, 1);
    elapsed = label("", 12, "#96adbb");
    elapsed->setObjectName("raidElapsed");
    rowTop->addWidget(elapsed);
    rowTop->addWidget(button("团队宏", "raidMacros", [this] { macros(selected); }));
    rowTop->addWidget(button("导出", "raidExport", [this] { save(ready()); }));
    pages = new QStackedWidget;
    root->addWidget(pages, 1);
    auto *home = new QWidget;
    auto *body = new QGridLayout(home);
    body->setContentsMargins(0, 0, 0, 0);
    body->setSpacing(12);
    auto *gridBox    = card();
    auto *gridLayout = column(gridBox, 13, 5);
    auto *gridHead   = line(gridLayout);
    gridHead->addWidget(label("团队阵容", 15, "#edf1f7", 600));
    hero = label("", 12, "#a0b1c5");
    gridHead->addSpacing(9);
    gridHead->addWidget(hero);
    gridHead->addStretch();
    gridHead->addWidget(button("从单人工作台载入", "raidAdopt", [this] {
        if (task || !host->readSolo) {
            return;
        }
        try {
            auto  t     = team;
            auto &p     = t["party"][selected];
            auto  npc   = host->readSolo(p["id"]);
            npc["name"] = p["name"];
            npc["x"]    = p["x"];
            npc["y"]    = p["y"];
            p           = npc;
            apply(std::move(t));
        } catch (const std::exception &e) {
            QMessageBox::warning(host, "无法载入", QString::fromUtf8(e.what()));
        }
    }));
    auto *grid = new QGridLayout;
    grid->setSpacing(7);
    gridLayout->addLayout(grid, 1);
    for (int g = 0; g < 5; g++) {
        auto *gh = new QHBoxLayout;
        gh->addSpacing(5);
        gh->addWidget(label(group(g * 5), 13, "#cfd9e5", 500));
        gh->addStretch();
        auto *f = button("", "raidFormation" + QString::number(g + 1), [this, g] { formation(g); });
        f->setProperty("raidFormation", true);
        formations.append(f);
        gh->addWidget(f);
        grid->addLayout(gh, 0, g);
        grid->setColumnStretch(g, 1);
    }
    for (int i = 0; i < 25; i++) {
        auto *s = new Seat(*this, i);
        seats.append(s);
        grid->addWidget(s, i % 5 + 1, i / 5);
        grid->setRowStretch(i % 5 + 1, 1);
        s->swap = [this](int a, int b) {
            if (task) {
                return;
            }
            auto t = team;
            raid::SwapMembers(t, a, b);
            selected = b;
            apply(std::move(t));
            seats[a]->animate();
            seats[b]->animate();
        };
        QObject::connect(s, &QAbstractButton::clicked, host, [this, i] {
            if (i == selected && !task) {
                replace(i);
            } else {
                select(i);
            }
        });
    }
    body->addWidget(gridBox, 0, 0);
    auto *laneCard = card();
    auto *tl       = column(laneCard, 14, 4);
    auto *tools    = line(tl);
    tools->addWidget(label("增益时间轴", 15, "#edf1f7", 600));
    tools->addWidget(label("首场", 12, "#90a3b6"));
    tools->addStretch();
    tools->addWidget(button("宏联动", "raidLink", [this] { macros(selected, -1); }));
    auto *shared = new QCheckBox("团队增益");
    shared->setObjectName("raidShared");
    tools->addWidget(shared);
    QObject::connect(shared, &QCheckBox::clicked, host, [this](bool b) {
        auto t      = team;
        t["shared"] = b;
        apply(std::move(t));
    });
    auto *scroll = new QScrollArea;
    scroll->setWidgetResizable(true);
    lanes          = new Lanes(*this);
    lanes->clicked = [this](int i) {
        effectDetails(tracks[i].who, tracks[i].key);
    };
    scroll->setWidget(lanes);
    tl->addWidget(scroll, 1);
    body->addWidget(laneCard, 1, 0);
    auto *side       = new QWidget;
    auto *sideLayout = column(side, 0, 12);
    auto *score      = card();
    auto *c          = column(score, 17, 6);
    auto *title      = line(c);
    title->addWidget(label("团队秒伤", 14, "#c3d3dc", 500));
    title->addStretch();
    delta = label("", 13, "#61e4c6", 600);
    title->addWidget(delta);
    summary = label("—", 36, "#f0f6ff", 600);
    summary->setObjectName("raidDps");
    comparison = label("", 12, "#6ce5c8");
    c->addWidget(summary);
    c->addWidget(comparison);
    chart       = new Plot;
    chart->seek = [this](int f) {
        if (ready()) {
            tabs->setCurrentIndex(2);
            frame->setValue(f);
        }
    };
    c->addWidget(chart, 1);
    sideLayout->addWidget(score, 4);
    auto *info     = card();
    auto *wrap     = column(info, 1, 0);
    auto *identity = new Identity;
    identity->setMinimumHeight(78);
    identity->setMaximumHeight(121);
    wrap->addWidget(identity, 1);
    auto *head = new QHBoxLayout(identity);
    head->setContentsMargins(14, 9, 14, 9);
    head->setSpacing(12);
    auto *detail = new QVBoxLayout;
    detail->setContentsMargins(15, 13, 15, 15);
    detail->setSpacing(10);
    wrap->addLayout(detail, 3);
    image = new QLabel;
    image->setFixedSize(50, 50);
    head->addWidget(image);
    inspector = label("", 15, "#eef3fa", 600);
    inspector->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    head->addWidget(inspector, 1);
    head->addWidget(button("更换心法", "raidChange", [this] { replace(selected); }));
    auto *desc = label("", 13, "#7edbc8");
    desc->setObjectName("raidSelection");
    detail->addWidget(desc);
    effects = new QListWidget;
    effects->setSelectionMode(QAbstractItemView::NoSelection);
    effects->setIconSize({ 25, 25 });
    effects->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Ignored);
    detail->addWidget(effects, 1);
    QObject::connect(effects, &QListWidget::itemClicked, host, [this](QListWidgetItem *it) {
        effectDetails(it->data(Qt::UserRole).toInt(), it->data(Qt::UserRole + 1).toInt());
    });
    auto *choices = line(detail);
    choices->addWidget(button("角色配置", "raidEdit", [this] { edit(selected); }));
    choices->addWidget(button("循环宏", "raidMacro", [this] { macros(selected); }));
    sideLayout->addWidget(info, 5);
    body->addWidget(side, 0, 1, 2, 1);
    body->setColumnStretch(0, 7);
    body->setColumnStretch(1, 3);
    body->setRowStretch(0, 6);
    body->setRowStretch(1, 4);
    pages->addWidget(home);
    reports();
    QObject::connect(tabs, &QTabBar::currentChanged, host, [this](int i) {
        stopPlay();
        pages->setCurrentIndex(i);
        if (i == 3 && !output(person(selected))) {
            supportMember->setCurrentIndex(supportMember->findData(selected));
        }
    });
    QObject::connect(&refresh, &QTimer::timeout, host, [this] { showProgress(); });
    refresh.setInterval(150);
    draw();
}

RaidPage::Impl::~Impl()
{
    if (task) {
        job->control.cancel.store(true);
        task->wait();
        delete task;
    }
}

void RaidPage::Impl::controls()
{
    bar->setVisible(!task);
    progressBar->setVisible(task != nullptr);
    for (auto *b : { single, run }) {
        b->setEnabled(!task && !blocked);
    }
    for (auto key : { "raidEdit", "raidChange", "raidAdopt", "raidMacros", "raidMacro", "raidSchemes", "raidUndo", "raidExport", "raidShared" })
    {
        host->findChild<QWidget *>(key)->setEnabled(!task);
    }
    host->findChild<QPushButton *>("raidUndo")->setEnabled(!task && !undo.empty());
    for (auto *f : formations) {
        f->setEnabled(!task);
    }
}

void RaidPage::Impl::draw()
{
    update();
    series.clear();
    params->setText(QString("%1 级  ·  %2 秒").arg(team["level"].get<int>()).arg(team["sec"].get<int>()));
    rounds->setValue(team["count"]);
    plans->setText(str(team["title"]) + "  ▾");
    host->findChild<QCheckBox *>("raidShared")->setChecked(team["shared"]);
    int tank = 0, heal = 0;
    for (int i = 0; i < 25; ++i) {
        auto &p            = person(i);
        tank              += role(p)["role"] == "tank";
        heal              += role(p)["role"] == "heal";
        const bool leader  = team["leaders"][i / 5] == p["id"];
        seats[i]->setAccessibleName(group(i) + " · " + name(p) + (leader ? " · 阵眼" : ""));
        seats[i]->setToolTip(QString("%1 号位 · %2 · %3").arg(i + 1).arg(str(role(p)["sect"]), str(role(p)["name"])) +
                             (leader ? " · 阵眼\n" + formationDescription(p) : QString{}) + "\n拖动换位，选中后再点可换心法");
        seats[i]->update();
    }
    hero->setText(QString("坦克 %1     治疗 %2     输出 %3").arg(tank).arg(heal).arg(25 - tank - heal));
    for (int g = 0; g < 5; g++) {
        const auto &owner = member(team["leaders"][g]);
        auto       *f     = formations[g];
        const bool  muted = team["shared"] == false;
        f->setProperty("muted", muted);
        f->style()->unpolish(f);
        f->style()->polish(f);
        f->setText(str(formationInfo(owner)["label"]) + "  ▾");
        f->setAccessibleName(group(g * 5) + "阵眼 · " + name(owner));
        f->setToolTip(f->accessibleName() + "\n" + formationDescription(owner) + (muted ? "\n团队增益已关闭" : ""));
    }
    if (ready()) {
        int buckets = std::min(90, team["sec"].get<int>());
        series.fill(0., buckets);
        for (auto &e : result["first"]["events"]) {
            series[std::min(buckets - 1, e[0].get<int>() * buckets / ticks())] += e[3].get<double>() * 16 * buckets / ticks();
        }
        summary->setText(num(sum));
        delta->setText(solo > 0 && result["paired"] == true
                           ? QString("%1%2%").arg(sum >= solo ? "+" : "").arg(num((sum / solo - 1) * 100, 2))
                           : "");
        comparison->setText(result["paired"] == true ? QString("无团辅  %1    净收益  %2").arg(num(solo), diff(sum - solo)) : "未启用外部团辅");
        int       n      = result["rounds"];
        const int reused = result.value("reusedBaselines", 0);
        elapsed->setToolTip(reused ? QString("已复用 %1 名成员的同条件无团辅对照").arg(reused) : QString());
        double t = result["elapsed"];
        elapsed->setText(QString("%1 场  ·  %2 线程  ·  %3 秒").arg(num(n)).arg(result["workers"].get<int>()).arg(num(t, 2)));
        status->setText(n > 1 ? QString("平均 %1 场/秒  ·  仅保留首场回放").arg(num(n / t)) : "首场回放已就绪");
    } else {
        delta->clear();
        summary->setText("—");
        comparison->setText("等待运行");
        status->setText("配置已修改");
        elapsed->clear();
    }
    chart->setData(series, ticks());
    lanes->sync();
    select(selected);
    refreshReports();
    controls();
}

void RaidPage::Impl::select(int i)
{
    seats[selected]->update();
    selected = i;
    seats[i]->update();
    auto &p  = person(i);
    int   id = p["id"];
    image->setPixmap(face(p).pixmap(48, 48));
    inspector->setText(name(p) + "\n" + str(role(p)["sect"]) + " · " + group(i));
    auto *hint = host->findChild<QLabel *>("raidSelection");
    hint->setText(!ready()    ? ""
                  : output(p) ? QString("秒伤  %1     团辅收益  %2").arg(num(dps[id]), diff(dps[id] - base[id]))
                              : "提供的团队增益");
    effects->clear();
    for (auto &t : tracks) {
        const auto itSource = std::find_if(bySource.cbegin(), bySource.cend(), [&](const auto &one) {
            return one.key == t.key && one.who == id;
        });
        const bool sends    = itSource != bySource.cend();
        if (!sends && !output(p)) {
            continue;
        }
        if (!sends && !t.covered(id)) {
            continue;
        }
        auto *it     = new QListWidgetItem(effects);
        auto *widget = new QWidget;
        widget->setAttribute(Qt::WA_TransparentForMouseEvents);
        auto *h = new QHBoxLayout(widget);
        h->setContentsMargins(2, 1, 4, 1);
        h->setSpacing(9);
        auto *art = new QLabel;
        art->setPixmap(GameIcon(rule(t.key)["pic"].get<int>()).pixmap(24, 24));
        h->addWidget(art);
        h->addWidget(label(t.title));
        h->addStretch();
        h->addWidget(label(sends ? QString("%1 次 / 场").arg(num(double(itSource->count) / result["rounds"].get<int>(), 1)) : t.from, 12, "#95a6ba"));
        auto *percent =
            label(rule(t.key).value("instant", false) ? QStringLiteral("瞬时")
                                                      : num(sends ? itSource->average : 100. * t.covered(id) / ticks(), 1) + "%",
                  12,
                  "#dee8f3");
        percent->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
        percent->setFixedWidth(54);
        h->addWidget(percent);
        it->setSizeHint(QSize(0, 35));
        effects->setItemWidget(it, widget);
        it->setData(Qt::UserRole, sends ? id : t.who);
        it->setData(Qt::UserRole + 1, t.key);
        it->setToolTip(str(rule(t.key)["kindText"]) + (rule(t.key).value("instant", false) ? ""
                                                       : sends                             ? " · 平均覆盖率"
                                                                                           : " · 首场个人覆盖率"));
    }
}

void RaidPage::Impl::apply(J next)
{
    try {
        raid::Validate(next);
        if (next == team) {
            return;
        }
        undo.push_back(std::move(team));
        if (undo.size() > 20) {
            undo.erase(undo.begin());
        }
        team   = std::move(next);
        result = nullptr;
        draw();
    } catch (const std::exception &e) {
        QMessageBox::warning(host, "未能应用", QString::fromUtf8(e.what()));
    }
}

void RaidPage::Impl::schedule(int n, int remove, int key)
{
    if (task || blocked) {
        return;
    }
    auto j = std::make_shared<raid_ui::Job>();
    try {
        j->request = raid::Request(team, remove, key);
    } catch (const std::exception &e) {
        QMessageBox::warning(host, "团队配置", QString::fromUtf8(e.what()));
        return;
    }
    j->threads = std::min(n, threads->value());
    j->count   = n;
    j->paired  = team["shared"] == true && !remove;
    j->omit    = remove;
    j->key     = key;
    job        = j;
    task       = QThread::create([j, cache = baselines[n > 1]] {
        try {
            j->result = raid::Run(j->request, j->count, j->threads, j->paired, j->control, cache.get());
        } catch (const std::exception &e) {
            j->error = QString::fromUtf8(e.what());
        }
    });
    QObject::connect(task, &QThread::finished, host, [this] { finish(); }, Qt::QueuedConnection);
    if (ready()) {
        elapsed->setText("上次结果   " + elapsed->text().remove("上次结果   "));
    }
    clock.start();
    stopPlay();
    task->start();
    refresh.start();
    showProgress();
    controls();
    Q_EMIT host->RunningChanged();
}

void RaidPage::Impl::showProgress()
{
    if (!task) {
        return;
    }
    int    n       = job->control.completed.load();
    double seconds = clock.elapsed() / 1000.;
    progress->setRange(0, job->count);
    progress->setValue(n);
    progress->setFormat(QString("%1 / %2   %p%").arg(num(n), num(job->count)));
    running->setText(n && seconds > .25
                         ? QString("%1 场/秒   剩余 %2 秒").arg(num(n / seconds), num(seconds * (job->count - n) / n))
                         : "准备模拟…");
    status->setText(QString("%1 · %2 线程 · 已用 %3 秒").arg(job->omit ? "复算收益" : "模拟团队").arg(job->threads).arg(num(seconds, 1)));
    cancel->setEnabled(!job->control.cancel.load());
}

void RaidPage::Impl::finish()
{
    refresh.stop();
    task->wait();
    task->deleteLater();
    task   = nullptr;
    auto j = std::move(job);
    controls();
    Q_EMIT host->RunningChanged();
    if (!j->error.isEmpty()) {
        status->setText("运行失败");
        QMessageBox::warning(host, "团队运行失败", j->error);
        return;
    }
    if (j->result.is_null() || j->control.cancel.load()) {
        status->setText("已取消");
        return;
    }
    if (j->omit) {
        status->setText("复算完成");
        impact(*j);
        return;
    }
    result = std::move(j->result);
    draw();
}

RaidPage::RaidPage(QWidget *parent) : QWidget(parent), d(std::make_unique<Impl>(this)) { }

RaidPage::~RaidPage() = default;

void RaidPage::SetSoloActive(bool b)
{
    d->blocked = b;
    d->controls();
}

void RaidPage::Run(bool single)
{
    d->schedule(single ? 1 : d->rounds->value());
}

void RaidPage::Activate()
{
    if (!d->initialized && !d->blocked) {
        d->initialized = true;
        Run(true);
    }
}

bool RaidPage::Running() const
{
    return d->task;
}

void RaidPage::Cancel()
{
    if (d->task) {
        d->job->control.cancel.store(true);
        d->cancel->setEnabled(false);
    }
}
} // namespace desktop
