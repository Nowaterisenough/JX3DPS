#include "simulation_options.h"
#include "src/engine/client.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <functional>
#include <initializer_list>
#include <optional>
#include <utility>
#include <vector>

#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFileDialog>
#include <QFormLayout>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QJsonArray>
#include <QJsonDocument>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMessageBox>
#include <QPainter>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QRegularExpressionValidator>
#include <QSaveFile>
#include <QScreen>
#include <QScrollArea>
#include <QScrollBar>
#include <QSettings>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QStackedWidget>
#include <QTabWidget>
#include <QTextBlock>
#include <QTextBrowser>
#include <QThread>
#include <QTimer>
#include <QToolButton>
#include <QToolTip>
#include <QVBoxLayout>

#include "controls/code_editor/code_editor.h"
#include "controls/equipment_panel/equipment_panel.h"
#include "controls/icon_atlas.h"
#include "controls/theme/fixed_unit_spin_box.h"
#include "controls/theme/header_group_box.h"
#include "controls/theme/text_combo_box.h"
#include "controls/theme/segmented_tabs.h"

#include "diagnostics.h"
#include "equipment_attributes.h"
#include "flow_macro.h"
#include "flow_timeline_editor.h"
#include "game_attributes.h"
#include "game_icons.h"
#include "runtime_backend.h"
#include "talent_panel.h"

using namespace JX3DPS;

namespace {
QString FoodFamily(desktop::Specialization spec);
constexpr int MaxBaseAttribute = 1000000;
constexpr std::array EquipmentStatRows{0, 1, 3, 4, 6, 7, 5, 8};
bool ResolveItems(const QJsonObject &state, desktop::Specialization spec, QJsonObject &items, QString &error)
{
    const auto info = desktop::Info(spec);
    return EquipmentPanel::ResolveSelection(state.value("items").toObject(), desktop::Text(info.faction),
                                             desktop::Text(info.major), info.damage == "Physics" ? "外功" : "内功",
                                             items, error);
}

QJsonObject NormalizeLoadout(QJsonObject state)
{
    if (state.contains("manual")) {
        auto manual = state.value("manual").toObject();
        for (const auto &key : manual.keys()) {
            if (key.startsWith("equipment/")) manual.remove(key);
        }
        state.insert("manual", manual);
    }
    return state;
}

QJsonObject AttributePanel(const runtime::season50::Attributes &a, int major)
{
    return { { "attackBase", int(a.attack_base) }, { "attackClass", int(a.attack_by_class) },
             { "weapon", int(a.weapon) }, { "crit", int(a.crit) }, { "critPower", int(a.crit_power) },
             { "overcomeBase", int(a.overcome) }, { "strain", int(a.strain) }, { "surplus", int(a.surplus) },
             { "haste", int(a.haste) }, { "importedMajor", major },
             { "attackBonus", a.attack_percent * 100.0 / 1024 }, { "overcomeBonus", 0 }, { "critBonus", 0 }, { "critPowerBonus", 0 },
             { "hasteBonus", 0 }, { "damageBonus", 0 }, { "strainBonus", 0 }, { "pveBonus", 0 }, { "ignoreShield", 0 } };
}

QJsonObject SchoolPanel(const runtime::season50::Book &book)
{
    return AttributePanel(book.default_attributes, book.default_major);
}

runtime::season50::Attributes BaseAttributes(const QJsonObject &v)
{
    const auto pct = [&](const char *key, int scale = 1024) {
        return qRound(v[key].toDouble() * scale / 100.);
    };
    runtime::season50::Attributes a;
    a.attack_base       = v["attackBase"].toInt();
    a.weapon            = v["weapon"].toInt();
    a.crit              = v["crit"].toInt();
    a.crit_power        = v["critPower"].toInt();
    a.overcome          = v["overcomeBase"].toInt();
    a.strain            = v["strain"].toInt();
    a.surplus           = v["surplus"].toInt();
    a.haste             = v["haste"].toInt();
    a.attack_by_class    = v["attackClass"].toInt();
    a.attack_percent     = pct("attackBonus");
    a.overcome_percent   = pct("overcomeBonus");
    a.crit_basis_points  = pct("critBonus", 10000);
    a.crit_power_percent = pct("critPowerBonus");
    a.haste_percent      = pct("hasteBonus");
    a.damage_percent     = pct("damageBonus");
    a.strain_percent     = pct("strainBonus");
    a.pve_percent        = pct("pveBonus");
    a.ignore_shield      = pct("ignoreShield");
    return a;
}

class SeedEdit final : public QLineEdit
{
public:
    using QLineEdit::QLineEdit;

protected:
    void keyPressEvent(QKeyEvent *event) override
    {
        // On macOS bare Home/End normally scroll rather than moving within a long field.
        const auto mods = event->modifiers();
        if (mods == Qt::NoModifier || mods == Qt::ShiftModifier) {
            if (event->key() == Qt::Key_Home) return home(mods.testFlag(Qt::ShiftModifier));
            if (event->key() == Qt::Key_End) return end(mods.testFlag(Qt::ShiftModifier));
        }
        QLineEdit::keyPressEvent(event);
    }
};

std::optional<quint64> ParseSeed(const QString &text)
{
    static const QRegularExpression digits(QStringLiteral("^[0-9]{1,20}$"));
    if (!digits.match(text).hasMatch()) return std::nullopt;
    bool valid = false;
    const auto value = text.toULongLong(&valid);
    if (!valid) return std::nullopt;
    return value;
}

QSpinBox *Integer(QFormLayout *form, const char *key, const QString &label, int value, int minimum, int maximum)
{
    auto *input = new QSpinBox;
    input->setObjectName(QString::fromLatin1(key));
    input->setRange(minimum, maximum);
    input->setValue(value);
    input->setGroupSeparatorShown(true);
    input->setProperty("defaultValue", value);
    form->addRow(label, input);
    return input;
}

template <typename Input = QDoubleSpinBox>
Input *Decimal(QFormLayout *form, const char *key, const QString &label, double value, double minimum, double maximum, int decimals = 2)
{
    auto *input = new Input;
    input->setObjectName(QString::fromLatin1(key));
    input->setDecimals(decimals);
    input->setRange(minimum, maximum);
    input->setValue(value);
    input->setProperty("defaultValue", value);
    form->addRow(label, input);
    return input;
}
} // namespace

SimulationOptions::SimulationOptions(QWidget *parent,Mode mode) : QWidget(parent),m_mode(mode)
{
    Q_INIT_RESOURCE(desktop_data);
    auto *layout = new QGridLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(6);
    const auto GROUP = [&](const QString &title, const char *name) {
        auto *box = new desktop::HeaderGroupBox(title, this);
        box->setObjectName(QString::fromLatin1(name));
        auto *content = new QVBoxLayout(box);
        content->setContentsMargins(10, 6, 10, 8);
        content->setSpacing(4);
        return content;
    };
    m_profileBar = new QWidget(this);
    m_profileBar->setObjectName("configurationSchemes");
    auto *profile_layout = new QVBoxLayout(m_profileBar);
    profile_layout->setContentsMargins(0, 0, 0, 0);
    m_profileBar->hide();
    auto *settings_layout = GROUP(QStringLiteral("战斗设置"), "runSettings");
    auto *permanent_layout = GROUP(QStringLiteral("常驻增益"), "permanentPanel");
    for (auto *box : { settings_layout->parentWidget(), permanent_layout->parentWidget() }) {
        box->setStyleSheet(QStringLiteral("QGroupBox#%1 { margin-top: %2px; } QGroupBox#%1::title { top: 5px; }")
                               .arg(box->objectName())
                               .arg(desktop::AttributeHeaderHeight + desktop::AttributeHeaderSpacing));
    }
    auto *permanent_header =
        static_cast<desktop::HeaderGroupBox *>(permanent_layout->parentWidget())->HeaderActions(desktop::AttributeHeaderHeight);
    auto *raid = new QCheckBox(QStringLiteral("开荒拉满"));
    // Exclude the native checkbox's extra layout margins from the 28 px header.
    raid->setAttribute(Qt::WA_LayoutUsesWidgetRect);
    raid->setObjectName("raidFull");
    raid->setToolTip(QStringLiteral("套用本心法的副本阵眼、小药和团队增益。手选同类项目可覆盖预设。"));
    permanent_header->addWidget(raid);
    if (mode == Mode::Member) {
        raid->hide();
        auto setConsumables = [this](bool fill) {
            const auto &book     = desktop::School(Specialization());
            const auto  defaults = runtime::season50::FullRaidPermanents(book);
            for (auto *box : m_permanents) {
                if (box->property("family").toString() != FoodFamily(Specialization())) {
                    continue;
                }
                const auto category = box->objectName().section('/', -1).toStdString();
                if (category == "阵法") {
                    continue;
                }
                auto it = defaults.find(category);
                box->setCurrentIndex(fill && it != defaults.end() ? std::max(0, box->findText(desktop::Text(it->second))) : 0);
            }
        };
        for (bool fill : { true, false }) {
            auto *action = new QToolButton;
            action->setText(fill ? tr("推荐") : tr("清空"));
            action->setObjectName(fill ? "memberRecommended" : "memberClear");
            action->setToolTip(fill ? tr("使用本心法的推荐消耗品") : tr("清空本人的消耗品"));
            permanent_header->addWidget(action);
            connect(action, &QToolButton::clicked, this, [setConsumables, fill] { setConsumables(fill); });
        }
    }
    auto *settings_row = new QWidget(this);
    settings_row->setObjectName("simulationSettingsRow");
    auto *settings_row_layout = new QVBoxLayout(settings_row);
    settings_row_layout->setContentsMargins(0, 0, 0, 0);
    settings_row_layout->setSpacing(6);
    layout->addWidget(settings_row, 1, 0, 1, 3);
    settings_row_layout->addWidget(settings_layout->parentWidget());
    // Share vertical space per row, including when switching to the recipe tab.
    settings_row_layout->addWidget(permanent_layout->parentWidget(), 5);
    m_runMenu = new QToolButton;
    m_runMenu->setText(tr("运行选项"));
    m_runMenu->setPopupMode(QToolButton::InstantPopup);
    static_cast<desktop::HeaderGroupBox *>(settings_layout->parentWidget())->HeaderActions(desktop::AttributeHeaderHeight)->addWidget(m_runMenu);
    m_inputPanels = { m_profileBar };
    SetupProfiles(profile_layout);
    m_specialization = new desktop::IconComboBox(QStringLiteral("心法"), this, false);
    m_specialization->setObjectName(QStringLiteral("specialization"));
    for (const auto &book : runtime::season50::Books()) {
        const auto spec = static_cast<desktop::Specialization>(m_specialization->count());
        m_specialization->addItem(desktop::GameIcon(spec, desktop::Text(book.name)),
                                  desktop::Text(book.name) + " · " + desktop::Text(desktop::Info(spec).faction),
                                  desktop::Text(book.code));
    }
    for (int index = 0; index < m_specialization->count(); ++index) {
        m_specialization->setItemData(index, m_specialization->itemText(index) + QStringLiteral("\n点击图标切换心法"), Qt::ToolTipRole);
    }
    m_specialization->setToolTip(QStringLiteral("心法：太虚剑意 · 纯阳\n点击图标切换心法"));
    auto *specialization_row = new QHBoxLayout;
    specialization_row->setSpacing(8);
    specialization_row->addWidget(m_specialization);
    auto *specialization_name = new QLabel(m_specialization->currentText());
    specialization_name->setObjectName(QStringLiteral("selectedSpecializationName"));
    specialization_row->addWidget(specialization_name, 1);
    connect(m_specialization, &QComboBox::currentTextChanged, specialization_name, &QLabel::setText);
    auto *profiles = new QToolButton;
    profiles->setObjectName("profileMenu");
    profiles->setText(tr("方案"));
    connect(profiles, &QToolButton::clicked, this, &SimulationOptions::ShowProfiles);
    specialization_row->addWidget(profiles);
    layout->addLayout(specialization_row, 0, 0, 1, 3);
    m_inputPanels.push_back(profiles);
    specialization_name->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    m_inputPanels.push_back(m_specialization);
    auto *run_content = new QWidget;
    run_content->setObjectName(QStringLiteral("runParameters"));
    auto *run = new QGridLayout(run_content);
    run->setContentsMargins(0, 0, 0, 0);
    run->setSpacing(5);
    run->setColumnStretch(0, 1);
    run->setColumnStretch(1, 1);
    settings_layout->addWidget(run_content, 1);
    m_inputPanels.push_back(run_content);
    auto *flow_layout = GROUP(QStringLiteral("流程宏"), "flowMacroPanel");
    flow_layout->parentWidget()->setStyleSheet(
        QStringLiteral("QGroupBox#flowMacroPanel { margin-top: 32px; } QGroupBox#flowMacroPanel::title { top: 5px; }"));
    m_flowValues = desktop::FlowDefaults();
    m_flowEditor = new CodeEditor;
    m_flowEditor->setObjectName(QStringLiteral("flowMacroEditor"));
    m_flowEditor->setAccessibleName(QStringLiteral("流程宏脚本"));
    m_flowEditor->SetSyntaxType(CodeEditor::J_X3_MACRO);
    m_flowEditor->SetShowLineNumbers(false);
    m_flowEditor->setLineWrapMode(QPlainTextEdit::NoWrap);
    m_flowEditor->horizontalScrollBar()->setObjectName("macroHorizontalScroll");
    m_flowEditor->horizontalScrollBar()->setAccessibleName(tr("横向滚动流程宏"));
    m_flowEditor->SetSyntaxValidator([](const QString &source) {
        QList<SyntaxError> errors;
        for (const auto &error : desktop::CompileFlowMacro(source).errors) {
            errors.append({ error.line, error.column, error.length, SyntaxError::SYNTAX_ERROR, error.message });
        }
        return errors;
    });
    m_flowTimeline = new desktop::FlowTimelineEditor(m_flowEditor);
    flow_layout->addWidget(m_flowTimeline, 1);
    m_flowStatus = new QLabel;
    m_flowStatus->setObjectName(QStringLiteral("flowMacroStatus"));
    m_flowStatus->setTextFormat(Qt::PlainText);
    m_flowStatus->setFixedHeight(30);
    m_flowStatus->setWordWrap(true);
    flow_layout->addWidget(m_flowStatus);
    m_flowTimeline->statusChanged = [this](const QString &text, bool error) {
        m_flowStatus->setText(text);
        m_flowStatus->setToolTip(text);
        m_flowStatus->setStyleSheet(QStringLiteral("font-size: 11px; color: %1;").arg(error ? "#f08078" : "#92929d"));
    };
    auto *flow_help = new QDialog(this);
    flow_help->setObjectName(QStringLiteral("flowMacroHelpDialog"));
    flow_help->setWindowTitle(QStringLiteral("流程宏语法 · 时间轴"));
    flow_help->resize(650, 500);
    auto *flow_help_layout = new QVBoxLayout(flow_help);
    auto *flow_help_text   = new QTextBrowser;
    flow_help_text->setHtml(
        QStringLiteral(
            "<h2>流程宏与时间轴</h2><p>无时间前缀或 0 秒节点用于每场开战前初始化，随后运行右侧循环宏。"
            "省略的参数采用默认值，分行重复赋值以后面的值为准。支持 # 和 // 注释。</p><pre>%1</pre>"
            "<p><b>/set_target</b>：level 等级、shield 防御、life 气血、distance 距离、vulnerable 易伤。"
            "life 和 vulnerable 建议带百分号；不带百分号时按比例解释，例如 life=0.5 等于 life=50%。</p>"
            "<p><b>/set_player</b> 可用 life 设置自身气血，hit 按最大气血百分比扣除一次伤害。qidian 设置太虚、紫霞的初始气点，范围 0 至 10。</p><p>一行可写多个 "
            "参数=值；等号两侧不要留空格。"
            "可使用 00:00 或 00:00.00 前缀表示开场。流程宏编辑第一个目标。请在战斗时间轴添加目标、选择主目标并设置切换时间。</p>"
            "<p>战中可设置目标气血和距离、自身气血和单次受击。同一行先设置气血再扣除伤害。</p><pre>00:30 /set_target life=50%\n00:45.0625 /set_target "
            "distance=3\n00:50 /set_player hit=31%</pre>"
            "<p>时间格式为 分:秒，最多四位小数，精度 1/16 秒。节点按时间执行，相同时间按源码顺序执行。"
            "等级、防御、易伤和角色初始资源只能在 0 秒设置。距离沿用技能现有的判距规则，不自动取消读条或持续伤害。</p>"
            "<p>时间轴支持双击添加/编辑、拖动调整时间、滚轮缩放和空白处拖动平移；修改与脚本同步，可撤销。"
            "最多 256 个节点，时间不超过 24 小时。战斗区间不包含结束帧，位于结束处或之后的节点标灰且不会执行。</p>"
            "<p>在循环宏里用 <code>target_id=2</code> 判断是否已转火到目标 2。"
            "流程宏不支持等待或停止指令。"
            "流程宏不设置技能断点，技能循环与断点调试仍在循环宏中。</p>")
            .arg(desktop::FlowMacroFromValues(m_flowValues).toHtmlEscaped()));
    flow_help_layout->addWidget(flow_help_text);
    auto *help = new QToolButton;
    help->setObjectName(QStringLiteral("openFlowMacroHelp"));
    help->setText(QStringLiteral("语法…"));
    auto *flow_actions =
        static_cast<desktop::HeaderGroupBox *>(flow_layout->parentWidget())->HeaderActions(desktop::AttributeHeaderHeight);
    auto *expand_flow = new QToolButton;
    expand_flow->setObjectName(QStringLiteral("openFlowTimeline"));
    expand_flow->setText(QStringLiteral("展开…"));
    flow_actions->addWidget(expand_flow);
    flow_actions->addWidget(help);
    connect(expand_flow, &QToolButton::clicked, m_flowTimeline, &desktop::FlowTimelineEditor::OpenEditor);
    connect(help, &QToolButton::clicked, flow_help, [flow_help] {
        flow_help->show();
        flow_help->raise();
        flow_help->activateWindow();
    });
    auto *tabs = new desktop::SegmentedTabs(this);
    tabs->setObjectName(QStringLiteral("configurationTabs"));
    tabs->setAttribute(Qt::WA_LayoutUsesWidgetRect);
    static_cast<desktop::SegmentedTabBar *>(tabs->tabBar())->SetSegmentHeight(desktop::AttributeHeaderHeight);
    tabs->setStyleSheet(QStringLiteral("QTabWidget#configurationTabs::pane { top: %1px; }").arg(desktop::AttributeHeaderSpacing));
    m_inputPanels.push_back(tabs);
    const auto PAGE = [&](QTabWidget *owner, const QString &title) {
        auto *content = new QWidget;
        auto *form = new QFormLayout(content);
        form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
        form->setContentsMargins(10,4,10,4);
        form->setVerticalSpacing(3);
        auto *scroll  = new QScrollArea;
        scroll->setWidgetResizable(true);
        scroll->setFrameShape(QFrame::NoFrame);
        scroll->setWidget(content);
        owner->addTab(scroll, title);
        return form;
    };
    m_attributeEditor = new QDialog(this);
    m_attributeEditor->setObjectName(QStringLiteral("attributeValueEditor"));
    m_attributeEditor->setWindowTitle(QStringLiteral("属性输入 · 50级"));
    m_attributeEditor->setWindowModality(Qt::WindowModal);
    m_attributeEditor->resize(540, 510);
    auto *attribute_editor_layout = new QVBoxLayout(m_attributeEditor);
    m_attributeNote = new QLabel;
    m_attributeNote->setWordWrap(true);
    attribute_editor_layout->addWidget(m_attributeNote);
    auto *editor_tabs = new desktop::SegmentedTabs(m_attributeEditor);
    editor_tabs->setObjectName(QStringLiteral("attributeEditorTabs"));
    attribute_editor_layout->addWidget(editor_tabs, 1);
    auto *attributes = PAGE(editor_tabs, QStringLiteral("数值"));
    auto *bonuses    = PAGE(editor_tabs, QStringLiteral("加成"));
    editor_tabs->widget(1)->setObjectName(QStringLiteral("bonusesScroll"));
    m_inputPanels.push_back(attributes->parentWidget());
    m_inputPanels.push_back(bonuses->parentWidget());
    auto *attribute_buttons = new QDialogButtonBox(QDialogButtonBox::Close);
    attribute_buttons->button(QDialogButtonBox::Close)->setText(QStringLiteral("关闭"));
    attribute_editor_layout->addWidget(attribute_buttons);
    connect(attribute_buttons, &QDialogButtonBox::rejected, m_attributeEditor, &QDialog::close);
    auto *attribute_scroll = new QScrollArea(this);
    attribute_scroll->setObjectName(QStringLiteral("attributesScroll"));
    attribute_scroll->setWidgetResizable(true);
    attribute_scroll->setFrameShape(QFrame::NoFrame);
    m_attributePane  = attribute_scroll;
    m_gameAttributes = new desktop::GameAttributePanel;
    attribute_scroll->setWidget(m_gameAttributes);
    m_gameGains = new desktop::AttributeGainsPanel(this);
    const auto HIGHLIGHT_ATTRIBUTE = [this](int index) {
        m_gameAttributes->HighlightRow(index);
        m_gameGains->HighlightRow(index);
    };
    m_gameAttributes->hoverChanged = HIGHLIGHT_ATTRIBUTE;
    m_gameGains->hoverChanged      = HIGHLIGHT_ATTRIBUTE;
    m_inputPanels.push_back(m_gameAttributes->edit);
    connect(m_gameAttributes->edit, &QPushButton::clicked, this, [this] {
        m_attributeEditor->show();
        m_attributeEditor->raise();
    });
    m_equipmentDialog = new QDialog(this);
    m_equipmentDialog->setObjectName(QStringLiteral("equipmentDialog"));
    m_equipmentDialog->setMinimumSize(960, 560);
    m_equipmentDialog->resize(QSize(1190, 724).boundedTo(screen()->availableGeometry().size() - QSize(36, 72)));
    m_equipmentDialog->setModal(false);
    auto *equipment_dialog_layout = new QVBoxLayout(m_equipmentDialog);
    equipment_dialog_layout->setContentsMargins(16, 12, 16, 12);
    equipment_dialog_layout->setSpacing(10);
    auto *equipment = new QToolButton(m_attributeEditor);
    equipment->setObjectName("openEquipment");
    equipment->setProperty("moduleAction", true);
    equipment->setText(tr("配装"));
    attribute_buttons->addButton(equipment, QDialogButtonBox::ActionRole);
    connect(equipment, &QToolButton::clicked, this, [this] {
        m_attributeEditor->hide();
        ShowEquipment();
    });
    auto *columns = new QHBoxLayout;
    columns->setSpacing(16);
    equipment_dialog_layout->addLayout(columns, 1);
    m_equipment = new EquipmentPanel;
    columns->addWidget(m_equipment, 1);
    connect(m_equipment, &EquipmentPanel::LoadoutChanged, this, [this](const QJsonObject &loadout) {
        m_equipmentEdited=true;
        const auto items = loadout.value("items").toObject();
        ApplyEquipment(items, !items.isEmpty());
    });
    auto *side = new QWidget;
    side->setObjectName("equipmentSimulation");
    side->setFixedWidth(282);
    columns->addWidget(side);
    auto *simulation = new QVBoxLayout(side);
    simulation->setContentsMargins(0, 0, 0, 0);
    simulation->setSpacing(9);
    m_equipmentStatsTitle = new QLabel;
    m_equipmentStatsTitle->setProperty("cardTitle", true);
    simulation->addWidget(m_equipmentStatsTitle);
    auto *statsCard = new QFrame;
    statsCard->setProperty("statModule", true);
    auto *stats = new QGridLayout(statsCard);
    stats->setHorizontalSpacing(7);
    stats->setVerticalSpacing(9);
    stats->setContentsMargins(10, 12, 10, 12);
    for (int i = 0; std::cmp_less(i, EquipmentStatRows.size()); ++i) {
        auto *label = new QLabel;
        auto *value = new QLabel;
        label->setProperty("muted", true);
        value->setAlignment(Qt::AlignVCenter | Qt::AlignRight);
        value->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
        stats->addWidget(label, i / 2, (i % 2) * 2);
        stats->addWidget(value, i / 2, (i % 2) * 2 + 1);
        m_equipmentStats.emplace_back(label, value);
    }
    stats->setColumnStretch(1, 1);
    stats->setColumnStretch(3, 1);
    simulation->addWidget(statsCard);
    auto *effectsHeader = new QHBoxLayout;
    auto *effectsTitle = new QLabel(tr("装备特效"));
    effectsTitle->setProperty("cardTitle", true);
    effectsHeader->addWidget(effectsTitle);
    effectsHeader->addStretch();
    m_effectsCount = new QLabel;
    m_effectsCount->setProperty("muted", true);
    effectsHeader->addWidget(m_effectsCount);
    simulation->addLayout(effectsHeader);
    m_equipmentEffects = new QListWidget;
    m_equipmentEffects->setObjectName("activeEquipmentEffects");
    m_equipmentEffects->setAccessibleName(tr("随装备生效的特效"));
    m_equipmentEffects->setSelectionMode(QAbstractItemView::NoSelection);
    m_equipmentEffects->setFocusPolicy(Qt::NoFocus);
    m_equipmentEffects->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_equipmentEffects->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    m_equipmentEffects->setUniformItemSizes(true);
    m_equipmentEffects->setSpacing(2);
    m_equipmentEffects->setStyleSheet(QStringLiteral(
        "QListWidget { background: transparent; border: none; padding: 0; }"
        "QListWidget::item { background: #26262c; padding: 0; border-radius: 6px; }"));
    simulation->addWidget(m_equipmentEffects, 1);
    m_effectsEmpty = new QLabel(tr("暂无装备特效\n可在候选栏筛选「特效」装备。"));
    m_effectsEmpty->setObjectName("emptyEquipmentEffects");
    m_effectsEmpty->setProperty("muted", true);
    m_effectsEmpty->setAlignment(Qt::AlignCenter);
    simulation->addWidget(m_effectsEmpty, 1);
    auto *usageHint = new QLabel(tr("主动技能按宏中的 /use 释放。"));
    usageHint->setProperty("muted", true);
    simulation->addWidget(usageHint);
    auto *footer = new QHBoxLayout;
    m_equipmentUsage = new QLabel;
    m_equipmentUsage->setObjectName("equipmentUsage");
    m_equipmentUsage->setProperty("muted", true);
    m_equipmentUsage->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    footer->addWidget(m_equipmentUsage, 1);
    m_equipmentSource = new QPushButton;
    m_equipmentSource->setObjectName("equipmentSource");
    m_equipmentSource->setAutoDefault(false);
    footer->addWidget(m_equipmentSource);
    m_inputPanels.push_back(m_equipmentSource);
    connect(m_equipmentSource, &QPushButton::clicked, this, [this] {
        ApplyEquipment(m_equipment->Loadout().value("items").toObject(), !m_loadout.contains("manual"));
    });
    auto *equipment_buttons = new QDialogButtonBox(QDialogButtonBox::Close);
    auto *close = equipment_buttons->button(QDialogButtonBox::Close);
    close->setText(tr("关闭"));
    close->setAutoDefault(false);
    footer->addWidget(equipment_buttons);
    equipment_dialog_layout->addLayout(footer);
    connect(equipment_buttons, &QDialogButtonBox::rejected, m_equipmentDialog, &QDialog::close);
    auto *talent_stack   = new QStackedWidget;
    auto *talent_headers = new QStackedWidget;
    talent_headers->setObjectName(QStringLiteral("talentHeaders"));
    // A single corner widget keeps the tab hit targets at the same x-coordinate as well.
    auto *footerHeader = new QStackedWidget;
    footerHeader->setFixedHeight(desktop::AttributeHeaderHeight);
    footerHeader->addWidget(talent_headers);
    auto *recipeHint = new QLabel(tr("限选四本"));
    recipeHint->setProperty("muted", true);
    recipeHint->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    footerHeader->addWidget(recipeHint);
    tabs->setCornerWidget(footerHeader, Qt::TopRightCorner);
    connect(tabs, &QTabWidget::currentChanged, footerHeader, &QStackedWidget::setCurrentIndex);
    tabs->setMinimumHeight(150);
    tabs->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Ignored);
    settings_row_layout->addWidget(tabs, 3);
    auto *recipe_stack = new QStackedWidget;
    tabs->addTab(talent_stack, QStringLiteral("奇穴"));
    tabs->addTab(recipe_stack, QStringLiteral("秘籍"));
    for (int index = 0; index < m_specialization->count(); ++index) {
        const auto  spec  = static_cast<desktop::Specialization>(index);
        const auto &book  = desktop::School(spec);
        const auto  code  = desktop::Text(book.code);
        auto       *panel = new desktop::TalentPanel(spec);
        m_talentPanels.push_back(panel);
        panel->SetColumns(3);
        panel->RestoreSelection(panel->DefaultSelection());
        panel->setObjectName(QStringLiteral("talents%1").arg(index));
        panel->setProperty("schoolCode", code);
        talent_headers->addWidget(panel->TakeHeader());
        auto *scroll = new QScrollArea;
        scroll->setWidgetResizable(true);
        scroll->setFrameShape(QFrame::NoFrame);
        scroll->setObjectName(QStringLiteral("talentsScroll%1").arg(index));
        scroll->setWidget(panel);
        talent_stack->addWidget(scroll);
        auto *recipes = new QWidget;
        recipes->setObjectName("recipes/" + code);
        auto *recipeRow = new QVBoxLayout(recipes);
        recipeRow->setContentsMargins(9, 3, 9, 3);
        recipeRow->setSpacing(3);
        auto *selector = new desktop::TextComboBox;
        selector->setObjectName("recipeSkill/" + code);
        selector->setMinimumWidth(155);
        selector->setAccessibleName(tr("选择秘籍对应的技能"));
        selector->setToolTip(tr("选择招式查看秘籍，每个招式最多选四本。"));
        recipeRow->addWidget(selector);
        auto *choices = new QStackedWidget;
        choices->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Ignored);
        recipeRow->addWidget(choices, 1);
        recipe_stack->addWidget(recipes);
        QMap<QString, QGridLayout *> recipe_groups;
        for (auto name : book.recipes) {
            auto binding = std::ranges::find(book.recipe_groups, name, &std::pair<std::string_view, std::string_view>::first);
            auto groupName = binding == book.recipe_groups.end() ? desktop::Text(name) : desktop::Text(binding->second);
            if (!recipe_groups.contains(groupName)) {
                selector->addItem(desktop::GameIcon(spec, groupName), groupName, groupName);
                auto *group = new QWidget;
                auto *grid = new QGridLayout(group);
                grid->setContentsMargins(0, 0, 0, 0);
                grid->setHorizontalSpacing(12);
                grid->setVerticalSpacing(2);
                recipe_groups[groupName] = grid;
                auto *scroll = new QScrollArea;
                scroll->setFrameShape(QFrame::NoFrame);
                scroll->setWidgetResizable(true);
                scroll->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
                scroll->setWidget(group);
                choices->addWidget(scroll);
            }
            auto *input = new QCheckBox(desktop::Text(name).section("·", -1));
            if (std::ranges::contains(book.preset_only_recipes, name)) {
                input->setToolTip(QStringLiteral("方案中保留此秘籍，当前木桩模拟尚未结算此效果。"));
            }
            if (auto info = book.single_target_recipe_notes.find(name); info != book.single_target_recipe_notes.end()) {
                input->setToolTip(desktop::Text(info->second));
            }
            input->setObjectName("recipe/" + code + "/" + desktop::Text(name));
            input->setChecked(std::ranges::find(book.default_recipes, name) != book.default_recipes.end());
            input->setProperty("defaultChecked", input->isChecked());
            auto *grid = recipe_groups[groupName];
            const int pos = grid->count();
            grid->addWidget(input, pos % 2, pos / 2);
            grid->setColumnStretch(pos / 2, 1);
            connect(input, &QCheckBox::toggled, this, [grid, input](bool on) {
                if (!on) {
                    return;
                }
                int count = 0;
                for (int i = 0; i < grid->count(); ++i) {
                    count += static_cast<QCheckBox *>(grid->itemAt(i)->widget())->isChecked();
                }
                if (count > 4) {
                    input->setChecked(false);
                    QToolTip::showText(input->mapToGlobal(QPoint(0, 0)), QStringLiteral("每个技能最多选择四本秘籍"), input);
                }
            });
        }
        if (book.recipes.empty()) {
            selector->hide();
            choices->addWidget(new QLabel(tr("此心法暂无已接入的秘籍")));
        } else {
            connect(selector, &QComboBox::currentIndexChanged, choices, &QStackedWidget::setCurrentIndex);
            const auto updateCounts = [selector, choices] {
                for (int i = 0; i < selector->count(); ++i) {
                    const auto boxes = choices->widget(i)->findChildren<QCheckBox *>();
                    const auto count = std::ranges::count_if(boxes, &QCheckBox::isChecked);
                    const auto text = QStringLiteral("%1   %2/4").arg(selector->itemData(i).toString()).arg(count);
                    if (selector->itemText(i) != text) selector->setItemText(i, text);
                }
            };
            connect(this, &SimulationOptions::InputsChanged, recipes, [=] {
                if (tabs->currentIndex() == 1 && recipes == recipe_stack->currentWidget()) updateCounts();
            });
            connect(tabs, &QTabWidget::currentChanged, recipes, [=](int tab) {
                if (tab == 1 && recipes == recipe_stack->currentWidget()) updateCounts();
            });
            connect(recipe_stack, &QStackedWidget::currentChanged, recipes, [=](int current) {
                if (current == index && tabs->currentIndex() == 1) updateCounts();
            });
        }
    }
    const auto runField = [&](int row, int column, const char *key, const QString &label,
                              QAbstractSpinBox *input) {
        input->setObjectName(QString::fromLatin1(key));
        input->setAccessibleName(label);
        input->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
        input->setButtonSymbols(QAbstractSpinBox::NoButtons);
        auto *caption = new QLabel(label);
        caption->setProperty("muted", true);
        caption->setBuddy(input);
        run->addWidget(caption, row, column);
        run->addWidget(input, row+1, column);
    };
    const auto integer = [](int value, int min, int max) {
        auto *input = new QSpinBox;
        input->setRange(min, max);
        input->setValue(value);
        input->setProperty("defaultValue", value);
        return input;
    };
    m_iterations = integer(100000, 1, 1000000000);
    m_workers = integer(std::max(1, QThread::idealThreadCount()), 1, 4096);
    auto *seconds = new desktop::FixedUnitDoubleSpinBox;
    seconds->setDecimals(4);
    seconds->setRange(.0625, 86400);
    seconds->setValue(300);
    seconds->setProperty("defaultValue",300.);
    auto *delay = integer(0, 0, 160);
    delay->setSuffix(tr(" 帧"));
    runField(0, 0, "seconds", tr("战斗时长"), seconds);
    runField(0, 1, "iterations", tr("模拟场数"), m_iterations);
    runField(2, 0, "delay", tr("输入延迟"), delay);
    runField(2, 1, "workers", tr("工作线程"), m_workers);
    seconds->SetUnit(QStringLiteral("秒"));
    seconds->setAccessibleDescription(QStringLiteral("单位：秒"));
    m_seconds = seconds;
    m_seconds->setSingleStep(0.0625);
    connect(m_seconds, &QDoubleSpinBox::editingFinished, this, [this] {
        m_seconds->setValue(std::llround(m_seconds->value() * 16.0) / 16.0);
    });
    auto *seed_controls = new QWidget;
    seed_controls->setObjectName(QStringLiteral("seedSettings"));
    auto *seed_layout = new QHBoxLayout(seed_controls);
    seed_layout->setContentsMargins(0, 0, 0, 0);
    seed_layout->setSpacing(4);
    m_seedMode = new desktop::TextComboBox;
    m_seedMode->setObjectName(QStringLiteral("seedMode"));
    m_seedMode->addItem(QStringLiteral("固定"), QStringLiteral("fixed"));
    m_seedMode->addItem(QStringLiteral("随机"), QStringLiteral("random"));
    m_seedMode->setCurrentIndex(0);
    m_seedMode->setSizeAdjustPolicy(QComboBox::AdjustToContents);
    m_seedMode->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    m_seedMode->setMinimumWidth(70);
    m_seed = new SeedEdit(QStringLiteral("0"));
    m_seed->setObjectName(QStringLiteral("seed"));
    m_seed->setValidator(new QRegularExpressionValidator(QRegularExpression(QStringLiteral("[0-9]{1,20}")), m_seed));
    m_seed->setMinimumWidth(0);
    m_seed->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
    seed_layout->addWidget(m_seedMode);
    seed_layout->addWidget(m_seed, 1);
    const auto seed_hint = [this] {
        const bool random = m_seedMode->currentData().toString() == QStringLiteral("random");
        m_seed->setEnabled(!random);
        if (random) {
            m_seed->setToolTip(QStringLiteral("每场模拟使用独立随机种子；固定种子输入仅用于切回固定模式。"));
            m_seedMode->setToolTip(QStringLiteral("每场模拟使用独立随机种子。"));
        } else if (const auto error = SeedError(); !error.isEmpty()) {
            m_seed->setToolTip(error);
        } else {
            m_seed->setToolTip(
                QStringLiteral("当前种子：%1\n相同种子可复现相同战斗；调试和单次记录复现其中第一场。").arg(m_seed->text()));
            m_seedMode->setToolTip(QStringLiteral("固定种子可复现相同战斗。"));
        }
    };
    connect(m_seed, &QLineEdit::textChanged, this, seed_hint);
    connect(m_seedMode, &QComboBox::currentIndexChanged, this, seed_hint);
    seed_hint();
    auto *seedLabel = new QLabel(tr("随机种子"));
    seedLabel->setProperty("muted",true);
    seedLabel->setBuddy(m_seed);
    run->addWidget(seedLabel, 4, 0, 1, 2);
    run->addWidget(seed_controls, 5, 0, 1, 2);

    const struct
    {
        const char *key;
        const char *label;
    } baseFields[] = {
        { "attackBase", "基础攻击" }, { "attackClass", "心法攻击" }, { "weapon", "武器伤害" },
        { "crit", "会心等级" }, { "critPower", "会效等级" }, { "overcomeBase", "基础破防" },
        { "strain", "无双等级" }, { "haste", "加速等级" }, { "importedMajor", "已计入的主属性" }
    };
    const auto initialPanel = SchoolPanel(desktop::School(Specialization()));
    for (const auto &field : baseFields) {
        Integer(attributes, field.key, QString::fromUtf8(field.label), initialPanel[field.key].toInt(), 0, MaxBaseAttribute);
    }
    for (const auto &[key, label] :
         std::initializer_list<std::pair<const char *, const char *>>{
             { "attackBonus",    "攻击加成"       },
             { "overcomeBonus",  "破防加成"       },
             { "critBonus",      "会心几率加成"   },
             { "critPowerBonus", "会效加成"       },
             { "hasteBonus",     "加速加成"       },
             { "damageBonus",    "伤害加成"       },
             { "strainBonus",    "无双加成"       },
             { "pveBonus",       "非侠士伤害加成" },
             { "ignoreShield",   "无视防御"       }
    })
    {
        Decimal(bonuses, key, QString::fromUtf8(label), 0, 0, QString::fromLatin1(key) == "ignoreShield" ? 100 : 976.562, 3)
            ->setSuffix(" %");
    }
    auto *permanent_scroll = new QScrollArea;
    permanent_scroll->setObjectName(QStringLiteral("permanentsScroll"));
    m_inputPanels.push_back(permanent_scroll);
    permanent_scroll->setWidgetResizable(true);
    permanent_scroll->setFrameShape(QFrame::NoFrame);
    m_permanentViewport = permanent_scroll->viewport();
    auto *permanent_stack = new QStackedWidget;
    // The viewport sizes the icons. A hidden school's old minimum height
    // must not keep the stack taller than the viewport after shrinking.
    permanent_stack->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Ignored);
    permanent_scroll->setWidget(permanent_stack);
    permanent_layout->addWidget(permanent_scroll);
    QFile permanent_file(":/desktop/permanents50.json");
    if (!permanent_file.open(QIODevice::ReadOnly)) {
        throw std::runtime_error("missing level-50 consumables");
    }
    const auto        consumables = QJsonDocument::fromJson(permanent_file.readAll()).object();
    const QStringList categories{ "阵法",     "食品增强", "食品辅助", "药品增强", "药品辅助",
                                  "家园菜品", "家园酒品", "武器磨石", "团队宴席", "家园香水" };
    for (const auto &family : QStringList{ "外功", "内功", "天罗诡道" }) {
        auto *content = new QWidget;
        auto *grid = new QGridLayout(content);
        grid->setContentsMargins(0, 0, 0, 0);
        grid->setSpacing(4);
        for (int column = 0; column < 2; ++column) grid->setColumnStretch(column, 1);
        permanent_stack->addWidget(content);
        for (const auto &category : categories) {
            if(mode==Mode::Member && category=="阵法") continue;
            auto entries = consumables[family].toObject()[category].toArray();
            if (entries.isEmpty()) {
                continue;
            }
            auto *cell = new QWidget;
            auto *row  = new QHBoxLayout(cell);
            row->setContentsMargins(0, 0, 0, 0);
            auto *combo = new desktop::IconComboBox(category);
            combo->setObjectName("permanent/" + family + "/" + category);
            combo->setFixedSize(desktop::MinimumLoadoutIcon, desktop::MinimumLoadoutIcon);
            combo->setProperty("family", family);
            combo->addItem(QStringLiteral("无"), QJsonObject{});
            for (const auto &v : entries) {
                auto e = v.toObject();
                combo->addItem(desktop::GameIcon(e["icon"].toInt()), e["name"].toString(), e["stats"].toObject());
            }
            row->setSpacing(4);
            row->addWidget(combo);
            auto *caption = new QLabel(category);
            caption->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
            caption->setObjectName(combo->objectName() + "Caption");
            caption->setStyleSheet("font-size:11px; color:#92929d");
            row->addWidget(caption, 1);
            const auto pos = grid->count();
            grid->addWidget(cell, pos / 2, pos % 2);
            m_permanents.push_back(combo);
        }
    }
    m_permanentViewport->installEventFilter(this);
    auto *import_attributes = new QPushButton(tr("导入"));
    import_attributes->setAccessibleName(tr("导入魔盒属性"));
    import_attributes->setToolTip(tr("导入魔盒属性"));
    import_attributes->setObjectName(QStringLiteral("importAttributes"));
    import_attributes->setProperty("moduleAction", true);
    attribute_buttons->addButton(import_attributes, QDialogButtonBox::ActionRole);
    m_inputPanels.push_back(import_attributes);
    connect(import_attributes, &QPushButton::clicked, this, [this] {
        QDialog dialog(m_attributeEditor);
        dialog.setWindowTitle(QStringLiteral("导入魔盒属性"));
        dialog.resize(620, 480);
        auto *rows = new QVBoxLayout(&dialog);
        auto *note = new QLabel(QStringLiteral("粘贴魔盒导出的属性对象。按当前心法读取对应伤害类型的属性；导入会替换属"
                                               "性并清空常驻增益选择，避免重复叠加。"));
        note->setWordWrap(true);
        rows->addWidget(note);
        auto *text = new QPlainTextEdit(&dialog);
        rows->addWidget(text);
        auto *status = new QLabel(&dialog);
        status->setWordWrap(true);
        rows->addWidget(status);
        auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
        buttons->button(QDialogButtonBox::Ok)->setText(QStringLiteral("导入"));
        buttons->button(QDialogButtonBox::Cancel)->setText(QStringLiteral("取消"));
        rows->addWidget(buttons);
        connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
        connect(buttons, &QDialogButtonBox::accepted, &dialog, [&, this] {
            QJsonParseError parse;
            const auto      JSON = QJsonDocument::fromJson(text->toPlainText().toUtf8(), &parse);
            QString         error;
            if (parse.error != QJsonParseError::NoError || !JSON.isObject()) {
                status->setText(QStringLiteral("请输入有效的属性对象。"));
            } else if (!ImportAttributes(JSON.object(), error)) {
                status->setText(error);
            } else {
                dialog.accept();
            }
        });
        dialog.exec();
    });
    BindConfigurationInputs();
    const auto updateSchool = [=, this] {
        auto spec  = Specialization();
        int  index = static_cast<int>(spec);
        const auto code = m_specialization->currentData().toString();
        if (m_panelSchool != code) {
            const auto defaults = SchoolPanel(desktop::School(spec));
            if (!m_panelSchool.isEmpty()) {
                QJsonObject panel;
                for (auto it = defaults.begin(); it != defaults.end(); ++it) panel.insert(it.key(), Values().value(it.key()));
                panel.insert("loadout", m_loadout);
                m_panelDrafts.insert(m_panelSchool, panel);
            }
            m_panelSchool = code;
            auto draft = m_panelDrafts.value(code).toObject();
            m_loadout = NormalizeLoadout(draft.value("loadout").toObject());
            QString error;
            if (!ValidateLoadout(m_loadout, draft, spec, error)) {
                qWarning() << "Invalid saved equipment:" << error;
                m_loadout = {};
                draft = {};
            }
            QJsonObject items;
            ResolveItems(m_loadout, spec, items, error);
            UpdateEquippedItems(items);
            for (auto it = defaults.begin(); it != defaults.end(); ++it) {
                const auto value = draft.value(it.key()).isDouble() ? draft.value(it.key()) : it.value();
                if (auto *integer = m_integers.value(it.key())) {
                    integer->setProperty("defaultValue", it.value().toInt());
                    integer->setValue(value.toInt());
                } else if (auto *decimal = m_decimals.value(it.key())) {
                    decimal->setProperty("defaultValue", it.value().toDouble());
                    decimal->setValue(value.toDouble());
                } else if (it.key() == QStringLiteral("surplus")) {
                    // Keep the old profile field for round trips. Season 50 has no surplus input.
                    m_values.insert(it.key(), value);
                }
            }
        }
        UpdateEquipmentSource();
        m_equipmentDialog->setWindowTitle(desktop::ClassName(spec) + " · 配装");
        talent_stack->setCurrentIndex(index);
        talent_headers->setCurrentIndex(index);
        recipe_stack->setCurrentIndex(index);
        permanent_stack->setCurrentIndex(FoodFamily(spec) == "天罗诡道"      ? 2
                                         : desktop::Info(spec).damage == "Physics" ? 0
                                                                                   : 1);
        if (m_equipmentDialog->isVisible()) {
            ShowEquipment();
        }
        m_specialization->setToolTip(m_specialization->currentText());
        emit SpecializationChanged();
    };
    connect(m_specialization, &QComboBox::currentIndexChanged, this, updateSchool);
    connect(m_specialization, &QComboBox::currentIndexChanged, this, &SimulationOptions::QueueRefresh);
    QSettings SETTINGS;
    if(mode==Mode::Workbench) m_panelDrafts = QJsonDocument::fromJson(SETTINGS.value("simulation/schoolPanels").toByteArray()).object();
    updateSchool();
    m_flowEditor->setPlainText(desktop::FlowMacroFromValues(desktop::FlowDefaults()));
    const auto saved = mode==Mode::Workbench?SETTINGS.value("simulation/season50").toByteArray():QByteArray{};
    if (!saved.isEmpty()) {
        QString error;
        auto snapshot = QJsonDocument::fromJson(saved).object();
        auto values = snapshot.value("values").toObject();
        const int index = m_specialization->findData(snapshot.value("specialization").toString());
        if (!SETTINGS.contains("simulation/schoolPanels") && index >= 0 && snapshot["version"] == 5) {
            const auto defaults = SchoolPanel(desktop::School(static_cast<desktop::Specialization>(index)));
            bool placeholder = true;
            for (auto it = defaults.begin(); it != defaults.end(); ++it)
                placeholder &= values[it.key()].isDouble() && values[it.key()].toDouble() == (it.key() == "attackBase" ? 10000 : 0);
            if (placeholder) {
                for (auto it = defaults.begin(); it != defaults.end(); ++it) values[it.key()] = it.value();
                for (const auto &school : runtime::season50::Books()) {
                    const auto prefix = "recipe/" + desktop::Text(school.code) + "/";
                    const bool chosen = std::ranges::any_of(school.recipes, [&](auto recipe) {
                        return values[prefix + desktop::Text(recipe)].toBool();
                    });
                    if (!chosen) {
                        for (auto recipe : school.default_recipes) values[prefix + desktop::Text(recipe)] = true;
                    }
                }
                snapshot["values"] = values;
            }
        }
        if (!RestoreSnapshot(snapshot, error)) {
            qWarning() << "Invalid saved 50-level configuration:" << error;
        }
    }
    if (mode==Mode::Workbench && saved.isEmpty()) {
        m_specialization->setCurrentIndex(SETTINGS.value("simulation/specialization", 0).toInt() == 1 ? 1 : 0);
    }
    if (mode==Mode::Workbench && SETTINGS.contains("simulation/season50FlowDraft")) {
        m_flowEditor->setPlainText(SETTINGS.value("simulation/season50FlowDraft").toString());
    }
    updateSchool();
    auto *reset = findChild<QMenu *>("configurationMenu")->addAction(QStringLiteral("重置配置"));
    reset->setObjectName("resetConfiguration");
    connect(reset, &QAction::triggered, this, [this] {
        m_loadout = {};
        UpdateEquippedItems({});
        UpdateEquipmentSource();
        if (m_equipmentDialog->isVisible()) ShowEquipment();
        m_values.insert(QStringLiteral("surplus"), 0);
        for (auto *panel : m_talentPanels) {
            panel->RestoreSelection(panel->DefaultSelection());
        }
        for (auto *input : std::as_const(m_integers)) {
            if (input->property("defaultValue").isValid()) {
                input->setValue(input->property("defaultValue").toInt());
            }
        }
        for (auto *input : std::as_const(m_decimals)) {
            if (input->property("defaultValue").isValid()) {
                input->setValue(input->property("defaultValue").toDouble());
            }
        }
        for (auto *input : std::as_const(m_checks)) {
            SetCheckBox(input, input->property("defaultChecked").toBool());
        }
        for (auto *cb : m_permanents) {
            cb->setCurrentIndex(0);
        }
        m_encounter = {};
        m_flowEditor->setPlainText(desktop::FlowMacroFromValues(desktop::FlowDefaults()));
        m_seedMode->setCurrentIndex(0);
        m_seed->setText("0");
    });
    layout->setSpacing(8);
    layout->setRowStretch(1, 1);
    m_flowDialog = new QDialog(this);
    m_flowDialog->setWindowTitle(tr("战斗流程"));
    m_flowDialog->resize(860, 580);
    auto *dialogLayout = new QVBoxLayout(m_flowDialog);
    dialogLayout->addWidget(flow_layout->parentWidget());
    m_attributePane->hide();
    m_gameGains->hide();
    if (mode == Mode::Member) {
        m_specialization->hide();
        specialization_name->hide();
        profiles->hide();
        settings_layout->parentWidget()->hide();
        layout->removeWidget(settings_row);
        layout->addWidget(m_attributePane, 0, 0, 1, 1);
        layout->addWidget(settings_row, 0, 1, 1, 1);
        layout->setRowStretch(1, 0);
        layout->setRowStretch(0, 1);
        layout->setColumnStretch(0, 43);
        layout->setColumnStretch(1, 57);
        settings_row_layout->setStretchFactor(permanent_layout->parentWidget(), 5);
        settings_row_layout->setStretchFactor(tabs, 4);
        m_attributePane->show();
        m_gameAttributes->edit->setStyleSheet("padding:0px; font-size:12px;");
        m_equipmentDialog->setWindowModality(Qt::WindowModal);
        m_specialization->setEnabled(false);
    }
    connect(m_gameAttributes->panelMode, &QTabBar::currentChanged, this, [this] {
        if (m_mode == Mode::Workbench) {
            QSettings().setValue(QStringLiteral("interface/permanentsInPanel"), m_gameAttributes->IncludesPermanents());
        }
        RefreshGameAttributes();
    });
    connect(m_flowEditor, &QPlainTextEdit::textChanged, this, &SimulationOptions::UpdateFlowMacro);
    connect(m_seconds, &QDoubleSpinBox::valueChanged, this, [this](double seconds) {
        m_flowTimeline->SetDuration(qRound(seconds * JX3DPS::FRAMES_PER_SECOND));
    });
    m_flowTimeline->SetDuration(qRound(m_seconds->value() * 16));
    UpdateFlowMacro();
}

SimulationOptions::~SimulationOptions()
{
    // Syntax-highlighter teardown can emit textChanged while child widgets are being deleted.
    disconnect(m_flowEditor, nullptr, this, nullptr);
    m_flowTimeline->statusChanged = {};
}

bool SimulationOptions::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == m_permanentViewport && event->type() == QEvent::Resize) {
        // Five two-column rows share one size with the three rows of talents.
        const int pitch = m_permanentViewport->height() / 5;
        const int side = std::clamp(pitch - 11, desktop::MinimumLoadoutIcon, desktop::MaximumLoadoutIcon);
        if (!m_permanents.empty() && m_permanents.front()->width() != side) {
            for (auto *combo : m_permanents) combo->setFixedSize(side, side);
            for (auto *panel : m_talentPanels) panel->SetSlotIconSize(side);
        }
    }
    return QWidget::eventFilter(watched, event);
}

void SimulationOptions::BindConfigurationInputs()
{
    // Only persistent inputs belong to a profile. The timeline creates transient editors of its own.
    m_values = m_flowValues;
    const auto bind = [this](auto *input, auto signal, auto read) {
        const auto key = input->objectName();
        m_values.insert(key, std::invoke(read, input));
        connect(input, signal, this, [this, input, key, read] {
            // A recipe or equipment constraint may have reverted the original signal already.
            m_values.insert(key, std::invoke(read, input));
            QueueRefresh();
        });
    };
    const auto bindNumbers = [&]<class SpinBox>(QMap<QString, SpinBox *> &fields) {
        for (auto *input : findChildren<SpinBox *>()) {
            if (input->property("flowViewOnly").toBool()) continue;
            fields.insert(input->objectName(), input);
            bind(input, &SpinBox::valueChanged, &SpinBox::value);
        }
    };
    bindNumbers(m_integers);
    bindNumbers(m_decimals);
    for (auto *input : findChildren<QCheckBox *>()) {
        if (input->property("flowViewOnly").toBool()) continue;
        m_checks.append(input);
        bind(input, &QCheckBox::toggled, &QCheckBox::isChecked);
    }
    for (auto *input : m_permanents) bind(input, &QComboBox::currentIndexChanged, &QComboBox::currentIndex);
    // JSON numbers cannot portably preserve all uint64 seeds.
    bind(m_seed, &QLineEdit::textChanged, &QLineEdit::text);
    bind(m_seedMode, &QComboBox::currentIndexChanged, [](const QComboBox *box) { return box->currentData().toString(); });
    for (int i = 0; i < m_specialization->count(); ++i) {
        const auto key = m_specialization->itemData(i).toString();
        auto *panel = m_talentPanels[i];
        m_talents.insert(key, panel->Selection());
        connect(panel, &desktop::TalentPanel::SelectionChanged, this, [this, panel, key] {
            m_talents.insert(key, panel->Selection());
            QueueRefresh();
        });
    }
}

void SimulationOptions::SetCheckBox(QCheckBox *input, bool checked)
{
    if (input->isChecked() == checked) return;
    // Bulk loads are already validated. Do not apply interactive limits to intermediate states.
    const QSignalBlocker blocker(input->property("defaultChecked").isValid() ? input : nullptr);
    input->setChecked(checked);
    if (input->signalsBlocked()) {
        m_values.insert(input->objectName(), input->isChecked());
        QueueRefresh();
    }
}

void SimulationOptions::QueueRefresh()
{
    if (m_refreshQueued || !m_flowInitialized) return;
    m_refreshQueued = true;
    QTimer::singleShot(0, this, [this] {
        if (m_refreshQueued) RefreshGameAttributes();
    });
}

int SimulationOptions::LightWeaponGap() const
{
    const auto &book = desktop::School(Specialization());
    if (book.code != "wsj") return 0;
    if (!m_loadout.contains("manual")) {
        return Values()["weapon"].toInt() == book.default_attributes.weapon ? book.default_attributes.light_weapon_gap : 0;
    }
    const auto pair = m_equippedItems["武器"].toObject()["swords"].toObject();
    return pair["heavy"].toObject()["damage"].toInt() - pair["light"].toObject()["damage"].toInt();
}

void SimulationOptions::RefreshGameAttributes()
{
    m_refreshQueued = false;
    desktop::AttributeRows<QString> panel;
    desktop::AttributeRows<QString> changes{};
    panel.fill(QStringLiteral("--"));
    const auto &VALUES  = Values();
    const bool INCLUDED = m_gameAttributes->IncludesPermanents();
    try {
        const auto READ_PANEL = [](const runtime::season50::Attributes &a, double major) -> desktop::AttributeRows<double> {
            return { major,
                     double(a.attack_base * (1024 + a.attack_percent) / 1024 + a.attack_by_class),
                     100.,
                     std::min(100., 100 * a.crit / (9.609 * 990) + a.crit_basis_points / 100.),
                     175. + 100 * std::min(1280, runtime::season50::Rating(a.crit_power, 3.54) + a.crit_power_percent) / 1024.,
                     100. * std::min(256, runtime::season50::Rating(a.haste, 10.21) + a.haste_percent) / 1024.,
                     100. * runtime::season50::Rating(a.overcome * (1024 + a.overcome_percent) / 1024, 10.483) / 1024.,
                     100. * (runtime::season50::Rating(a.strain, 7.117) + a.strain_percent) / 1024.,
                     double(a.weapon) };
        };
        // Both columns use the same rounded base. Do not build an entire simulation config
        // or copy every school's loadout to preview the active school's permanent bonuses.
        const auto spec = Specialization();
        const auto &book = desktop::School(spec);
        const auto family = FoodFamily(spec);
        const bool raid = VALUES["raidFull"].toBool();
        const auto defaults = raid ? runtime::season50::FullRaidPermanents(book) : std::map<std::string, std::string>{};
        for (auto *input : m_permanents) {
            if (input->property("family").toString() != family) continue;
            const auto label = raid ? desktop::Text(defaults.at(input->objectName().section('/', -1).toStdString())) : QStringLiteral("无");
            if (input->itemText(0) != label) {
                const QSignalBlocker blocker(input);
                input->setItemText(0, label);
                QIcon icon;
                if (raid) {
                    for (int i=1; i<input->count(); ++i)
                        if (input->itemText(i)==label) icon=input->itemIcon(i);
                }
                if (raid && icon.isNull()) {
                    for (const auto &entry : runtime::season50::PermanentOptions(book))
                        if (entry.name == label.toStdString()) icon = desktop::GameIcon(entry.icon);
                }
                input->setItemIcon(0, icon);
            }
            auto *caption = input->parentWidget()->findChild<QLabel *>(input->objectName() + "Caption");
            const auto category = input->objectName().section('/', -1);
            const auto text = input->currentText();
            caption->setText(!raid && !input->currentIndex() ? category : text.section(u'（',0,0).section(u'(',0,0));
            caption->setToolTip(category + " · " + text);
        }
        auto attributes = BaseAttributes(VALUES);
        const int major = VALUES["importedMajor"].toInt();
        const auto BASE = READ_PANEL(attributes, major);
        auto current = BASE;
        if (INCLUDED) {
            const int total = runtime::season50::ApplyPermanents(book, attributes, major, SelectedPermanents(VALUES, spec), raid);
            current = READ_PANEL(attributes, total);
        }
        for (int i = 0; std::cmp_less(i, panel.size()); ++i) {
            const bool PERCENTAGE = i >= 2 && i <= 7;
            const int  DECIMALS   = PERCENTAGE ? 2 : 0;
            const auto SUFFIX     = PERCENTAGE ? QStringLiteral("%") : QString{};
            panel[i]              = i == 0 && VALUES.value("importedMajor").toInt() <= 0
                                        ? QStringLiteral("--")
                                        : QString::number(current[i], 'f', DECIMALS) + SUFFIX;
            const double SCALE    = PERCENTAGE ? 100 : 1;
            const auto   DELTA    = (std::round(current[i] * SCALE) - std::round(BASE[i] * SCALE)) / SCALE;
            if (INCLUDED && DELTA != 0) {
                changes[i] = (DELTA > 0 ? QStringLiteral("+") : QString{}) + QString::number(DELTA, 'f', DECIMALS) + SUFFIX;
            }
        }
        m_gameAttributes->setToolTip({});
    } catch (const std::exception &error) {
        m_gameAttributes->setToolTip(QString::fromUtf8(error.what()));
    }
    const auto rating = [&](const char *key) { return QLocale(QLocale::English).toString(VALUES[key].toInt()); };
    auto attack = rating("attackBase");
    const int extra = VALUES["attackClass"].toInt();
    if (extra) attack += (extra < 0 ? " − " : " + ") + QLocale(QLocale::English).toString(std::abs(extra));
    m_gameAttributes->SetRatings({QString{}, attack, tr("固定"), rating("crit"), rating("critPower"),
                                  rating("haste"), rating("overcomeBase"), rating("strain"), {}});
    m_gameAttributes->SetValues(Specialization(), panel, changes, INCLUDED);
    if (const int gap = LightWeaponGap(); gap > 0) {
        const int heavy = panel[8].toInt();
        const auto tip = tr("轻剑武伤 %1 · 重剑武伤 %2").arg(heavy - gap).arg(heavy);
        m_gameAttributes->findChild<QLabel *>("gameAttributeValue_weapon")->setToolTip(tip);
        panel[8] = tr("%1 / %2").arg(heavy - gap).arg(heavy);
    }
    const auto source = m_loadout.contains("manual") ? tr("配装 %1 分").arg(m_loadout.value("score").toInt()) : tr("录入面板");
    m_equipmentStatsTitle->setText(source + (INCLUDED ? tr(" · 计入常驻增益") : tr(" · 基础面板")));
    for (std::size_t i = 0; i < EquipmentStatRows.size(); ++i) {
        const auto row = EquipmentStatRows[i];
        const auto [label, value] = m_equipmentStats[i];
        label->setText(desktop::GameAttributeName(row, Specialization()));
        value->setText(panel[row]);
        value->setToolTip(label->text() + "  " + panel[row]);
    }
    if (m_gainSnapshot.isEmpty()) m_gameGains->Clear(Specialization());
    else m_gameGains->SetInputsCurrent(m_gainMacroMatches && m_gainSnapshot == Snapshot());
    emit InputsChanged();
}

bool SimulationOptions::CheckFlowMacro(QString &error) const
{
    error = m_flowError;
    return error.isEmpty();
}

void SimulationOptions::FocusFlowMacro()
{
    ShowFlow();
    m_flowTimeline->ShowScript();
    QMetaObject::invokeMethod(m_flowEditor, "CheckSyntax", Qt::DirectConnection);
    const auto COMPILED = desktop::CompileFlowMacro(m_flowEditor->toPlainText());
    m_flowEditor->setFocus();
    if (COMPILED.errors.isEmpty()) {
        return;
    }
    const auto &error = COMPILED.errors.front();
    const auto  BLOCK = m_flowEditor->document()->findBlockByNumber(error.line - 1);
    if (!BLOCK.isValid()) {
        return;
    }
    QTextCursor cursor(BLOCK);
    cursor.setPosition(BLOCK.position() + error.column);
    cursor.setPosition(qMin(BLOCK.position() + error.column + error.length, BLOCK.position() + BLOCK.length() - 1),
                       QTextCursor::KeepAnchor);
    m_flowEditor->setTextCursor(cursor);
    m_flowEditor->ensureCursorVisible();
}

void SimulationOptions::UpdateFlowMacro()
{
    const auto SOURCE = m_flowEditor->toPlainText();
    // Syntax highlighting and theme changes also emit textChanged; only source edits change configuration.
    if (m_flowInitialized && SOURCE == m_flowSource) {
        return;
    }
    m_flowInitialized   = true;
    m_flowSource        = SOURCE;
    const auto COMPILED = desktop::CompileFlowMacro(SOURCE);
    m_flowError = COMPILED.ErrorText();
    if (COMPILED.errors.isEmpty()) {
        m_flowValues = COMPILED.values;
        for (auto it = m_flowValues.constBegin(); it != m_flowValues.constEnd(); ++it)
            m_values.insert(it.key(), it.value());
        m_flowEvents = COMPILED.TargetEvents();
    }
    RefreshGameAttributes();
}

void SimulationOptions::SetAttributeGainResult(const SimulationResult &result)
{
    const auto snapshot = result.gainsRequested ? Snapshot() : QJsonObject{};
    if (m_gainSnapshot != snapshot) m_gameGains->Clear(Specialization());
    m_gainSnapshot = snapshot;
    m_gameGains->SetResult(result, Specialization());
    if (result.gainsRequested) m_gameGains->SetInputsCurrent(m_gainMacroMatches);
}

desktop::GainComparisonMode SimulationOptions::GainMode() const
{
    return m_gameGains->Mode();
}

bool SimulationOptions::AutoCalculateGains() const
{
    return m_gameGains->calculate->isChecked();
}

void SimulationOptions::SetGainMacroMatches(bool matches)
{
    if (matches == m_gainMacroMatches) return;
    m_gainMacroMatches = matches;
    if (!m_gainSnapshot.isEmpty()) m_gameGains->SetInputsCurrent(matches && m_gainSnapshot == Snapshot());
}

void SimulationOptions::ClearAttributeGains()
{
    m_gainMacroMatches = true;
    m_gainSnapshot = {};
    m_gameGains->Clear(Specialization());
}

void SimulationOptions::SetInputsEnabled(bool enabled)
{
    if (!enabled) {
        m_attributeEditor->hide();
    }
    m_flowTimeline->SetReadOnly(!enabled);
    m_equipment->SetReadOnly(!enabled);
    m_gameGains->calculate->setEnabled(enabled);
    for (auto *panel : m_inputPanels) {
        panel->setEnabled(enabled);
    }
}

void SimulationOptions::ShowAttributeGains()
{
    m_gameGains->findChild<QTabBar *>("attributeGainMode")->setFocus(Qt::OtherFocusReason);
}

QAction *SimulationOptions::GainsAction() const
{
    return m_gameGains->calculate;
}

bool SimulationOptions::IsItemEnabled(const QString &name) const
{
    const auto &book = desktop::School(Specialization());
    for (const auto &item : book.items) {
        if (desktop::Text(item.name) != name) continue;
        const auto choice = book.actions[item.slot].choice;
        return std::ranges::any_of(m_activeEffects, [&](const auto &gear) {
            return choice == gear || (book.LegendaryChoice(choice) &&
                   std::ranges::contains(runtime::season50::LegendaryWeapons, gear, &runtime::season50::LegendaryTier::name));
        });
    }
    return false;
}

void SimulationOptions::UpdateEquippedItems(const QJsonObject &items)
{
    m_equippedItems = items;
    m_activeEffects.clear();
    const int scroll = m_equipmentEffects->verticalScrollBar()->value();
    m_equipmentEffects->clear();
    const auto spec = Specialization();
    const auto panel = desktop::equipment::CalculatePanel(spec, items);
    // Keep the book's order stable for the engine. Never read effect switches
    // from a profile or retain an old proc after removing its source item.
    for (const auto choice : desktop::School(spec).equipment) {
        const auto key = desktop::Text(choice);
        const auto it = panel.effects.constFind(key);
        if (it == panel.effects.cend()) continue;
        m_activeEffects.emplace_back(choice);
        auto *row = new QListWidgetItem(m_equipmentEffects);
        row->setSizeHint({0, 48});
        row->setData(Qt::UserRole, key);
        row->setData(Qt::AccessibleTextRole, it->name + " " + it->summary);
        auto *content = new QWidget;
        auto *layout = new QHBoxLayout(content);
        layout->setContentsMargins(8, 4, 6, 4);
        layout->setSpacing(9);
        auto *icon = new QLabel;
        icon->setFixedSize(30, 30);
        icon->setPixmap(desktop::EquipmentIconAtlas().Lookup(QString::number(it->icon)).scaled(30, 30, Qt::KeepAspectRatio, Qt::SmoothTransformation));
        layout->addWidget(icon);
        auto *text = new QLabel;
        text->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
        text->setText(QStringLiteral("<b>%1</b><br><span style='font-size:11px;color:#b1b2bd'>%2</span>")
                          .arg(it->name.toHtmlEscaped(), it->summary.toHtmlEscaped()));
        layout->addWidget(text, 1);
        content->setToolTip(it->name + "\n" + it->description);
        m_equipmentEffects->setItemWidget(row, content);
    }
    m_equipmentEffects->verticalScrollBar()->setValue(scroll);
    m_effectsCount->setText(tr("%1 项 · 自动").arg(m_activeEffects.size()));
    m_effectsEmpty->setVisible(m_activeEffects.empty());
    m_equipmentEffects->setVisible(!m_activeEffects.empty());
    if (m_loadout.contains("manual")) {
        m_loadout.insert("score", panel.gearScore);
        for (auto key : desktop::equipment::BaseKeys) {
            m_integers.value(key)->setValue(panel.values.value(key).toInt());
        }
    }
}

void SimulationOptions::ApplyEquipment(const QJsonObject &items, bool active)
{
    auto manual = m_loadout.value("manual").toObject();
    m_loadout = {};
    if (!items.isEmpty()) m_loadout.insert("items", EquipmentPanel::Selection(items));
    if (active && !items.isEmpty()) {
        if (manual.isEmpty()) {
            for (auto key : desktop::equipment::BaseKeys) manual.insert(key, Values().value(key));
        }
        m_loadout.insert("manual", manual);
    } else if (!manual.isEmpty()) {
        for (auto key : desktop::equipment::BaseKeys) m_integers.value(key)->setValue(manual.value(key).toInt());
    }
    // The panel selector only switches numeric inputs. Item effects always follow the worn slots.
    UpdateEquippedItems(items);
    UpdateEquipmentSource();
    RefreshGameAttributes();
}

void SimulationOptions::UpdateEquipmentSource()
{
    const bool active = m_loadout.contains("manual");
    for (auto key : desktop::equipment::BaseKeys) m_integers.value(key)->setReadOnly(active);
    m_gameAttributes->edit->setToolTip(tr("编辑属性、导入或配装"));
    m_attributeNote->setText(active ? tr("基础数值由当前配装计算。可在「加成」中调整额外加成，或在配装窗口切回录入面板。")
                                   : tr("这里编辑等级、基础数值和额外加成，主面板显示折算后的结果。修改即时生效。"));
    m_equipmentSource->setVisible(!m_loadout.isEmpty());
    m_equipmentSource->setText(active ? tr("切回录入面板") : tr("使用当前配装"));
    m_equipmentUsage->setText(active ? tr("配装已同步到模拟。卸下最后一件将恢复录入面板。")
                              : m_loadout.isEmpty() ? tr("选用装备后按实际穿戴重算，原面板会保留。")
                                                    : tr("当前使用录入数值。装备特效仍随穿戴生效。"));
}

void SimulationOptions::ValidateMemberLoadout(const desktop::Config &cfg, const QJsonObject &loadout)
{
    const auto values = AttributePanel(cfg.attributes, cfg.base_major.value_or(cfg.book->default_major));
    QString error;
    if (!ValidateLoadout(NormalizeLoadout(loadout), values, desktop::ClassOf(cfg), error)) {
        throw std::invalid_argument(error.toStdString());
    }
}

bool SimulationOptions::ValidateLoadout(const QJsonObject &state, const QJsonObject &values,
                                        desktop::Specialization spec, QString &error)
{
    if (state.isEmpty()) return true;
    const auto selection = state.value("items").toObject();
    if (selection.isEmpty() || state.size() != (state.contains("manual") ? 3 : 1)) {
        error = tr("配装数据无效。");
        return false;
    }
    QJsonObject items;
    if (!ResolveItems(state, spec, items, error)) return false;
    if (!state.contains("manual")) return true;
    const auto manual = state.value("manual").toObject();
    const auto panel = desktop::equipment::CalculatePanel(spec, items);
    const auto &stats = panel.values;
    if (state.value("score").toInt(-1) != panel.gearScore || manual.size() != stats.size()) {
        error = tr("配装分数或保存的录入面板无效。");
        return false;
    }
    for (auto it = stats.begin(); it != stats.end(); ++it) {
        const int original = manual.value(it.key()).toInt(-1);
        if (original < 0 || original > MaxBaseAttribute || values.value(it.key()) != it.value()) {
            error = tr("配置中的%1与配装不一致。").arg(desktop::FieldName(it.key()));
            return false;
        }
    }
    return true;
}

void SimulationOptions::ShowEquipment()
{
    const auto  spec = Specialization();
    const auto &book = desktop::School(spec);
    auto        info = desktop::Info(spec);
    QJsonArray  skills, recipes;
    const auto catalog = book.Catalog();
    for (auto slot : book.castable) {
        if (!catalog.ItemName(slot).empty()) continue;
        skills.append(QJsonObject{
            { "skillName", desktop::Text(book.skills[slot].name) }
        });
    }
    for (auto name : book.recipes) {
        recipes.append(QJsonObject{
            { "name", desktop::Text(name) }
        });
    }
    const auto groups = desktop::TalentPanel::Profile(spec).value("groups").toArray();
    QJsonArray tiers;
    for (int i = 0; i < groups.size(); ++i) {
        QJsonArray entries;
        for (const auto &v : groups[i].toObject()["choices"].toArray()) {
            auto t     = v.toObject();
            t["level"] = i + 1;
            t["icon"]  = QJsonObject{
                { "FileName", QString::number(t["icon"].toInt()) + ".png" }
            };
            entries.append(t);
        }
        tiers.append(QJsonObject{
            { "kungfuSkills", entries }
        });
    }
    QJsonObject ref{
        { "skill",          QJsonObject{ { "remarks", QJsonArray{ QJsonObject{ { "forceSkills", skills } } } } } },
        { "talent",         QJsonObject{ { "kungfuLevel", tiers } }                                              },
        { "recipe_catalog", recipes                                                                              }
    };
    const auto kind = info.damage == "Physics" ? QStringLiteral("外功") : QStringLiteral("内功");
    m_equipment->SetSeasonSchool(desktop::Text(book.name), desktop::Text(info.faction), desktop::Text(info.major), kind, ref, m_equippedItems);
    m_equipmentDialog->show();
    m_equipmentDialog->raise();
    m_equipmentDialog->activateWindow();
}

void SimulationOptions::CloseAuxiliaryWindows()
{
    for (auto *dialog : findChildren<QDialog *>()) {
        dialog->close();
    }
}

int SimulationOptions::DurationFrames() const
{
    return qRound(m_seconds->value() * JX3DPS::FRAMES_PER_SECOND);
}

void SimulationOptions::SetEncounter(const runtime::season50::Encounter &plan, const QString &source)
{
    runtime::season50::ValidateEncounter(plan);
    m_encounter = plan.targets.empty() && plan.windows.empty() ? QJsonObject{} :
        QJsonDocument::fromJson(QByteArray::fromStdString(JX3DPS::engine::EncodeEncounter(plan))).object();
    if (source != m_flowSource) {
        QTextCursor cursor(m_flowEditor->document());
        cursor.select(QTextCursor::Document);
        cursor.insertText(source);
    }
    RefreshGameAttributes();
}

static runtime::season50::Encounter ReadEncounter(const QJsonObject &object)
{
    if (object.isEmpty()) return {};
    return JX3DPS::engine::DecodeEncounter(QJsonDocument(object).toJson(QJsonDocument::Compact).toStdString());
}

void SimulationOptions::ShowFlow()
{
    m_flowDialog->show();
    m_flowDialog->raise();
}

QWidget *SimulationOptions::TakeComparison(QWidget *parent)
{
    auto *panel = new QFrame(parent);
    panel->setObjectName("attributeComparison");
    auto *row = new QHBoxLayout(panel);
    desktop::card::SetFont(panel);
    row->setContentsMargins(16, 4, 16, 10);
    row->setSpacing(0);
    m_attributePane->setMinimumWidth(196);
    m_gameGains->setMinimumWidth(178);
    m_attributePane->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Expanding);
    m_gameGains->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Expanding);
    row->addWidget(m_attributePane, 52);
    auto *divider = new QWidget;
    divider->setFixedWidth(1);
    divider->setStyleSheet("background:#2a3039;");
    auto *rule = new QVBoxLayout;
    rule->setContentsMargins(0, 50, 0, 0);
    rule->addWidget(divider);
    row->addLayout(rule);
    row->addWidget(m_gameGains, 48);
    m_attributePane->show();
    m_gameGains->show();
    return panel;
}

void SimulationOptions::SetRunMenu(QMenu *menu)
{
    m_runMenu->setMenu(menu);
}

void SimulationOptions::ShowProfiles()
{
    auto *dialog = qobject_cast<QDialog *>(m_profileBar->parentWidget());
    if (!dialog) {
        dialog = new QDialog(this);
        dialog->setWindowTitle(tr("配置方案"));
        auto *layout = new QVBoxLayout(dialog);
        layout->addWidget(m_profileBar);
        m_profileBar->show();
    }
    dialog->show();
    dialog->raise();
}

void SimulationOptions::AttachRunBar(QWidget *bar)
{
    static_cast<QGridLayout *>(layout())->addWidget(bar, 2, 0, 1, 3);
}

namespace {
QString FoodFamily(desktop::Specialization spec)
{
    return desktop::Text(runtime::season50::PermanentFamily(desktop::School(spec)));
}
} // namespace

std::map<std::string, std::string> SimulationOptions::SelectedPermanents(const QJsonObject &v, desktop::Specialization spec) const
{
    std::map<std::string, std::string> selected;
    const auto family = FoodFamily(spec);
    for (const auto *combo : m_permanents) {
        const int index = v[combo->objectName()].toInt();
        if (index > 0 && combo->property("family").toString() == family)
            selected.emplace(combo->objectName().section('/', -1).toStdString(), combo->itemText(index).toStdString());
    }
    return selected;
}

runtime::season50::Config SimulationOptions::Config() const
{
    QString error;
    if (!CheckFlowMacro(error)) {
        throw std::invalid_argument(error.toStdString());
    }
    auto config = ConfigFromValues(Values(), Specialization(), m_talents.value(m_panelSchool).toArray(), m_flowEvents);
    config.encounter = ReadEncounter(m_encounter);
    config.equipment = m_activeEffects;
    if (m_loadout.contains("manual")) config.gear_score = m_loadout.value("score").toInt();
    config.attributes.light_weapon_gap = LightWeaponGap();
    return config;
}

QJsonArray SimulationOptions::MemberTalents() const
{
    return m_talentPanels.at(static_cast<int>(Specialization()))->Selection();
}

// Keep personal bonuses as selections. Config() normally folds them into the
// solo panel, which would make them impossible to remove after a team import.
desktop::Config SimulationOptions::MemberConfig() const
{
    auto      cfg                   = Config();
    const int gap                   = cfg.attributes.light_weapon_gap;
    cfg.attributes                  = BaseAttributes(Values());
    cfg.attributes.light_weapon_gap = gap;
    cfg.permanents                  = SelectedPermanents(Values(), Specialization());
    if (cfg.raid_full) {
        cfg.permanents.merge(runtime::season50::FullRaidPermanents(*cfg.book));
    }
    cfg.permanents.erase("阵法");
    cfg.raid_full = false;
    if (m_mode == Mode::Member && !m_equipmentEdited && m_loadout.isEmpty()) {
        cfg.equipment                   = m_existingEffects;
        cfg.gear_score                  = m_existingScore;
        cfg.attributes.light_weapon_gap = std::min<int>(m_existingGap, cfg.attributes.weapon);
    }
    return cfg;
}

void SimulationOptions::LoadMember(const desktop::Config &cfg, const QJsonObject &loadout, const QJsonArray &ids)
{
    if (m_mode != Mode::Member) {
        throw std::logic_error("需要独立的成员配置面板");
    }
    const auto spec  = desktop::ClassOf(cfg);
    const int  index = static_cast<int>(spec);
    m_specialization->setCurrentIndex(index);
    const auto &a   = cfg.attributes;
    auto        set = [this](const char *name, int value) {
        m_integers.value(name)->setValue(value);
    };
    set("attackBase", a.attack_base);
    set("attackClass", a.attack_by_class);
    set("crit", a.crit);
    set("critPower", a.crit_power);
    set("overcomeBase", a.overcome);
    set("strain", a.strain);
    set("haste", a.haste);
    set("weapon", a.weapon);
    set("delay", cfg.delay);
    set("importedMajor", cfg.base_major.value_or(cfg.book->default_major));
    m_values.insert("surplus", int(a.surplus));
    auto bonus = [this](const char *key, int value, int div = 1024) {
        m_decimals.value(key)->setValue(value * 100. / div);
    };
    bonus("attackBonus", a.attack_percent);
    bonus("overcomeBonus", a.overcome_percent);
    bonus("critBonus", a.crit_basis_points, 10000);
    bonus("critPowerBonus", a.crit_power_percent);
    bonus("hasteBonus", a.haste_percent);
    bonus("damageBonus", a.damage_percent);
    bonus("strainBonus", a.strain_percent);
    bonus("pveBonus", a.pve_percent);
    bonus("ignoreShield", a.ignore_shield);
    const auto prefix = "recipe/" + desktop::Text(cfg.book->code) + "/";
    for (auto *box : m_checks) {
        if (box->objectName().startsWith(prefix)) {
            SetCheckBox(box, false);
        }
    }
    for (auto *box : m_checks) {
        if (box->objectName().startsWith(prefix)) {
            const auto name = box->objectName().mid(prefix.size()).toStdString();
            SetCheckBox(box, std::ranges::find(cfg.recipes, name) != cfg.recipes.end());
        }
    }
    for (auto *box : m_permanents) {
        if (box->property("family").toString() != FoodFamily(spec)) {
            continue;
        }
        const auto key = box->objectName().section('/', -1).toStdString();
        const auto it  = cfg.permanents.find(key);
        const int  n   = it == cfg.permanents.end() ? 0 : box->findText(desktop::Text(it->second));
        if (n < 0) {
            throw std::invalid_argument("未知的成员消耗品：" + key);
        }
        box->setCurrentIndex(n);
    }
    QString     error;
    auto       *panel = m_talentPanels.at(index);
    QStringList names;
    for (auto &n : cfg.talents) {
        names << desktop::Text(n);
    }
    auto selection = ids;
    if (!panel->ValidateSelection(selection, error) || desktop::TalentPanel::Names(spec, selection) != names) {
        selection = panel->SelectionFor(names);
    }
    panel->RestoreSelection(selection);
    m_loadout = NormalizeLoadout(loadout);
    QJsonObject items;
    if (!ValidateLoadout(m_loadout, Values(), spec, error) || !ResolveItems(m_loadout, spec, items, error)) {
        throw std::invalid_argument(error.toStdString());
    }
    m_existingEffects = cfg.equipment;
    m_existingScore   = cfg.gear_score;
    m_existingGap     = cfg.attributes.light_weapon_gap;
    m_equipmentEdited = false;
    UpdateEquippedItems(items);
    UpdateEquipmentSource();
    RefreshGameAttributes();
}

desktop::Config SimulationOptions::ActiveConfig() const
{
    return Config();
}

desktop::Specialization SimulationOptions::Specialization() const
{
    return static_cast<desktop::Specialization>(std::max(0, m_specialization->currentIndex()));
}

runtime::season50::Config SimulationOptions::ConfigFromValues(
    const QJsonObject                    &values,
    desktop::Specialization               spec,
    const QJsonArray                     &talents,
    std::span<const runtime::TargetEvent> events) const
{
    runtime::season50::Config cfg;
    cfg.book                = &desktop::School(spec);
    cfg.precombat = cfg.book->precombat;
    const auto &book        = *cfg.book;
    const auto &v = values;
    auto selected = SelectedPermanents(v, spec);
    cfg.delay = v["delay"].toInt();
    cfg.player_life = v["playerLife"].toDouble(100.) / 100.;
    cfg.target = { v["targetLevel"].toInt(), v["shield"].toInt(), v["targetLife"].toDouble() / 100., v["distance"].toDouble(), qRound(v["vulnerable"].toDouble() * 1024 / 100.) };
    cfg.target_events.assign(events.begin(), events.end());
    if (book.initial_qidian_option) {
        cfg.initial_qidian = v["qidian"].toInt();
    }
    auto &a = cfg.attributes;
    a = BaseAttributes(v);
    cfg.raid_full = v["raidFull"].toBool();
    cfg.base_major = v["importedMajor"].toInt();
    if (cfg.raid_full) {
        cfg.permanents = std::move(selected);
    } else {
        runtime::season50::ApplyPermanents(book, a, v["importedMajor"].toInt(), selected);
    }
    for (const auto &name : desktop::TalentPanel::Names(spec, talents)) {
        cfg.talents.push_back(name.toStdString());
    }
    const auto code = desktop::Text(book.code);
    for (auto name : book.recipes) {
        if (v["recipe/" + code + "/" + desktop::Text(name)].toBool()) {
            cfg.recipes.emplace_back(name);
        }
    }
    return cfg;
}
QString SimulationOptions::SeedError() const
{
    if (m_seedMode->currentData().toString() == "random" || ParseSeed(m_seed->text())) return {};
    return tr("固定种子须为 0 至 18446744073709551615 之间的整数。");
}

void SimulationOptions::FocusSeed()
{
    m_seed->setFocus(Qt::OtherFocusReason);
    m_seed->selectAll();
    QToolTip::showText(m_seed->mapToGlobal(m_seed->rect().bottomLeft()), SeedError(), m_seed);
}

runtime::BatchOptions SimulationOptions::Batch() const
{
    runtime::BatchOptions batch;
    batch.iterations  = m_iterations->value();
    batch.workers     = m_workers->value();
    batch.duration    = static_cast<tick_t>(std::llround(m_seconds->value() * 16.0));
    batch.random_seed = m_seedMode->currentData().toString() == QStringLiteral("random");
    const auto seed = ParseSeed(m_seed->text());
    if (!batch.random_seed && !seed) throw std::invalid_argument(SeedError().toStdString());
    batch.seed = seed.value_or(0);
    batch.damage_capacity   = (static_cast<std::size_t>(batch.duration) * 16) + 64;
    batch.mutation_capacity = (static_cast<std::size_t>(batch.duration) * 40) + 128 + (m_flowEvents.size() * 2);
    if (!m_encounter.isEmpty()) {
        const auto plan = ReadEncounter(m_encounter);
        batch.mutation_capacity += plan.switches.size() * (desktop::School(Specialization()).buffs.size() + 3);
        for (const auto &target : plan.targets) batch.mutation_capacity += target.events.size() * 2;
    }
    return batch;
}

void SimulationOptions::SaveSettings() const
{
    auto      snapshot = Snapshot();
    QSettings settings;
    settings.setValue("simulation/schoolPanels", QJsonDocument(m_panelDrafts).toJson(QJsonDocument::Compact));
    settings.setValue("simulation/season50FlowDraft", m_flowSource);
    if (!m_flowError.isEmpty()) {
        snapshot["flowMacro"] = desktop::FlowMacroFromValues(m_flowValues);
    }
    settings.setValue("simulation/season50", QJsonDocument(snapshot).toJson(QJsonDocument::Compact));
}
QString SimulationOptions::ProfileName() const
{
    if (m_profileName.isEmpty()) return {};
    const auto saved = QJsonDocument::fromJson(QSettings().value("simulation/profiles").toByteArray()).object();
    return saved.value(m_profileName).toObject() == Snapshot() ? m_profileName : QString{};
}

QJsonObject SimulationOptions::Snapshot() const
{
    QJsonObject snapshot{
        { "format",         "jx3dps.desktop.config"                    },
        { "version",        11                                         },
        { "loadout",        m_loadout                                  },
        { "specialization", m_specialization->currentData().toString() },
        { "values",         Values()                                   },
        { "flowMacro",      m_flowSource                               },
        { "talents",        m_talents                                  }
    };
    if (!m_encounter.isEmpty()) snapshot.insert("encounter",m_encounter);
    return snapshot;
}

bool SimulationOptions::ValidateSnapshot(const QJsonObject &snapshot, QString &error) const
{
    error.clear();
    const int index = m_specialization->findData(snapshot.value("specialization").toString());
    if (snapshot["version"] != 11 || snapshot["format"] != "jx3dps.desktop.config" || index < 0 ||
        !snapshot["values"].isObject() || !snapshot["loadout"].isObject())
    {
        error = QStringLiteral("配置版本或心法无效");
        return false;
    }
    const auto VALUES = snapshot.value("values").toObject();
    if (!ValidateLoadout(snapshot["loadout"].toObject(), VALUES, static_cast<desktop::Specialization>(index), error)) return false;
    if (!snapshot.value("flowMacro").isString()) {
        error = QStringLiteral("流程宏必须是文本。");
        return false;
    }
    const auto FLOW = desktop::CompileFlowMacro(snapshot.value("flowMacro").toString());
    if (!FLOW.errors.isEmpty()) {
        error = FLOW.ErrorText();
        return false;
    }
    for (const auto &field : desktop::FlowFields) {
        if (field.combat_only) continue;
        const auto KEY = QString::fromLatin1(field.key);
        if (!desktop::ValidFlowValue(field, VALUES.value(KEY)) || VALUES.value(KEY) != FLOW.values.value(KEY)) {
            error = QStringLiteral("流程宏与配置值不一致：%1").arg(desktop::FieldName(KEY));
            return false;
        }
    }
    const auto TALENTS = snapshot.value("talents").toObject();
    for (int i = 0; i < m_specialization->count(); ++i) {
        const auto t = TALENTS.value(m_specialization->itemData(i).toString());
        if (!t.isArray() || !m_talentPanels[i]->ValidateSelection(t.toArray(), error)) {
            if (error.isEmpty()) {
                error = QStringLiteral("奇穴配置无效");
            }
            return false;
        }
    }
    if (VALUES.keys() != Values().keys()) {
        error = QStringLiteral("配置缺少字段或包含未知字段。");
        return false;
    }
    const auto INVALID = [&](const QString &key) {
        error = QStringLiteral("配置值无效：%1").arg(desktop::FieldName(key));
        return false;
    };
    const auto surplus = VALUES.value("surplus").toInt(-1);
    if (surplus < 0 || surplus > 1000000) return INVALID(QStringLiteral("surplus"));
    for (const auto *input : std::as_const(m_integers)) {
        const auto v = VALUES.value(input->objectName());
        const auto N = v.toDouble();
        if (!v.isDouble() || !std::isfinite(N) || N < input->minimum() || N > input->maximum() || std::floor(N) != N) {
            return INVALID(input->objectName());
        }
    }
    for (const auto *input : std::as_const(m_decimals)) {
        const auto v     = VALUES.value(input->objectName());
        const auto N     = v.toDouble();
        const auto SCALE = std::pow(10.0, input->decimals());
        if (!v.isDouble() || !std::isfinite(N) || N < input->minimum() || N > input->maximum() ||
            std::abs((N * SCALE) - std::round(N * SCALE)) > 0.0001)
        {
            return INVALID(input->objectName());
        }
    }
    for (const auto *input : std::as_const(m_checks)) {
        if (!VALUES.value(input->objectName()).isBool()) {
            return INVALID(input->objectName());
        }
    }
    for (const auto *input : m_permanents) {
        const auto value = VALUES.value(input->objectName());
        if (!value.isDouble() || value.toDouble() != value.toInt() || value.toInt() < 0 || value.toInt() >= input->count())
        {
            return INVALID(input->objectName());
        }
    }
    const auto SEED_MODE = VALUES.value("seedMode");
    if (!SEED_MODE.isString() || (SEED_MODE.toString() != QStringLiteral("fixed") && SEED_MODE.toString() != QStringLiteral("random"))) {
        return INVALID(QStringLiteral("seedMode"));
    }
    const auto SEED  = VALUES.value("seed");
    const bool RANDOM_SEED = SEED_MODE.toString() == QStringLiteral("random");
    if (!SEED.isString()) {
        return INVALID(QStringLiteral("seed"));
    }
    const auto SEED_TEXT = SEED.toString();
    if ((!RANDOM_SEED || !SEED_TEXT.isEmpty()) && !ParseSeed(SEED_TEXT)) return INVALID(QStringLiteral("seed"));
    try {
        if (snapshot.contains("encounter") && !snapshot.value("encounter").isObject())
            throw std::invalid_argument("时间轴格式无效");
        ReadEncounter(snapshot.value("encounter").toObject());
        // Validate coupled rules (recipes, haste, etc.) before changing any control.
        for (int i = 0; i < m_specialization->count(); ++i) {
            auto spec = static_cast<desktop::Specialization>(i);
            runtime::season50::Prepare(
                ConfigFromValues(VALUES, spec, TALENTS[m_specialization->itemData(i).toString()].toArray(), FLOW.TargetEvents()));
        }
    } catch (const std::exception &exception) {
        error = desktop::Diagnostic(QString::fromUtf8(exception.what()));
        return false;
    }
    return true;
}

QJsonObject SimulationOptions::NormalizeSnapshot(const QJsonObject &snapshot) const
{
    // A pre-compression configuration has incompatible combat stats and option IDs.
    // Carry only portable run settings and dated target movements into a fresh 50-level profile.
    const int version = snapshot["version"].toInt();
    const auto talentNames = [](const auto &names) {
        QStringList out;
        for (auto name : names) out.append(desktop::Text(name));
        return out;
    };
    if (version >= 5 && version <= 11 && snapshot["format"] == "jx3dps.desktop.config") {
        auto values = snapshot.value("values").toObject();
        auto talents = snapshot.value("talents").toObject();
        bool migrated = false;
        if (!values.contains("surplus")) {
            values.insert("surplus", 0);
            migrated = true;
        }
        // Older workspaces have no entries at all for a school added after they were saved.
        if (snapshot.value("talents").isObject()) {
            for (int i = 0; i < m_specialization->count(); ++i) {
                const auto code = m_specialization->itemData(i).toString();
                if (talents.contains(code) || snapshot["specialization"] == code) continue;
                const auto recipes = "recipe/" + code + "/", gear = "equipment/" + code + "/";
                if (std::ranges::any_of(values.keys(), [&](const QString &key) {
                    return key.startsWith(recipes) || key.startsWith(gear);
                })) continue;
                const auto &book = desktop::School(static_cast<desktop::Specialization>(i));
                talents.insert(code, m_talentPanels[i]->DefaultSelection());
                for (auto name : book.recipes)
                    values.insert(recipes + desktop::Text(name), std::ranges::contains(book.default_recipes, name));
                migrated = true;
            }
        }
        if (!values.contains("playerLife")) {
            values.insert("playerLife", 100.);
            migrated = true;
        }
        if (!values.contains("seedMode")) {
            values.insert("seedMode", QStringLiteral("fixed"));
            migrated = true;
        }
        if (version < 9 && values.contains("seed") && !values.value("seed").isString()) {
            values["seed"] = QString::number(values.value("seed").toVariant().toULongLong());
            migrated = true;
        }
        if (version == 8) {
            const auto add_unselected = [&](const QString &key) {
                if (!values.contains(key)) {
                    values.insert(key, false);
                    migrated = true;
                }
            };
            for (const auto &book : runtime::season50::Books()) {
                for (auto recipe : book.saved.added_recipes_v8)
                    add_unselected("recipe/" + desktop::Text(book.code) + "/" + desktop::Text(recipe));
            }
            add_unselected("raidFull");
        }
        for (const auto &book : runtime::season50::Books()) {
            const auto prefix = "recipe/" + desktop::Text(book.code) + "/";
            for (auto [oldName, newName] : book.recipe_aliases) {
                const auto from = prefix + desktop::Text(oldName), to = prefix + desktop::Text(newName);
                if (!values.contains(from)) continue;
                auto previous = values.take(from);
                if (!values.contains(to)) values.insert(to, previous);
                migrated = true;
            }
        }
        if (migrated || version == 8) {
            auto next = snapshot;
            next["values"] = values;
            if (snapshot.value("talents").isObject()) next["talents"] = talents;
            if (version == 8) next["version"] = 9;
            return NormalizeSnapshot(next);
        }
    }
    if ((version == 9 || version == 10) && snapshot["format"] == "jx3dps.desktop.config") {
        auto upgraded = snapshot;
        auto values = snapshot["values"].toObject();
        auto state = version == 10 ? snapshot["loadout"].toObject() : QJsonObject{};
        // Legacy enchants can only survive on a corresponding worn item.
        auto items = state.value("items").toObject();
        const auto prefix = "equipment/" + snapshot["specialization"].toString() + "/";
        for (const auto &slot : items.keys()) {
            for (const auto &name : desktop::equipment::Enchants(slot)) {
                if (!values.value(prefix + name).toBool()) continue;
                auto selection = items.value(slot).toObject();
                selection.insert("attached_enchant", name);
                items.insert(slot, selection);
                break;
            }
        }
        if (!items.isEmpty()) state.insert("items", items);
        for (const auto &key : values.keys()) {
            if (key.startsWith("equipment/")) values.remove(key);
        }
        upgraded["values"] = values;
        upgraded["version"] = 11;
        upgraded["loadout"] = NormalizeLoadout(state);
        return upgraded;
    }
    if (version == 7 && snapshot["format"] == "jx3dps.desktop.config" && snapshot["values"].isObject()) {
        auto upgraded = snapshot;
        auto values = snapshot["values"].toObject();
        auto selections = snapshot["talents"].toObject();
        for (int i = 0; i < m_specialization->count(); ++i) {
            const auto spec = static_cast<desktop::Specialization>(i);
            const auto &book = desktop::School(spec);
            const auto code = desktop::Text(book.code);
            const auto prior = selections.value(code).toArray();
            QString error;
            if (!m_talentPanels[i]->ValidateSelection(prior, error)) continue;
            const auto current = m_talentPanels[i]->DefaultSelection();
            const auto priorNames = desktop::TalentPanel::Names(spec, prior);
            const auto expected = book.saved.talents_v7.empty() ? desktop::TalentPanel::Names(spec, current) : talentNames(book.saved.talents_v7);
            const bool factoryTalents = std::ranges::is_permutation(priorNames, expected);
            const auto prefix = "recipe/" + code + "/";
            bool factoryRecipes = true;
            for (auto recipe : book.recipes) {
                const auto key = prefix + desktop::Text(recipe);
                if (!values.contains(key)) continue;
                const bool added = book.saved.all_recipes_added_v7 || std::ranges::contains(book.saved.added_recipes_v7, recipe);
                const bool removed = std::ranges::contains(book.saved.removed_recipes_v7, recipe);
                const bool previouslySelected = removed || (!added && std::ranges::contains(book.default_recipes, recipe));
                if (!values[key].isBool() || values[key].toBool() != previouslySelected) factoryRecipes = false;
            }
            if (factoryTalents) selections[code] = current;
            for (auto recipe : book.recipes) {
                const auto key = prefix + desktop::Text(recipe);
                if (factoryRecipes && factoryTalents) values[key] = std::ranges::contains(book.default_recipes, recipe);
                else if (!values.contains(key)) values[key] = false;
            }
        }
        upgraded["talents"] = selections;
        upgraded["values"] = values;
        upgraded["version"] = 8;
        return NormalizeSnapshot(upgraded);
    }
    if (version == 6 && snapshot["format"] == "jx3dps.desktop.config" && snapshot["values"].isObject() && snapshot["talents"].isObject()) {
        // Upgrade factory loadouts; custom talent choices and explicitly selected recipes are preserved.
        auto upgraded=snapshot;
        auto values=snapshot["values"].toObject(), selections=snapshot["talents"].toObject();
        for(int i=0;i<m_specialization->count();++i){
            const auto spec=static_cast<desktop::Specialization>(i);
            const auto &book=desktop::School(spec);
            const auto code=desktop::Text(book.code);
            const auto prior=selections[code].toArray();
            QString error;
            if(!m_talentPanels[i]->ValidateSelection(prior,error)) continue;
            const auto names=desktop::TalentPanel::Names(spec,prior);
            const bool factory=std::ranges::is_permutation(names,talentNames(book.saved.talents_v6));
            const auto prefix="recipe/"+code+"/";
            bool factoryRecipes=true;
            for(auto recipe:book.recipes){
                auto key=prefix+desktop::Text(recipe);
                bool recommended=std::ranges::find(book.default_recipes,recipe)!=book.default_recipes.end();
                if(values.contains(key) && (!values[key].isBool() || values[key].toBool()!=recommended))factoryRecipes=false;
            }
            if(factory) selections[code]=m_talentPanels[i]->DefaultSelection();
            for(auto recipe:book.recipes){
                auto key=prefix+desktop::Text(recipe);
                if(!values.contains(key))
                    values[key]=factory && factoryRecipes && std::ranges::find(book.default_recipes,recipe)!=book.default_recipes.end();
            }
        }
        upgraded["values"]=values;
        upgraded["talents"]=selections;
        upgraded["version"]=8;
        return NormalizeSnapshot(upgraded);
    }
    if (version == 5 && snapshot["format"] == "jx3dps.desktop.config" && snapshot["values"].isObject()) {
        auto upgraded = snapshot;
        upgraded["version"] = 6;
        return NormalizeSnapshot(upgraded);
    }
    if (snapshot["format"] != "jx3dps.desktop.config" || version < 1 || version > 4) {
        return snapshot;
    }
    const auto id = snapshot["specialization"];
    if (!id.isUndefined() && id != 0 && id != 1) {
        return snapshot;
    }
    auto index = id.toInt(0);
    if (index != 0 && index != 1) {
        return snapshot;
    }
    auto migrated = Snapshot();
    migrated["loadout"] = QJsonObject{};
    auto values   = migrated["values"].toObject();
    for (auto *input : std::as_const(m_integers)) {
        if (input->property("defaultValue").isValid()) {
            values[input->objectName()] = input->property("defaultValue").toInt();
        }
    }
    for (auto *input : std::as_const(m_decimals)) {
        if (input->property("defaultValue").isValid()) {
            values[input->objectName()] = input->property("defaultValue").toDouble();
        }
    }
    for (auto *input : std::as_const(m_checks)) {
        if (values.contains(input->objectName())) {
            values[input->objectName()] = input->property("defaultChecked").toBool();
        }
    }
    for (auto *combo : m_permanents) {
        values[combo->objectName()] = 0;
    }
    if (!snapshot["values"].isObject()) {
        return snapshot;
    }
    auto old = snapshot["values"].toObject();
    const auto defaults = SchoolPanel(desktop::School(static_cast<desktop::Specialization>(index)));
    for (auto it = defaults.begin(); it != defaults.end(); ++it) values[it.key()] = it.value();
    for (const auto key : { "seed", "iterations", "workers", "seconds", "delay" }) {
        if (old.contains(key)) {
            values[key] = old[key];
        }
    }
    auto flow = desktop::FlowDefaults();
    for (auto &field : desktop::FlowFields) {
        if (field.combat_only) continue;
        values[field.key] = flow[field.key];
    }
    QString macro = desktop::FlowMacroFromValues(flow);
    for (const auto &line : snapshot["flowMacro"].toString().split('\n')) {
        if (QRegularExpression(QStringLiteral("^\\s*[0-9]+:[0-9]+")).match(line).hasMatch()) {
            macro += '\n' + line;
        }
    }
    auto       ts = migrated["talents"].toObject();
    for (int i = 0; i < m_specialization->count(); ++i)
        ts[m_specialization->itemData(i).toString()] = m_talentPanels[i]->DefaultSelection();
    migrated["talents"]        = ts;
    migrated["values"]         = values;
    migrated["flowMacro"]      = macro;
    migrated["specialization"] = index ? "mw" : "tx";
    return migrated;
}
bool SimulationOptions::RestoreSnapshot(const QJsonObject &original, QString &error)
{
    const auto snapshot = NormalizeSnapshot(original);
    if (!ValidateSnapshot(snapshot, error)) {
        return false;
    }
    const auto VALUES  = snapshot.value("values").toObject();
    const auto TALENTS = snapshot.value("talents").toObject();
    m_specialization->setCurrentIndex(m_specialization->findData(snapshot.value("specialization").toString()));
    m_loadout = snapshot.value("loadout").toObject();
    QJsonObject items;
    ResolveItems(m_loadout, Specialization(), items, error);
    UpdateEquippedItems(items);
    UpdateEquipmentSource();
    if (m_equipmentDialog->isVisible()) ShowEquipment();
    m_values.insert(QStringLiteral("surplus"), VALUES.value("surplus"));
    for (int index = 0; index < m_specialization->count(); ++index) {
        m_talentPanels[index]->RestoreSelection(TALENTS.value(m_specialization->itemData(index).toString()).toArray());
    }
    for (auto *input : std::as_const(m_integers)) {
        input->setValue(VALUES.value(input->objectName()).toInt());
    }
    for (auto *input : std::as_const(m_decimals)) {
        input->setValue(VALUES.value(input->objectName()).toDouble());
    }
    for (auto *input : std::as_const(m_checks)) {
        SetCheckBox(input, VALUES.value(input->objectName()).toBool());
    }
    m_seedMode->setCurrentIndex(m_seedMode->findData(VALUES.value("seedMode").toString()));
    m_seed->setText(VALUES.value("seed").toString());
    for (auto *input : m_permanents) {
        input->setCurrentIndex(VALUES.value(input->objectName()).toInt());
    }
    m_encounter = snapshot.value("encounter").toObject();
    m_flowEditor->setPlainText(snapshot.value("flowMacro").toString());
    // During initial settings restoration the editor signal isn't connected yet.
    UpdateFlowMacro();
    RefreshGameAttributes();
    return true;
}

bool SimulationOptions::ExportConfiguration(const QString &path, QString &error) const
{
    const auto snapshot = Snapshot();
    if (!ValidateSnapshot(snapshot, error)) {
        return false;
    }
    const auto BYTES = QJsonDocument(snapshot).toJson();
    QSaveFile  file(path);
    if (!file.open(QIODevice::WriteOnly) || file.write(BYTES) != BYTES.size() || !file.commit()) {
        error = file.errorString();
        return false;
    }
    return true;
}

bool SimulationOptions::ImportConfiguration(const QString &path, QString &error)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        error = file.errorString();
        return false;
    }
    if (file.size() > 1024 * 1024) {
        error = QStringLiteral("配置文件超过 1 MiB。");
        return false;
    }
    const auto BYTES = file.readAll();
    if (file.error() != QFileDevice::NoError) {
        error = file.errorString();
        return false;
    }
    QJsonParseError parse;
    const auto      document = QJsonDocument::fromJson(BYTES, &parse);
    if (parse.error != QJsonParseError::NoError || !document.isObject()) {
        error = QStringLiteral("配置文件格式错误，请检查文件内容（位置 %1）。").arg(parse.offset);
        return false;
    }
    return RestoreSnapshot(document.object(), error);
}

bool SimulationOptions::ImportAttributes(const QJsonObject &attributes, QString &error)
{
    auto                              snapshot  = Snapshot();
    auto                              values    = snapshot.value("values").toObject();
    // Imported totals already include equipment. Keep the user's item list available for switching back.
    auto loadout = m_loadout;
    loadout.remove("manual");
    loadout.remove("score");
    snapshot["loadout"] = loadout;
    const auto                        info      = desktop::Info(Specialization());
    const auto                        PREFIX    = desktop::Text(info.damage);
    const auto CRITICAL = desktop::School(Specialization()).raid.family == "天罗诡道" && attributes.contains("PhysicsCriticalStrike")
                              ? QStringLiteral("Physics") : PREFIX;
    const auto                        MAJOR_KEY =
        info.major == "身法"   ? "Agility"
        : info.major == "力道" ? "Strength"
        : info.major == "元气" ? "Spunk"
                               : "Spirit";
    const std::pair<QString, QString> FIELDS[] = {
        { PREFIX + "AttackPowerBase",     "attackBase"    },
        { CRITICAL + "CriticalStrike",    "crit"          },
        { CRITICAL + "CriticalDamagePower", "critPower"   },
        { PREFIX + "Overcome",            "overcomeBase"  },
        { "Strain",                       "strain"        },
        { "Haste",                        "haste"         },
        { MAJOR_KEY,                      "importedMajor" },

        { "MeleeWeaponDamage",            "weapon"        }
    };
    const auto READ = [&](const QString &key, int &number) {
        const auto value = attributes.value(key);
        if (!value.isDouble() || !std::isfinite(value.toDouble()) || value.toDouble() < 0 ||
            value.toDouble() > 1000000 || std::floor(value.toDouble()) != value.toDouble())
        {
            error = QStringLiteral("魔盒属性缺少有效的整数项目：%1").arg(key);
            return false;
        }
        number = value.toInt();
        return true;
    };
    for (const auto &[SOURCE, DESTINATION] : FIELDS) {
        int value = 0;
        if (!READ(SOURCE, value)) {
            return false;
        }
        values.insert(DESTINATION, value);
    }
    int surplus = 0;
    if (attributes.contains("SurplusValue") && !READ(QStringLiteral("SurplusValue"), surplus)) return false;
    values.insert("surplus", surplus);
    int random_weapon = 0;
    if (!READ(QStringLiteral("MeleeWeaponDamageRand"), random_weapon)) {
        return false;
    }
    values.insert("weapon", values.value("weapon").toInt() + (random_weapon / 2));
    const auto MAJOR = static_cast<value_t>(values.value("importedMajor").toInt());
    values.insert("attackClass", static_cast<int>(MAJOR * info.attack_from_major / 1024));

    for (const char *key :
         { "attackBonus", "overcomeBonus", "critBonus", "critPowerBonus", "hasteBonus", "damageBonus", "strainBonus", "ignoreShield" })
    {
        values.insert(key, 0);
    }
    values.insert("pveBonus", 0);
    for (const auto *input : m_permanents) {
        values.insert(input->objectName(), 0);
    }
    snapshot.insert("values", values);
    return RestoreSnapshot(snapshot, error);
}

void SimulationOptions::SetupProfiles(QVBoxLayout *layout)
{
    auto *group    = layout->parentWidget();
    auto *rows     = layout;
    auto *profiles = new desktop::TextComboBox(group);
    profiles->setObjectName(QStringLiteral("configurationProfile"));
    profiles->setEditable(true);
    // Long profile names must not widen the shared grid or clip the run button.
    profiles->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
    profiles->setMinimumWidth(110);
    profiles->setInsertPolicy(QComboBox::NoInsert);
    profiles->setAccessibleName(QStringLiteral("方案名称"));
    profiles->setToolTip(tr("输入新名称后保存，或选择已有方案并点击加载。方案不包含循环宏。"));
    profiles->lineEdit()->setMaxLength(100);
    const auto SAVED = QJsonDocument::fromJson(QSettings().value(QStringLiteral("simulation/profiles")).toByteArray()).object();
    for (auto it = SAVED.begin(); it != SAVED.end(); ++it) profiles->addItem(it.key(), it.value().toObject());
    profiles->setCurrentIndex(-1);
    profiles->setPlaceholderText(QStringLiteral("输入方案名称或选择已有方案"));
    profiles->lineEdit()->setPlaceholderText(QStringLiteral("输入或选择方案"));
    auto placeholder_palette = profiles->lineEdit()->palette();
    placeholder_palette.setColor(QPalette::PlaceholderText, QColor(QStringLiteral("#94a5b0")));
    profiles->lineEdit()->setPalette(placeholder_palette);
    auto *buttons = new QHBoxLayout;
    auto *caption = new QLabel(tr("配置方案"));
    caption->setObjectName("profileCaption");
    caption->setProperty("cardTitle", true);
    caption->setBuddy(profiles);
    buttons->addWidget(caption);
    buttons->addSpacing(4);
    buttons->addWidget(profiles, 1);
    const auto BUTTON = [&](const QString &label, const char *name, auto callback) {
        auto *item = new QPushButton(label, group);
        item->setObjectName(QString::fromLatin1(name));
        buttons->addWidget(item);
        connect(item, &QPushButton::clicked, this, callback);
        return item;
    };
    const auto READ = [] {
        return QJsonDocument::fromJson(QSettings().value(QStringLiteral("simulation/profiles")).toByteArray()).object();
    };
    const auto WRITE = [this](const QJsonObject &data) {
        QSettings settings;
        settings.setValue("simulation/profiles", QJsonDocument(data).toJson(QJsonDocument::Compact));
        settings.sync();
        if (settings.status() == QSettings::NoError) return true;
        QMessageBox::warning(this, tr("配置方案"), tr("写入方案失败，请检查配置目录的写入权限。"));
        return false;
    };
    const auto report = [this](const QString &error) {
        QMessageBox::warning(this, QStringLiteral("配置"), error);
    };
    auto *save = BUTTON(QStringLiteral("保存"), "saveProfile", [=, this] {
        const auto NAME = profiles->currentText().trimmed();
        if (NAME.isEmpty()) {
            report(QStringLiteral("请先输入方案名称。"));
            return;
        }
        QString    error;
        const auto snapshot = Snapshot();
        if (!ValidateSnapshot(snapshot, error)) {
            report(error);
            return;
        }
        auto data = READ();
        const int index = profiles->findText(NAME);
        const auto previous = data.value(NAME).toObject();
        // Choosing a name in the list does not load its configuration. Protect the other plan
        // and any newer version saved from another workbench window.
        if (data.contains(NAME) && previous != snapshot &&
            (NAME != m_profileName || previous["specialization"] != snapshot["specialization"] ||
             previous != profiles->itemData(index).toJsonObject())) {
            if (QMessageBox::question(this, tr("覆盖方案"),
                    tr("用当前配置覆盖已有方案“%1”？如需保留两份，请取消后输入新名称。").arg(NAME),
                    QMessageBox::Yes | QMessageBox::Cancel, QMessageBox::Cancel) != QMessageBox::Yes) return;
        }
        data.insert(NAME, snapshot);
        if (!WRITE(data)) return;
        m_profileName = NAME;
        if (index < 0) profiles->addItem(NAME, snapshot);
        else profiles->setItemData(index, snapshot);
        profiles->setCurrentIndex(profiles->findText(NAME));
        profiles->setEditText(NAME);
        emit ProfileNotice(tr("已保存方案“%1”").arg(NAME));
    });
    auto *load = BUTTON(QStringLiteral("加载"), "loadProfile", [=, this] {
        const auto NAME = profiles->currentText().trimmed();
        QString    error;
        const auto DATA = READ();
        if (!DATA.contains(NAME)) {
            report(QStringLiteral("请先选择已保存的方案。"));
            return;
        }
        if (!RestoreSnapshot(DATA.value(NAME).toObject(), error)) {
            report(error);
        } else {
            m_profileName = NAME;
            const int index = profiles->findText(NAME);
            profiles->setItemData(index, DATA.value(NAME).toObject());
            profiles->setCurrentIndex(index);
            profiles->setEditText(NAME);
            emit ProfileNotice(tr("已加载方案“%1”").arg(NAME));
        }
    });
    auto *more = new QToolButton(group);
    more->setText(QStringLiteral("管理"));
    more->setPopupMode(QToolButton::InstantPopup);
    auto *menu = new QMenu(more);
    menu->setObjectName(QStringLiteral("configurationMenu"));
    more->setMenu(menu);
    buttons->addWidget(more);
    rows->addLayout(buttons);
    const auto MENU_ACTION = [&](const QString &label, const char *name, auto callback) {
        auto *item = menu->addAction(label);
        item->setObjectName(QString::fromLatin1(name));
        connect(item, &QAction::triggered, this, callback);
        return item;
    };
    auto *remove = MENU_ACTION(QStringLiteral("删除方案"), "deleteProfile", [=, this] {
        const auto NAME = profiles->currentText().trimmed();
        auto       data = READ();
        if (!data.contains(NAME)) {
            return;
        }
        if (QMessageBox::question(this, QStringLiteral("删除方案"), QStringLiteral("确定删除“%1”？").arg(NAME)) != QMessageBox::Yes)
        {
            return;
        }
        data.remove(NAME);
        if (!WRITE(data)) return;
        if (m_profileName == NAME) m_profileName.clear();
        profiles->removeItem(profiles->findText(NAME));
        profiles->setCurrentIndex(-1);
        profiles->clearEditText();
        emit ProfileNotice(tr("已删除方案“%1”，当前配置保留").arg(NAME));
    });
    const auto refresh = [=, this] {
        const auto name = profiles->currentText().trimmed();
        const int index = profiles->findText(name);
        const bool exists = index >= 0;
        const bool active = exists && name == m_profileName;
        const auto saved = profiles->itemData(index).toJsonObject();
        const bool same = exists && saved == Snapshot();
        const bool overwrite = exists && (!active || saved["specialization"] != m_panelSchool);
        caption->setText(name.isEmpty() ? tr("配置方案") : !exists ? tr("新方案") :
                         !active ? tr("待加载") : same ? tr("已保存") : tr("已修改"));
        save->setText(overwrite && !same ? tr("覆盖") : tr("保存"));
        save->setEnabled(!name.isEmpty() && !same);
        save->setToolTip(name.isEmpty() ? tr("请先输入方案名称") : same ? tr("当前配置与该方案一致") :
                         overwrite ? tr("用当前配置覆盖所选方案，操作前会确认") : tr("保存当前配置，不包含循环宏"));
        load->setEnabled(exists);
        load->setToolTip(exists ? tr("载入“%1”的配置，不会替换循环宏").arg(name) : tr("请先选择已保存的方案"));
        remove->setEnabled(exists);
        caption->setToolTip(exists && !active ? tr("仅选中了方案名称，点击加载才会应用。") : save->toolTip());
    };
    connect(profiles, &QComboBox::editTextChanged, this, refresh);
    connect(this, &SimulationOptions::InputsChanged, this, refresh);
    connect(this, &SimulationOptions::ProfileNotice, this, refresh);
    refresh();
    MENU_ACTION(QStringLiteral("导入配置"), "importConfiguration", [=, this] {
        const auto PATH = QFileDialog::getOpenFileName(this, QStringLiteral("导入配置"), {}, QStringLiteral("配置文件 (*.json)"));
        if (PATH.isEmpty()) {
            return;
        }
        QString error;
        if (!ImportConfiguration(PATH, error)) {
            report(error);
        } else {
            m_profileName.clear();
            profiles->setCurrentIndex(-1);
            profiles->clearEditText();
            emit ProfileNotice(tr("已导入配置"));
        }
    });
    MENU_ACTION(QStringLiteral("导出配置"), "exportConfiguration", [=, this] {
        const auto PATH =
            QFileDialog::getSaveFileName(this, QStringLiteral("导出配置"), QStringLiteral("心法配置.json"), QStringLiteral("配置文件 (*.json)"));
        if (PATH.isEmpty()) {
            return;
        }
        QString error;
        if (!ExportConfiguration(PATH, error)) report(error);
        else emit ProfileNotice(tr("已导出配置"));
    });
    menu->addSeparator();
}
