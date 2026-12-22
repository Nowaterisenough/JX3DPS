#pragma once

#include <QAbstractTableModel>
#include "combat_event.h"
#include "src/global/types.h"

// The view, trace export and timeline all use the original event order.
class CombatEventModel final : public QAbstractTableModel
{
public:
    using QAbstractTableModel::QAbstractTableModel;

    int rowCount(const QModelIndex &parent = {}) const override { return parent.isValid() ? 0 : events_.size(); }
    static constexpr int TargetColumn = 6;
    int columnCount(const QModelIndex &parent = {}) const override { return parent.isValid() ? 0 : TargetColumn + 1; }

    QVariant headerData(int section, Qt::Orientation orientation, int role) const override
    {
        static const QStringList titles{ "帧", "秒", "技能", "伤害", "命中结果", "序号", "伤害目标" };
        if (orientation == Qt::Horizontal && role == Qt::DisplayRole) return titles.value(section);
        return QAbstractTableModel::headerData(section, orientation, role);
    }

    QVariant data(const QModelIndex &index, int role) const override
    {
        if (!index.isValid() || index.row() >= events_.size()) return {};
        if (role == Qt::TextAlignmentRole && index.column() != 2 && index.column() != TargetColumn)
            return int(Qt::AlignRight | Qt::AlignVCenter);
        if (role != Qt::DisplayRole) return {};
        const auto &event = events_[index.row()];
        switch (index.column()) {
            case 0: return event.frame;
            case 1: return QString::number(JX3DPS::FramesToSeconds(event.frame), 'f', 4);
            case 2: return event.name;
            case 3: return event.damage;
            case 4: return event.outcome == 1 ? tr("会心") : event.outcome == 0 ? tr("命中") : event.outcome == 4 ? tr("识破") : tr("未命中");
            case 5: return event.sequence;
            case TargetColumn: return event.target;
            default: return {};
        }
    }

    const CombatEvents &Events() const { return events_; }

    void Append(const CombatEvents &hits)
    {
        if (hits.isEmpty()) return;
        beginInsertRows({}, events_.size(), events_.size() + hits.size() - 1);
        events_ += hits;
        endInsertRows();
    }

    void Clear()
    {
        beginResetModel();
        events_.clear();
        endResetModel();
    }

private:
    CombatEvents events_;
};
