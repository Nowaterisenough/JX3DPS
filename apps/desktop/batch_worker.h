#ifndef BATCH_WORKER_H
#define BATCH_WORKER_H

#include <QThread>

#include "src/core/runtime/batch.hpp"
#include "src/engine/client.hpp"

#include "buff_trace.h"
#include "combat_event.h"
#include "combat_history.h"
#include "runtime_catalog.h"
#include "simulation_result.h"

class BatchWorker final : public QThread
{
    Q_OBJECT

public:
    BatchWorker(JX3DPS::runtime::MacroProgram program,
                JX3DPS::runtime::BatchOptions options,
                desktop::Config               config,
                QObject                      *parent          = nullptr,
                bool                          capture_trace   = false,
                bool                          calculate_gains = false,
                desktop::GainComparisonMode   gain_mode       = desktop::GainComparisonMode::SAME_VALUE,
                bool                          hotspots        = false);
    ~BatchWorker() override;

    bool          IsRecording() const { return m_captureTrace; }
    void          RequestCancel();
    std::uint64_t Completed() const;
    std::uint64_t Requested() const;

signals:
    void ResultReady(const QString &result);
    void StatisticsReady(const SimulationResult &result);
    void Failed(const QString &error);
    void TraceReady(const CombatEvents &events);
    void BuffTraceReady(const BuffEvents &events);
    void HistoryReady(const desktop::HistoryChunk &history);

protected:
    void run() override;

private:
    JX3DPS::runtime::MacroProgram m_program;
    JX3DPS::runtime::BatchOptions m_options;
    desktop::Config               m_config;
    JX3DPS::runtime::BatchControl m_control;
    JX3DPS::engine::Handle        m_engine         = JX3DPS::engine::Create();
    bool                          m_captureTrace   = false;
    bool                          m_calculateGains = false;
    desktop::GainComparisonMode   m_gainMode;
    bool                          m_hotspots;
};

#endif // BATCH_WORKER_H
