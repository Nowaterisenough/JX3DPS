#ifndef DESKTOP_MACRO_STEP_H
#define DESKTOP_MACRO_STEP_H

#include <QMetaType>
#include <QString>
#include <QVector>

inline constexpr int MacroStepHistoryLimit = 2048;
inline constexpr int MacroPathLimit = 32;

struct MacroVisit
{
    QString name;
    int     frame;
    int     sourceLine; // The /switch line, or zero for the initial section.

    bool operator==(const MacroVisit &) const = default;
};

using MacroPath = QList<MacroVisit>;

enum class MacroStepKind
{
    CONDITION,
    ACTION,
    SKIPPED,
    INTERRUPTION,
    SWITCH
};

struct MacroStep
{
    quint64       ordinal = 0;
    int           frame = 0, line = 0;
    MacroStepKind kind = MacroStepKind::CONDITION;
    QString       expression, outcome, details;
    bool          passed = false;
};

using MacroSteps = QVector<MacroStep>;
Q_DECLARE_METATYPE(MacroSteps)

#endif
