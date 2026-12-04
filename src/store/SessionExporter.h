#pragma once

#include <QJsonObject>
#include <QString>
#include <QStringList>

namespace genxrace {

class SessionStore;

// Writes sessions to a folder the driver picks (docs/database.md, "Export"). Only reads the
// database.
//
//   <date> <track> <car>.json           the session, laps, sectors, tyres, corner results, calls
//   <date> <track> <car> laps.csv       one row per lap
//   <date> <track> <car> lap <n>.csv    optional: the samples of each lap, one row per 5 m
class SessionExporter
{
public:
    explicit SessionExporter(const SessionStore &store);

    // The session as the JSON file holds it: {"format": "genxrace-session", "version": 1, ...}.
    QJsonObject sessionJson(qint64 sessionId) const;
    QString lapsCsv(qint64 sessionId) const;
    QString samplesCsv(qint64 lapId) const;

    // "2026-11-29 1405 Spa Ferrari 488 GT3", safe as a Windows file name.
    QString baseName(qint64 sessionId) const;

    // Writes one session. Returns the files written, or an empty list with error set.
    QStringList exportSession(qint64 sessionId, const QString &folder, bool withSamples, QString *error = nullptr) const;
    // Every session.
    QStringList exportAll(const QString &folder, bool withSamples, QString *error = nullptr) const;

    // Documents\GenXRace exports
    static QString defaultFolder();

private:
    const SessionStore &m_store;
};

} // namespace genxrace
