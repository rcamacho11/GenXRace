#include "store/ProfileStore.h"

#include "store/Database.h"

#include <QSqlError>
#include <QSqlQuery>
#include <QVariant>

namespace genxrace {

namespace {

template <typename T>
QVariant opt(const std::optional<T> &v)
{
    return v ? QVariant::fromValue(*v) : QVariant(QMetaType::fromType<T>());
}

// Text columns are NOT NULL DEFAULT '': an empty QString() would bind as NULL.
QString text(const QString &s)
{
    return s.isNull() ? QStringLiteral("") : s;
}

template <typename T>
std::optional<T> optValue(const QVariant &v)
{
    if (v.isNull())
        return std::nullopt;
    return v.value<T>();
}

} // namespace

ProfileStore::ProfileStore(Database &db)
    : m_db(db)
{
}

std::optional<DriverProfile> ProfileStore::profile() const
{
    QSqlQuery q(m_db.connection());
    if (!q.exec(QStringLiteral("SELECT display_name, experience, notes, updated_at FROM driver_profile WHERE id = 1"))
        || !q.next()) {
        m_error = q.lastError().text();
        return std::nullopt;
    }
    return DriverProfile{q.value(0).toString(), q.value(1).toString(), q.value(2).toString(),
                         q.value(3).toLongLong()};
}

bool ProfileStore::setProfile(const QString &displayName, const QString &experience, const QString &notes,
                              qint64 now)
{
    QSqlQuery q(m_db.connection());
    q.prepare(QStringLiteral("UPDATE driver_profile SET display_name = ?, experience = ?, notes = ?, updated_at = ? "
                             "WHERE id = 1"));
    q.addBindValue(text(displayName));
    q.addBindValue(text(experience));
    q.addBindValue(text(notes));
    q.addBindValue(now);
    if (!q.exec()) {
        m_error = q.lastError().text();
        return false;
    }
    return true;
}

std::optional<qint64> ProfileStore::addGoal(const Goal &g)
{
    const bool closed = g.status != QLatin1String("active");
    QSqlQuery q(m_db.connection());
    q.prepare(QStringLiteral("INSERT INTO goals (focus, title, detail, car_id, track_layout_id, corner_id, status, "
                             "created_at, closed_at) VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?)"));
    q.addBindValue(text(g.focus));
    q.addBindValue(text(g.title));
    q.addBindValue(text(g.detail));
    q.addBindValue(g.carId.isEmpty() ? QVariant(QMetaType::fromType<QString>()) : QVariant(g.carId));
    q.addBindValue(opt(g.trackLayoutId));
    q.addBindValue(opt(g.cornerId));
    q.addBindValue(text(g.status));
    q.addBindValue(g.createdAt);
    q.addBindValue(closed ? opt(std::optional<qint64>(g.closedAt.value_or(g.createdAt)))
                          : QVariant(QMetaType::fromType<qint64>()));
    if (!q.exec()) {
        m_error = q.lastError().text();
        return std::nullopt;
    }
    return q.lastInsertId().toLongLong();
}

QList<Goal> ProfileStore::goals(bool activeOnly) const
{
    QList<Goal> list;
    QSqlQuery q(m_db.connection());
    const QString sql = QStringLiteral("SELECT id, focus, title, detail, car_id, track_layout_id, corner_id, status, "
                                       "created_at, closed_at FROM goals %1 ORDER BY created_at, id")
                            .arg(activeOnly ? QStringLiteral("WHERE status = 'active'") : QString());
    if (!q.exec(sql)) {
        m_error = q.lastError().text();
        return list;
    }
    while (q.next()) {
        Goal g;
        g.id = q.value(0).toLongLong();
        g.focus = q.value(1).toString();
        g.title = q.value(2).toString();
        g.detail = q.value(3).toString();
        g.carId = q.value(4).toString();
        g.trackLayoutId = optValue<qint64>(q.value(5));
        g.cornerId = optValue<qint64>(q.value(6));
        g.status = q.value(7).toString();
        g.createdAt = q.value(8).toLongLong();
        g.closedAt = optValue<qint64>(q.value(9));
        list.append(g);
    }
    return list;
}

bool ProfileStore::setGoalStatus(qint64 goalId, const QString &status, qint64 now)
{
    const bool closed = status != QLatin1String("active");
    QSqlQuery q(m_db.connection());
    q.prepare(QStringLiteral("UPDATE goals SET status = ?, closed_at = ? WHERE id = ?"));
    q.addBindValue(status);
    q.addBindValue(closed ? QVariant(now) : QVariant(QMetaType::fromType<qint64>()));
    q.addBindValue(goalId);
    if (!q.exec()) {
        m_error = q.lastError().text();
        return false;
    }
    if (q.numRowsAffected() != 1) {
        m_error = QStringLiteral("No goal %1").arg(goalId);
        return false;
    }
    return true;
}

} // namespace genxrace
