#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFileDialog>
#include <QFormLayout>
#include <QGridLayout>
#include <QLineEdit>
#include <QSaveFile>
#include <QSettings>
#include <QShortcut>
#include <QTabWidget>
#include <QTextBlock>
#include <QWidgetAction>

#include "controls/code_editor/code_editor.h"
#include "src/class/common/book.hpp"

#include "raid_loadout.h"
#include "raid_widgets.h"
#include "simulation_options.h"
#include "talent_panel.h"

namespace desktop {
using namespace raid_ui;

namespace {
using namespace JX3DPS::runtime::season50;

void footer(QDialog &dlg, QVBoxLayout *v)
{
    auto *bb = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    bb->button(QDialogButtonBox::Ok)->setText("应用");
    bb->button(QDialogButtonBox::Cancel)->setText("取消");
    QObject::connect(bb, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
    QObject::connect(bb, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    v->addWidget(bb);
}

void warn(QWidget *owner, const std::exception &err)
{
    QMessageBox::warning(owner, "无法应用设置", QString::fromUtf8(err.what()));
}

QWidget *gridPage(QTabWidget *tabs, QString name, QGridLayout *&grid)
{
    auto *scroll = new QScrollArea;
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    auto *page = new QWidget;
    grid       = new QGridLayout(page);
    grid->setContentsMargins(10, 16, 10, 12);
    grid->setHorizontalSpacing(15);
    grid->setVerticalSpacing(9);
    grid->setAlignment(Qt::AlignTop);
    scroll->setWidget(page);
    tabs->addTab(scroll, name);
    return page;
}

QDoubleSpinBox *coordinate(double initial, double lo = -100)
{
    auto *n = new QDoubleSpinBox;
    n->setRange(lo, 100);
    n->setDecimals(1);
    n->setValue(initial);
    n->setSuffix(" 尺");
    return n;
}

QSpinBox *spin(int value, int low, int high)
{
    auto *n = new QSpinBox;
    n->setRange(low, high);
    n->setValue(value);
    return n;
}
} // namespace

void RaidPage::Impl::planMenu()
{
    QMenu menu(host);
    for (int i = 0; i < int(raid::Catalog()["presetNames"].size()); ++i) {
        menu.addAction(str(raid::Catalog()["presetNames"][i]), [this, i] {
            apply(raid::Preset(i));
            host->Run(true);
        });
    }
    menu.addSeparator();
    menu.addAction("保存方案…", [this] { save(false); });
    menu.addAction("导入团队…", [this] { importTeam(); });
    menu.addAction("计算说明", [this] {
        QMessageBox::information(
            host,
            "团队计算 · 苍生铸世",
            "25 份宏按每秒 16 帧推进，队友增益在成功触发后的下一帧生效。可用 [buff:团·仙王蛊鼎] 检查外部增益。\n\n"
            "每队一名阵眼。常驻属性按本队受益心法结算。焚影阵的驱夜断愁从全团随机抽取 6 "
            "人，其余阵法效果按本队或阵眼本人结算。悬停阵眼查看各重效果。\n\n"
            "故长、归元仅本人受益。普通碎星辰、破苍穹从次帧起作用于本队 10 "
            "尺内成员，个人气场优先。无方五重按中和快照选档，用受益人面板破防近似毒性破防"
            "，附伤为估算值。箭穿七札的会心等级转伤按公开计算器估算。\n"
            "\n"
            "受击、被会心、闪避与首领定身只在配置对应事件后判定。重伤、未收录技能和治疗会心未计入，部分触发间隔待实测。"
            "\n\n"
            "开启团队增益时，每场使用同种子额外运行一次无团辅对照。伤害、技能和覆盖率按全部场次统计，仅首场保留可回放事"
            "件。\n\n"
            "坦克和治疗只计算影响输出的动作。位置固定，首领气血按阶段设置。部分招式距离采用模型值。部分技能基础调息、公"
            "共调息、盾挡扣怒和通用内"
            "力收支仍待实测。");
    });
    menu.exec(plans->mapToGlobal(QPoint(0, plans->height())));
}

void RaidPage::Impl::save(bool report)
{
    auto path = QFileDialog::getSaveFileName(host, "导出团队", report ? "团队模拟结果.json" : "团队方案.json", "JSON (*.json)");
    if (path.isEmpty()) {
        return;
    }
    J out = {
        { "version", 2    },
        { "team",    team }
    };
    if (report && ready()) {
        out["report"] = result;
    }
    auto      data = out.dump();
    QSaveFile file(path);
    if (!file.open(QFile::WriteOnly) || file.write(data.data(), data.size()) != qint64(data.size()) || !file.commit()) {
        QMessageBox::warning(host, "导出失败", file.errorString());
    } else {
        status->setText("已导出 " + QFileInfo(path).fileName());
    }
}

void RaidPage::Impl::importTeam()
{
    auto path = QFileDialog::getOpenFileName(host, "导入 25 人方案", {}, "JSON (*.json)");
    if (path.isEmpty()) {
        return;
    }
    QFile file(path);
    if (!file.open(QFile::ReadOnly) || file.size() > 64 * 1024 * 1024) {
        QMessageBox::warning(host, "导入失败", "文件无法打开或超过 64 MB");
        return;
    }
    try {
        auto data = J::parse(file.readAll().toStdString());
        auto next = data.contains("team") ? data.at("team") : data;
        raid::UpgradeFormations(next);
        auto request = raid::Request(next);
        ValidateLoadouts(next);
        request["sec"]   = 1;
        request["watch"] = 0;
        raid::Trace(request);
        apply(std::move(next));
    } catch (const std::exception &e) {
        warn(host, e);
    }
}

void RaidPage::Impl::setParameters()
{
    QDialog dlg(host);
    dlg.setWindowTitle("团队参数");
    dlg.setMinimumWidth(420);
    auto *v    = column(&dlg, 20, 16);
    auto *form = new QFormLayout;
    form->setSpacing(10);
    v->addLayout(form);
    auto *title = new QLineEdit(str(team["title"]));
    title->setMaxLength(24);
    form->addRow("方案名称", title);
    auto *level = spin(team["level"], 50, 54);
    form->addRow("首领等级", level);
    auto *armor = spin(team["shield"], 0, 100000);
    form->addRow("基础防御", armor);
    auto *resist = spin(team.value("resist", 0), 0, 100);
    resist->setSuffix(" %");
    resist->setToolTip("仅填写首领额外减伤，刀宗阵的灭影追风可抵消最多 10 个百分点");
    form->addRow("额外减伤", resist);
    auto *sec = spin(team["sec"], 1, 1800);
    sec->setSuffix(" 秒");
    form->addRow("战斗时长", sec);
    auto *dist = coordinate(team["dist"], 0);
    form->addRow("首领距离", dist);
    auto *seed = new QLineEdit(QString::number(team["seed"].get<quint32>()));
    form->addRow("随机种子", seed);
    QStringList values;
    for (auto &pair : team["phases"]) {
        values << QString("%1 %2").arg(pair[0].get<int>()).arg(pair[1].get<double>());
    }
    auto *phases = new QLineEdit(values.join(", "));
    phases->setPlaceholderText("120 70，240 30");
    form->addRow("首领气血", phases);
    v->addWidget(label("每组填写开始秒数和气血百分比。留空保持满血。", 12, "#a3b0bf"));
    auto  mechanics = team.value("mechanics", J::array());
    auto *events    = button("", "raidEncounter", [&] {
        QDialog editor(&dlg);
        editor.setWindowTitle("首领事件");
        auto *box       = column(&editor, 16, 10);
        auto *tableView = table({ "战斗时间", "事件", "成员或持续时间", "" });
        tableView->horizontalHeader()->setSectionResizeMode(3, QHeaderView::Fixed);
        tableView->setColumnWidth(3, 58);
        tableView->horizontalHeader()->setSectionResizeMode(2, QHeaderView::Fixed);
        tableView->setColumnWidth(2, 246);
        tableView->verticalHeader()->setDefaultSectionSize(42);
        tableView->setSelectionMode(QAbstractItemView::NoSelection);
        box->addWidget(tableView, 1);
        auto entry = [&](int at, QString action, int value) {
            const int n = tableView->rowCount();
            tableView->insertRow(n);
            auto *time = new QDoubleSpinBox;
            time->setDecimals(4);
            time->setRange(0, 1800);
            time->setSingleStep(1.0 / 16);
            time->setValue(at / 16.);
            time->setSuffix(" 秒");
            tableView->setCellWidget(n, 0, time);
            auto *kind = new QComboBox;
            kind->addItems({ "受击", "被会心", "闪避", "定身" });
            kind->setCurrentText(action);
            tableView->setCellWidget(n, 1, kind);
            auto *dest      = new QStackedWidget;
            auto *memberBox = new QComboBox;
            for (int i = 0; i < 25; ++i) {
                memberBox->addItem(face(person(i)),
                                   QString("%1 · %2 · %3").arg(i + 1).arg(group(i), name(person(i))),
                                   person(i)["id"].get<int>());
            }
            const bool root = action == "定身";
            memberBox->setCurrentIndex(root ? selected : index(value));
            auto *duration = new QDoubleSpinBox;
            duration->setDecimals(4);
            duration->setRange(1. / 16, 1800);
            duration->setValue(root ? value / 16. : 5.);
            duration->setSuffix(" 秒");
            dest->addWidget(memberBox);
            dest->addWidget(duration);
            dest->setCurrentIndex(int(root));
            QObject::connect(kind, &QComboBox::currentTextChanged, dest, [dest](const QString &s) {
                dest->setCurrentIndex(s == "定身");
            });
            tableView->setCellWidget(n, 2, dest);
            auto *del = button("移除", "raidLink", [tableView, time] {
                tableView->removeRow(tableView->indexAt(time->pos()).row());
            });
            tableView->setCellWidget(n, 3, del);
        };
        for (const auto &ev : mechanics) {
            entry(ev[0], str(ev[1]), ev[2]);
        }
        if (mechanics.empty()) {
            entry(0, "受击", person(selected)["id"]);
        }
        auto *add = button("添加事件", "raidAddEvent", [&] {
            entry(0, "受击", person(selected)["id"]);
            tableView->scrollToBottom();
        });
        box->addWidget(add, 0, Qt::AlignLeft);
        footer(editor, box);
        editor.resize(650, 365);
        while (editor.exec()) {
            J edited = J::array();
            for (int n = 0; n < tableView->rowCount(); ++n) {
                int   at     = qRound(static_cast<QDoubleSpinBox *>(tableView->cellWidget(n, 0))->value() * 16);
                auto  action = static_cast<QComboBox *>(tableView->cellWidget(n, 1))->currentText();
                auto *dest   = static_cast<QStackedWidget *>(tableView->cellWidget(n, 2));
                const int value = action == "定身" ? qRound(static_cast<QDoubleSpinBox *>(dest->widget(1))->value() * 16)
                                                   : static_cast<QComboBox *>(dest->widget(0))->currentData().toInt();
                edited.push_back({ at, action.toStdString(), value });
            }
            auto check         = team;
            check["mechanics"] = edited;
            check["sec"]       = sec->value();
            check["phases"]    = J::array();
            try {
                raid::Validate(check);
            } catch (const std::exception &e) {
                warn(&dlg, e);
                continue;
            }
            std::stable_sort(edited.begin(), edited.end(), [](const J &a, const J &b) { return a[0] < b[0]; });
            mechanics = std::move(edited);
            break;
        }
    });
    auto  caption   = [&] {
        events->setText(mechanics.empty() ? QStringLiteral("添加首领事件…")
                                          : QString("编辑首领事件 · %1 条").arg(mechanics.size()));
    };
    caption();
    QObject::connect(events, &QPushButton::clicked, &dlg, caption);
    v->addWidget(events);
    footer(dlg, v);
    while (dlg.exec()) {
        try {
            auto t     = team;
            t["title"] = title->text().trimmed().toStdString();
            bool ok    = false;
            t["seed"]  = seed->text().toUInt(&ok);
            if (!ok || title->text().trimmed().isEmpty()) {
                throw std::invalid_argument("请检查名称与随机种子");
            }
            t["sec"]       = sec->value();
            t["level"]     = level->value();
            t["shield"]    = armor->value();
            t["resist"]    = resist->value();
            t["mechanics"] = mechanics;
            t["dist"]      = dist->value();
            t["phases"]    = J::array();
            for (auto text : phases->text().trimmed().replace("，", ",").split(',', Qt::SkipEmptyParts)) {
                auto parts = text.simplified().split(' ');
                int  time  = parts[0].toInt(&ok);
                if (!ok || parts.size() != 2) {
                    throw std::invalid_argument("气血阶段格式错误");
                }
                t["phases"].push_back({ time, parts[1].toDouble() });
            }
            raid::Validate(t);
            apply(std::move(t));
            break;
        } catch (const std::exception &e) {
            warn(host, e);
        }
    }
}

void RaidPage::Impl::formation(int g)
{
    QMenu menu(host);
    menu.setObjectName("raidFormationMenu");
    menu.setStyleSheet(R"(
        QMenu#raidFormationMenu {background:#171d25;color:#dae3ed;border:1px solid #394452;padding:6px;}
        QMenu#raidFormationMenu QPushButton {min-height:56px;max-height:56px;background:transparent;border:1px solid transparent;border-radius:6px;padding:0;}
        QMenu#raidFormationMenu QPushButton[active="true"] {background:#302a20;border-color:#58462e;}
        QMenu#raidFormationMenu QPushButton:hover, QMenu#raidFormationMenu QPushButton:focus {background:#25333e;border-color:#485b6c;}
        QMenu#raidFormationMenu QPushButton:pressed {background:#1b242d;}
        QMenu#raidFormationMenu::item {padding:9px 12px;}
        QMenu#raidFormationMenu::item:selected {background:#25333e;}
        QMenu#raidFormationMenu::separator {height:1px;background:#323d49;margin:5px;}
    )");
    auto add = [&menu](QWidget *w) {
        auto *action = new QWidgetAction(&menu);
        action->setDefaultWidget(w);
        menu.addAction(action);
        return action;
    };
    const int current = team["leaders"][g];
    auto *caption = label(group(g * 5) + "阵眼" + (team["shared"] == false ? "  ·  团队增益已关闭" : ""), 12, "#a6b5c6", 500);
    caption->setContentsMargins(10, 4, 0, 8);
    add(caption)->setEnabled(false);
    for (int i = g * 5; i < g * 5 + 5; i++) {
        const auto &m      = person(i);
        const int   id     = m["id"];
        auto       *option = new QPushButton;
        option->setObjectName("raidLeader" + QString::number(id));
        option->setProperty("active", current == id);
        option->setCursor(Qt::PointingHandCursor);
        option->setFixedSize(364, 58);
        auto *grid = new QGridLayout(option);
        grid->setContentsMargins(10, 6, 12, 6);
        grid->setHorizontalSpacing(10);
        grid->setVerticalSpacing(1);
        auto *avatar = new QLabel;
        avatar->setPixmap(face(m).pixmap(32, 32));
        grid->addWidget(avatar, 0, 0, 2, 1);
        const auto memberTitle = QString("%1  %2").arg(i + 1, 2, 10, QChar('0')).arg(name(m));
        auto      *title       = label(memberTitle, 13, "#edf2f7", 600);
        title->setText(title->fontMetrics().elidedText(memberTitle, Qt::ElideRight, 155));
        grid->addWidget(title, 0, 1);
        grid->setColumnStretch(1, 1);
        const auto &info = formationInfo(m);
        grid->addWidget(label((current == id ? "✓  " : "") + str(info["label"]), 13, current == id ? "#f2cf91" : "#c2cfdd", 500), 0, 2);
        grid->addWidget(label(formationDescription(m, true), 12, m["code"] == "fysj" ? "#f2cf91" : "#a4b5c6"), 1, 1, 1, 2);
        option->setAccessibleName(memberTitle + " · " + str(info["name"]));
        option->setToolTip(formationDescription(m));
        for (auto *l : option->findChildren<QLabel *>()) {
            l->setAttribute(Qt::WA_TransparentForMouseEvents);
        }
        auto *action = add(option);
        action->setData(id);
        action->setText(option->accessibleName());
        QObject::connect(option, &QPushButton::clicked, action, &QAction::trigger);
        QObject::connect(action, &QAction::triggered, &menu, [&, id, i] {
            menu.close();
            if (current == id) {
                return;
            }
            auto next          = team;
            next["leaders"][g] = id;
            apply(std::move(next));
            seats[i]->animate();
        });
    }
    if (ready() && team["shared"] == true) {
        menu.addSeparator();
        menu.addAction("复算本队阵法收益",
                       [this, current] { schedule(result["rounds"], current, raid::ExcludeFormation); });
    }
    menu.exec(formations[g]->mapToGlobal(QPoint(0, formations[g]->height())));
}

void RaidPage::Impl::replace(int index)
{
    if (task) {
        return;
    }
    QDialog dlg(host);
    dlg.setWindowTitle(QString("选择心法 · %1 号位").arg(index + 1));
    auto *v      = column(&dlg, 20, 10);
    auto *search = new QLineEdit;
    search->setClearButtonEnabled(true);
    search->setPlaceholderText("搜索心法或门派");
    v->addWidget(search);
    for (auto [role, caption] :
         {
             std::pair{ "tank", "坦克" },
             { "heal", "治疗" },
             { "dps",  "输出" }
    })
    {
        v->addWidget(label(caption, 13, "#9eacbd"));
        auto *grid = new QGridLayout;
        v->addLayout(grid);
        int n = 0;
        for (auto &[code, data] : raid::Catalog()["roles"].items()) {
            if (data["role"] != role) {
                continue;
            }
            auto *item = button(str(data["name"]), "raidPick_" + QString::fromStdString(code), [&, code] {
                if (person(index)["code"] != code) {
                    auto  t   = team;
                    auto &old = t["party"][index];
                    auto  m   = raid::Member(code, old["id"]);
                    for (auto k : { "x", "y", "name" }) {
                        m[k] = old[k];
                    }
                    old = m;
                    apply(std::move(t));
                }
                dlg.accept();
            });
            item->setIcon(face(J{
                { "code", code }
            }));
            item->setIconSize({ 28, 28 });
            item->setFixedSize(126, 49);
            item->setToolTip(str(data["sect"]));
            item->setCheckable(true);
            item->setChecked(person(index)["code"] == code);
            grid->addWidget(item, n / 5, n % 5);
            ++n;
            QObject::connect(search, &QLineEdit::textChanged, item, [item, c = str(data["name"]) + str(data["sect"])](auto text) {
                item->setVisible(c.contains(text.trimmed()));
            });
        }
    }
    dlg.setFixedSize(714, 642);
    v->addStretch();
    dlg.exec();
}

void RaidPage::Impl::edit(int i)
{
    if (task) {
        return;
    }
    auto    next = team;
    auto   &m    = next["party"][i];
    auto    c    = m["code"].get<std::string>();
    QDialog dlg(host);
    dlg.setWindowTitle(str(role(m)["name"]) + " · 角色配置");
    dlg.setObjectName("raidMemberDialog");
    dlg.resize(output(m) ? QSize(875, 685) : QSize(770, 500));
    dlg.setMinimumSize(720, output(m) ? 560 : 445);
    auto *v    = column(&dlg, 18, 12);
    auto *h    = line(v);
    auto *icon = new QLabel;
    icon->setPixmap(face(m).pixmap(36, 36));
    h->addWidget(icon);
    h->addWidget(label(QString("%1  %2").arg(i + 1, 2, 10, QChar('0')).arg(str(role(m)["name"])), 15, "#ebf2f7", 600));
    auto *title = new QLineEdit(str(m["name"]));
    title->setMaxLength(16);
    title->setPlaceholderText("成员名称");
    h->addWidget(title, 1);
    auto *lag = spin(m["delay"], 0, 160);
    lag->setSuffix(" 帧");
    h->addWidget(label("延迟"));
    h->addWidget(lag);
    auto *x = coordinate(m["x"]), *y = coordinate(m["y"]);
    h->addWidget(label("横向"));
    h->addWidget(x);
    h->addWidget(label("纵向"));
    h->addWidget(y);
    auto *tabs = new QTabWidget;
    tabs->setObjectName("raidMemberTabs");
    v->addWidget(tabs, 1);
    QGridLayout *grid    = nullptr;
    const auto   numeric = [&](J &data, QString caption, std::string k, int low, int high, int n) {
        auto *b = spin(data.at(k), low, high);
        b->setObjectName("raid_" + QString::fromStdString(k));
        grid->addWidget(label(caption), n / 2, n % 2 * 2);
        grid->addWidget(b, n / 2, n % 2 * 2 + 1);
        QObject::connect(b, &QSpinBox::valueChanged, &dlg, [&data, k](int a) { data[k] = a; });
    };
    auto check = [&](J &data, QString caption, std::string k, int n, bool integer) {
        auto *b = new QCheckBox(caption);
        b->setChecked(integer ? data[k] == 1 : data[k] == true);
        grid->addWidget(b, n / 2, n % 2 * 2, 1, 2);
        QObject::connect(b, &QCheckBox::clicked, &dlg, [&data, k, integer](bool a) {
            data[k] = integer ? J(int(a)) : J(a);
        });
    };
    raid_ui::SaveBuild saveBuild;
    if (output(m)) {
        try {
            saveBuild = raid_ui::OutputBuild(tabs, m);
        } catch (const std::exception &e) {
            warn(host, e);
            return;
        }
    } else {
        gridPage(tabs, "心法机制", grid);
        auto &o = m["opt"];
        numeric(o, role(m)["role"] == "tank" ? "基础体质" : "基础根骨", "primary", 0, 100000, 0);
        numeric(o, "加速等级", "haste", 0, 100000, 1);
        int         n      = 2;
        const auto &fields = raid::Catalog()["fieldsBy"].at(c);
        for (auto &[key, f] : fields.items()) {
            if (IsBuildField(key)) {
                continue;
            }
            auto caption = str(f["label"]);
            if (f.contains("choices")) {
                auto *combo = new QComboBox;
                int   j     = 0;
                for (auto &choice : f["choices"]) {
                    combo->addItem(str(choice), f.contains("values") ? f["values"][j].get<int>() : j);
                    ++j;
                }
                combo->setCurrentIndex(combo->findData(o[key].get<int>()));
                grid->addWidget(label(caption), n / 2, n % 2 * 2);
                grid->addWidget(combo, n / 2, n % 2 * 2 + 1);
                QObject::connect(combo, &QComboBox::currentIndexChanged, &dlg, [&o, key, combo] {
                    o[key] = combo->currentData().toInt();
                });
            } else if (f.value("bool", false)) {
                check(o, caption, key, n, true);
            } else {
                numeric(o, caption, key, f["min"], f["max"], n);
            }
            ++n;
        }
        if (c == "lj" || c == "xz" || c == "ys") {
            auto *focus = new QComboBox;
            focus->addItem(c == "ys" ? "自身" : "首位输出", 0);
            for (auto &a : team["party"]) {
                if (c == "ys" ? a["id"] != team["party"][i]["id"] : output(a)) {
                    focus->addItem(face(a), name(a), a["id"].get<int>());
                }
            }
            focus->setCurrentIndex(std::max(0, focus->findData(o["target"].get<int>())));
            grid->addWidget(label(c == "ys" ? "上元目标" : "治疗目标"), (n + 1) / 2, 0);
            grid->addWidget(focus, (n + 1) / 2, 1, 1, 3);
            QObject::connect(focus, &QComboBox::currentIndexChanged, &dlg, [&o, focus] {
                o["target"] = focus->currentData().toInt();
            });
            n += 2;
        }
        auto *help = label(str(raid::Catalog()["supportHelp"].at(c)), 12, "#93a6b9");
        help->setWordWrap(true);
        grid->addWidget(help, (n + 1) / 2 + 1, 0, 1, 4);
        saveBuild = raid_ui::SupportBuild(tabs, m);
        if (c == "tg") {
            auto *talents   = tabs->findChild<TalentPanel *>("supportTalents");
            auto *block     = tabs->findChild<QSpinBox *>("raid_block");
            auto  updateCap = [block, talents] {
                block->setMaximum(talents->SelectedNames().contains("坚韧") ? 200 : 100);
            };
            updateCap();
            QObject::connect(talents, &TalentPanel::SelectionChanged, block, updateCap);
        }
    }
    if (!m["emit"].empty()) {
        gridPage(tabs, "团队增益", grid);
        int n = 0;
        for (auto &r : raid::Catalog()["rules"]) {
            auto k = r["k"].get<std::string>();
            if (!m["emit"].contains(k)) {
                continue;
            }
            auto &e  = m["emit"][k];
            auto *cb = new QCheckBox(str(r["name"]));
            cb->setChecked(e["enabled"]);
            cb->setIcon(GameIcon(r["pic"]));
            cb->setToolTip(str(r["kindText"]));
            if (r["form"] == true) {
                cb->setText(QString("%1重 · %2 · %3").arg(r["tier"].get<int>()).arg(str(r["name"]), str(r["skill"])));
                if (team["leaders"][i / 5] != m["id"]) {
                    cb->setEnabled(false);
                    cb->setToolTip("在团队编排中设为本队阵眼后生效");
                }
            }
            QObject::connect(cb, &QCheckBox::clicked, &dlg, [&e](bool on) { e["enabled"] = on; });
            grid->addWidget(cb, n, 0);
            if (r["form"] == true) {
                grid->addWidget(label(effectScope(r), 12, "#a4b5c6"), n++, 1);
                continue;
            }
            auto      *scope     = new QComboBox;
            const bool partyOnly = r.value("scope", "") == "party";
            if (partyOnly) {
                scope->addItem(r.at("radius") == 0 ? QStringLiteral("本队") : QString("本队 · %1 尺").arg(r.at("radius").get<int>()), "party");
            } else {
                scope->addItem("全团", "raid");
                scope->addItem("施放者所在小队", "party");
                for (int g = 0; g < 5; ++g) {
                    scope->addItem(group(g * 5), "g" + QString::number(g));
                }
            }
            for (int j = 0; j < raid::Size; ++j) {
                const auto &a = person(j);
                if (output(a) && (!partyOnly || (j / 5 == i / 5 && j != i && raid::MatchesSchool(r, role(a))))) {
                    scope->addItem(name(a), "p" + QString::number(a["id"].get<int>()));
                }
            }
            if (r.contains("selfOnlyTalent") || r.contains("requiredTalent")) {
                const bool required = r.contains("requiredTalent");
                auto      *options = tabs->findChild<SimulationOptions *>("memberOptions");
                const auto talent  = str(r[required ? "requiredTalent" : "selfOnlyTalent"]);
                const auto effect  = str(r["name"]);
                auto       refresh = [cb, scope, options, talent, effect, required, &e] {
                    const bool blocked = required != TalentPanel::Names(options->Specialization(), options->MemberTalents()).contains(talent);
                    cb->setEnabled(!blocked);
                    cb->setChecked(!blocked && e.at("enabled").get<bool>());
                    cb->setText(!blocked ? effect : required ? effect + " · 未选" + talent : effect + " · " + talent + "仅本人");
                    scope->setVisible(!blocked);
                };
                refresh();
                QObject::connect(options, &SimulationOptions::InputsChanged, cb, refresh);
            } else if (k == "mist") {
                auto *talents = tabs->findChild<TalentPanel *>("supportTalents");
                auto refresh = [cb, scope, talents, &e] {
                    const bool available = !talents->SelectedNames().contains("飘黄");
                    cb->setEnabled(available);
                    cb->setChecked(available && e.at("enabled").get<bool>());
                    cb->setText(available ? "逐云隐匿" : "逐云隐匿 · 已选飘黄");
                    scope->setEnabled(available);
                };
                refresh();
                QObject::connect(talents, &TalentPanel::SelectionChanged, cb, refresh);
            } else if (r.contains("talentId") || r.contains("actionTalentId")) {
                auto      *talents = tabs->findChild<TalentPanel *>("supportTalents");
                const auto talent  = str(r[r.contains("actionTalentId") ? "skill" : "name"]);
                const auto effect  = str(r["name"]);
                auto       refresh = [cb, scope, talents, talent, effect, k, &e] {
                    const auto selected = talents->SelectedNames();
                    const bool replaced = selected.contains("破阵乐");
                    const bool available = k == "pozhen" ? replaced && selected.contains("号令三军")
                                           : selected.contains(talent) && !(k == "gu" && replaced);
                    cb->setEnabled(available);
                    cb->setChecked(available && e.at("enabled").get<bool>());
                    cb->setText(available ? effect : k == "gu" && replaced ? effect + " · 已替换"
                                              : effect + " · 未选" + (k == "pozhen" && replaced ? QStringLiteral("号令三军") : talent));
                    scope->setEnabled(available);
                };
                refresh();
                QObject::connect(talents, &TalentPanel::SelectionChanged, cb, refresh);
            }
            const auto selected = str(e["scope"]);
            if (partyOnly && scope->findData(selected) < 0) {
                scope->addItem(selected == "g" + QString::number(i / 5) ? "本队 · 指定小队" : "指定目标不在本队", selected);
            }
            scope->setCurrentIndex(scope->findData(selected));
            QObject::connect(scope, &QComboBox::currentIndexChanged, &dlg, [&e, scope] {
                e["scope"] = scope->currentData().toString().toStdString();
            });
            grid->addWidget(scope, n++, 1);
        }
    }
    // Both snapshots go through the same controls. Materializing legacy
    // defaults or reordering a selection is not an edit.
    const auto readDraft = [&] {
        saveBuild();
        m["name"]  = title->text().trimmed().toStdString();
        m["delay"] = lag->value();
        m["x"]     = x->value();
        m["y"]     = y->value();
    };
    try {
        readDraft();
    } catch (const std::exception &e) {
        warn(host, e);
        return;
    }
    const auto initial = m;
    footer(dlg, v);
    while (dlg.exec()) {
        try {
            readDraft();
            if (m == initial) {
                return;
            }
            auto req   = raid::Request(next);
            req["sec"] = 1;
            raid::Trace(req);
            apply(next);
            break;
        } catch (const std::exception &e) {
            warn(host, e);
        }
    }
}

void RaidPage::Impl::macros(int slot, int initial)
{
    if (task) {
        return;
    }
    if (initial < 0) {
        if (!ready()) {
            return;
        }
        QDialog dialog(host);
        dialog.setWindowTitle("宏联动 · 首场");
        auto *v   = column(&dialog);
        auto *log = table({ "时间", "读取增益", "成员", "技能", "宏行" });
        v->addWidget(log);
        auto &links = result["first"]["links"];
        for (auto &e : links) {
            auto &m = member(e[1]);
            row(log, { stamp(e[0]), str(rule(e[4])["name"]), name(m), str(e[3]), num(e[2]) }, face(m));
        }
        if (links.empty()) {
            v->addWidget(label("本场没有依赖队友增益的成功施放。"));
        }
        QObject::connect(log, &QTableWidget::cellDoubleClicked, &dialog, [&](int i, int) {
            auto e = links[i];
            dialog.accept();
            macros(index(e[1]), e[2]);
        });
        dialog.resize(675, 400);
        dialog.exec();
        return;
    }
    J       next    = team, steps;
    int     current = -1, cursor = -1;
    QDialog dlg(host);
    dlg.setWindowTitle("团队宏");
    dlg.resize(930, 615);
    auto *root   = column(&dlg, 16, 12);
    auto *h      = line(root);
    auto *people = new QListWidget;
    people->setFixedWidth(183);
    people->setIconSize({ 24, 24 });
    h->addWidget(people);
    auto *v = new QVBoxLayout;
    h->addLayout(v, 1);
    auto *tools   = line(v);
    auto *caption = label("", 15, "#e8f1fb", 600);
    tools->addWidget(caption);
    tools->addStretch();
    auto *editor = new CodeEditor;
    editor->setObjectName("raidEditor");
    editor->SetSyntaxType(CodeEditor::J_X3_MACRO);
    editor->SetSyntaxCheckEnabled(false);
    editor->setLineWrapMode(QPlainTextEdit::NoWrap);
    v->addWidget(editor, 1);
    auto *state = label("", 12, "#73dcbb");
    state->setWordWrap(true);
    v->addWidget(state);
    auto *hints = label("在行号处切换断点。使用 [buff:团·仙王蛊鼎] 等条件读取队友增益。", 12, "#99aabb");
    hints->setWordWrap(true);
    v->addWidget(hints);
    auto locate = [&](int n) {
        auto b = editor->document()->findBlockByLineNumber(n - 1);
        if (b.isValid()) {
            editor->setTextCursor(QTextCursor(b));
            editor->centerCursor();
            editor->SetCurrentDebugLine(n);
        }
    };
    QObject::connect(editor, &QPlainTextEdit::textChanged, &dlg, [&] {
        if (current < 0) {
            return;
        }
        next["party"][current]["macro"] = editor->toPlainText().toStdString();
        steps.clear();
        cursor = -1;
        editor->ClearCurrentDebugLine();
        state->setText("已修改");
    });
    for (int i = 0; i < 25; ++i) {
        auto &p = person(i);
        people->addItem(new QListWidgetItem(face(p), QString("%1 · %2").arg(i + 1, 2, 10, QChar('0')).arg(name(p))));
    }
    QObject::connect(people, &QListWidget::currentRowChanged, &dlg, [&](int i) {
        if (i < 0) {
            return;
        }
        current = -1;
        auto &m = next["party"][i];
        editor->ClearAllBreakpoints();
        editor->ClearCurrentDebugLine();
        editor->setPlainText(str(m["macro"]));
        caption->setText(group(i) + " · " + name(m));
        current = i;
        steps.clear();
        cursor = -1;
        state->setText("F10 单步    F5 继续");
        editor->setFocus();
    });
    people->setCurrentRow(slot);
    if (initial > 0) {
        editor->SetBreakpoint(initial, true);
        locate(initial);
    }
    auto runStep = [&](bool resume) {
        try {
            if (steps.empty()) {
                auto req     = raid::Request(next);
                req["watch"] = person(current)["id"];
                steps        = raid::Trace(req).at("debug");
                cursor       = -1;
            }
            auto bps = editor->GetBreakpoints();
            int  n   = cursor + 1;
            if (resume) {
                while (n < int(steps.size()) && (!bps.contains(steps[n][1].get<int>()) ||
                                                 (n && steps[n - 1][0] == steps[n][0] && steps[n - 1][1] == steps[n][1])))
                {
                    ++n;
                }
            }
            if (n >= int(steps.size())) {
                state->setText(steps.size() >= 45000 ? "已到调试记录上限" : "本场已结束");
                cursor = -1;
                editor->ClearCurrentDebugLine();
                return;
            }
            auto &x = steps[cursor = n];
            locate(x[1]);
            const QStringList why{ "未施放",   "运功中",   "引导中",   "调息中",   "公共调息",
                                   "资源不足", "充能不足", "超出距离", "缺少奇穴", "前置条件不足" };
            QString           what = x[2] == 1 ? (x[3] == true ? "条件成立" : "条件不成立")
                                               : (x[3] == true ? "施放成功" : why.value(x[4].get<int>()));
            state->setText(QString("%1   第 %2 帧   第 %3 行   %4").arg(stamp(x[0]), num(x[0]), num(x[1]), what));
        } catch (const std::exception &e) {
            state->setText(QString::fromUtf8(e.what()));
        }
    };
    tools->addWidget(button("单步", "raidStep", [&] { runStep(false); }));
    tools->addWidget(button("继续", "raidContinue", [&] { runStep(true); }));
    tools->addWidget(button("恢复默认", "raidDefaultMacro", [&] {
        auto m = raid::Member(person(current)["code"], person(current)["id"]);
        editor->selectAll();
        editor->insertPlainText(str(m["macro"]));
    }));
    QObject::connect(new QShortcut(Qt::Key_F10, &dlg), &QShortcut::activated, &dlg, [&] { runStep(false); });
    QObject::connect(new QShortcut(Qt::Key_F5, &dlg), &QShortcut::activated, &dlg, [&] { runStep(true); });
    footer(dlg, root);
    while (dlg.exec()) {
        try {
            auto req   = raid::Request(next);
            req["sec"] = 1;
            raid::Trace(req);
            apply(next);
            select(current);
            break;
        } catch (const std::exception &e) {
            warn(host, e);
        }
    }
}
} // namespace desktop
