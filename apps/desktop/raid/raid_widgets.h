#pragma once
#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QElapsedTimer>
#include <QFrame>
#include <QHeaderView>
#include <QLabel>
#include <QListWidget>
#include <QMenu>
#include <QMessageBox>
#include <QProgressBar>
#include <QPushButton>
#include <QScrollArea>
#include <QSlider>
#include <QSpinBox>
#include <QStackedWidget>
#include <QTableWidget>
#include <QThread>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>

#include "controls/theme/segmented_tabs.h"

#include "game_icons.h"
#include "raid_page.h"

namespace desktop::raid_ui {
namespace raid = JX3DPS::raid;
using J        = raid::Json;
using namespace Qt::StringLiterals;

inline QString str(const J &v)
{
    return QString::fromStdString(v.get<std::string>());
}

inline QString num(double value, int precision = 0)
{
    return QLocale(QLocale::English).toString(value, 'f', precision);
}

inline QString diff(double v)
{
    return (v > 0 ? "+" : "") + num(v);
}

inline QString stamp(int frame)
{
    return QStringLiteral("%1:%2.%3")
        .arg(frame / 960, 2, 10, QChar('0'))
        .arg(frame / 16 % 60, 2, 10, QChar('0'))
        .arg(frame % 16 * 1000 / 16, 3, 10, QChar('0'));
}

inline const J &role(const J &p)
{
    return raid::Catalog().at("roles").at(p.at("code").get<std::string>());
}

inline bool output(const J &p)
{
    return role(p)["role"] == "dps";
}

inline QString name(const J &p)
{
    return str(p["name"].empty() || p["name"] == "" ? role(p)["name"] : p["name"]);
}

inline QString group(int i)
{
    return QStringLiteral("%1队").arg(QStringLiteral("一二三四五").at(i / 5));
}

inline QIcon face(const J &p)
{
    if (output(p)) {
        return GameIcon(SchoolFromId(str(p["code"])), str(role(p)["name"]));
    }
    return QIcon(":/desktop/team/" + str(p["code"]) + ".png");
}

inline const J &rule(int k)
{
    return raid::Catalog().at("rules").at(k);
}

inline const J &formationInfo(const J &p)
{
    return raid::Catalog().at("formations").at(p.at("code").get<std::string>());
}

inline QString effectScope(const J &r)
{
    const auto scope = r.value("scope", "");
    if (scope == "raid6") {
        return "全团随机 6 人";
    }
    if (scope == "self") {
        return "阵眼本人";
    }
    return "本队";
}

inline QString formationDescription(const J &p, bool compact = false)
{
    const auto &info = formationInfo(p);
    QStringList lines{ str(info["name"]) + "  ·  " + str(info["note"]) };
    QStringList brief, tiers;
    for (const auto &r : raid::Catalog()["rules"]) {
        if (r["form"] != true || r["from"][0] != p["code"]) {
            continue;
        }
        bool       enabled = p["emit"].at(r["k"].get<std::string>())["enabled"] == true;
        const auto scope   = effectScope(r);
        auto       tier    = QStringLiteral("一二三四五六").at(r["tier"].get<int>() - 1);
        const auto detail =
            QString("%1重 · %2 · %3  %4").arg(tier).arg(scope, str(r["skill"]), enabled ? str(r["kindText"]) : QStringLiteral("已关闭"));
        if (r["tier"] == 4) {
            tiers.prepend(detail);
        } else {
            tiers.append(detail);
        }
        if (enabled && r["scope"] != "self") {
            brief.prepend(scope + " · " + str(r["skill"]));
        }
        if (enabled && r["scope"] == "self" && r["tier"] == 4) {
            const auto label = str(r["name"]).section("·", -1);
            brief << (r["k"] == "daozong"   ? QStringLiteral("阵眼会效")
                      : r["k"] == "penglai" ? QStringLiteral("阵眼攻击")
                      : r["k"] == "root"    ? QStringLiteral("阵眼 · 命中定身目标")
                                            : "阵眼" + label);
        }
    }
    if (compact) {
        return brief.empty() ? str(info["note"]) : brief.join("   /   ");
    }
    lines += tiers;
    if (info.contains("limit")) {
        lines << str(info["limit"]);
    }
    return lines.join("\n");
}

inline QLabel *label(const QString &text, int size = 13, QString color = "#d9e2eb", int weight = 400)
{
    auto *l = new QLabel(text);
    l->setTextFormat(Qt::PlainText);
    l->setStyleSheet(QString("color:%1;font-size:%2px;font-weight:%3;background:transparent").arg(color).arg(size).arg(weight));
    return l;
}

inline QPushButton *button(QString title, QString id, std::function<void()> fn)
{
    auto *b = new QPushButton(title);
    b->setCursor(Qt::PointingHandCursor);
    b->setObjectName(id);
    QObject::connect(b, &QPushButton::clicked, b, std::move(fn));
    return b;
}

inline QFrame *card()
{
    auto *q = new QFrame;
    q->setObjectName("raidCard");
    return q;
}

inline QVBoxLayout *column(QWidget *w, int margin = 14, int gap = 10)
{
    auto *v = new QVBoxLayout(w);
    v->setContentsMargins(margin, margin, margin, margin);
    v->setSpacing(gap);
    return v;
}

inline QHBoxLayout *line(QVBoxLayout *v, int gap = 9)
{
    auto *h = new QHBoxLayout;
    h->setSpacing(gap);
    v->addLayout(h);
    return h;
}

inline QTableWidget *table(QStringList keys)
{
    auto *t = new QTableWidget(0, keys.size());
    t->setHorizontalHeaderLabels(keys);
    t->verticalHeader()->hide();
    t->verticalHeader()->setDefaultSectionSize(34);
    t->setSelectionBehavior(QAbstractItemView::SelectRows);
    t->setSelectionMode(QAbstractItemView::SingleSelection);
    t->setShowGrid(false);
    t->setEditTriggers(QAbstractItemView::NoEditTriggers);
    t->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    t->setHorizontalScrollMode(QAbstractItemView::ScrollPerPixel);
    t->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    t->setMinimumSize(0, 0);
    t->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Ignored);
    return t;
}

inline void row(QTableWidget *table, QStringList values, QIcon icon = {}, int key = 0)
{
    int n = table->rowCount();
    table->insertRow(n);
    for (int i = 0; i < values.size(); ++i) {
        auto *v = new QTableWidgetItem(values[i]);
        if (!i) {
            v->setIcon(icon);
        }
        v->setToolTip(values[i]);
        v->setData(Qt::UserRole, key);
        table->setItem(n, i, v);
    }
}

struct Job
{
    raid::Control control;
    J             request, result;
    QString       error;
    int           count = 1, threads = 1, omit = 0, key = -1;
    bool          paired = true;
};
class Seat;
class Plot;
class Lanes;

struct Track
{
    int     who, key;
    QString title, from;
    double  average = 0;
    qint64  count   = 0;
    using Ranges    = QVector<QPair<int, int>>;
    Ranges                 spans;
    std::array<Ranges, 26> recipients;

    int covered(int id) const
    {
        int frames = 0;
        for (auto [l, r] : recipients[id]) {
            frames += r - l;
        }
        return frames;
    }
};

struct State
{
    J                      team     = raid::Preset(3), result;
    int                    selected = 1;
    QVector<Track>         tracks, bySource;
    std::array<double, 26> dps{}, base{};
    std::array<int, 26>    positions{};
    double                 sum = 0, solo = 0;

    int index(int id) const { return positions.at(id); }

    const J &member(int id) const { return team["party"][index(id)]; }

    J &person(int i) { return team["party"][i]; }

    bool ready() const { return result.is_object(); }

    int ticks() const { return team["sec"].get<int>() * 16; }

    void update();
};

class Seat final : public QAbstractButton
{
public:
    Seat(State &s, int index);
    std::function<void(int, int)> swap;
    void                          animate();

private:
    State            &model;
    int               pos;
    QPoint            press;
    QVariantAnimation anim;
    bool              hover = false, dragging = false, drop = false;
    void              paintEvent(QPaintEvent *) override;
    void              mousePressEvent(QMouseEvent *) override;
    void              mouseMoveEvent(QMouseEvent *) override;
    void              dragEnterEvent(QDragEnterEvent *) override;
    void              dragLeaveEvent(QDragLeaveEvent *) override;
    void              dropEvent(QDropEvent *) override;
    void              enterEvent(QEnterEvent *) override;
    void              leaveEvent(QEvent *) override;
};

class Plot final : public QWidget
{
public:
    explicit Plot(QWidget *parent = nullptr);
    void setData(QVector<double> v, int ticks, QVector<double> second = {});

    void cursor(int f)
    {
        frame = f;
        update();
    }

    std::function<void(int)> seek;

private:
    int               end = 0, frame = -1;
    QVector<double>   values, other;
    QVariantAnimation reveal;
    void              paintEvent(QPaintEvent *) override;
    void              mouseMoveEvent(QMouseEvent *) override;
    void              mousePressEvent(QMouseEvent *) override;
};

class Lanes final : public QWidget
{
public:
    explicit Lanes(State &m);
    std::function<void(int)> clicked;
    void                     sync();

private:
    State            &model;
    QVariantAnimation reveal;
    void              paintEvent(QPaintEvent *) override;
    void              mousePressEvent(QMouseEvent *) override;
    void              mouseMoveEvent(QMouseEvent *) override;
};
} // namespace desktop::raid_ui

namespace desktop {
struct RaidPage::Impl : raid_ui::State
{
    using J = raid_ui::J;
    RaidPage                     *host;
    QThread                      *task = nullptr;
    QTimer                        refresh;
    QElapsedTimer                 clock;
    std::shared_ptr<raid_ui::Job> job;
    // One single-fight entry and one batch entry. Jobs never overlap.
    std::array<std::shared_ptr<JX3DPS::raid::BaselineCache>, 2> baselines{ std::make_shared<JX3DPS::raid::BaselineCache>(),
                                                                           std::make_shared<JX3DPS::raid::BaselineCache>() };
    bool                     blocked = false, initialized = false;
    QWidget                 *bar, *progressBar;
    QLabel                  *delta, *summary, *comparison, *elapsed, *running, *status, *hero, *inspector, *image;
    QProgressBar            *progress;
    QPushButton             *run, *single, *params, *cancel, *plans;
    QSpinBox                *rounds, *threads;
    SegmentedTabBar         *tabs;
    QStackedWidget          *pages;
    QVector<raid_ui::Seat *> seats;
    QVector<QPushButton *>   formations;
    raid_ui::Plot           *chart;
    raid_ui::Lanes          *lanes;
    QListWidget             *effects;
    QTableWidget            *rank, *sources, *records, *activeEffects, *cooldowns, *actions;
    QComboBox               *replayMember, *supportMember, *logType;
    QSlider                 *frame, *at;
    raid_ui::Plot           *replayChart, *resources;
    QLabel                  *playStamp, *balance;
    QTimer                   play;
    QVector<double>          series;
    QVector<int>             eventOrder;
    std::vector<J>           undo;
    explicit Impl(RaidPage *);
    ~Impl();
    void draw();
    void select(int);
    void apply(J);
    void schedule(int count, int remove = 0, int key = -1);
    void finish();
    void showProgress();
    void controls();
    void planMenu();
    void importTeam();
    void save(bool report);
    void setParameters();
    void replace(int);
    void edit(int);
    void macros(int, int line = 0);
    void formation(int);
    void skillDetails(int);
    void effectDetails(int, int);
    void sharedDetails(int);
    void impact(const raid_ui::Job &);
    void reports();
    void refreshReports();
    void replayRows();
    void seek(int);
    void stopPlay();
    void resourceRows();
    void resourceFrame(int);
};
} // namespace desktop
