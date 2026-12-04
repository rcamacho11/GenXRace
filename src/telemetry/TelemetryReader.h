#pragma once

#include "laps/LapRecorder.h"
#include "store/LapSamples.h"
#include "store/SessionStore.h"
#include "telemetry/SessionState.h"
#include "telemetry/SharedMemoryReader.h"
#include "telemetry/TelemetryFrame.h"

#include <QElapsedTimer>
#include <QList>
#include <QObject>
#include <QTimer>

#include <memory>

namespace genxrace {

// What the Live page shows, sent at most 10 times a second.
struct LiveState
{
    QString state;      // SessionStateMachine::key
    QString stateLabel; // SessionStateMachine::label
    TelemetryFrame frame;
    int lapNo = 0;
    bool lapClean = false;
    std::optional<int> deltaMs; // against the reference lap at this point
};

// Reads AC on its own thread: 60 Hz while AC's status is LIVE, 4 Hz paused, 0.5 Hz otherwise.
// Owns the LapRecorder. Everything leaves through queued signals with small value types.
class TelemetryReader : public QObject
{
    Q_OBJECT

public:
    explicit TelemetryReader(QObject *parent = nullptr);
    ~TelemetryReader() override;

public slots:
    void start();
    void stop();
    // Laps of the current session are compared with this one for the live delta.
    void setDeltaReference(const genxrace::LapSamples &reference);
    // Distances at which each coached corner is over, to analyse it on the next straight.
    void setCornerExits(const QList<double> &exitM);

signals:
    void acRunningChanged(bool running);
    void sessionStarted(const genxrace::StaticInfo &info, const genxrace::TelemetryFrame &frame);
    void sessionEnded(const genxrace::TelemetryFrame &lastFrame);
    void liveState(const genxrace::LiveState &state);
    void driveState(const genxrace::DriveState &state);
    void lapCompleted(const genxrace::LapRecord &lap);
    // A corner of the lap being driven is done: the samples so far, to analyse it now.
    void cornerDone(int lapNo, int cornerIndex, const genxrace::LapSamples &samples, int filled);

private:
    void poll();
    void setInterval(int ms);
    void endSession();

    std::unique_ptr<SharedMemoryReader> m_reader;
    QTimer *m_timer = nullptr;
    QElapsedTimer m_uiClock;
    QElapsedTimer m_driveClock;
    bool m_acRunning = false;
    bool m_inSession = false;
    StaticInfo m_static;
    int m_sessionType = -2;
    int m_lastPacket = -1;
    int m_lastStatus = -1;
    TelemetryFrame m_lastFrame;
    LapRecorder m_recorder;
    LapSamples m_reference;
    QList<double> m_cornerExits;
    QList<bool> m_cornerDone;
    int m_cornerLap = 0;
};

} // namespace genxrace

Q_DECLARE_METATYPE(genxrace::LiveState)
