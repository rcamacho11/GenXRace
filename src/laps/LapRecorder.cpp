#include "laps/LapRecorder.h"

#include <cmath>

namespace genxrace {

namespace {

// How far from the line a lap may start and still count as started at the line.
constexpr double kLineToleranceM = 40.0;
// A crossing and AC's lap count further apart than this are not the same lap.
constexpr qint64 kPairWindowMs = 4000;

const char *const kWheels[4] = {"FL", "FR", "RL", "RR"};

float lerp(float a, float b, double t)
{
    return float(a + (b - a) * t);
}

} // namespace

void LapRecorder::reset(double trackLengthM, int sectorCount)
{
    m_length = trackLengthM;
    m_sectorCount = std::max(1, sectorCount);
    m_started = false;
    m_completed = 0;
    m_lap = LapState();
    m_lastPos = 0;
    m_havePrev = false;
    m_pending.reset();
    m_countedTimeMs.reset();
}

int LapRecorder::sampleCount() const
{
    return m_length > 0 ? int(std::floor(m_length / LapSamples::kStepM)) + 1 : 0;
}

LapRecorder::LapState LapRecorder::newLap(bool atLine, float fuel) const
{
    LapState lap;
    lap.samples = LapSamples(sampleCount());
    lap.startedAtLine = atLine;
    lap.fuelStart = fuel;
    lap.fuelEnd = fuel;
    return lap;
}

void LapRecorder::track(LapState &lap, const TelemetryFrame &f)
{
    if (f.tyresOut > 2)
        lap.cut = true;
    if (f.inPitLane || f.inPit)
        lap.pit = true;
    lap.fuelEnd = f.fuelL;
    for (int w = 0; w < 4; ++w) {
        lap.core[w].add(f.tyreCoreC[w]);
        lap.inner[w].add(f.tyreInnerC[w]);
        lap.mid[w].add(f.tyreMidC[w]);
        lap.outer[w].add(f.tyreOuterC[w]);
        lap.psi[w].add(f.psi[w]);
        lap.wearEnd[w] = f.wear[w];
    }
    if (f.sectorIndex != lap.lastSectorIndex) {
        // Into the next sector: lastSectorTime is the one just finished. Into sector 0 is the
        // line, whose last sector is worked out from the lap time instead.
        if (f.sectorIndex == lap.lastSectorIndex + 1 && f.lastSectorMs > 0)
            lap.sectors.append(f.lastSectorMs);
        lap.lastSectorIndex = f.sectorIndex;
    }
}

void LapRecorder::sample(LapState &lap, const TelemetryFrame &a, double aM, double aTime, const TelemetryFrame &b,
                         double bM, double bTime, double fromM, double toM)
{
    const int count = lap.samples.sampleCount();
    if (count == 0 || bM <= aM)
        return;
    int k = int(std::floor(fromM / LapSamples::kStepM)) + 1;
    if (fromM < 0)
        k = 0;
    for (; k < count; ++k) {
        const double d = k * double(LapSamples::kStepM);
        if (d > toM + 1e-6)
            break;
        const double t = std::clamp((d - aM) / (bM - aM), 0.0, 1.0);
        LapSamples &s = lap.samples;
        s.set(LapSamples::Speed, k, lerp(a.speedKmh, b.speedKmh, t));
        s.set(LapSamples::Throttle, k, lerp(a.throttle, b.throttle, t));
        s.set(LapSamples::Brake, k, lerp(a.brake, b.brake, t));
        s.set(LapSamples::Steering, k, lerp(a.steerDeg, b.steerDeg, t));
        s.set(LapSamples::Gear, k, float(t < 0.5 ? a.gear : b.gear));
        s.set(LapSamples::Rpm, k, lerp(a.rpm, b.rpm, t));
        for (int w = 0; w < 4; ++w) {
            s.set(LapSamples::TyreTempFL + w, k, lerp(a.tyreCoreC[w], b.tyreCoreC[w], t));
            s.set(LapSamples::PsiFL + w, k, lerp(a.psi[w], b.psi[w], t));
            s.set(LapSamples::SlipFL + w, k, lerp(a.slip[w], b.slip[w], t));
        }
        s.set(LapSamples::PosX, k, lerp(a.x, b.x, t));
        s.set(LapSamples::PosZ, k, lerp(a.z, b.z, t));
        s.set(LapSamples::LapTimeMs, k, float(aTime + (bTime - aTime) * t));
        if (lap.filled == 0 && k > 0) {
            // The first points before the car's first tick (a lap joined part way, or the first
            // few metres after the grid) copy the first point, so the lap still draws.
            for (int j = 0; j < k; ++j) {
                for (int c = 0; c < LapSamples::kChannels; ++c)
                    s.set(c, j, s.value(c, k));
            }
        }
        lap.filled = std::max(lap.filled, k + 1);
    }
}

std::optional<LapRecord> LapRecorder::addFrame(const TelemetryFrame &f, qint64 nowMs)
{
    if (m_length <= 0)
        return std::nullopt;
    // Paused, replay or menu: nothing moves. Interpolation restarts after it.
    if (f.status != 2) {
        m_havePrev = false;
        return std::nullopt;
    }

    const double pos = std::clamp(double(f.normPos), 0.0, 1.0) * m_length;

    if (!m_started) {
        m_started = true;
        m_completed = f.completedLaps;
        m_lap = newLap(pos < kLineToleranceM, f.fuelL);
        m_lastPos = pos;
        m_prev = f;
        m_havePrev = true;
        track(m_lap, f);
        return std::nullopt;
    }

    // A new session in the same AC session (restart): the counter goes back.
    if (f.completedLaps < m_completed) {
        const double length = m_length;
        const int sectors = m_sectorCount;
        reset(length, sectors);
        return addFrame(f, nowMs);
    }

    std::optional<LapRecord> done;

    if (m_havePrev) {
        const double prevPos = m_lastPos;
        const bool wrapped = m_prev.normPos > 0.75f && f.normPos < 0.25f;
        if (wrapped) {
            // The tail of the old lap runs to the line; the new lap starts at it. Lap time at
            // the points is carried on from each side at the speed between the two ticks.
            const double span = (m_length - prevPos) + pos;
            const double v = std::max(1.0, (m_prev.speedKmh + f.speedKmh) / 2 / 3.6);
            const double prevT = m_prev.currentTimeMs;
            sample(m_lap, m_prev, prevPos, prevT, f, prevPos + span, prevT + span / v * 1000.0, prevPos,
                   m_length);
            m_pending = m_lap;
            m_pendingAt = nowMs;
            m_lap = newLap(true, f.fuelL);
            const double headT = std::max(0.0, f.currentTimeMs - pos / v * 1000.0);
            sample(m_lap, m_prev, pos - span, headT - (m_length - prevPos) / v * 1000.0, f, pos,
                   f.currentTimeMs, -1, pos);
        } else if (pos >= prevPos) {
            sample(m_lap, m_prev, prevPos, m_prev.currentTimeMs, f, pos, f.currentTimeMs, prevPos, pos);
        } else if (prevPos - pos > 50) {
            // Jumped backwards without crossing the line: back to the pits, or a reset.
            m_lap.pit = true;
        }
    } else if (m_lap.filled == 0 && pos < kLineToleranceM) {
        m_lap.startedAtLine = true;
    }
    track(m_lap, f);

    // AC counted a lap.
    if (f.completedLaps > m_completed) {
        m_completed = f.completedLaps;
        if (m_pending) {
            done = finish(*m_pending, m_completed, f.lastTimeMs, nowMs);
            m_pending.reset();
        } else {
            m_countedTimeMs = f.lastTimeMs;
            m_countedAt = nowMs;
        }
    }
    // The line came after the count.
    if (m_pending && m_countedTimeMs) {
        done = finish(*m_pending, m_completed, *m_countedTimeMs, nowMs);
        m_pending.reset();
        m_countedTimeMs.reset();
    }
    // A crossing AC never counted (or a count with no crossing) is not a lap.
    if (m_pending && nowMs - m_pendingAt > kPairWindowMs)
        m_pending.reset();
    if (m_countedTimeMs && nowMs - m_countedAt > kPairWindowMs)
        m_countedTimeMs.reset();

    m_lastPos = pos;
    m_prev = f;
    m_havePrev = true;
    return done;
}

LapRecord LapRecorder::finish(LapState &lap, int lapNo, int timeMs, qint64 nowMs) const
{
    LapRecord r;
    r.lapNo = lapNo;
    r.timeMs = timeMs;
    r.completedAt = nowMs;

    const int count = lap.samples.sampleCount();
    // The last few points before the line can be missing when ticks are far apart.
    if (lap.filled > 0) {
        for (int k = lap.filled; k < count; ++k) {
            for (int c = 0; c < LapSamples::kChannels; ++c)
                lap.samples.set(c, k, lap.samples.value(c, lap.filled - 1));
        }
    }
    const bool complete = lap.startedAtLine && count > 0 && lap.filled >= count - 2;

    if (lap.pit) {
        r.valid = false;
        r.invalidReason = QStringLiteral("pit_lane");
    } else if (lap.cut) {
        r.valid = false;
        r.invalidReason = QStringLiteral("tyres_out");
    } else if (!complete || timeMs <= 0) {
        r.valid = false;
        r.invalidReason = QStringLiteral("incomplete");
    }

    QList<int> sectors = lap.sectors;
    if (sectors.size() == m_sectorCount - 1 && timeMs > 0) {
        int sum = 0;
        for (int s : sectors)
            sum += s;
        if (timeMs - sum > 0)
            sectors.append(timeMs - sum);
    }
    if (sectors.size() == m_sectorCount)
        r.sectorsMs = sectors;

    const double used = lap.fuelStart - lap.fuelEnd;
    if (used > 0 && used < 50)
        r.fuelUsedL = used;

    for (int w = 0; w < 4; ++w) {
        if (lap.core[w].n == 0)
            continue;
        TyreLap t;
        t.wheel = QString::fromLatin1(kWheels[w]);
        t.coreAvgC = lap.core[w].avg();
        t.coreMaxC = lap.core[w].max;
        t.innerAvgC = lap.inner[w].avg();
        t.midAvgC = lap.mid[w].avg();
        t.outerAvgC = lap.outer[w].avg();
        t.psiAvg = lap.psi[w].avg();
        t.wearEnd = lap.wearEnd[w];
        r.tyres.append(t);
    }
    r.samples = lap.samples;
    return r;
}

} // namespace genxrace
