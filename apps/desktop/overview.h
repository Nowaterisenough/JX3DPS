#pragma once

#include <QFrame>
#include <QLabel>
#include <QVariantAnimation>
#include <QWidget>

#include "runtime_catalog.h"
#include "simulation_result.h"

namespace desktop {
class DpsPlot final : public QWidget
{
public:
    explicit DpsPlot(QWidget *parent);
    void SetResult(const SimulationResult &result);
    void ShowDistribution(bool enabled);

private:
    void                 paintEvent(QPaintEvent *) override;
    void                 mouseMoveEvent(QMouseEvent *) override;
    void                 leaveEvent(QEvent *) override;
    std::vector<double>  series_;
    std::vector<quint64> histogram_;
    double               seconds_ = 0., low_ = 0., high_ = 0.;
    int                  hovered_      = -1;
    bool                 distribution_ = false;
    QVariantAnimation    reveal_;
};

class SegmentedTabBar;

class ResultOverview final : public QFrame
{
public:
    explicit ResultOverview(QWidget *parent);
    void Clear();
    void SetStale(bool stale);
    void SetResult(const SimulationResult &result, Specialization school, const QString &elapsed);
    void AppendDetails(const QString &text);

private:
    void resizeEvent(QResizeEvent *event) override;
    void UpdateSize();
    SegmentedTabBar *chartMode_;
    DpsPlot *plot_;
    QLabel *title_, *mean_, *delta_, *details_, *high_, *low_, *damage_;
    QString summary_, trend_;
    double previous_ = 0.;
};

class SkillBreakdown final : public QWidget
{
public:
    explicit SkillBreakdown(QWidget *parent);
    void SetResult(const SimulationResult &result, Specialization school);

private:
    void                     paintEvent(QPaintEvent *) override;
    QVector<SkillStatistics> skills_;
    Specialization           school_{};
    double                   total_ = 0, duration_ = 0;
    QVariantAnimation        reveal_;
    int                      hovered_ = -1;
    void                     mouseMoveEvent(QMouseEvent *) override;
    void                     leaveEvent(QEvent *) override;
};
} // namespace desktop
