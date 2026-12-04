#include "store/SessionExporter.h"

#include "store/SessionStore.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStandardPaths>
#include <QTimeZone>

namespace genxrace {

namespace {

template <typename T>
QJsonValue optJson(const std::optional<T> &v)
{
    return v ? QJsonValue(double(*v)) : QJsonValue(QJsonValue::Null);
}

QString csvNumber(double v, int decimals)
{
    return QString::number(v, 'f', decimals);
}

QString csvOpt(const std::optional<double> &v, int decimals)
{
    return v ? csvNumber(*v, decimals) : QString();
}

bool writeText(const QString &path, const QByteArray &data, QString *error)
{
    QSaveFile f(path);
    if (!f.open(QIODevice::WriteOnly) || f.write(data) != data.size() || !f.commit()) {
        if (error)
            *error = QStringLiteral("Cannot write %1").arg(QDir::toNativeSeparators(path));
        return false;
    }
    return true;
}

const char *const kChannelNames[LapSamples::kChannels] = {
    "speed_kmh", "throttle", "brake", "steering_deg", "gear", "rpm",
    "tyre_c_fl", "tyre_c_fr", "tyre_c_rl", "tyre_c_rr",
    "psi_fl", "psi_fr", "psi_rl", "psi_rr",
    "slip_fl", "slip_fr", "slip_rl", "slip_rr",
    "x_m", "z_m", "lap_time_ms"};

} // namespace

SessionExporter::SessionExporter(const SessionStore &store)
    : m_store(store)
{
}

QString SessionExporter::defaultFolder()
{
    return QDir(QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation))
        .filePath(QStringLiteral("GenXRace exports"));
}

QString SessionExporter::baseName(qint64 sessionId) const
{
    const auto s = m_store.session(sessionId);
    if (!s)
        return QStringLiteral("session %1").arg(sessionId);
    const QString date = QDateTime::fromMSecsSinceEpoch(s->startedAt).toString(QStringLiteral("yyyy-MM-dd HHmm"));
    QString name = QStringLiteral("%1 %2 %3").arg(date, s->trackName, s->carName);
    static const QRegularExpression bad(QStringLiteral("[<>:\"/\\\\|?*\\x00-\\x1F]"));
    name.replace(bad, QStringLiteral("_"));
    return name.trimmed();
}

QJsonObject SessionExporter::sessionJson(qint64 sessionId) const
{
    const auto d = m_store.sessionDetail(sessionId);
    if (!d)
        return {};
    const SessionSummary &s = d->summary;

    QJsonObject root;
    root.insert(QStringLiteral("format"), QStringLiteral("genxrace-session"));
    root.insert(QStringLiteral("version"), 1);

    QJsonObject session{
        {QStringLiteral("id"), double(s.id)},
        {QStringLiteral("type"), s.sessionType},
        {QStringLiteral("started_at"), QDateTime::fromMSecsSinceEpoch(s.startedAt, QTimeZone::UTC).toString(Qt::ISODateWithMs)},
        {QStringLiteral("ended_at"), s.endedAt ? QJsonValue(QDateTime::fromMSecsSinceEpoch(*s.endedAt, QTimeZone::UTC).toString(Qt::ISODateWithMs))
                                               : QJsonValue(QJsonValue::Null)},
        {QStringLiteral("weather"), d->weather},
        {QStringLiteral("air_temp_c"), optJson(d->airTempC)},
        {QStringLiteral("road_temp_c"), optJson(d->roadTempC)},
        {QStringLiteral("grip"), optJson(d->grip)},
        {QStringLiteral("tyre_compound"), d->tyreCompound},
        {QStringLiteral("fuel_start_l"), optJson(d->fuelStartL)},
        {QStringLiteral("abs_setting"), optJson(d->absSetting)},
        {QStringLiteral("tc_setting"), optJson(d->tcSetting)},
        {QStringLiteral("car_count"), optJson(d->carCount)},
        {QStringLiteral("position_start"), optJson(d->positionStart)},
        {QStringLiteral("position_finish"), optJson(d->positionFinish)},
        {QStringLiteral("engineer_on"), s.engineerOn},
        {QStringLiteral("notes"), s.notes},
    };
    root.insert(QStringLiteral("session"), session);
    root.insert(QStringLiteral("car"), QJsonObject{{QStringLiteral("id"), s.carId},
                                                   {QStringLiteral("name"), s.carName},
                                                   {QStringLiteral("class"), d->carClass}});
    root.insert(QStringLiteral("track"), QJsonObject{{QStringLiteral("id"), d->trackId},
                                                     {QStringLiteral("layout"), d->layout},
                                                     {QStringLiteral("name"), s.trackName},
                                                     {QStringLiteral("length_m"), d->lengthM}});

    QJsonArray laps;
    for (const LapRow &lap : m_store.laps(sessionId)) {
        QJsonObject l{{QStringLiteral("lap"), lap.lapNo},
                      {QStringLiteral("time_ms"), lap.timeMs},
                      {QStringLiteral("valid"), lap.valid},
                      {QStringLiteral("invalid_reason"), lap.invalidReason.isEmpty() ? QJsonValue(QJsonValue::Null)
                                                                                     : QJsonValue(lap.invalidReason)},
                      {QStringLiteral("fuel_used_l"), optJson(m_store.lapFuel(lap.id))}};
        QJsonArray sectors;
        for (int ms : lap.sectorsMs)
            sectors.append(ms);
        l.insert(QStringLiteral("sectors_ms"), sectors);
        QJsonObject tyres;
        for (const TyreLap &t : m_store.tyres(lap.id)) {
            tyres.insert(t.wheel, QJsonObject{{QStringLiteral("core_avg_c"), t.coreAvgC},
                                              {QStringLiteral("core_max_c"), t.coreMaxC},
                                              {QStringLiteral("inner_avg_c"), optJson(t.innerAvgC)},
                                              {QStringLiteral("mid_avg_c"), optJson(t.midAvgC)},
                                              {QStringLiteral("outer_avg_c"), optJson(t.outerAvgC)},
                                              {QStringLiteral("psi_avg"), t.psiAvg},
                                              {QStringLiteral("wear_end"), optJson(t.wearEnd)}});
        }
        l.insert(QStringLiteral("tyres"), tyres);
        QJsonArray corners;
        for (const CornerResultRow &row : m_store.cornerResults(lap.id)) {
            const CornerResult &c = row.result;
            corners.append(QJsonObject{{QStringLiteral("corner"), row.cornerName},
                                       {QStringLiteral("time_lost_ms"), c.timeLostMs},
                                       {QStringLiteral("brake_point_m"), optJson(c.brakePointM)},
                                       {QStringLiteral("peak_brake"), optJson(c.peakBrake)},
                                       {QStringLiteral("min_speed_kmh"), optJson(c.minSpeedKmh)},
                                       {QStringLiteral("min_speed_at_m"), optJson(c.minSpeedAtM)},
                                       {QStringLiteral("throttle_point_m"), optJson(c.throttlePointM)},
                                       {QStringLiteral("full_throttle_s"), optJson(c.fullThrottleS)},
                                       {QStringLiteral("coast_s"), optJson(c.coastS)},
                                       {QStringLiteral("lockup"), c.lockup},
                                       {QStringLiteral("wheelspin"), c.wheelspin},
                                       {QStringLiteral("cause"), c.cause.isEmpty() ? QJsonValue(QJsonValue::Null)
                                                                                   : QJsonValue(c.cause)}});
        }
        l.insert(QStringLiteral("corners"), corners);
        laps.append(l);
    }
    root.insert(QStringLiteral("laps"), laps);

    QJsonArray calls;
    for (const CallRow &c : m_store.calls(sessionId)) {
        calls.append(QJsonObject{{QStringLiteral("at"), QDateTime::fromMSecsSinceEpoch(c.at, QTimeZone::UTC).toString(Qt::ISODateWithMs)},
                                 {QStringLiteral("lap"), optJson(c.lapNo)},
                                 {QStringLiteral("corner"), c.cornerName.isEmpty() ? QJsonValue(QJsonValue::Null)
                                                                                   : QJsonValue(c.cornerName)},
                                 {QStringLiteral("source"), c.source},
                                 {QStringLiteral("kind"), c.kind},
                                 {QStringLiteral("text"), c.text},
                                 {QStringLiteral("spoken"), c.spoken}});
    }
    root.insert(QStringLiteral("calls"), calls);
    return root;
}

QString SessionExporter::lapsCsv(qint64 sessionId) const
{
    const QList<LapRow> laps = m_store.laps(sessionId);
    int sectorCount = 0;
    for (const LapRow &l : laps)
        sectorCount = std::max(sectorCount, int(l.sectorsMs.size()));
    QStringList header{QStringLiteral("lap"), QStringLiteral("time_ms"), QStringLiteral("valid"),
                       QStringLiteral("invalid_reason")};
    for (int i = 1; i <= sectorCount; ++i)
        header << QStringLiteral("s%1_ms").arg(i);
    header << QStringLiteral("fuel_used_l");
    for (const char *w : {"fl", "fr", "rl", "rr"})
        header << QStringLiteral("core_avg_c_%1").arg(QLatin1String(w));
    for (const char *w : {"fl", "fr", "rl", "rr"})
        header << QStringLiteral("psi_avg_%1").arg(QLatin1String(w));

    QString out = header.join(QLatin1Char(',')) + QStringLiteral("\r\n");
    for (const LapRow &l : laps) {
        QStringList row{QString::number(l.lapNo), QString::number(l.timeMs), l.valid ? QStringLiteral("1") : QStringLiteral("0"),
                        l.invalidReason};
        for (int i = 0; i < sectorCount; ++i)
            row << (i < l.sectorsMs.size() ? QString::number(l.sectorsMs.at(i)) : QString());
        row << csvOpt(m_store.lapFuel(l.id), 3);
        const QList<TyreLap> tyres = m_store.tyres(l.id);
        QStringList temps, psi;
        for (const char *w : {"FL", "FR", "RL", "RR"}) {
            QString t, p;
            for (const TyreLap &ty : tyres) {
                if (ty.wheel == QLatin1String(w)) {
                    t = csvNumber(ty.coreAvgC, 1);
                    p = csvNumber(ty.psiAvg, 2);
                }
            }
            temps << t;
            psi << p;
        }
        row << temps << psi;
        out += row.join(QLatin1Char(',')) + QStringLiteral("\r\n");
    }
    return out;
}

QString SessionExporter::samplesCsv(qint64 lapId) const
{
    const auto samples = m_store.samples(lapId);
    if (!samples)
        return QString();
    QStringList header{QStringLiteral("distance_m")};
    for (const char *name : kChannelNames)
        header << QLatin1String(name);
    QString out = header.join(QLatin1Char(',')) + QStringLiteral("\r\n");
    for (int i = 0; i < samples->sampleCount(); ++i) {
        QStringList row{csvNumber(i * double(samples->stepM()), 1)};
        for (int c = 0; c < LapSamples::kChannels; ++c)
            row << QString::number(samples->value(c, i), 'g', 7);
        out += row.join(QLatin1Char(',')) + QStringLiteral("\r\n");
    }
    return out;
}

QStringList SessionExporter::exportSession(qint64 sessionId, const QString &folder, bool withSamples, QString *error) const
{
    QStringList written;
    if (!QDir().mkpath(folder)) {
        if (error)
            *error = QStringLiteral("Cannot create %1").arg(QDir::toNativeSeparators(folder));
        return {};
    }
    const QJsonObject json = sessionJson(sessionId);
    if (json.isEmpty()) {
        if (error)
            *error = QStringLiteral("No session %1").arg(sessionId);
        return {};
    }
    const QDir dir(folder);
    const QString base = baseName(sessionId);
    const QString jsonPath = dir.filePath(base + QStringLiteral(".json"));
    if (!writeText(jsonPath, QJsonDocument(json).toJson(QJsonDocument::Indented), error))
        return {};
    written << jsonPath;
    const QString csvPath = dir.filePath(base + QStringLiteral(" laps.csv"));
    if (!writeText(csvPath, lapsCsv(sessionId).toUtf8(), error))
        return {};
    written << csvPath;
    if (withSamples) {
        for (const LapRow &l : m_store.laps(sessionId)) {
            const QString csv = samplesCsv(l.id);
            if (csv.isEmpty())
                continue;
            const QString path = dir.filePath(base + QStringLiteral(" lap %1.csv").arg(l.lapNo));
            if (!writeText(path, csv.toUtf8(), error))
                return {};
            written << path;
        }
    }
    return written;
}

QStringList SessionExporter::exportAll(const QString &folder, bool withSamples, QString *error) const
{
    QStringList written;
    for (const SessionSummary &s : m_store.sessions()) {
        const QStringList files = exportSession(s.id, folder, withSamples, error);
        if (files.isEmpty())
            return {};
        written << files;
    }
    return written;
}

} // namespace genxrace
