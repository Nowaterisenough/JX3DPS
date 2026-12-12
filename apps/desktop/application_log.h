#pragma once

#include <QString>
#include <QtLogging>

namespace desktop {
// Install after assigning the application identity and before creating any workers.
class ApplicationLog final
{
public:
    static QString Directory();
    explicit ApplicationLog(const QString &directory = Directory());
    ~ApplicationLog();
    ApplicationLog(const ApplicationLog &) = delete;
    ApplicationLog &operator=(const ApplicationLog &) = delete;

private:
    QtMessageHandler previous_ = nullptr;
    bool installed_ = false;
};
} // namespace desktop
