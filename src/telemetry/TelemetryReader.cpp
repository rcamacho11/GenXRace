#include "telemetry/TelemetryReader.h"

#include "telemetry/AcSharedMemory.h"

#include <QDateTime>

#include <cmath>

namespace genxrace {

namespace {

constexpr int kLiveMs = 16;    // about 60 Hz
constexpr int kPausedMs = 250; // 4 Hz
constexpr int kIdleMs = 2000;  // 0.5 Hz
constexpr int kUiMs = 100;     // Live page and speech scheduler: 10 Hz

} // namespace

TelemetryReader::TelemetryReader(QObject *parent)
    : QObject(parent)
    , m_reader(std::make_unique<SharedMemoryReader>())
{
}

TelemetryReader::~TelemetryReader() = default;

void TelemetryReader::start()
{
    if (!m_timer) {
        m_timer = new QTimer(this);
        m_timer->setTimerType(Qt::PreciseTimer);
        connect(m_timer, &QTimer::timeout, this, &TelemetryReader::poll);
    }
    m_uiClock.start();
    m_driveClock.start();
    setInterval(kIdleMs);
    poll();
}

void TelemetryReader::stop()
{
    if (m_timer)
        m_timer->stop();
    if (m_inSession)
        endSession();
    m_reader->close();
}

void TelemetryReader::setInterval(int ms)
{
    if (m_timer && (m_timer->interval() != ms || !m_timer->isActive()))
        m_timer->start(ms);
}

void TelemetryReader::setDeltaReference(const LapSamples &reference)
{
    m_reference = reference;
}

void TelemetryReader::setCornerExits(const QList<double> &exitM)
{
    m_cornerExits = exitM;
    m_cornerDone = QList<bool>(exitM.size(), false);
}

void TelemetryReader::endSession()
{
    m_inSession = false;
    m_sessionType = -2;
    emit sessionEnded(m_lastFrame);
}

void TelemetryReader::poll()
{
    const bool wasRunning = m_acRunning;
    if (!m_reader->isOpen())
        m_reader->open();
    TelemetryFrame f;
    m_acRunning = m_reader->isOpen() && m_reader->readFrame(&f);
    if (m_acRunning != wasRunning)
        emit acRunningChanged(m_acRunning);

    if (!m_acRunning) {
        if (m_inSession)
            endSession();
        m_reader->close();
        setInterval(kIdleMs);
        if (m_uiClock.elapsed() >= kUiMs || wasRunning) {
            m_uiClock.restart();
            LiveState s;
            s.state = SessionStateMachine::key(SessionState::WaitingForAc);
            s.stateLabel = SessionStateMachine::label(SessionState::WaitingForAc);
            emit liveState(s);
        }
        return;
    }

    // Session boundaries: leaving the menu starts one, going back to it ends it. A different car,
    // track or session type, or the lap count going back to 0, is a new session.
    if (m_inSession) {
        StaticInfo now;
        m_reader->readStatic(&now);
        const bool restarted = f.completedLaps < m_lastFrame.completedLaps;
        if (f.status == ac::Off || now != m_static || f.sessionType != m_sessionType || restarted)
            endSession();
    }
    if (!m_inSession && (f.status == ac::Live || f.status == ac::Pause)) {
        StaticInfo info;
        m_reader->readStatic(&info);
        if (!info.carId.isEmpty() && !info.trackId.isEmpty() && info.trackLengthM > 10) {
            m_static = info;
            m_sessionType = f.sessionType;
            m_inSession = true;
            m_recorder.reset(info.trackLengthM, info.sectorCount);
            m_reference = LapSamples();
            m_cornerDone = QList<bool>(m_cornerExits.size(), false);
            m_cornerLap = 0;
            emit sessionStarted(info, f);
        }
    }

    setInterval(f.status == ac::Live ? kLiveMs : f.status == ac::Pause ? kPausedMs : kIdleMs);

    if (m_inSession && f.status == ac::Live && f.physicsPacket != m_lastPacket) {
        m_lastPacket = f.physicsPacket;
        const qint64 now = QDateTime::currentMSecsSinceEpoch();
        if (auto lap = m_recorder.addFrame(f, now))
            emit lapCompleted(*lap);

        // Corner exits on the lap being driven.
        const int lapNo = m_recorder.currentLapNo();
        if (lapNo != m_cornerLap) {
            m_cornerLap = lapNo;
            m_cornerDone.fill(false);
        }
        const double pos = m_recorder.positionM();
        for (int i = 0; i < m_cornerExits.size(); ++i) {
            if (!m_cornerDone.at(i) && pos >= m_cornerExits.at(i) && pos - m_cornerExits.at(i) < 300
                && m_recorder.filled() > int(m_cornerExits.at(i) / LapSamples::kStepM)) {
                m_cornerDone[i] = true;
                if (m_recorder.currentLapClean())
                    emit cornerDone(lapNo, i, m_recorder.current(), m_recorder.filled());
            }
        }
    }
    m_lastFrame = f;
    m_lastStatus = f.status;

    const SessionState state = SessionStateMachine::from(true, f, m_recorder.currentLapClean());
    if (m_driveClock.elapsed() >= kUiMs) {
        m_driveClock.restart();
        DriveState d;
        d.onTrack = m_inSession && SessionStateMachine::onTrack(state);
        d.lapNo = m_recorder.currentLapNo();
        d.posM = float(m_recorder.positionM());
        d.speedKmh = f.speedKmh;
        d.brake = f.brake;
        d.steerDeg = f.steerDeg;
        emit driveState(d);

        LiveState s;
        s.state = SessionStateMachine::key(state);
        s.stateLabel = SessionStateMachine::label(state);
        s.frame = f;
        s.lapNo = m_recorder.currentLapNo();
        s.lapClean = m_recorder.currentLapClean();
        if (!m_reference.isEmpty() && m_recorder.filled() > 0 && m_recorder.currentLapClean()) {
            const int idx = std::min(m_recorder.filled() - 1, m_reference.sampleCount() - 1);
            if (idx > 20) {
                const float ref = m_reference.value(LapSamples::LapTimeMs, idx);
                const float cur = m_recorder.current().value(LapSamples::LapTimeMs, idx);
                s.deltaMs = int(std::lround(cur - ref));
            }
        }
        emit liveState(s);
    }
}

} // namespace genxrace
