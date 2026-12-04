#pragma once

#include <QList>
#include <QString>

#include <optional>

namespace genxrace {

class Database;

// The one driver_profile row.
struct DriverProfile
{
    QString displayName;
    QString experience = QStringLiteral("club"); // new, club, experienced, pro
    QString notes;
    qint64 updatedAt = 0;
};

// What the driver is working on (goals table).
struct Goal
{
    qint64 id = 0;
    QString focus; // braking, corner, exit, consistency, tyres, fuel, racecraft, other
    QString title;
    QString detail;
    QString carId;
    std::optional<qint64> trackLayoutId;
    std::optional<qint64> cornerId;
    QString status = QStringLiteral("active"); // active, done, dropped
    qint64 createdAt = 0;
    std::optional<qint64> closedAt;
};

// Driver profile and goals. Times are passed in, so callers (and genxrace-seed) control them.
class ProfileStore
{
public:
    explicit ProfileStore(Database &db);

    std::optional<DriverProfile> profile() const;
    bool setProfile(const QString &displayName, const QString &experience, const QString &notes, qint64 now);

    std::optional<qint64> addGoal(const Goal &goal);
    QList<Goal> goals(bool activeOnly = false) const;
    // done and dropped set closed_at; active clears it.
    bool setGoalStatus(qint64 goalId, const QString &status, qint64 now);

    QString lastError() const { return m_error; }

private:
    Database &m_db;
    mutable QString m_error;
};

} // namespace genxrace
