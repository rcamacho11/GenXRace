// LapRecorder: resampling every 5 m, the lap split at the line, validity and sector times.
// Frames are made the way AC sends them at 60 Hz: normalizedCarPosition, iCurrentTime,
// completedLaps and iLastTime.

#include "laps/LapRecorder.h"

#include <QtTest>

#include <cmath>
#include <functional>

using genxrace::LapRecord;
using genxrace::LapRecorder;
using genxrace::LapSamples;
using genxrace::TelemetryFrame;

namespace {

constexpr double kLength = 1000.0;
constexpr double kSpeed = 50.0; // m/s, so a lap is 20 s
constexpr int kTickMs = 16;

struct Drive
{
    LapRecorder rec;
    double distance = 0;   // since the start, may exceed one lap
    int completed = 0;
    int lapStartMs = 0;
    int clockMs = 0;
    int sectorIndex = 0;
    int sectorStartMs = 0;
    int lastSectorMs = 0;
    int lastLapMs = 0;
    int countDelayTicks = 0; // AC counts the lap this many ticks after the line
    int pendingCount = -1;
    QList<LapRecord> laps;
    std::function<void(TelemetryFrame &)> tweak;

    void start(double atM)
    {
        rec.reset(kLength, 3);
        distance = atM;
    }

    void tick()
    {
        const double before = distance;
        distance += kSpeed * kTickMs / 1000.0;
        clockMs += kTickMs;
        const int lapBefore = int(before / kLength);
        const int lapNow = int(distance / kLength);
        if (lapNow > lapBefore) {
            lastLapMs = clockMs - lapStartMs;
            lapStartMs = clockMs;
            lastSectorMs = clockMs - sectorStartMs;
            sectorStartMs = clockMs;
            sectorIndex = 0;
            pendingCount = countDelayTicks;
        }
        const double pos = std::fmod(distance, kLength);
        const int sector = std::min(2, int(pos / (kLength / 3)));
        if (sector != sectorIndex) {
            lastSectorMs = clockMs - sectorStartMs;
            sectorStartMs = clockMs;
            sectorIndex = sector;
        }
        if (pendingCount == 0) {
            ++completed;
            pendingCount = -1;
        } else if (pendingCount > 0) {
            --pendingCount;
        }

        TelemetryFrame f;
        f.status = 2;
        f.physicsPacket = clockMs;
        f.normPos = float(pos / kLength);
        f.completedLaps = completed;
        f.currentTimeMs = clockMs - lapStartMs;
        f.lastTimeMs = lastLapMs;
        f.sectorIndex = sectorIndex;
        f.lastSectorMs = lastSectorMs;
        f.speedKmh = float(kSpeed * 3.6);
        f.throttle = 1;
        f.gear = 4;
        f.rpm = 7000;
        for (int w = 0; w < 4; ++w) {
            f.tyreCoreC[w] = 85;
            f.psi[w] = 27.5f;
            f.wear[w] = 0.97f;
            f.tyreInnerC[w] = 88;
            f.tyreMidC[w] = 85;
            f.tyreOuterC[w] = 82;
        }
        f.x = float(pos);
        f.fuelL = float(50 - distance / 1000.0);
        if (tweak)
            tweak(f);
        if (auto lap = rec.addFrame(f, clockMs))
            laps.append(*lap);
    }

    void driveTo(double totalM)
    {
        while (distance < totalM)
            tick();
    }
};

} // namespace

class TestLaps : public QObject
{
    Q_OBJECT

private slots:
    void fullLapIsSampledEvery5Metres()
    {
        Drive d;
        d.start(0.2);
        d.driveTo(2 * kLength + 50);
        QCOMPARE(d.laps.size(), 2);
        const LapRecord &lap = d.laps.at(1);
        QVERIFY2(lap.valid, qPrintable(lap.invalidReason));
        QCOMPARE(lap.lapNo, 2);
        QCOMPARE(lap.samples.sampleCount(), 201);
        QCOMPARE(lap.timeMs, 20000);
        // Lap time along the lap rises steadily from about 0 to about the lap time.
        const float first = lap.samples.value(LapSamples::LapTimeMs, 0);
        const float last = lap.samples.value(LapSamples::LapTimeMs, 200);
        QVERIFY2(first < 50, qPrintable(QString::number(first)));
        QVERIFY2(std::abs(last - 20000) < 100, qPrintable(QString::number(last)));
        for (int i = 1; i < 201; ++i)
            QVERIFY2(lap.samples.value(LapSamples::LapTimeMs, i) >= lap.samples.value(LapSamples::LapTimeMs, i - 1), qPrintable(QString::number(i)));
        // Position x follows distance, so each point sits 5 m further on.
        QVERIFY(std::abs(lap.samples.value(LapSamples::PosX, 100) - 500) < 1);
        QCOMPARE(lap.samples.value(LapSamples::Speed, 50), float(kSpeed * 3.6));
    }

    void sectorsComeFromAcAndAddUp()
    {
        Drive d;
        d.start(0.2);
        d.driveTo(2 * kLength + 50);
        const LapRecord &lap = d.laps.at(1);
        QCOMPARE(lap.sectorsMs.size(), 3);
        int sum = 0;
        for (int s : lap.sectorsMs)
            sum += s;
        QCOMPARE(sum, lap.timeMs);
    }

    void lapWrapAtStartLineKeepsDistance()
    {
        // AC counts the lap a few ticks after the position wraps.
        Drive d;
        d.countDelayTicks = 3;
        d.start(0.2);
        d.driveTo(3 * kLength + 100);
        QCOMPARE(d.laps.size(), 3);
        const LapRecord &lap = d.laps.at(1);
        QVERIFY(lap.valid);
        QVERIFY(std::abs(lap.samples.value(LapSamples::PosX, 199) - 995) < 1);
        QVERIFY(std::abs(lap.samples.value(LapSamples::PosX, 1) - 5) < 1);
    }

    void outLapIsNotCounted()
    {
        Drive d;
        d.start(600); // joined part way round, as when leaving the pits
        d.driveTo(kLength + 100);
        QCOMPARE(d.laps.size(), 1);
        QVERIFY(!d.laps.first().valid);
        QCOMPARE(d.laps.first().invalidReason, QStringLiteral("incomplete"));
    }

    void invalidReasons_data()
    {
        QTest::addColumn<QString>("reason");
        QTest::newRow("tyres_out") << "tyres_out";
        QTest::newRow("pit_lane") << "pit_lane";
    }

    void invalidReasons()
    {
        QFETCH(QString, reason);
        Drive d;
        d.start(0.2);
        d.tweak = [&](TelemetryFrame &f) {
            const double pos = f.normPos * kLength;
            if (d.completed == 1 && pos > 400 && pos < 420) {
                if (reason == QLatin1String("tyres_out"))
                    f.tyresOut = 3;
                else
                    f.inPitLane = true;
            }
        };
        d.driveTo(2 * kLength + 50);
        QCOMPARE(d.laps.size(), 2);
        QVERIFY(d.laps.at(0).valid);
        QVERIFY(!d.laps.at(1).valid);
        QCOMPARE(d.laps.at(1).invalidReason, reason);
    }

    void twoTyresOffIsStillValid()
    {
        Drive d;
        d.start(0.2);
        d.tweak = [&](TelemetryFrame &f) {
            if (d.completed == 1)
                f.tyresOut = 2;
        };
        d.driveTo(2 * kLength + 50);
        QVERIFY(d.laps.at(1).valid);
    }

    void tyresAndFuelPerLap()
    {
        Drive d;
        d.start(0.2);
        d.driveTo(2 * kLength + 50);
        const LapRecord &lap = d.laps.at(1);
        QCOMPARE(lap.tyres.size(), 4);
        QCOMPARE(lap.tyres.first().wheel, QStringLiteral("FL"));
        QCOMPARE(lap.tyres.first().coreAvgC, 85.0);
        QVERIFY(std::abs(lap.tyres.first().psiAvg - 27.5) < 1e-4);
        QVERIFY(lap.fuelUsedL);
        QVERIFY(std::abs(*lap.fuelUsedL - 1.0) < 0.01);
    }

    void pauseDoesNotBreakTheLap()
    {
        Drive d;
        d.start(0.2);
        d.tweak = [&](TelemetryFrame &f) {
            const double pos = f.normPos * kLength;
            if (d.completed == 1 && pos > 300 && pos < 310)
                f.status = 3; // paused
        };
        d.driveTo(2 * kLength + 50);
        QVERIFY(d.laps.at(1).valid);
    }

    void restartStartsOver()
    {
        Drive d;
        d.start(0.2);
        d.driveTo(kLength + 50);
        QCOMPARE(d.laps.size(), 1);
        d.completed = 0; // the session was restarted
        d.distance = 0.2;
        d.lapStartMs = d.clockMs;
        d.driveTo(kLength + 50);
        QCOMPARE(d.laps.size(), 2);
        QCOMPARE(d.laps.at(1).lapNo, 1);
    }
};

QTEST_GUILESS_MAIN(TestLaps)
#include "tst_laps.moc"
