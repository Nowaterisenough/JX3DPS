#include "raid_loadout.h"

#include <QFile>
#include <QGridLayout>
#include <QJsonDocument>
#include <QTabWidget>
#include <QToolTip>

#include "src/engine/config_json.hpp"

#include "raid_widgets.h"
#include "simulation_options.h"
#include "talent_panel.h"

namespace desktop::raid_ui {
namespace {
QJsonDocument readJson(const J &j)
{
    return QJsonDocument::fromJson(QByteArray::fromStdString(j.dump()));
}

template <class T>
J writeJson(const T &q)
{
    return J::parse(QJsonDocument(q).toJson(QJsonDocument::Compact).toStdString());
}

QJsonObject supportProfile(const J &m)
{
    static const auto profiles = [] {
        QFile file(":/desktop/raid_support50.json");
        if (!file.open(QIODevice::ReadOnly)) {
            throw std::runtime_error("无法载入辅助心法数据");
        }
        return QJsonDocument::fromJson(file.readAll()).object()["profiles"].toObject();
    }();
    return profiles.value(str(m["code"])).toObject();
}

QWidget *page(QTabWidget *tabs, const QString &title)
{
    auto *content = new QWidget;
    auto *scroll  = new QScrollArea;
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setWidget(content);
    tabs->addTab(scroll, title);
    return content;
}
} // namespace

static Config outputConfig(const J &m)
{
    const auto code = m["code"].get<std::string>();
    auto       cfg  = JX3DPS::engine::Scenario(code);
    J          data = {
                 { "attributes", m.at("stats")     },
                 { "talents",    m.at("tal")       },
                 { "recipes",    m.at("recipes")   },
                 { "equipment",  m.at("equipment") },
                 { "delay",      m.at("delay")     }
    };
    for (auto key : { "permanents", "base_major", "initial_qidian", "gear_score", "precombat" }) {
        if (m.contains(key)) {
            data[key] = m.at(key);
        }
    }
    data.get_to(cfg);
    if (m["food"] == true) {
        cfg.permanents = JX3DPS::runtime::season50::FullRaidPermanents(*cfg.book);
    }
    cfg.permanents.erase("阵法");
    return cfg;
}

void ValidateLoadouts(const J &team)
{
    int slot = 0;
    for (const auto &m : team.at("party")) {
        ++slot;
        if (!output(m) || !m.contains("loadout") || m.at("loadout") == J::object()) {
            continue;
        }
        try {
            if (!m.at("loadout").is_object()) {
                throw std::invalid_argument("配装数据无效");
            }
            SimulationOptions::ValidateMemberLoadout(outputConfig(m), readJson(m.at("loadout")).object());
        } catch (const std::exception &e) {
            throw std::invalid_argument(std::to_string(slot) + " 号位 · " + name(m).toStdString() + " · " + e.what());
        }
    }
}

SaveBuild OutputBuild(QTabWidget *tabs, J &m)
{
    auto  cfg   = outputConfig(m);
    auto *panel = new QWidget;
    tabs->addTab(panel, "角色方案");
    auto *layout = column(panel, 10, 8);
    auto *inputs = new SimulationOptions(panel, SimulationOptions::Mode::Member);
    inputs->setObjectName("memberOptions");
    inputs->LoadMember(cfg,
                       readJson(m.value("loadout", J::object())).object(),
                       readJson(m.value("talentIds", J::array())).array());
    layout->addWidget(inputs, 1);
    auto *bar       = line(layout);
    auto *equipment = button("配装", "memberEquipment", [inputs] { inputs->ShowEquipment(); });
    bar->addWidget(equipment);
    auto *summary = label({}, 12, "#a4b5c6");
    bar->addWidget(summary);
    bar->addStretch();
    auto refresh = [inputs, summary] {
        const auto state     = inputs->MemberLoadout();
        const int  slotsUsed = state["items"].toObject().size();
        summary->setText(slotsUsed ? QString("已穿戴 %1 件").arg(slotsUsed) : "录入面板");
    };
    QObject::connect(inputs, &SimulationOptions::InputsChanged, panel, refresh);
    refresh();
    QSpinBox *points = nullptr;
    if (cfg.book->initial_qidian_option) {
        points = new QSpinBox;
        points->setRange(0, 10);
        points->setValue(cfg.initial_qidian.value_or(cfg.book->resources.at(0).initial));
        points->setObjectName("memberQidian");
        bar->addWidget(label("初始气点"));
        bar->addWidget(points);
    }
    // Older team exports contain named procs without item IDs. Keep them
    // editable until the member equips a real loadout.
    QVector<QCheckBox *> effects;
    if (!cfg.book->equipment.empty() && inputs->MemberLoadout().isEmpty()) {
        auto *group = page(tabs, "预设特效");
        auto *grid  = new QGridLayout(group);
        grid->setAlignment(Qt::AlignTop);
        grid->setVerticalSpacing(12);
        grid->addWidget(label("穿戴装备后，特效随装备生效。", 12, "#a4b5c6"), 0, 0, 1, 2);
        int i = 0;
        for (auto name : cfg.book->equipment) {
            auto *cb = new QCheckBox(Text(name));
            cb->setChecked(std::ranges::find(cfg.equipment, name) != cfg.equipment.end());
            grid->addWidget(cb, 1 + i / 2, i % 2);
            effects.append(cb);
            ++i;
        }
        QObject::connect(inputs, &SimulationOptions::InputsChanged, group, [group, inputs] {
            group->setEnabled(inputs->MemberLoadout().isEmpty());
        });
    }
    return [inputs, points, effects, &m] {
        auto config = inputs->MemberConfig();
        if (!effects.isEmpty() && inputs->MemberLoadout().isEmpty()) {
            config.equipment.clear();
            for (auto *cb : effects) {
                if (cb->isChecked()) {
                    config.equipment.push_back(cb->text().toStdString());
                }
            }
        }
        m["stats"]      = config.attributes;
        m["tal"]        = config.talents;
        m["talentIds"]  = writeJson(inputs->MemberTalents());
        m["recipes"]    = config.recipes;
        m["permanents"] = config.permanents;
        m["base_major"] = config.base_major.value_or(config.book->default_major);
        m["food"]       = false;
        m["equipment"]  = config.equipment;
        m["loadout"]    = writeJson(inputs->MemberLoadout());
        if (points) {
            m["initial_qidian"] = points->value();
        }
        if (config.gear_score) {
            m["gear_score"] = *config.gear_score;
        } else {
            m.erase("gear_score");
        }
    };
}

bool IsBuildField(std::string_view key)
{
    constexpr std::string_view controls[] = {
        "wind",        "prayer",   "cut",    "refund",   "flame",   "sujia",       "fort",       "suijiu",
        "flow",        "inkBook",  "nie",    "chang",    "fang",    "yinBook",     "chuanBook",  "fireBook",
        "executeBook", "roarBook", "puBook", "roarBack", "weiBack", "flowerBooks", "needleBooks"
    };
    return std::ranges::find(controls, key) != std::end(controls);
}

SaveBuild SupportBuild(QTabWidget *tabs, J &m)
{
    const auto  profile    = supportProfile(m);
    const auto &opt        = m.at("opt");
    const bool  tank       = role(m)["role"] == "tank";
    auto       *talentPage = page(tabs, "奇穴");
    auto       *v          = column(talentPage);
    auto       *talents    = new TalentPanel(profile);
    talents->setObjectName("supportTalents");
    auto *head = line(v);
    head->addWidget(label("只结算影响输出的奇穴，其他选择随方案保存。", 12, "#a4b5c6"));
    head->addStretch();
    head->addWidget(talents->TakeHeader());
    v->addWidget(talents, 1);
    talents->setMinimumHeight(228);
    talents->SetColumns(3);
    QStringList defaults;
    QJsonArray  bindings;
    for (auto g : profile["groups"].toArray()) {
        for (auto v : g.toObject()["choices"].toArray()) {
            const auto choice = v.toObject();
            if (!choice["modeled"].toBool()) {
                continue;
            }
            if (choice.contains("effect")) {
                // Old presets have no IDs and historically include these passives.
                defaults.append(choice["name"].toString());
                continue;
            }
            bindings.append(choice);
            const auto field = choice["field"].toString().toStdString();
            if (choice.contains("action") ? opt.value("talentAction", 1) : opt.value(field, 0) == choice["value"].toInt())
            {
                defaults.append(choice["name"].toString());
            }
        }
    }
    QString error;
    auto    ids = readJson(m.value("talentIds", J::array())).array();
    talents->RestoreSelection(talents->ValidateSelection(ids, error) ? ids : talents->SelectionFor(defaults));

    auto *books      = page(tabs, "秘籍");
    auto *bookLayout = column(books, 16, 14);
    auto *group      = new QComboBox;
    group->setObjectName("supportRecipeSkill");
    auto *stack = new QStackedWidget;
    bookLayout->addWidget(group);
    bookLayout->addWidget(stack, 1);
    bookLayout->addWidget(label("每个招式限选四本，未计入的效果在悬停时标明。", 12, "#a4b5c6"));
    auto                   data = profile["books"].toObject();
    QMap<int, QCheckBox *> picks;
    auto                   remains = opt;
    for (auto it = data.begin(); it != data.end(); ++it) {
        auto *skill = new QWidget;
        auto *grid  = new QGridLayout(skill);
        grid->setAlignment(Qt::AlignTop);
        grid->setVerticalSpacing(15);
        const auto skillName = it.key();
        const auto idx       = stack->addWidget(skill);
        group->addItem(skillName);
        auto updateCount = [skill, idx, group, skillName] {
            auto boxes = skill->findChildren<QCheckBox *>();
            int  count = std::ranges::count_if(boxes, [](auto *box) { return box->isChecked(); });
            group->setItemText(idx, QString("%1    %2/4").arg(skillName).arg(count));
            return count;
        };
        auto entries = it.value().toArray().toVariantList();
        std::stable_sort(entries.begin(), entries.end(), [](const auto &a, const auto &b) {
            return a.toMap()["value"].toInt() > b.toMap()["value"].toInt();
        });
        int n = 0;
        for (auto item : entries) {
            auto       entry   = item.toJsonObject();
            const auto id      = entry["id"].toInt();
            const auto field   = entry["field"].toString().toStdString();
            auto       caption = entry["desc"].toString();
            if (caption.size() > 21 || caption.isEmpty()) {
                caption = entry["name"].toString();
            }
            const auto value = entry["value"].toInt();
            auto      *cb    = new QCheckBox(caption);
            cb->setToolTip(entry["name"].toString() + "\n" + entry["desc"].toString() +
                           (field.empty() ? "\n仅保存选择，未计入输出。" : ""));
            cb->setObjectName("supportRecipe" + QString::number(id));
            picks[id] = cb;
            grid->addWidget(cb, n / 2, n % 2);
            ++n;
            if (m.contains("supportBooks")) {
                cb->setChecked(std::find(m["supportBooks"].begin(), m["supportBooks"].end(), id) != m["supportBooks"].end());
            } else if (value && remains.value(field, 0) >= value) {
                cb->setChecked(true);
                remains[field] = remains.value(field, 0) - value;
            }
            QObject::connect(cb, &QCheckBox::toggled, cb, [cb, updateCount](bool on) {
                if (updateCount() > 4 && on) {
                    cb->setChecked(false);
                    QToolTip::showText(cb->mapToGlobal(QPoint(0, 0)), "每个技能最多选择四本秘籍", cb);
                }
            });
        }
        updateCount();
    }
    if (data.isEmpty()) {
        group->hide();
        stack->addWidget(label("此心法暂无已接入的端游秘籍", 13, "#a4b5c6"));
    }
    QObject::connect(group, &QComboBox::currentIndexChanged, stack, &QStackedWidget::setCurrentIndex);
    auto *foodPage   = page(tabs, "常驻增益");
    auto *foodLayout = column(foodPage, 18, 16);
    auto *preview    = label("", 14, "#69dec0", 600);
    foodLayout->addWidget(preview);
    auto *foodGrid = new QGridLayout;
    foodGrid->setSpacing(16);
    foodLayout->addLayout(foodGrid);
    auto refresh = [&m, preview, tank] {
        const auto effective = raid::SupportOptions(m);
        preview->setText(QString("%1  %2      加速等级  %3").arg(tank ? "体质" : "根骨", num(effective["primary"]), num(effective["haste"])));
    };
    int slot = 0;
    for (const auto &[k, items] : raid::SupportFoods(tank).items()) {
        auto      *row      = new QHBoxLayout;
        const auto category = QString::fromStdString(k);
        auto      *box      = new IconComboBox(category);
        box->setFixedSize(42, 42);
        box->setObjectName("supportFood/" + category);
        box->addItem("无");
        for (auto &[name, item] : items.items()) {
            box->addItem(GameIcon(item["icon"].get<int>()), QString::fromStdString(name));
        }
        const auto current = m.value("permanents", J::object()).value(k, "");
        box->setCurrentIndex(std::max(0, box->findText(QString::fromStdString(current))));
        row->addWidget(box);
        auto *text = label(current.empty() ? category : QString::fromStdString(current));
        row->addWidget(text, 1);
        QObject::connect(box, &QComboBox::currentIndexChanged, box, [&m, k = std::string(k), box, text, category, refresh](int n) {
            if (n) {
                m["permanents"][k] = box->currentText().toStdString();
            } else if (m.contains("permanents")) {
                m["permanents"].erase(k);
            }
            text->setText(n ? box->currentText() : category);
            refresh();
        });
        foodGrid->addLayout(row, slot / 2, slot % 2);
        ++slot;
    }
    foodLayout->addStretch();
    refresh();
    QObject::connect(tabs, &QTabWidget::currentChanged, preview, [refresh] { refresh(); });
    return [talents, bindings, picks, &m] {
        auto &opt      = m["opt"];
        auto  selected = talents->SelectedNames();
        m["talentIds"] = writeJson(talents->Selection());
        for (auto v : bindings) {
            auto q   = v.toObject();
            auto key = q["field"].toString().toStdString();
            if (!key.empty()) {
                opt[key] = 0;
            }
        }
        for (auto v : bindings) {
            auto       q  = v.toObject();
            const bool on = selected.contains(q["name"].toString());
            if (q.contains("action")) {
                opt["talentAction"] = int(on);
            } else if (on) {
                opt[q["field"].toString().toStdString()] = q["value"].toInt();
            }
        }
        m["supportBooks"] = J::array();
        for (auto it = picks.cbegin(); it != picks.cend(); ++it) {
            if (it.value()->isChecked()) {
                m["supportBooks"].push_back(it.key());
            }
        }
        opt.update(raid::SupportBookOptions(m.at("code").get<std::string>(), m.at("supportBooks")));
    };
}
} // namespace desktop::raid_ui
