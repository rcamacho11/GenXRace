#include "store/SessionStore.h"

#include "store/Database.h"

#include <QDateTime>
#include <QJsonArray>
#include <QSqlError>
#include <QSqlQuery>
#include <QVariant>

#include <cmath>

namespace genxrace {

namespace {

template <typename T>
QVariant opt(const std::optional<T> &v)
{
    return v ? QVariant::fromValue(*v) : QVariant(QMetaType::fromType<T>());
}

// SQL NULL. A null QString would bind as NULL too, so execWith turns those into ''.
QVariant textOrNull(const QString &s)
{
    return s.isEmpty() ? QVariant() : QVariant(s);
}

template <typename T>
std::optional<T> optValue(const QVariant &v)
{
    if (v.isNull())
        return std::nullopt;
    return v.value<T>();
}

// Runs a prepared query with positional values.
bool execWith(QSqlQuery &q, const QString &sql, const QVariantList &values, QString &error)
{
    if (!q.prepare(sql)) {
        error = q.lastError().text();
        return false;
    }
    for (const QVariant &v : values) {
        // Text columns are NOT NULL DEFAULT '': an empty QString() is text, not NULL.
        if (v.typeId() == QMetaType::QString && v.toString().isNull())
            q.addBindValue(QStringLiteral(""));
        else
            q.addBindValue(v);
    }
    if (!q.exec()) {
        error = QStringLiteral("%1\n%2").arg(q.lastError().text(), sql.left(160));
        return false;
    }
    return true;
}

const char *kSummarySelect =
    "SELECT s.id, s.car_id, c.name, s.track_layout_id, t.name, s.session_type, s.started_at, s.ended_at, "
    "       (SELECT count(*) FROM laps l WHERE l.session_id = s.id), "
    "       (SELECT count(*) FROM laps l WHERE l.session_id = s.id AND l.valid = 1), "
    "       (SELECT min(l.time_ms) FROM laps l WHERE l.session_id = s.id AND l.valid = 1), "
    "       EXISTS (SELECT 1 FROM v_personal_best pb JOIN laps l ON l.id = pb.lap_id WHERE l.session_id = s.id), "
    "       s.engineer_on, s.notes "
    "FROM sessions s "
    "JOIN cars c ON c.car_id = s.car_id "
    "JOIN track_layouts t ON t.id = s.track_layout_id ";

SessionSummary readSummary(const QSqlQuery &q)
{
    SessionSummary s;
    s.id = q.value(0).toLongLong();
    s.carId = q.value(1).toString();
    s.carName = q.value(2).toString();
    s.trackLayoutId = q.value(3).toLongLong();
    s.trackName = q.value(4).toString();
    s.sessionType = q.value(5).toString();
    s.startedAt = q.value(6).toLongLong();
    s.endedAt = optValue<qint64>(q.value(7));
    s.laps = q.value(8).toInt();
    s.validLaps = q.value(9).toInt();
    s.bestMs = optValue<int>(q.value(10));
    s.holdsPersonalBest = q.value(11).toBool();
    s.engineerOn = q.value(12).toBool();
    s.notes = q.value(13).toString();
    return s;
}

} // namespace

SessionStore::SessionStore(Database &db)
    : m_db(db)
{
}

bool SessionStore::fail(const QString &message) const
{
    m_error = message;
    return false;
}

std::optional<qint64> SessionStore::startSession(const SessionStart &st)
{
    QSqlDatabase db = m_db.connection();
    if (!db.transaction()) {
        fail(db.lastError().text());
        return std::nullopt;
    }
    auto abort = [&]() -> std::optional<qint64> {
        db.rollback();
        return std::nullopt;
    };

    QSqlQuery q(db);
    // The catalog is written the first time a car, layout or corner is used, then never changed.
    if (!execWith(q, QStringLiteral("INSERT INTO cars (car_id, name, brand, car_class, first_seen_at) "
                                    "VALUES (?, ?, ?, ?, ?) ON CONFLICT (car_id) DO NOTHING"),
                  {st.car.carId, st.car.name, st.car.brand, st.car.carClass, st.startedAt}, m_error))
        return abort();
    if (!execWith(q, QStringLiteral("INSERT INTO track_layouts (track_id, layout, name, length_m, country) "
                                    "VALUES (?, ?, ?, ?, ?) ON CONFLICT (track_id, layout) DO NOTHING"),
                  {st.layout.trackId, st.layout.layout, st.layout.name, st.layout.lengthM, st.layout.country},
                  m_error))
        return abort();
    const auto layout = layoutId(st.layout.trackId, st.layout.layout);
    if (!layout)
        return abort();
    for (const CornerInfo &c : st.corners) {
        if (!execWith(q, QStringLiteral("INSERT INTO corners (track_layout_id, corner_no, name, start_pos, end_pos, source) "
                                        "VALUES (?, ?, ?, ?, ?, ?) ON CONFLICT (track_layout_id, corner_no) DO NOTHING"),
                      {*layout, c.cornerNo, c.name, c.startPos, c.endPos, c.source}, m_error))
            return abort();
    }

    if (!execWith(q, QStringLiteral(
                         "INSERT INTO sessions (car_id, track_layout_id, session_type, started_at, weather, air_temp_c, "
                         "road_temp_c, grip, tyre_compound, fuel_start_l, abs_setting, tc_setting, car_count, "
                         "position_start, engineer_on, notes) VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?)"),
                  {st.car.carId, *layout, st.sessionType, st.startedAt, st.weather, opt(st.airTempC),
                   opt(st.roadTempC), opt(st.grip), st.tyreCompound, opt(st.fuelStartL), opt(st.absSetting),
                   opt(st.tcSetting), opt(st.carCount), opt(st.positionStart), st.engineerOn ? 1 : 0, st.notes},
                  m_error))
        return abort();
    const qint64 id = q.lastInsertId().toLongLong();

    if (!db.commit()) {
        fail(db.lastError().text());
        return abort();
    }
    return id;
}

std::optional<qint64> SessionStore::addLap(qint64 sessionId, const LapRecord &lap)
{
    QSqlDatabase db = m_db.connection();
    QSqlQuery q(db);
    if (!execWith(q, QStringLiteral("SELECT track_layout_id FROM sessions WHERE id = ?"), {sessionId}, m_error))
        return std::nullopt;
    if (!q.next()) {
        fail(QStringLiteral("No session %1").arg(sessionId));
        return std::nullopt;
    }
    const qint64 layout = q.value(0).toLongLong();

    if (!db.transaction()) {
        fail(db.lastError().text());
        return std::nullopt;
    }
    auto abort = [&]() -> std::optional<qint64> {
        db.rollback();
        return std::nullopt;
    };

    if (!execWith(q, QStringLiteral("INSERT INTO laps (session_id, lap_no, time_ms, valid, invalid_reason, "
                                    "fuel_used_l, completed_at) VALUES (?, ?, ?, ?, ?, ?, ?)"),
                  {sessionId, lap.lapNo, lap.timeMs, lap.valid ? 1 : 0, textOrNull(lap.invalidReason),
                   opt(lap.fuelUsedL), lap.completedAt},
                  m_error))
        return abort();
    const qint64 lapId = q.lastInsertId().toLongLong();

    for (int i = 0; i < lap.sectorsMs.size(); ++i) {
        if (!execWith(q, QStringLiteral("INSERT INTO lap_sectors (lap_id, sector_no, time_ms) VALUES (?, ?, ?)"),
                      {lapId, i, lap.sectorsMs.at(i)}, m_error))
            return abort();
    }
    for (const TyreLap &t : lap.tyres) {
        if (!execWith(q, QStringLiteral("INSERT INTO lap_tyres (lap_id, wheel, core_avg_c, core_max_c, inner_avg_c, "
                                        "mid_avg_c, outer_avg_c, psi_avg, wear_end) VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?)"),
                      {lapId, t.wheel, t.coreAvgC, t.coreMaxC, opt(t.innerAvgC), opt(t.midAvgC), opt(t.outerAvgC),
                       t.psiAvg, opt(t.wearEnd)},
                      m_error))
            return abort();
    }
    if (!lap.samples.isEmpty()) {
        if (!execWith(q, QStringLiteral("INSERT INTO lap_samples (lap_id, format, step_m, sample_count, data) "
                                        "VALUES (?, ?, ?, ?, ?)"),
                      {lapId, LapSamples::kFormat, double(lap.samples.stepM()), lap.samples.sampleCount(),
                       lap.samples.encode()},
                      m_error))
            return abort();
    }
    for (const CornerResult &c : lap.corners) {
        const auto corner = cornerId(layout, c.cornerNo);
        if (!corner) {
            fail(QStringLiteral("No corner %1 on layout %2").arg(c.cornerNo).arg(layout));
            return abort();
        }
        if (!execWith(q, QStringLiteral(
                             "INSERT INTO corner_results (lap_id, corner_id, time_lost_ms, time_ms, brake_point_m, peak_brake, "
                             "min_speed_kmh, min_speed_at_m, throttle_point_m, full_throttle_s, coast_s, lockup, "
                             "wheelspin, cause) VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?)"),
                      {lapId, *corner, c.timeLostMs, opt(c.timeMs), opt(c.brakePointM), opt(c.peakBrake), opt(c.minSpeedKmh),
                       opt(c.minSpeedAtM), opt(c.throttlePointM), opt(c.fullThrottleS), opt(c.coastS),
                       c.lockup ? 1 : 0, c.wheelspin ? 1 : 0, textOrNull(c.cause)},
                      m_error))
            return abort();
    }
    for (const Call &call : lap.calls) {
        std::optional<qint64> corner;
        if (call.cornerNo) {
            corner = cornerId(layout, *call.cornerNo);
            if (!corner) {
                fail(QStringLiteral("No corner %1 on layout %2").arg(*call.cornerNo).arg(layout));
                return abort();
            }
        }
        if (!execWith(q, QStringLiteral("INSERT INTO calls (session_id, lap_id, corner_id, at, source, kind, text, spoken) "
                                        "VALUES (?, ?, ?, ?, ?, ?, ?, ?)"),
                      {sessionId, lapId, opt(corner), call.at, call.source, call.kind, call.text, call.spoken ? 1 : 0},
                      m_error))
            return abort();
    }

    if (!db.commit()) {
        fail(db.lastError().text());
        return abort();
    }
    return lapId;
}

bool SessionStore::addCall(qint64 sessionId, const Call &call)
{
    QSqlQuery q(m_db.connection());
    std::optional<qint64> corner;
    if (call.cornerNo) {
        if (!execWith(q, QStringLiteral("SELECT track_layout_id FROM sessions WHERE id = ?"), {sessionId}, m_error))
            return false;
        if (!q.next())
            return fail(QStringLiteral("No session %1").arg(sessionId));
        corner = cornerId(q.value(0).toLongLong(), *call.cornerNo);
        if (!corner)
            return fail(QStringLiteral("No corner %1").arg(*call.cornerNo));
    }
    return execWith(q, QStringLiteral("INSERT INTO calls (session_id, lap_id, corner_id, at, source, kind, text, spoken) "
                                      "VALUES (?, NULL, ?, ?, ?, ?, ?, ?)"),
                    {sessionId, opt(corner), call.at, call.source, call.kind, call.text, call.spoken ? 1 : 0},
                    m_error);
}

bool SessionStore::endSession(qint64 sessionId, qint64 endedAt, std::optional<int> positionFinish)
{
    QSqlQuery q(m_db.connection());
    if (!execWith(q, QStringLiteral("UPDATE sessions SET ended_at = ?, position_finish = ? WHERE id = ?"),
                  {endedAt, opt(positionFinish), sessionId}, m_error))
        return false;
    return q.numRowsAffected() == 1 || fail(QStringLiteral("No session %1").arg(sessionId));
}

QList<SessionSummary> SessionStore::sessions(std::optional<qint64> layoutId) const
{
    QList<SessionSummary> list;
    QSqlQuery q(m_db.connection());
    QString sql = QString::fromLatin1(kSummarySelect);
    QVariantList values;
    if (layoutId) {
        sql += QStringLiteral("WHERE s.track_layout_id = ? ");
        values << *layoutId;
    }
    sql += QStringLiteral("ORDER BY s.started_at DESC, s.id DESC");
    if (!execWith(q, sql, values, m_error))
        return list;
    while (q.next())
        list.append(readSummary(q));
    return list;
}

std::optional<SessionSummary> SessionStore::session(qint64 sessionId) const
{
    QSqlQuery q(m_db.connection());
    if (!execWith(q, QString::fromLatin1(kSummarySelect) + QStringLiteral("WHERE s.id = ?"), {sessionId}, m_error)
        || !q.next())
        return std::nullopt;
    return readSummary(q);
}

QList<LapRow> SessionStore::laps(qint64 sessionId) const
{
    QList<LapRow> rows;
    QSqlQuery q(m_db.connection());
    if (!execWith(q, QStringLiteral("SELECT l.id, l.lap_no, l.time_ms, l.valid, l.invalid_reason, "
                                    "       (SELECT group_concat(time_ms, ',') FROM "
                                    "          (SELECT time_ms FROM lap_sectors ls WHERE ls.lap_id = l.id ORDER BY sector_no)) "
                                    "FROM laps l WHERE l.session_id = ? ORDER BY l.lap_no"),
                  {sessionId}, m_error))
        return rows;
    while (q.next()) {
        LapRow r;
        r.id = q.value(0).toLongLong();
        r.lapNo = q.value(1).toInt();
        r.timeMs = q.value(2).toInt();
        r.valid = q.value(3).toBool();
        r.invalidReason = q.value(4).toString();
        const QString sectors = q.value(5).toString();
        if (!sectors.isEmpty()) {
            for (const QString &s : sectors.split(QLatin1Char(',')))
                r.sectorsMs.append(s.toInt());
        }
        rows.append(r);
    }
    return rows;
}

std::optional<LapSamples> SessionStore::samples(qint64 lapId) const
{
    QSqlQuery q(m_db.connection());
    if (!execWith(q, QStringLiteral("SELECT format, step_m, sample_count, data FROM lap_samples WHERE lap_id = ?"),
                  {lapId}, m_error)
        || !q.next())
        return std::nullopt;
    return LapSamples::decode(q.value(0).toInt(), q.value(1).toFloat(), q.value(2).toInt(), q.value(3).toByteArray());
}

std::optional<PersonalBest> SessionStore::personalBest(const QString &carId, qint64 layoutId) const
{
    QSqlQuery q(m_db.connection());
    if (!execWith(q, QStringLiteral("SELECT lap_id, time_ms FROM v_personal_best WHERE car_id = ? AND track_layout_id = ?"),
                  {carId, layoutId}, m_error)
        || !q.next())
        return std::nullopt;
    return PersonalBest{q.value(0).toLongLong(), q.value(1).toInt()};
}

std::optional<int> SessionStore::theoreticalBest(const QString &carId, qint64 layoutId) const
{
    QSqlQuery q(m_db.connection());
    if (!execWith(q, QStringLiteral("SELECT time_ms FROM v_theoretical_best WHERE car_id = ? AND track_layout_id = ?"),
                  {carId, layoutId}, m_error)
        || !q.next())
        return std::nullopt;
    return q.value(0).toInt();
}

QList<int> SessionStore::bestSectors(const QString &carId, qint64 layoutId) const
{
    QList<int> out;
    QSqlQuery q(m_db.connection());
    if (!execWith(q, QStringLiteral("SELECT time_ms FROM v_best_sectors WHERE car_id = ? AND track_layout_id = ? "
                                    "ORDER BY sector_no"),
                  {carId, layoutId}, m_error))
        return out;
    while (q.next())
        out.append(q.value(0).toInt());
    return out;
}

std::optional<qint64> SessionStore::layoutId(const QString &trackId, const QString &layout) const
{
    QSqlQuery q(m_db.connection());
    if (!execWith(q, QStringLiteral("SELECT id FROM track_layouts WHERE track_id = ? AND layout = ?"),
                  {trackId, layout}, m_error)
        || !q.next())
        return std::nullopt;
    return q.value(0).toLongLong();
}

std::optional<qint64> SessionStore::cornerId(qint64 layoutId, int cornerNo) const
{
    QSqlQuery q(m_db.connection());
    if (!execWith(q, QStringLiteral("SELECT id FROM corners WHERE track_layout_id = ? AND corner_no = ?"),
                  {layoutId, cornerNo}, m_error)
        || !q.next())
        return std::nullopt;
    return q.value(0).toLongLong();
}

std::optional<SessionDetail> SessionStore::sessionDetail(qint64 sessionId) const
{
    const auto summary = session(sessionId);
    if (!summary)
        return std::nullopt;
    QSqlQuery q(m_db.connection());
    if (!execWith(q, QStringLiteral("SELECT t.track_id, t.layout, t.length_m, c.car_class, s.weather, s.air_temp_c, "
                                    "s.road_temp_c, s.grip, s.tyre_compound, s.fuel_start_l, s.abs_setting, s.tc_setting, "
                                    "s.car_count, s.position_start, s.position_finish "
                                    "FROM sessions s JOIN cars c ON c.car_id = s.car_id "
                                    "JOIN track_layouts t ON t.id = s.track_layout_id WHERE s.id = ?"),
                  {sessionId}, m_error)
        || !q.next())
        return std::nullopt;
    SessionDetail d;
    d.summary = *summary;
    d.trackId = q.value(0).toString();
    d.layout = q.value(1).toString();
    d.lengthM = q.value(2).toDouble();
    d.carClass = q.value(3).toString();
    d.weather = q.value(4).toString();
    d.airTempC = optValue<double>(q.value(5));
    d.roadTempC = optValue<double>(q.value(6));
    d.grip = optValue<double>(q.value(7));
    d.tyreCompound = q.value(8).toString();
    d.fuelStartL = optValue<double>(q.value(9));
    d.absSetting = optValue<double>(q.value(10));
    d.tcSetting = optValue<double>(q.value(11));
    d.carCount = optValue<int>(q.value(12));
    d.positionStart = optValue<int>(q.value(13));
    d.positionFinish = optValue<int>(q.value(14));
    return d;
}

QList<CornerResultRow> SessionStore::cornerResults(qint64 lapId) const
{
    QList<CornerResultRow> rows;
    QSqlQuery q(m_db.connection());
    if (!execWith(q, QStringLiteral("SELECT c.corner_no, c.name, c.start_pos, cr.time_lost_ms, cr.brake_point_m, "
                                    "cr.peak_brake, cr.min_speed_kmh, cr.min_speed_at_m, cr.throttle_point_m, "
                                    "cr.full_throttle_s, cr.coast_s, cr.lockup, cr.wheelspin, cr.cause, cr.time_ms, c.end_pos "
                                    "FROM corner_results cr JOIN corners c ON c.id = cr.corner_id "
                                    "WHERE cr.lap_id = ? ORDER BY c.start_pos"),
                  {lapId}, m_error))
        return rows;
    while (q.next()) {
        CornerResultRow row;
        row.result.cornerNo = q.value(0).toInt();
        row.cornerName = q.value(1).toString();
        row.startPos = q.value(2).toDouble();
        row.result.timeLostMs = q.value(3).toInt();
        row.result.brakePointM = optValue<double>(q.value(4));
        row.result.peakBrake = optValue<double>(q.value(5));
        row.result.minSpeedKmh = optValue<double>(q.value(6));
        row.result.minSpeedAtM = optValue<double>(q.value(7));
        row.result.throttlePointM = optValue<double>(q.value(8));
        row.result.fullThrottleS = optValue<double>(q.value(9));
        row.result.coastS = optValue<double>(q.value(10));
        row.result.lockup = q.value(11).toBool();
        row.result.wheelspin = q.value(12).toBool();
        row.result.cause = q.value(13).toString();
        row.result.timeMs = optValue<int>(q.value(14));
        row.endPos = q.value(15).toDouble();
        rows.append(row);
    }
    return rows;
}

QList<CornerTimeRow> SessionStore::cornerTimes(qint64 sessionId) const
{
    QList<CornerTimeRow> rows;
    QSqlQuery q(m_db.connection());
    if (!execWith(q, QStringLiteral("SELECT cr.lap_id, c.corner_no, cr.time_ms "
                                    "FROM corner_results cr JOIN laps l ON l.id = cr.lap_id "
                                    "JOIN corners c ON c.id = cr.corner_id "
                                    "WHERE l.session_id = ? AND cr.time_ms IS NOT NULL"),
                  {sessionId}, m_error))
        return rows;
    while (q.next())
        rows.append({q.value(0).toLongLong(), q.value(1).toInt(), q.value(2).toInt()});
    return rows;
}

QList<TyreLap> SessionStore::tyres(qint64 lapId) const
{
    QList<TyreLap> rows;
    QSqlQuery q(m_db.connection());
    if (!execWith(q, QStringLiteral("SELECT wheel, core_avg_c, core_max_c, inner_avg_c, mid_avg_c, outer_avg_c, psi_avg, "
                                    "wear_end FROM lap_tyres WHERE lap_id = ? "
                                    "ORDER BY CASE wheel WHEN 'FL' THEN 0 WHEN 'FR' THEN 1 WHEN 'RL' THEN 2 ELSE 3 END"),
                  {lapId}, m_error))
        return rows;
    while (q.next()) {
        TyreLap t;
        t.wheel = q.value(0).toString();
        t.coreAvgC = q.value(1).toDouble();
        t.coreMaxC = q.value(2).toDouble();
        t.innerAvgC = optValue<double>(q.value(3));
        t.midAvgC = optValue<double>(q.value(4));
        t.outerAvgC = optValue<double>(q.value(5));
        t.psiAvg = q.value(6).toDouble();
        t.wearEnd = optValue<double>(q.value(7));
        rows.append(t);
    }
    return rows;
}

std::optional<double> SessionStore::lapFuel(qint64 lapId) const
{
    QSqlQuery q(m_db.connection());
    if (!execWith(q, QStringLiteral("SELECT fuel_used_l FROM laps WHERE id = ?"), {lapId}, m_error) || !q.next())
        return std::nullopt;
    return optValue<double>(q.value(0));
}

QList<CallRow> SessionStore::calls(qint64 sessionId) const
{
    QList<CallRow> rows;
    QSqlQuery q(m_db.connection());
    if (!execWith(q, QStringLiteral("SELECT k.id, k.lap_id, l.lap_no, c.name, k.at, k.source, k.kind, k.text, k.spoken "
                                    "FROM calls k LEFT JOIN laps l ON l.id = k.lap_id "
                                    "LEFT JOIN corners c ON c.id = k.corner_id "
                                    "WHERE k.session_id = ? ORDER BY k.at, k.id"),
                  {sessionId}, m_error))
        return rows;
    while (q.next()) {
        CallRow r;
        r.id = q.value(0).toLongLong();
        r.lapId = optValue<qint64>(q.value(1));
        r.lapNo = optValue<int>(q.value(2));
        r.cornerName = q.value(3).toString();
        r.at = q.value(4).toLongLong();
        r.source = q.value(5).toString();
        r.kind = q.value(6).toString();
        r.text = q.value(7).toString();
        r.spoken = q.value(8).toBool();
        rows.append(r);
    }
    return rows;
}

QList<LayoutChoice> SessionStore::layoutsWithSessions() const
{
    QList<LayoutChoice> rows;
    QSqlQuery q(m_db.connection());
    if (!execWith(q, QStringLiteral("SELECT t.id, t.name, count(s.id) FROM track_layouts t "
                                    "JOIN sessions s ON s.track_layout_id = t.id GROUP BY t.id ORDER BY t.name, t.id"),
                  {}, m_error))
        return rows;
    while (q.next())
        rows.append({q.value(0).toLongLong(), q.value(1).toString(), q.value(2).toInt()});
    return rows;
}

bool SessionStore::setNotes(qint64 sessionId, const QString &notes)
{
    QSqlQuery q(m_db.connection());
    if (!execWith(q, QStringLiteral("UPDATE sessions SET notes = ? WHERE id = ?"), {notes, sessionId}, m_error))
        return false;
    return q.numRowsAffected() == 1 || fail(QStringLiteral("No session %1").arg(sessionId));
}

bool SessionStore::markCallSpoken(qint64 sessionId, qint64 at, const QString &text)
{
    QSqlQuery q(m_db.connection());
    return execWith(q, QStringLiteral("UPDATE calls SET spoken = 1 WHERE session_id = ? AND at = ? AND text = ?"),
                    {sessionId, at, text}, m_error);
}

namespace {

void incrementalVacuum(const QSqlDatabase &db)
{
    QSqlQuery vacuum(db);
    if (vacuum.exec(QStringLiteral("PRAGMA incremental_vacuum"))) {
        while (vacuum.next()) {
        }
    }
}

} // namespace

bool SessionStore::deleteSession(qint64 sessionId)
{
    QSqlQuery q(m_db.connection());
    if (!execWith(q, QStringLiteral("DELETE FROM sessions WHERE id = ?"), {sessionId}, m_error))
        return false;
    if (q.numRowsAffected() != 1)
        return fail(QStringLiteral("No session %1").arg(sessionId));
    q.finish();
    incrementalVacuum(m_db.connection());
    return true;
}

int SessionStore::deleteAllSessions()
{
    QSqlQuery q(m_db.connection());
    if (!execWith(q, QStringLiteral("DELETE FROM sessions"), {}, m_error))
        return -1;
    const int n = q.numRowsAffected();
    q.finish();
    incrementalVacuum(m_db.connection());
    return n;
}

QJsonObject SessionStore::historyBlock(const QString &carId, qint64 layoutId) const
{
    QJsonObject history;
    QSqlQuery q(m_db.connection());

    QJsonObject driver;
    if (execWith(q, QStringLiteral("SELECT display_name, experience, notes FROM driver_profile WHERE id = 1"), {}, m_error)
        && q.next()) {
        driver.insert(QStringLiteral("name"), q.value(0).toString());
        driver.insert(QStringLiteral("experience"), q.value(1).toString());
        driver.insert(QStringLiteral("notes"), q.value(2).toString());
    }
    history.insert(QStringLiteral("driver"), driver);

    // Active goals that apply here: no car or this car, no layout or this layout.
    QJsonArray goals;
    if (execWith(q, QStringLiteral("SELECT g.focus, g.title, g.detail, c.name FROM goals g "
                                   "LEFT JOIN corners c ON c.id = g.corner_id "
                                   "WHERE g.status = 'active' AND (g.car_id IS NULL OR g.car_id = ?) "
                                   "AND (g.track_layout_id IS NULL OR g.track_layout_id = ?) ORDER BY g.created_at"),
                 {carId, layoutId}, m_error)) {
        while (q.next()) {
            QJsonObject g{{QStringLiteral("focus"), q.value(0).toString()},
                          {QStringLiteral("title"), q.value(1).toString()}};
            if (!q.value(2).toString().isEmpty())
                g.insert(QStringLiteral("detail"), q.value(2).toString());
            if (!q.value(3).isNull())
                g.insert(QStringLiteral("corner"), q.value(3).toString());
            goals.append(g);
        }
    }
    history.insert(QStringLiteral("goals"), goals);

    QJsonObject combo;
    if (execWith(q, QStringLiteral("SELECT count(DISTINCT s.id), count(l.id) FROM sessions s "
                                   "LEFT JOIN laps l ON l.session_id = s.id WHERE s.car_id = ? AND s.track_layout_id = ?"),
                 {carId, layoutId}, m_error)
        && q.next()) {
        combo.insert(QStringLiteral("sessions"), q.value(0).toInt());
        combo.insert(QStringLiteral("laps"), q.value(1).toInt());
    }
    if (const auto pb = personalBest(carId, layoutId))
        combo.insert(QStringLiteral("personal_best_ms"), pb->timeMs);
    if (const auto tb = theoreticalBest(carId, layoutId))
        combo.insert(QStringLiteral("theoretical_best_ms"), *tb);
    if (execWith(q, QStringLiteral("SELECT s.started_at, "
                                   "  (SELECT min(time_ms) FROM laps WHERE session_id = s.id AND valid = 1), "
                                   "  (SELECT count(*) FROM laps WHERE session_id = s.id AND valid = 1) "
                                   "FROM sessions s WHERE s.car_id = ? AND s.track_layout_id = ? "
                                   "ORDER BY s.started_at DESC LIMIT 1"),
                 {carId, layoutId}, m_error)
        && q.next()) {
        QJsonObject last{{QStringLiteral("date"),
                          QDateTime::fromMSecsSinceEpoch(q.value(0).toLongLong()).date().toString(Qt::ISODate)},
                         {QStringLiteral("valid_laps"), q.value(2).toInt()}};
        if (!q.value(1).isNull())
            last.insert(QStringLiteral("best_ms"), q.value(1).toInt());
        combo.insert(QStringLiteral("last_session"), last);
    }
    history.insert(QStringLiteral("this_combo"), combo);

    QJsonArray recurring;
    const QString recent = QStringLiteral("(SELECT id FROM sessions WHERE car_id = ? AND track_layout_id = ? "
                                          "ORDER BY started_at DESC LIMIT 5)");
    if (execWith(q,
                 QStringLiteral("SELECT c.name, avg(cr.time_lost_ms), count(*), "
                                "  (SELECT cr2.cause FROM corner_results cr2 JOIN laps l2 ON l2.id = cr2.lap_id "
                                "   WHERE cr2.corner_id = cr.corner_id AND cr2.cause IS NOT NULL AND l2.session_id IN %1 "
                                "   GROUP BY cr2.cause ORDER BY count(*) DESC, cr2.cause LIMIT 1) "
                                "FROM corner_results cr JOIN laps l ON l.id = cr.lap_id "
                                "JOIN corners c ON c.id = cr.corner_id "
                                "WHERE l.session_id IN %2 GROUP BY cr.corner_id "
                                "HAVING avg(cr.time_lost_ms) > 0 ORDER BY avg(cr.time_lost_ms) DESC LIMIT 3")
                     .arg(recent, recent),
                 {carId, layoutId, carId, layoutId}, m_error)) {
        while (q.next()) {
            QJsonObject r{{QStringLiteral("corner"), q.value(0).toString()},
                          {QStringLiteral("avg_lost_s"), std::round(q.value(1).toDouble()) / 1000.0},
                          {QStringLiteral("laps"), q.value(2).toInt()}};
            if (!q.value(3).isNull())
                r.insert(QStringLiteral("main_cause"), q.value(3).toString());
            recurring.append(r);
        }
    }
    history.insert(QStringLiteral("recurring"), recurring);
    return history;
}

qint64 SessionStore::databaseSizeBytes() const
{
    QSqlQuery q(m_db.connection());
    if (q.exec(QStringLiteral("SELECT page_count * page_size FROM pragma_page_count(), pragma_page_size()")) && q.next())
        return q.value(0).toLongLong();
    return 0;
}

} // namespace genxrace
