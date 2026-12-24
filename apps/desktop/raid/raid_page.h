#pragma once

#include <functional>
#include <memory>

#include <QWidget>

#include "src/raid/team.hpp"

namespace desktop {
class RaidPage final : public QWidget
{
    Q_OBJECT

public:
    explicit RaidPage(QWidget *parent);
    ~RaidPage() override;
    bool                                   Running() const;
    void                                   SetSoloActive(bool active);
    void                                   Run(bool single = false);
    void                                   Cancel();
    void                                   Activate();
    std::function<JX3DPS::raid::Json(int)> readSolo;
signals:
    void RunningChanged();

private:
    struct Impl;
    std::unique_ptr<Impl> d;
};
} // namespace desktop
