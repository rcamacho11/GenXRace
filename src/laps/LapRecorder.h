#pragma once

#include "store/SessionStore.h"
#include "telemetry/TelemetryFrame.h"

#include <QList>

#include <algorithm>
#include <optional>

namespace genxrace {

// Turns telemetry ticks into laps sampled every 5 m from the start line (docs/backend.md).
//
// - Distance is normalizedCarPosition times the track length. When the position jumps from near
//   1 to near 0 the car crossed the line; the samples gathered so far belong to the lap AC counts
//   on this tick or the next few (the two do not always land on the same tick).
// - Lap and sector times come from AC (iLastTime, lastSectorTime), never from our own clock.
// - A lap is invalid when more than two tyres were off at any point (AC's cut rule), when it
//   touched the pit lane, or when it did not start at the line (an out lap, or joined late).
class LapRecorder
{
public:
    LapRecorder() = default;

    // Starts over for a session on a track of this length with this many sectors.
    void reset(double trackLengthM, int sectorCount);

    // Feeds one tick. Returns a finished lap when AC counted one and the line was crossed.
    std::optional<LapRecord> addFrame(const TelemetryFrame &f, qint64 nowMs);

    // The lap being driven, counted from 1.
    int currentLapNo() const { return m_completed + 1; }
    // Distance from the line on the lap being driven, in metres.
    double positionM() const { return m_lastPos; }
    // Samples of the lap being driven, filled up to filled() points.
    const LapSamples &current() const { return m_lap.samples; }
    int filled() const { return m_lap.filled; }
    bool currentLapClean() const { return !m_lap.cut && !m_lap.pit && m_lap.startedAtLine; }

    double trackLengthM() const { return m_length; }
    int sampleCount() const;

private:
    struct Accum
    {
        double sum = 0;
        double max = -1e9;
        int n = 0;
        void add(double v)
        {
            sum += v;
            max = std::max(max, v);
            ++n;
        }
        double avg() const { return n ? sum / n : 0; }
    };

    struct LapState
    {
        LapSamples samples;
        int filled = 0;
        bool startedAtLine = false;
        bool cut = false;
        bool pit = false;
        float fuelStart = 0;
        float fuelEnd = 0;
        QList<int> sectors;
        int lastSectorIndex = 0;
        Accum core[4], inner[4], mid[4], outer[4], psi[4];
        float wearEnd[4] = {1, 1, 1, 1};
    };

    LapState newLap(bool atLine, float fuel) const;
    void track(LapState &lap, const TelemetryFrame &f);
    // Writes the 5 m points in (fromM, toM] by interpolating between frames a and b, whose
    // distances are aM and bM and lap times aTime and bTime.
    void sample(LapState &lap, const TelemetryFrame &a, double aM, double aTime, const TelemetryFrame &b,
                double bM, double bTime, double fromM, double toM);
    LapRecord finish(LapState &lap, int lapNo, int timeMs, qint64 nowMs) const;

    double m_length = 0;
    int m_sectorCount = 3;
    bool m_started = false;
    int m_completed = 0;

    LapState m_lap;
    double m_lastPos = 0;
    TelemetryFrame m_prev;
    bool m_havePrev = false;

    // The line was crossed but AC has not counted the lap yet, or the other way round.
    std::optional<LapState> m_pending;
    qint64 m_pendingAt = 0;
    std::optional<int> m_countedTimeMs;
    qint64 m_countedAt = 0;
};

} // namespace genxrace
