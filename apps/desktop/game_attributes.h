#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <functional>
#include <optional>
#include <utility>

#include <QAction>
#include <QEnterEvent>
#include <QFrame>
#include <QLabel>
#include <QPainter>
#include <QPushButton>
#include <QSettings>
#include <QTableWidget>
#include <QToolButton>
#include <QVBoxLayout>

#include "controls/theme/segmented_tabs.h"
#include "controls/theme/workbench_card.h"

#include "runtime_catalog.h"
#include "simulation_result.h"

namespace desktop {
struct GameAttributeRow
{
    const char *key;
    const char *label;
    const char *gain;
};

// Confirmed game-client screenshot in JX3BOX post 65071; runtime-only rows follow it.
inline constexpr std::array<GameAttributeRow, 9> GameAttributeRows{
    { { "major", "主属性", "" },
     { "attack", "攻击力", "基础攻击" },
     { "hit", "命中", "" },
     { "critical", "会心", "会心等级" },
     { "criticalPower", "会心效果", "会效等级" },
     { "haste", "加速", "加速等级" },
     { "overcome", "破防", "破防等级" },
     { "strain", "无双", "无双等级" },
     { "weapon", "武器伤害", "武器伤害" } }
};

template <class T>
using AttributeRows = std::array<T, GameAttributeRows.size()>;

inline QString GameAttributeName(int row, Specialization specialization)
{
    return (row != 0) ? QString::fromUtf8(GameAttributeRows.at(row).label) : Text(Info(specialization).major);
}

inline const AttributeGain *GameAttributeGain(const SimulationResult &result, int row)
{
    const auto NAME = QString::fromUtf8(GameAttributeRows.at(row).gain);
    if (NAME.isEmpty()) {
        return nullptr;
    }
    for (const auto &gain : result.gains) {
        if (gain.attribute == NAME) {
            return &gain;
        }
    }
    return nullptr;
}

inline QString MissingGainText(int row, const SimulationResult &result)
{
    return row == 0   ? QStringLiteral("暂未支持")
           : row == 2 ? QStringLiteral("固定命中")
           : result.gainsRequested && !result.Complete()
               ? QStringLiteral("未完成")
               : QStringLiteral("未计算");
}

inline void FillGameGainTable(QTableWidget *table, const SimulationResult &result, Specialization specialization, bool detailed)
{
    table->setToolTip(GainComparisonDescription(result.gainMode));
    table->setRowCount(GameAttributeRows.size());
    for (int row = 0; std::cmp_less(row, GameAttributeRows.size()); ++row) {
        const auto *gain = GameAttributeGain(result, row);
        QStringList values{ GameAttributeName(row, specialization) };
        if ((gain != nullptr) && gain->increment > 0 && result.FightSeconds() > 0) {
            const double DPS       = gain->stats.mean_damage / result.FightSeconds();
            const double DELTA     = DPS - result.MeanDps();
            const auto   PER_POINT = QString::number(DELTA / gain->increment, 'f', detailed ? 4 : 2);
            const auto   percent =
                result.MeanDps() > 0 ? QString::number(DELTA * 100 / result.MeanDps(), 'f', 2) + '%' : QStringLiteral("--");
            if (detailed) {
                values << QString::number(gain->increment) << QString::number(gain->stats.count)
                       << QString::number(DPS, 'f', 1) << QString::number(DELTA, 'f', 1);
            }
            values << PER_POINT << percent;
        } else {
            while (values.size() < (detailed ? 6 : 2)) {
                values << QStringLiteral("--");
            }
            values << MissingGainText(row, result);
        }
        for (int column = 0; column < values.size(); ++column) {
            auto *item = new QTableWidgetItem(values[column]);
            item->setData(Qt::UserRole, QString::fromLatin1(GameAttributeRows[row].key));
            item->setToolTip((gain != nullptr) ? QStringLiteral("%1：增加 %2 点%3的模拟收益；不是增加 1% 面板数值。")
                                                     .arg(GainComparisonName(result.gainMode))
                                                     .arg(gain->increment)
                                                     .arg(gain->attribute)
                                               : MissingGainText(row, result));
            if (column != 0) {
                item->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);
            }
            table->setItem(row, column, item);
        }
    }
}

inline constexpr int AttributeRowHeight     = 19;
inline constexpr int AttributeHeaderHeight  = 28;
inline constexpr int AttributeHeaderSpacing = 4;

class AttributeComparisonRow final : public QWidget
{
public:
    std::function<void(int)> hovered;

    explicit AttributeComparisonRow(int index, QWidget *parent = nullptr) : QWidget(parent), index_(index)
    {
        setMinimumHeight(AttributeRowHeight);
    }

    void SetHighlighted(bool highlighted)
    {
        if (highlighted_ == highlighted) {
            return;
        }
        highlighted_ = highlighted;
        setProperty("comparisonHighlighted", highlighted);
        update();
    }

    void SetImpact(double relative)
    {
        impact_ = relative;
        update();
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter painter(this);
        painter.fillRect(0, 0, width(), 1, QColor(255, 255, 255, 11));
        if (highlighted_) {
            auto tint = theme::AccentColor(this);
            tint.setAlpha(27);
            painter.fillRect(rect(), tint);
        }
        if (impact_ == 0) return;
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setPen(Qt::NoPen);
        const double extent = width() * (33. / 48) * std::abs(impact_);
        auto fill = impact_ < 0 ? QColor(theme::Error) : theme::AccentColor(this);
        QLinearGradient bar(0, 0, extent, 0);
        fill.setAlpha(0);
        bar.setColorAt(0, fill);
        fill.setAlpha(33);
        bar.setColorAt(1, fill);
        painter.setBrush(bar);
        painter.drawRoundedRect(QRectF(0, 3, extent, height() - 6), 4, 4);
    }

    void enterEvent(QEnterEvent *event) override
    {
        if (hovered) {
            hovered(index_);
        }
        QWidget::enterEvent(event);
    }

    void leaveEvent(QEvent *event) override
    {
        if (hovered) {
            hovered(-1);
        }
        QWidget::leaveEvent(event);
    }

    void hideEvent(QHideEvent *event) override
    {
        if (highlighted_ && hovered) {
            hovered(-1);
        }
        QWidget::hideEvent(event);
    }

private:
    int  index_;
    bool highlighted_ = false;
    double impact_ = 0;
};

// The two panes share a baseline and a single six-column grid. Weights are
// relative to the entire card, including the center rule after the panel value.
inline QHBoxLayout *AttributeModuleHeader(QWidget *owner, QVBoxLayout *layout)
{
    auto *header = new QWidget(owner);
    header->setObjectName("attributeModuleHeader");
    header->setFixedHeight(46);
    auto *row = new QHBoxLayout(header);
    row->setContentsMargins(0, 0, 0, 0);
    row->setSpacing(0);
    layout->addWidget(header);
    return row;
}

inline QLabel *AttributeCell(QHBoxLayout *row, int weight, bool muted = false, bool left = false, int inset = 0)
{
    auto *cell = new QLabel;
    cell->setProperty("cardHint", muted);
    cell->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    cell->setAlignment(Qt::AlignVCenter | (left ? Qt::AlignLeft : Qt::AlignRight));
    cell->setContentsMargins(0, 0, inset, 0);
    row->addWidget(cell, weight);
    return cell;
}

inline QVBoxLayout *AttributeModuleBody(QWidget *owner, QVBoxLayout *layout, bool gains)
{
    auto *body = new QWidget(owner);
    body->setObjectName("attributeModuleBody");
    body->setProperty("statModule", true);
    body->setAttribute(Qt::WA_StyledBackground);
    auto *content = new QVBoxLayout(body);
    content->setContentsMargins(0, 0, 0, 0);
    content->setSpacing(0);
    auto *columns = new QWidget;
    columns->setFixedHeight(25);
    auto *labels = new QHBoxLayout(columns);
    labels->setContentsMargins(0, 0, 0, 0);
    labels->setSpacing(0);
    if (gains) {
        AttributeCell(labels, 13, true)->setText(QStringLiteral("增量"));
        AttributeCell(labels, 20, true)->setText(QStringLiteral("秒伤变化"));
        AttributeCell(labels, 15, true)->setText(QStringLiteral("提升"));
    } else {
        AttributeCell(labels, 15, true, true)->setText(QStringLiteral("属性"));
        AttributeCell(labels, 19, true)->setText(QStringLiteral("基础数值"));
        AttributeCell(labels, 18, true, false, 11)->setText(QStringLiteral("面板"));
    }
    content->addWidget(columns);
    layout->addWidget(body, 1);
    return content;
}

class GameAttributePanel final : public QWidget
{
public:
    QPushButton             *edit;
    SegmentedTabBar         *panelMode;
    std::function<void(int)> hoverChanged;

    explicit GameAttributePanel(QWidget *parent = nullptr) : QWidget(parent)
    {
        setObjectName(QStringLiteral("gameAttributePanel"));
        card::SetFont(this);
        setProperty("statSection", true);
        setAttribute(Qt::WA_StyledBackground);
        auto *section = new QVBoxLayout(this);
        section->setContentsMargins(0, 0, 0, 0);
        section->setSpacing(AttributeHeaderSpacing);
        setMinimumWidth(1);
        setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Expanding);
        section->setSizeConstraint(QLayout::SetNoConstraint);
        auto *header = AttributeModuleHeader(this, section);
        title_ = card::Title(header, card::Symbol::Character, tr("角色属性"));
        title_->setObjectName("attributeModuleTitle");
        panelMode = new SegmentedTabBar(this);
        panelMode->setObjectName(QStringLiteral("permanentsInPanel"));
        panelMode->setAccessibleName(tr("角色属性显示方式"));
        panelMode->SetCardStyle(29, 13, 11);
        panelMode->addTab(tr("增益前"));
        panelMode->addTab(tr("增益后"));
        panelMode->setCurrentIndex(QSettings().value(QStringLiteral("interface/permanentsInPanel"), true).toBool() ? 1 : 0);
        const auto hint = tr("仅切换属性显示。模拟和收益计算始终使用已选增益。");
        panelMode->setTabToolTip(0, tr("显示叠加常驻增益前的属性。\n") + hint);
        panelMode->setTabToolTip(1, tr("显示叠加常驻增益后的属性，悬停查看变化量。\n") + hint);
        header->addWidget(panelMode);
        header->addSpacing(3);
        edit = new QPushButton(card::Icon(card::Symbol::Edit), tr("编辑"), this);
        edit->setObjectName("editGameAttributes");
        edit->setAccessibleName(tr("编辑角色属性"));
        edit->setProperty("cardAction", true);
        edit->setIconSize({14, 14});
        edit->setFixedSize(44, 26);
        header->addWidget(edit);
        header->addSpacing(4);
        auto *layout = AttributeModuleBody(this, section, false);
        for (int i = 0; std::cmp_less(i, GameAttributeRows.size()); ++i) {
            auto *row = rows_[i] = new AttributeComparisonRow(i, this);
            row->hovered         = [this](int index) {
                if (hoverChanged) {
                    hoverChanged(index);
                }
            };
            row->setObjectName(QStringLiteral("gameAttributeRow_%1").arg(QString::fromLatin1(GameAttributeRows[i].key)));
            row->setProperty("attributeKey", QString::fromLatin1(GameAttributeRows[i].key));
            auto *cells = new QHBoxLayout(row);
            cells->setContentsMargins(0, 0, 0, 0);
            cells->setSpacing(0);
            names_[i] = AttributeCell(cells, 15, false, true);
            base_[i] = AttributeCell(cells, 19, true);
            base_[i]->setObjectName(QStringLiteral("gameAttributeBase_%1").arg(QString::fromLatin1(GameAttributeRows[i].key)));
            values_[i] = AttributeCell(cells, 18, false, false, 11);
            values_[i]->setText("--");
            values_[i]->setObjectName(QStringLiteral("gameAttributeValue_%1").arg(QString::fromLatin1(GameAttributeRows[i].key)));
            values_[i]->setTextInteractionFlags(Qt::TextSelectableByMouse);
            layout->addWidget(row, 1);
        }
    }

    void resizeEvent(QResizeEvent *event) override
    {
        QWidget::resizeEvent(event);
        const bool compact = width() < 233;
        edit->setText(compact ? QString{} : tr("编辑"));
        edit->setFixedWidth(compact ? 22 : 44);
        const bool small = width() < 224;
        if (small != small_) {
            small_ = small;
            title_->setStyleSheet(small ? "font-size:14px;font-weight:600;" : "");
            panelMode->SetCardStyle(29, small ? 9 : 13, small ? 10 : 11);
            base_[1]->setStyleSheet(small ? "font-size:10px;" : "");
        }
    }

    void HighlightRow(int index)
    {
        for (int i = 0; std::cmp_less(i, rows_.size()); ++i) {
            rows_[i]->SetHighlighted(i == index);
        }
    }

    bool IncludesPermanents() const { return panelMode->currentIndex() == 1; }

    void SetRatings(const AttributeRows<QString> &ratings)
    {
        for (size_t i = 0; i < ratings.size(); ++i) {
            base_[i]->setText(ratings[i]);
            base_[i]->setToolTip(ratings[i]);
            if (i == 1) base_[i]->setAccessibleName(tr("基础攻击与心法攻击"));
        }
    }

    void SetValues(Specialization                 specialization,
                   const AttributeRows<QString> &values,
                   const AttributeRows<QString> &changes  = {},
                   bool                           included = true)
    {
        const auto mode = included ? tr("增益后") : tr("增益前");
        for (int i = 0; std::cmp_less(i, GameAttributeRows.size()); ++i) {
            const QString name = GameAttributeName(i, specialization);
            names_[i]->setText(name);
            const auto delta = included ? changes[i] : QString{};
            auto *label = values_[i];
            label->setProperty("displayValue", values[i]);
            label->setProperty("permanentDelta", delta);
            bool numeric = false;
            const int amount = values[i].toInt(&numeric);
            label->setText(numeric ? QLocale(QLocale::English).toString(amount) : values[i]);
            auto tip = mode + " · " + name + " " + label->text();
            if (!delta.isEmpty()) tip += tr("\n常驻增益变化 %1").arg(delta);
            if (i == 0 && !numeric) tip += tr("\n未录入主属性");
            if (i == 2) tip += tr("\n当前模拟固定命中");
            label->setAccessibleName(name);
            label->setAccessibleDescription(tip);
            label->setToolTip(tip);
        }
    }

private:
    AttributeRows<AttributeComparisonRow *> rows_{};
    AttributeRows<QLabel *>                 names_{}, values_{}, base_{};
    QLabel *title_;
    bool small_ = false;
};

class AttributeGainsPanel final : public QWidget
{
public:
    QAction                 *calculate;
    std::function<void(int)> hoverChanged;

    explicit AttributeGainsPanel(QWidget *parent = nullptr) : QWidget(parent)
    {
        setObjectName(QStringLiteral("attributeGainsModule"));
        setProperty("statSection", true);
        setAttribute(Qt::WA_StyledBackground);
        auto *section = new QVBoxLayout(this);
        section->setContentsMargins(0, 0, 0, 0);
        section->setSpacing(AttributeHeaderSpacing);
        auto *header = AttributeModuleHeader(this, section);
        header->addSpacing(11);
        title_ = new QLabel(tr("属性收益"));
        title_->setObjectName("attributeModuleTitle");
        title_->setStyleSheet("font-size:14px;font-weight:600");
        header->addWidget(title_);
        header->addStretch();
        mode_ = new SegmentedTabBar(this);
        mode_->setObjectName(QStringLiteral("attributeGainMode"));
        mode_->SetCardStyle(32, 20, 12);
        // Keep the persisted mode indices (same value = 0) while showing same cost first.
        mode_->setLayoutDirection(Qt::RightToLeft);
        header->addWidget(mode_);
        mode_->addTab(GainComparisonName(GainComparisonMode::SAME_VALUE));
        mode_->addTab(QStringLiteral("同费用"));
        mode_->setAccessibleName(QStringLiteral("收益比较方式"));
        for (int i = 0; i < 2; ++i) {
            mode_->setTabToolTip(i, GainComparisonDescription(static_cast<GainComparisonMode>(i)) + QStringLiteral("条形长度表示秒伤变化的绝对值。在运行选项开启“自动收益”后，下次模拟会一并计算收益。"));
        }
        mode_->setCurrentIndex(QSettings().value(QStringLiteral("interface/gainComparisonMode"), 0).toInt() == 1 ? 1 : 0);
        auto *layout = AttributeModuleBody(this, section, true);
        for (int i = 0; std::cmp_less(i, GameAttributeRows.size()); ++i) {
            auto *row = rows_[i] = new AttributeComparisonRow(i, this);
            row->hovered         = [this](int index) {
                if (hoverChanged) {
                    hoverChanged(index);
                }
            };
            row->setObjectName(QStringLiteral("gameAttributeGainRow_%1").arg(QString::fromLatin1(GameAttributeRows[i].key)));
            row->setProperty("attributeKey", QString::fromLatin1(GameAttributeRows[i].key));
            auto *line = new QHBoxLayout(row);
            line->setContentsMargins(0, 0, 0, 0);
            line->setSpacing(0);
            const auto key = QString::fromLatin1(GameAttributeRows[i].key);
            increments_[i] = AttributeCell(line, 13, true);
            increments_[i]->setObjectName("gameAttributeGainName_" + key);
            gains_[i] = AttributeCell(line, 20);
            gains_[i]->setObjectName("gameAttributeGain_" + key);
            changes_[i] = AttributeCell(line, 15);
            changes_[i]->setObjectName("gameAttributeGainChange_" + key);
            changes_[i]->setProperty("percentage", true);
            layout->addWidget(row, 1);
        }
        calculate = new QAction(tr("自动收益"), this);
        calculate->setObjectName("attributeGains");
        calculate->setCheckable(true);
        calculate->setChecked(QSettings().value(QStringLiteral("interface/autoCalculateGains"), false).toBool());
        connect(calculate, &QAction::toggled, this, [this](bool checked) {
            QSettings().setValue(QStringLiteral("interface/autoCalculateGains"), checked);
            Refresh();
        });
        connect(mode_, &QTabBar::currentChanged, this, [this] {
            QSettings().setValue(QStringLiteral("interface/gainComparisonMode"), mode_->currentIndex());
            Refresh();
        });
        Refresh();
    }

    GainComparisonMode Mode() const { return static_cast<GainComparisonMode>(mode_->currentIndex()); }

    void SetResult(const SimulationResult &result, Specialization specialization)
    {
        if (!result.gainsRequested) {
            Clear(specialization);
            return;
        }
        specialization_                                                    = specialization;
        results_[result.gainMode == GainComparisonMode::SAME_COST ? 1 : 0] = result;
        Refresh();
    }

    // Keep both comparison modes for one input set. Undo can reveal them without another simulation.
    void SetInputsCurrent(bool current)
    {
        if (current_ == current) return;
        current_ = current;
        Refresh();
    }

    void Clear(Specialization specialization)
    {
        if (current_ && specialization == specialization_ && !results_[0] && !results_[1]) return;
        current_ = true;
        specialization_ = specialization;
        results_        = {};
        Refresh();
    }

    void HighlightRow(int index)
    {
        for (int i = 0; std::cmp_less(i, rows_.size()); ++i) {
            rows_[i]->SetHighlighted(i == index);
        }
    }

private:
    void Refresh()
    {
        const auto &selected = results_[mode_->currentIndex()];
        const bool cached = current_ && selected.has_value();
        SimulationResult empty;
        empty.gainMode          = Mode();
        const auto &result      = cached ? *selected : empty;
        const auto  DESCRIPTION = GainComparisonDescription(Mode());
        title_->setText(cached ? tr("上次收益") : tr("属性收益"));
        title_->setStyleSheet(cached ? "font-size:14px;font-weight:600;color:#e6bc74"
                                     : "font-size:14px;font-weight:600;color:#edf1f6");
        title_->setToolTip(!current_ ? tr("输入已修改，请重新运行")
                          : cached ? DESCRIPTION
                          : calculate->isChecked() ? tr("下次全量运行时计算收益") : tr("可在运行选项中开启自动收益"));
        AttributeRows<const AttributeGain *> active{};
        AttributeRows<double> deltas{};
        double maximum = 0;
        if (result.FightSeconds() > 0) {
            for (int i = 0; std::cmp_less(i, active.size()); ++i) {
                const auto *gain = GameAttributeGain(result, i);
                if (!gain || gain->increment <= 0) continue;
                active[i] = gain;
                deltas[i] = gain->stats.mean_damage / result.FightSeconds() - result.MeanDps();
                maximum = std::max(maximum, std::abs(deltas[i]));
            }
        }
        calculate->setToolTip(
            QStringLiteral(
                "选中后，点击「全量运行」时一并计算%1收益；不选中则只模拟基准战斗。\n"
                "切换此开关不会启动任务；不作用于断点调试和单次记录。收益共需三组战斗，结果按比较模式分别保留。\n%2")
                .arg(GainComparisonName(Mode()), DESCRIPTION));
        for (int i = 0; std::cmp_less(i, GameAttributeRows.size()); ++i) {
            const auto *gain = active[i];
            const double delta = deltas[i];
            rows_[i]->SetImpact(maximum > 0 ? delta / maximum : 0);
            increments_[i]->setText(gain ? QStringLiteral("+%1").arg(gain->increment) : QString{});
            const auto rounded = qRound64(delta);
            const auto change = QLocale(QLocale::English).toString(rounded);
            gains_[i]->setText(gain ? (rounded > 0 ? "+" + change : change) : QStringLiteral("—"));
            gains_[i]->setStyleSheet(gain ? "color:#edf1f6" : "color:#76828f");
            changes_[i]->setStyleSheet(QStringLiteral("color:%1").arg(
                delta < 0 ? QString::fromLatin1(theme::Error) : theme::AccentColor(this).name()));
            const double percent = result.MeanDps() > 0 ? delta * 100 / result.MeanDps() : 0;
            changes_[i]->setText(gain && result.MeanDps() > 0
                ? (percent >= .005 ? "+" : "") + QString::number(percent, 'f', 2) + '%' : QString{});
            const auto NAME = GameAttributeName(i, specialization_);
            rows_[i]->setAccessibleName(NAME + QStringLiteral("收益"));
            const auto TIP =
                ((gain != nullptr)
                     ? QStringLiteral("%1 · %2：增加 %3 点%4。秒伤增量 %5，提升 %6。")
                           .arg(GainComparisonName(Mode()), NAME)
                           .arg(gain->increment)
                           .arg(gain->attribute, QString::number(delta, 'f', 2), changes_[i]->text())
                     : NAME + QStringLiteral("：") + MissingGainText(i, result)) +
                '\n' + DESCRIPTION;
            rows_[i]->setToolTip(TIP);
            increments_[i]->setToolTip(TIP);
            gains_[i]->setToolTip(TIP);
            changes_[i]->setToolTip(TIP);
            rows_[i]->setAccessibleDescription(TIP);
        }
    }

    SegmentedTabBar                               *mode_;
    QLabel                                        *title_;
    AttributeRows<QLabel *>                       increments_{};
    Specialization                                 specialization_ = Specialization::TAI_XU;
    std::array<std::optional<SimulationResult>, 2> results_{};
    bool current_ = true;
    AttributeRows<AttributeComparisonRow *>       rows_{};
    AttributeRows<QLabel *>                       gains_{}, changes_{};
};
} // namespace desktop
