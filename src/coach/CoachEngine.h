#pragma once

#include "coach/CornerMap.h"
#include "store/LapSamples.h"
#include "store/SessionStore.h"

#include <QHash>
#include <QMetaType>
#include <QRandomGenerator>
#include <QList>
#include <QString>

#include <optional>

namespace genxrace {

// How the coach treats a car (docs/backend.md, "thresholds are per class").
struct CoachProfile
{
    QString carClass = QStringLiteral("Race");
    bool hasAbs = false;
    bool hasTc = false;
    int maxRpm = 0; // from AC's static info; 0 when unknown, then no RPM gear calls

    // GT3, GT2, LMP and F1 cars run on downforce: no trail-braking talk in fast corners.
    bool downforce() const;
};

// What one corner of one lap measured, before it is compared with the reference.
struct CornerMetrics
{
    std::optional<double> brakePointM;
    std::optional<double> peakBrake;
    std::optional<double> releaseS;      // peak brake to off the brake
    std::optional<double> minSpeedKmh;
    std::optional<double> minSpeedAtM;
    std::optional<double> throttlePointM; // throttle past 30 percent after the apex
    std::optional<double> fullThrottleS;  // apex to full throttle
    double coastS = 0;                    // off both pedals between brake and throttle
    bool lockup = false;
    bool wheelspin = false;
    std::optional<double> windowS;        // time through the corner window
    std::optional<double> brakeSpeedKmh;  // speed where braking starts
    std::optional<int> apexGear;          // gear at the slowest point, when in gear
    std::optional<double> apexRpm;
    bool limiter = false;                 // on the limiter under power between apex and exit
    // Metres from the AI line towards the inside of the corner (negative: the outside), where the
    // car crossed the AI line's turn-in, apex and exit.
    std::optional<double> lineTurnInM;
    std::optional<double> lineApexM;
    std::optional<double> lineExitM;
};

// One call the coach would make, with what it is about.
struct CoachCall
{
    int cornerNo = 0;
    // brake_point, release, min_speed, throttle, coast, lockup, wheelspin, gear_down, gear_up,
    // line_turn_in, line_apex, line_exit
    QString cause;
    QString text;   // spoken: corner name first, one action, one number
    QString detail; // for Review and Claude: what the data shows
    int timeLostMs = 0;
};

struct CornerAnalysis
{
    CornerResult result;
    CornerMetrics metrics;
    std::optional<CoachCall> call;   // the top cause, when it is worth a call
    std::optional<CoachCall> second; // the next cause, for the Detailed setting
};

// Works out, per corner, where time went against the reference lap and turns the biggest cause
// into one call. The only place advice is decided. No state between laps; each call is said in
// one of several wordings, picked at random, so the same advice does not sound the same.
class CoachEngine
{
public:
    // A corner with less than this lost gets no call.
    static constexpr int kCallThresholdMs = 50;
    // With no best lap, gear calls come from RPM: under this share of max RPM at the apex the
    // engine is lugging (one gear lower), at this share or over it is on the limiter (one higher).
    static constexpr double kLugShare = 0.45;
    static constexpr double kLimiterShare = 0.97;

    CoachEngine() = default;

    void setCorners(const CornerMap &map) { m_map = map; }
    void setProfile(const CoachProfile &profile) { m_profile = profile; }
    const CornerMap &cornerMap() const { return m_map; }

    // Metrics of one corner. filled limits the samples that exist (a lap in progress).
    CornerMetrics measure(const LapSamples &lap, int cornerIndex, int filled = -1) const;

    // One corner against the reference (which may be empty: then only lockups and wheelspin).
    CornerAnalysis analyzeCorner(const LapSamples &lap, const LapSamples *reference, int cornerIndex,
                                 int filled = -1);

    // Every way a cause can be said, after the corner name, with its number filled in. 3 to 6 each;
    // they all give the same one action.
    static QStringList wordings(const QString &cause, const QString &number = QString());
    // Seeds the wording pick, so tests can repeat a run.
    void seedWordings(quint32 seed) { m_rng.seed(seed); }

    // Every coached corner of a finished lap.
    QList<CornerAnalysis> analyzeLap(const LapSamples &lap, const LapSamples *reference);

    // The sample window of a corner: from the braking zone in to the exit.
    std::pair<int, int> window(int cornerIndex, int sampleCount) const;

private:
    CornerMap m_map;
    CoachProfile m_profile;
    QRandomGenerator m_rng{QRandomGenerator::securelySeeded()};
};

} // namespace genxrace

Q_DECLARE_METATYPE(genxrace::CoachProfile)
