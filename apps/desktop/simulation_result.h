#ifndef DESKTOP_SIMULATION_RESULT_H
#define DESKTOP_SIMULATION_RESULT_H

#include <algorithm>

#include <QMetaType>
#include <QString>
#include <QVector>

#include "src/core/runtime/batch.hpp"

#include "attribute_gain_mode.h"

inline QString FormatElapsed(double seconds)
{
    if (seconds < .001) return QStringLiteral("%1 µs").arg(seconds * 1000000, 0, 'f', 0);
    if (seconds < 1.) return QStringLiteral("%1 ms").arg(seconds * 1000, 0, 'f', 1);
    return QStringLiteral("%1 秒").arg(seconds, 0, 'f', 2);
}

// Emitted once after a run; no per-fight Qt objects are created by batch workers.
struct AttributeGain
{
    QString                     attribute;
    int                         increment = 100;
    JX3DPS::runtime::BatchStats stats;
};

struct SkillStatistics
{
    int     skill = 0;
    QString name;
    qint64  damage = 0;
    quint64 count = 0, hit = 0, critical = 0, insight = 0, miss = 0;
};

struct FightHotspots
{
    struct Call
    {
        QString  function;
        unsigned parent    = 0;
        quint64  inclusive = 0, self = 0;
    };

    QVector<Call> calls;

    struct Worker
    {
        quint64 fights, samplePoints;
    };

    QVector<Worker>                                                                  workers;
    quint64                                                                          fights = 0, samplePoints = 0;
    double                                                                           workerMs = 0;
    std::array<double, static_cast<std::size_t>(JX3DPS::runtime::FightPhase::COUNT)> phaseUs{};
};

struct SimulationResult
{
    JX3DPS::runtime::BatchStats   stats;
    JX3DPS::runtime::BatchOptions options;
    double                        elapsedSeconds = 0;
    bool                          trace          = false;
    QVector<AttributeGain>        gains;
    bool                          gainsRequested = false;
    QVector<SkillStatistics>      skills;
    bool                          skillsCollected = false;
    desktop::GainComparisonMode   gainMode        = desktop::GainComparisonMode::SAME_VALUE;
    std::optional<FightHotspots>  hotspots;

    std::vector<double> dpsSeries;
    std::vector<quint64> histogram;

    int ActiveGainsCompleted() const
    {
        return static_cast<int>(std::ranges::count_if(gains, [](const AttributeGain &gain) {
            return gain.attribute != desktop::LegacySurplusName;
        }));
    }

    bool Complete() const
    {
        return stats.count == options.iterations && (!gainsRequested || ActiveGainsCompleted() == desktop::ActiveGainCount);
    }

    double FightSeconds() const { return JX3DPS::FramesToSeconds(options.duration); }

    double MeanDps() const { return stats.mean_damage / FightSeconds(); }
};

Q_DECLARE_METATYPE(SimulationResult)

#endif
