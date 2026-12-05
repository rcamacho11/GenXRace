// The whole live path without Assetto Corsa: a simulated AC publishes the three shared memory
// pages (same names and layout GenXRace reads) and drives laps of Spa along the fixture AI line,
// faster than real time. The real TelemetryReader, LapRecorder, CoachEngine, AnalysisWorker and
// SessionStore run inside AppController on a temporary data folder. Claude Code, audio and input
// devices stay off. Skipped when the real AC is running, since the page names would clash.

#include "app/AppController.h"
#include "app/HudState.h"
#include "app/TrackMapData.h"
#include "app/DataPaths.h"
#include "content/FastLaneAi.h"
#include "content/SectionsIni.h"
#include "store/Database.h"
#include "store/SessionStore.h"
#include "telemetry/AcSharedMemory.h"

#include <QDirIterator>
#include <QElapsedTimer>
#include <QFile>
#include <QSettings>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest>

#include <atomic>
#include <chrono>
#include <cmath>
#include <cstring>
#include <mutex>
#include <thread>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

using namespace genxrace;

namespace {

const QString kFixtures = QStringLiteral(GENXRACE_FIXTURES "/ac");
constexpr double kTimeScale = 10.0; // simulated seconds per real second

void copyWide(wchar_t *dst, int n, const QString &s)
{
    std::memset(dst, 0, size_t(n) * sizeof(wchar_t));
    s.left(n - 1).toWCharArray(dst);
}

// A simulated Assetto Corsa: owns the three named pages and writes a frame every 16 ms.
class AcSim
{
public:
    bool create()
    {
        for (int i = 0; i < 3; ++i) {
            static const wchar_t *names[3] = {L"Local\\acpmf_physics", L"Local\\acpmf_graphics", L"Local\\acpmf_static"};
            static const DWORD sizes[3] = {sizeof(ac::Physics), sizeof(ac::Graphics), sizeof(ac::Static)};
            m_map[i] = CreateFileMappingW(INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE, 0, sizes[i], names[i]);
            if (!m_map[i])
                return false;
            m_view[i] = MapViewOfFile(m_map[i], FILE_MAP_ALL_ACCESS, 0, 0, 0);
            if (!m_view[i])
                return false;
            std::memset(m_view[i], 0, sizes[i]);
        }
        return true;
    }

    ~AcSim()
    {
        stop();
        for (int i = 0; i < 3; ++i) {
            if (m_view[i])
                UnmapViewOfFile(m_view[i]);
            if (m_map[i])
                CloseHandle(m_map[i]);
        }
    }

    void load(const FastLaneAi &ai, double lengthM)
    {
        m_length = lengthM;
        const auto &pts = ai.points();
        const double scale = lengthM / ai.lengthM();
        for (const auto &p : pts) {
            m_dist.push_back(p.distanceM * scale);
            m_speed.push_back(std::max(40.0f, p.speedKmh) / 3.6);
        }
    }

    // Lap number (1 based) on which braking for the corner at [fromM, toM] starts earlyM early.
    void setMistake(int lap, double fromM, double toM, double earlyM)
    {
        m_mistakeLap = lap;
        m_mistakeFrom = fromM;
        m_mistakeTo = toM;
        m_mistakeEarly = earlyM;
    }

    void start()
    {
        auto *s = static_cast<ac::Static *>(m_view[2]);
        copyWide(s->smVersion, 15, QStringLiteral("1.7"));
        copyWide(s->acVersion, 15, QStringLiteral("1.16"));
        copyWide(s->carModel, 33, QStringLiteral("ks_ferrari_488_gt3"));
        copyWide(s->track, 33, QStringLiteral("spa"));
        copyWide(s->trackConfiguration, 33, QString());
        copyWide(s->playerName, 33, QStringLiteral("Test"));
        s->sectorCount = 3;
        s->numCars = 1;
        s->maxRpm = 8500;
        s->maxFuel = 120;
        s->trackSPlineLength = float(m_length);
        m_running = true;
        m_thread = std::thread([this] { run(); });
    }

    void stop()
    {
        m_running = false;
        if (m_thread.joinable())
            m_thread.join();
    }

    // Back to the AC menu: status OFF.
    void toMenu() { m_menu = true; }
    int completedLaps() const { return m_completed; }

private:
    double speedAt(double d, int lap) const
    {
        auto raw = [&](double x) {
            x = std::fmod(x + m_length, m_length);
            const auto it = std::lower_bound(m_dist.begin(), m_dist.end(), x);
            const size_t i = std::min(size_t(it - m_dist.begin()), m_dist.size() - 1);
            return m_speed[i];
        };
        double v = raw(d);
        // Braking early: the speed of a point further on arrives sooner.
        if (lap == m_mistakeLap && d >= m_mistakeFrom && d <= m_mistakeTo)
            v = std::min(v, raw(d + m_mistakeEarly));
        return v;
    }

    void run()
    {
        double d = 7; // on the grid, just past the line
        double lapStartS = 0;
        double simS = 0;
        int sector = 0;
        double sectorStartS = 0;
        int lastSectorMs = 0;
        int lastLapMs = 0;
        int packet = 0;
        double prevV = speedAt(d, 1);
        float fuel = 60;
        int holdTicks = 190; // about 3 s still on the grid, as AC sits in the pits at first
        while (m_running) {
            std::this_thread::sleep_for(std::chrono::milliseconds(16));
            const double dt = holdTicks-- > 0 ? 0.0 : 0.016 * kTimeScale;
            simS += dt;
            const int lap = m_completed + 1;
            const double v = speedAt(d, lap);
            d += v * dt;
            fuel -= float(v * dt / 1000 * 0.45);
            if (d >= m_length) {
                d -= m_length;
                lastLapMs = int((simS - lapStartS) * 1000);
                lastSectorMs = int((simS - sectorStartS) * 1000);
                lapStartS = simS;
                sectorStartS = simS;
                sector = 0;
                ++m_completed;
            }
            const int nowSector = std::min(2, int(d / (m_length / 3)));
            if (nowSector != sector) {
                lastSectorMs = int((simS - sectorStartS) * 1000);
                sectorStartS = simS;
                sector = nowSector;
            }
            const double accel = dt > 0 ? (v - prevV) / dt : 0.0;
            prevV = v;

            auto *p = static_cast<ac::Physics *>(m_view[0]);
            auto *g = static_cast<ac::Graphics *>(m_view[1]);
            p->packetId = ++packet;
            p->speedKmh = dt > 0 ? float(v * 3.6) : 0.0f;
            p->gas = accel < -2 ? 0.0f : 1.0f;
            p->brake = accel < -2 ? float(std::min(1.0, -accel / 14.0)) : 0.0f;
            p->gear = 2 + std::clamp(int(v * 3.6 / 50), 0, 5);
            p->rpms = 7000;
            p->fuel = fuel;
            p->abs = 0.3f;
            p->tc = 0.2f;
            p->airTemp = 24;
            p->roadTemp = 33;
            for (int w = 0; w < 4; ++w) {
                p->tyreCoreTemperature[w] = 88;
                p->wheelsPressure[w] = 27.6f;
                p->tyreWear[w] = 97;
                p->wheelSlip[w] = 0.02f;
            }
            g->packetId = packet;
            g->status = m_menu ? ac::Off : ac::Live;
            g->session = ac::Practice;
            g->completedLaps = m_completed;
            g->iCurrentTime = int((simS - lapStartS) * 1000);
            g->iLastTime = lastLapMs;
            g->currentSectorIndex = sector;
            g->lastSectorTime = lastSectorMs;
            g->normalizedCarPosition = float(d / m_length);
            g->sessionTimeLeft = 1800000;
            g->surfaceGrip = 0.98f;
            copyWide(g->tyreCompound, 33, QStringLiteral("Slick Medium"));
        }
    }

    HANDLE m_map[3] = {};
    void *m_view[3] = {};
    std::vector<double> m_dist;
    std::vector<double> m_speed;
    double m_length = 0;
    int m_mistakeLap = -1;
    double m_mistakeFrom = 0;
    double m_mistakeTo = 0;
    double m_mistakeEarly = 0;
    std::atomic<bool> m_running{false};
    std::atomic<bool> m_menu{false};
    std::atomic<int> m_completed{0};
    std::thread m_thread;
};

// CPU time of this process so far, in milliseconds.
double processCpuMs()
{
    FILETIME created, exited, kernel, user;
    GetProcessTimes(GetCurrentProcess(), &created, &exited, &kernel, &user);
    auto ms = [](const FILETIME &f) { return (double(f.dwHighDateTime) * 4294967296.0 + f.dwLowDateTime) / 10000.0; };
    return ms(kernel) + ms(user);
}

bool acIsRunning()
{
    HANDLE h = OpenFileMappingW(FILE_MAP_READ, FALSE, L"Local\\acpmf_physics");
    if (h)
        CloseHandle(h);
    return h != nullptr;
}

bool makeInstall(const QString &root)
{
    QDirIterator it(kFixtures, QDir::Files, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        const QString src = it.next();
        const QString dst = root + QStringLiteral("/content/") + QDir(kFixtures).relativeFilePath(src);
        QDir().mkpath(QFileInfo(dst).path());
        if (!QFile::copy(src, dst))
            return false;
    }
    return true;
}

} // namespace

class TestLive : public QObject
{
    Q_OBJECT

private slots:
    // The Review track map colours: against your best this session, on valid laps.
    void trackMapRatings()
    {
        using trackmap::rate;
        QCOMPARE(rate(9812, 9812, true), QStringLiteral("fastest"));
        QCOMPARE(rate(9900, 9812, true), QStringLiteral("good"));     // 0.088 s off
        QCOMPARE(rate(9912, 9812, true), QStringLiteral("good"));     // exactly 0.10 s
        QCOMPARE(rate(9913, 9812, true), QStringLiteral("okay"));
        QCOMPARE(rate(10112, 9812, true), QStringLiteral("okay"));    // exactly 0.30 s
        QCOMPARE(rate(10113, 9812, true), QStringLiteral("bad"));
        // An invalid lap is never the fastest, even when it was quicker.
        QCOMPARE(rate(9700, 9812, false), QStringLiteral("good"));
        // Laps saved before corner times existed have nothing to compare.
        QCOMPARE(rate(std::nullopt, 9812, true), QStringLiteral("none"));
        QCOMPARE(rate(9812, std::nullopt, false), QStringLiteral("none"));
        QCOMPARE(trackmap::rateLabel(QStringLiteral("okay")), QStringLiteral("Okay"));
        QCOMPARE(trackmap::seconds(9812), QStringLiteral("9.812 s"));
        QCOMPARE(trackmap::delta(340), QStringLiteral("+0.34 s"));
        QCOMPARE(trackmap::delta(-20), QStringLiteral("-0.02 s"));
        QCOMPARE(trackmap::delta(0), QStringLiteral("0.00 s"));

        // Sector splits: where the lap time first reaches the sector's end.
        LapSamples s(11);
        for (int i = 0; i < 11; ++i)
            s.set(LapSamples::LapTimeMs, i, float(i * 1000));
        QCOMPARE(trackmap::positionAtTime(s, 3000), 0.3);
        QCOMPARE(trackmap::positionAtTime(s, 3500), 0.4);
        QCOMPARE(trackmap::positionAtTime(s, 99000), 1.0);
    }

    // The HUD (issue #13): the corner ahead, by position on the lap.
    void hudNextCorner()
    {
        HudState h;
        QCOMPARE(h.nextCorner(100), -1); // no corners
        h.setCorners({{3, QStringLiteral("Les Combes"), 2100}, {1, QStringLiteral("La Source"), 300},
                      {2, QStringLiteral("Eau Rouge"), 900}},
                     7004);
        QCOMPARE(h.corners().at(h.nextCorner(0)).name, QStringLiteral("La Source"));    // before the first
        QCOMPARE(h.corners().at(h.nextCorner(300)).name, QStringLiteral("Eau Rouge"));  // at its start: the next one
        QCOMPARE(h.corners().at(h.nextCorner(1500)).name, QStringLiteral("Les Combes")); // mid-lap, after a jump
        QCOMPARE(h.corners().at(h.nextCorner(6900)).name, QStringLiteral("La Source"));  // past the last: wraps
        h.setLastCall(1, QStringLiteral("La Source: brake later"));
        QCOMPARE(h.lastCall(1), QStringLiteral("La Source: brake later"));
        QVERIFY(h.lastCall(2).isEmpty());
        h.clearCalls();
        QVERIFY(h.lastCall(1).isEmpty());
    }

    // This lap's trace fills by distance from the line, and starts again at the next lap.
    void hudTraces()
    {
        HudState h;
        QVERIFY(!h.addFrame(0.5, 200, 1, 0)); // joined mid-lap: waits for the line
        QVERIFY(h.lapSpeed().isEmpty());
        QVERIFY(h.addFrame(0.0, 100, 1, 0));
        QVERIFY(h.addFrame(0.1, 150, 0.5f, 0.25f));
        QCOMPARE(h.lapSpeed().size(), int(0.1 * HudState::kPoints) + 1);
        QCOMPARE(h.lapSpeed().last(), 150.0f);
        QCOMPARE(h.lapThrottle().last(), 50.0f); // percent
        QCOMPARE(h.lapBrake().last(), 25.0f);
        QVERIFY(!h.addFrame(0.05, 90, 0, 1)); // backwards (a spin): ignored
        QCOMPARE(h.lapSpeed().size(), int(0.1 * HudState::kPoints) + 1);
        QVERIFY(h.addFrame(1.0, 160, 1, 0)); // the end of the lap stays in range
        QCOMPARE(h.lapSpeed().size(), HudState::kPoints);
        h.startLap();
        QVERIFY(h.lapSpeed().isEmpty());

        // No best lap: an empty reference. A best lap: kPoints, first and last samples kept.
        h.setBest(LapSamples());
        QVERIFY(h.bestSpeed().isEmpty());
        LapSamples best(1401);
        for (int i = 0; i < 1401; ++i) {
            best.set(LapSamples::Speed, i, float(i));
            best.set(LapSamples::Brake, i, 0.5f);
        }
        h.setBest(best);
        QCOMPARE(h.bestSpeed().size(), HudState::kPoints);
        QCOMPARE(h.bestSpeed().first(), 0.0f);
        QCOMPARE(h.bestSpeed().last(), 1400.0f);
        QCOMPARE(h.bestBrake().at(10), 50.0f);
    }

    // Captions: shown for as long as they are spoken (design doc, "Caption states").
    void hudCaptions()
    {
        HudState h;
        h.speakStarted(5, QStringLiteral("La Source: brake later"));
        QCOMPARE(h.engineerLine(), QStringLiteral("La Source: brake later"));
        h.speakDone(4, true, 1000); // another item: no change
        QCOMPARE(h.engineerLine(), QStringLiteral("La Source: brake later"));
        h.speakStarted(6, QStringLiteral("Eau Rouge: flat")); // replaced by a newer item
        h.speakDone(5, true, 1000);
        QCOMPARE(h.engineerLine(), QStringLiteral("Eau Rouge: flat"));
        h.speakDone(6, true, 1000); // spoken: gone at once
        QVERIFY(h.engineerLine().isEmpty());
        QCOMPARE(h.nextDeadline(), 0);

        // No voice: the line stays for its reading time.
        const QString line = QStringLiteral("Bus Stop: carry more speed to the apex");
        h.speakStarted(7, line);
        h.speakDone(7, false, 1000);
        QCOMPARE(h.engineerLine(), line);
        QCOMPARE(h.nextDeadline(), 1000 + HudState::readingMs(line));
        QVERIFY(!h.tick(1000 + HudState::readingMs(line) - 1));
        QVERIFY(h.tick(1000 + HudState::readingMs(line)));
        QVERIFY(h.engineerLine().isEmpty());
        QCOMPARE(HudState::readingMs(QStringLiteral("Box")), 3000);

        // A question is held until its answer has been spoken.
        h.questionHeard(QStringLiteral("How are my tyres?"), 10000);
        QCOMPARE(h.driverLine(), QStringLiteral("How are my tyres?"));
        h.speakStarted(8, QStringLiteral("Fronts are in the window."));
        QVERIFY(!h.tick(10000 + HudState::kAnswerWaitMs + 1)); // answering: no timeout
        QCOMPARE(h.driverLine(), QStringLiteral("How are my tyres?"));
        h.speakDone(8, true, 30000);
        QVERIFY(h.driverLine().isEmpty());
        QVERIFY(h.engineerLine().isEmpty());

        // A question with no answer goes after 15 s.
        h.questionHeard(QStringLiteral("Where am I losing time?"), 40000);
        QVERIFY(!h.tick(40000 + HudState::kAnswerWaitMs - 1));
        QVERIFY(h.tick(40000 + HudState::kAnswerWaitMs));
        QVERIFY(h.driverLine().isEmpty());

        // Race engineer off: cleared, and nothing new shows.
        h.speakStarted(9, QStringLiteral("Pouhon: smooth"));
        h.setEngineerOn(false);
        QVERIFY(h.engineerLine().isEmpty());
        h.speakStarted(10, QStringLiteral("Stavelot: brake"));
        h.questionHeard(QStringLiteral("Fuel?"), 50000);
        QVERIFY(h.engineerLine().isEmpty());
        QVERIFY(h.driverLine().isEmpty());
        h.setEngineerOn(true);
        h.speakStarted(11, QStringLiteral("Blanchimont: flat"));
        QCOMPARE(h.engineerLine(), QStringLiteral("Blanchimont: flat"));
    }

    void lapsFromSharedMemoryReachTheDatabaseAndTheCoach()
    {
        if (acIsRunning())
            QSKIP("Assetto Corsa is running; its shared memory names are in use");

        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString install = dir.filePath(QStringLiteral("ac"));
        QVERIFY(makeInstall(install));
        const DataPaths paths = DataPaths::at(dir.filePath(QStringLiteral("data")), QStringLiteral("live-test"));
        QVERIFY(paths.ensureRoot());
        {
            QSettings ini(paths.settingsFile(), QSettings::IniFormat);
            ini.setValue(QStringLiteral("ac/installPath"), install);
            ini.setValue(QStringLiteral("engineer/on"), true);
            ini.setValue(QStringLiteral("hud/on"), true);
        }

        // The corner the mistake is made in, named from the fixture.
        QFile sectionsFile(kFixtures + QStringLiteral("/tracks/spa/data/sections.ini"));
        QVERIFY(sectionsFile.open(QIODevice::ReadOnly));
        const CornerInfo first = SectionsIni::parse(sectionsFile.readAll()).first();
        const double length = 7004;

        const auto ai = FastLaneAi::readFile(kFixtures + QStringLiteral("/tracks/spa/ai/fast_lane.ai"));
        QVERIFY(ai);
        AcSim sim;
        QVERIFY(sim.create());
        sim.load(*ai, length);
        sim.setMistake(2, first.startPos * length - 300, first.endPos * length, 40);

        AppController::Options options;
        options.paths = paths;
        options.telemetry = true;
        AppController app(options);
        QSignalSpy pages(&app, &AppController::showPage);

        QCOMPARE(app.sessionCount(), 0);
        sim.start();

        // The session starts with the car and track from the install.
        QTRY_VERIFY_WITH_TIMEOUT(app.sessionCount() == 1, 5000);
        QTRY_COMPARE_WITH_TIMEOUT(app.live().value(QStringLiteral("car")).toString(), QStringLiteral("Ferrari 488 GT3"), 3000);
        QCOMPARE(app.live().value(QStringLiteral("track")).toString(), QStringLiteral("Spa"));
        QTRY_COMPARE_WITH_TIMEOUT(app.acState(), QStringLiteral("flying"), 8000);

        // The HUD updates with the main window not active (AC has the focus): the next corner
        // from sections.ini and this lap's trace, filling as the car goes round.
        app.setWindowActive(false);
        QTRY_VERIFY_WITH_TIMEOUT(app.hud().value(QStringLiteral("lapSpeed")).toList().size() > 10, 40000);
        const int filled = int(app.hud().value(QStringLiteral("lapSpeed")).toList().size());
        QTRY_VERIFY_WITH_TIMEOUT(app.hud().value(QStringLiteral("lapSpeed")).toList().size() > filled, 3000);
        QVERIFY(!app.hud().value(QStringLiteral("corner")).toString().isEmpty());
        QVERIFY(app.hud().value(QStringLiteral("hasSession")).toBool());

        // Three laps. The CPU this costs (telemetry at 60 Hz, lap recording, coaching, the
        // database, and the simulator itself) is printed for docs/performance.md.
        const double cpuBefore = processCpuMs();
        QElapsedTimer wall;
        wall.start();
        QTRY_VERIFY_WITH_TIMEOUT(sim.completedLaps() >= 3, 90000);
        SYSTEM_INFO si;
        GetSystemInfo(&si);
        const double cpuPercent = (processCpuMs() - cpuBefore) / double(wall.elapsed()) / si.dwNumberOfProcessors * 100.0;
        qInfo("On track, without the UI: %.2f%% of total CPU (%lu logical processors), simulator included", cpuPercent,
              si.dwNumberOfProcessors);
        // The third lap needs a moment to be analysed and written.
        QTest::qWait(1500);

        // A call about the corner where braking was early, made on lap 2.
        bool called = false;
        for (const QVariant &v : app.feed()) {
            const QVariantMap item = v.toMap();
            if (item.value(QStringLiteral("text")).toString().startsWith(first.name + QStringLiteral(": brake")))
                called = true;
        }
        QVERIFY2(called, "no brake call for the first corner in the feed");

        sim.toMenu();
        QTRY_VERIFY_WITH_TIMEOUT(pages.count() > 0, 5000);
        QCOMPARE(pages.last().first().toInt(), 1); // Review opens after the session
        sim.stop();

        // What reached the database.
        Database db;
        QVERIFY(db.open(paths.databaseFile()));
        SessionStore store(db);
        const QList<SessionSummary> sessions = store.sessions();
        QCOMPARE(sessions.size(), 1);
        const SessionSummary s = sessions.first();
        QVERIFY(s.endedAt.has_value());
        QCOMPARE(s.carName, QStringLiteral("Ferrari 488 GT3"));
        const QList<LapRow> laps = store.laps(s.id);
        QVERIFY2(laps.size() >= 3, qPrintable(QString::number(laps.size())));
        QVERIFY2(laps.at(0).valid, qPrintable(laps.at(0).invalidReason));
        QVERIFY(laps.at(1).valid);
        QCOMPARE(laps.at(0).sectorsMs.size(), 3);
        // Lap 2 lost time in the first corner, with brake_point as the cause.
        bool found = false;
        for (const CornerResultRow &row : store.cornerResults(laps.at(1).id)) {
            if (row.cornerName == first.name) {
                found = true;
                QVERIFY2(row.result.timeLostMs >= 50, qPrintable(QString::number(row.result.timeLostMs)));
                QCOMPARE(row.result.cause, QStringLiteral("brake_point"));
            }
        }
        QVERIFY(found);
        // The call is stored with its lap.
        bool stored = false;
        for (const CallRow &c : store.calls(s.id)) {
            if (c.source == QLatin1String("coach") && c.lapNo == 2 && c.text.startsWith(first.name))
                stored = true;
        }
        QVERIFY(stored);
        // Samples every 5 m for the whole lap.
        const auto samples = store.samples(laps.at(0).id);
        QVERIFY(samples);
        QCOMPARE(samples->sampleCount(), int(length / 5) + 1);
        QVERIFY(samples->value(LapSamples::Speed, 0) > 0);
    }
};

QTEST_MAIN(TestLive)
#include "tst_live.moc"
