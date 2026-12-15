#pragma once

#include "release_notes.h"

#include <QDateTime>
#include <QSettings>

namespace updates {
// Kept in the host application's settings namespace. Opening a history view
// never advances the installed version or changes the restart marker.
struct Session {
    QString after;
    bool showOnce = false;

    static Session start(QSettings &s, const QString &current, const QDate &today)
    {
        const auto last = s.value("updates/lastVersion").toString();
        const auto version = numeric(current);
        if (version.isNull()) return {};
        if (numeric(last) == version) return {s.value("updates/after").toString(), false};
        const bool upgrade = !numeric(last).isNull() && numeric(last) < version;
        const bool confirmed = numeric(s.value("updates/confirmed").toString()) == version;
        const auto when = s.value("updates/when", "before").toString();
        const bool quiet = s.value("updates/quietDay").toDate() == today;
        s.remove("updates/confirmed");
        const QString after = upgrade ? last : QString{};
        s.setValue("updates/after", after);
        s.setValue("updates/lastVersion", current);
        return {after, upgrade && !quiet && (when == "after" || (when == "before" && !confirmed))};
    }

    static bool downloadDue(const QDateTime &last, const QDateTime &now)
    {
        return !last.isValid() || last > now || last.secsTo(now) >= 24 * 3600;
    }
};
} // namespace updates
