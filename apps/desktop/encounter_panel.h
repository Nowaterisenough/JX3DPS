#pragma once

#include <QFrame>

class SimulationOptions;

namespace desktop {
class EncounterPanel final : public QFrame
{
public:
    explicit EncounterPanel(SimulationOptions *options, QWidget *parent);

private:
    void               Edit(bool team);
    SimulationOptions *options_;
};
} // namespace desktop
