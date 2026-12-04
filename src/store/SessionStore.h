#pragma once

#include "store/LapSamples.h"

#include <QJsonObject>
#include <QMetaType>
#include <QList>
#include <QString>

#include <optional>

namespace genxrace {

class Database;

// One car as the catalog stores it (cars table).
struct CarInfo
{
    QString carId; // AC folder name, for example ks_ferrari_488_gt3
    QString name;
    QString brand;
    QString carClass; // GT3, GT4, GT2, LMP, F1, Vintage, Street, Drift, Race
};

// One track layout (track_layouts table). layout is '' when the track has one layout.
struct LayoutInfo
{
    QString trackId;
    QString layout;
    QString name;
    double lengthM = 0;
    QString country;
};

// One corner, named exactly as in sections.ini (corners table).
struct CornerInfo
{
    int cornerNo = 0;
    QString name;
    double startPos = 0;
    double endPos = 0;
    QString source = QStringLiteral("sections_ini"); // or fast_lane_ai
};

struct SessionStart
{
    CarInfo car;
    LayoutInfo layout;
    QList<CornerInfo> corners;
    QString sessionType = QStringLiteral("practice");
    qint64 startedAt = 0;
    QString weather;
    std::optional<double> airTempC;
    std::optional<double> roadTempC;
    std::optional<double> grip;
    QString tyreCompound;
    std::optional<double> fuelStartL;
    std::optional<double> absSetting;
    std::optional<double> tcSetting;
    std::optional<int> carCount;
    std::optional<int> positionStart;
    bool engineerOn = true;
    QString notes;
};

struct TyreLap
{
    QString wheel; // FL, FR, RL, RR
    double coreAvgC = 0;
    double coreMaxC = 0;
    std::optional<double> innerAvgC;
    std::optional<double> midAvgC;
    std::optional<double> outerAvgC;
    double psiAvg = 0;
    std::optional<double> wearEnd;
};

struct CornerResult
{
    int cornerNo = 0;
    int timeLostMs = 0;
    // Time through the corner window on this lap; empty for laps saved before migration 2.
    std::optional<int> timeMs;
    std::optional<double> brakePointM;
    std::optional<double> peakBrake;
    std::optional<double> minSpeedKmh;
    std::optional<double> minSpeedAtM;
    std::optional<double> throttlePointM;
    std::optional<double> fullThrottleS;
    std::optional<double> coastS;
    bool lockup = false;
    bool wheelspin = false;
    QString cause; // brake_point, release, min_speed, throttle, coast, lockup, wheelspin, gear_down, gear_up, line_turn_in, line_apex, line_exit, or empty
};

struct Call
{
    std::optional<int> cornerNo;
    qint64 at = 0;
    QString source; // coach, engineer, driver
    QString kind;   // call, debrief, answer, question
    QString text;
    bool spoken = false;
};

struct LapRecord
{
    int lapNo = 0;
    int timeMs = 0;
    bool valid = true;
    QString invalidReason; // tyres_out, pit_lane, incomplete; empty when valid
    std::optional<double> fuelUsedL;
    qint64 completedAt = 0;
    QList<int> sectorsMs;
    QList<TyreLap> tyres;
    LapSamples samples;
    QList<CornerResult> corners;
    QList<Call> calls;
};

struct LapRow
{
    qint64 id = 0;
    int lapNo = 0;
    int timeMs = 0;
    bool valid = true;
    QString invalidReason;
    QList<int> sectorsMs;
};

struct SessionSummary
{
    qint64 id = 0;
    QString carId;
    QString carName;
    qint64 trackLayoutId = 0;
    QString trackName;
    QString sessionType;
    qint64 startedAt = 0;
    std::optional<qint64> endedAt;
    int laps = 0;
    int validLaps = 0;
    std::optional<int> bestMs;
    bool holdsPersonalBest = false;
    bool engineerOn = true;
    QString notes;
};

struct PersonalBest
{
    qint64 lapId = 0;
    int timeMs = 0;
};

// Everything about one session that Review shows in its header and Export writes.
struct SessionDetail
{
    SessionSummary summary;
    QString trackId;
    QString layout;
    double lengthM = 0;
    QString carClass;
    QString weather;
    std::optional<double> airTempC;
    std::optional<double> roadTempC;
    std::optional<double> grip;
    QString tyreCompound;
    std::optional<double> fuelStartL;
    std::optional<double> absSetting;
    std::optional<double> tcSetting;
    std::optional<int> carCount;
    std::optional<int> positionStart;
    std::optional<int> positionFinish;
};

// One lap's time through one corner, for rating corners across a session.
struct CornerTimeRow
{
    qint64 lapId = 0;
    int cornerNo = 0;
    int timeMs = 0;
};

// A corner result as Review and Export read it, with the corner's name.
struct CornerResultRow
{
    CornerResult result;
    QString cornerName;
    double startPos = 0;
    double endPos = 0;
};

struct CallRow
{
    qint64 id = 0;
    std::optional<qint64> lapId;
    std::optional<int> lapNo;
    QString cornerName;
    qint64 at = 0;
    QString source;
    QString kind;
    QString text;
    bool spoken = false;
};

struct LayoutChoice
{
    qint64 id = 0;
    QString name;
    int sessions = 0;
};

// Writes sessions and laps, and reads them back for Sessions, Review and the Live delta.
// Never per tick: once at session start, once per lap (one transaction), once at session end.
class SessionStore
{
public:
    explicit SessionStore(Database &db);

    // Adds the car, layout and corners to the catalog if they are new, then the session row.
    std::optional<qint64> startSession(const SessionStart &start);
    // The lap with its sectors, tyres, samples, corner results and calls, all or nothing.
    std::optional<qint64> addLap(qint64 sessionId, const LapRecord &lap);
    // A call that belongs to no lap, such as a question asked in the pits.
    bool addCall(qint64 sessionId, const Call &call);
    bool endSession(qint64 sessionId, qint64 endedAt, std::optional<int> positionFinish = {});

    // Newest first. layoutId filters to one track layout.
    QList<SessionSummary> sessions(std::optional<qint64> layoutId = {}) const;
    std::optional<SessionSummary> session(qint64 sessionId) const;
    QList<LapRow> laps(qint64 sessionId) const;
    std::optional<LapSamples> samples(qint64 lapId) const;

    std::optional<PersonalBest> personalBest(const QString &carId, qint64 layoutId) const;
    std::optional<int> theoreticalBest(const QString &carId, qint64 layoutId) const;
    // Fastest valid time per sector on this car and layout, in sector order.
    QList<int> bestSectors(const QString &carId, qint64 layoutId) const;

    std::optional<qint64> layoutId(const QString &trackId, const QString &layout) const;
    std::optional<qint64> cornerId(qint64 layoutId, int cornerNo) const;

    std::optional<SessionDetail> sessionDetail(qint64 sessionId) const;
    QList<CornerResultRow> cornerResults(qint64 lapId) const;
    // Every saved corner time of every lap in the session, in one query.
    QList<CornerTimeRow> cornerTimes(qint64 sessionId) const;
    QList<TyreLap> tyres(qint64 lapId) const;
    QList<CallRow> calls(qint64 sessionId) const;
    std::optional<double> lapFuel(qint64 lapId) const;
    // Layouts that have sessions, for the Sessions filter.
    QList<LayoutChoice> layoutsWithSessions() const;

    bool setNotes(qint64 sessionId, const QString &notes);
    bool markCallSpoken(qint64 sessionId, qint64 at, const QString &text);

    // Removes the session with its laps, sectors, tyres, samples, corner results and calls
    // (ON DELETE CASCADE), then gives the space back (PRAGMA incremental_vacuum).
    bool deleteSession(qint64 sessionId);
    // Every session. The driver profile, goals and the catalog stay. Returns how many went.
    int deleteAllSessions();

    // The history block sent to Claude at session start (docs/database.md): driver, active goals,
    // this car on this layout, and the 3 corners losing most time over the last 5 sessions.
    QJsonObject historyBlock(const QString &carId, qint64 layoutId) const;

    qint64 databaseSizeBytes() const;
    QString lastError() const { return m_error; }

private:
    bool fail(const QString &message) const;

    Database &m_db;
    mutable QString m_error;
};

} // namespace genxrace

Q_DECLARE_METATYPE(genxrace::LapRecord)
