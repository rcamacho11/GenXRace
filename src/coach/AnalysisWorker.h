#pragma once

#include "coach/CoachEngine.h"
#include "coach/SpeechScheduler.h"
#include "store/SessionStore.h"
#include "telemetry/TelemetryFrame.h"

#include <QObject>
#include <QTimer>
#include <QVariantList>
#include <QVariantMap>

namespace genxrace {

// The analysis thread: CornerMap, CoachEngine and SpeechScheduler. Event driven on corner exit
// and lap end; the scheduler ticks every 100 ms.
class AnalysisWorker : public QObject
{
    Q_OBJECT

public:
    explicit AnalysisWorker(QObject *parent = nullptr);

    // Braking points of a lap: where the brake goes past 10 percent, in metres.
    static QList<double> brakingPoints(const LapSamples &lap);
    // How far off the AI line a corner was, for Claude: turn_in_m, apex_m, exit_m (metres, inside
    // positive), or empty when it was on the line at all three.
    static QVariantMap lineSummary(const CornerLine &line, const CornerMetrics &metrics);

public slots:
    void start();
    void setup(const genxrace::CornerMap &map, const genxrace::CoachProfile &profile,
               const genxrace::LapSamples &reference);
    void setEngineerOn(bool on);
    void setCallsOn(bool on);
    void setVerbosity(const QString &verbosity); // quiet, normal, detailed
    void onCornerDone(int lapNo, int cornerIndex, const genxrace::LapSamples &samples, int filled);
    void onLap(const genxrace::LapRecord &lap);
    void onDriveState(const genxrace::DriveState &state);
    // Claude's debriefs and answers join the same queue.
    void say(const QString &text, const QString &source, const QString &kind, bool answer, int lapNo);
    void spokenDone(qint64 id, bool spoken);
    void clear();

signals:
    // A coach call worked out on this lap; id is 0 when it is shown but not queued to speak.
    void callMade(const QVariantMap &call);
    void speakNow(qint64 id, const QString &text);
    // Something joined the speech queue: its audio can be built while it waits.
    void queued(const QString &text);
    void itemDone(qint64 id, bool spoken);
    // corners: the ones that lost time, with cause and detail. line: the corners where the car was
    // off the AI racing line, with how far at turn-in, apex and exit (metres, inside positive).
    void lapAnalyzed(const genxrace::LapRecord &lap, const QVariantList &corners, const QVariantList &line);

private:
    void tick();
    void queueCall(const CoachCall &call, int lapNo, double posM);
    void refreshBraking();

    CoachEngine m_coach;
    SpeechScheduler m_scheduler;
    LapSamples m_reference;
    int m_referenceMs = 0;
    DriveState m_drive;
    QTimer *m_timer = nullptr;
    bool m_engineerOn = true;
    bool m_callsOn = true;
    QString m_verbosity = QStringLiteral("normal");
    // Quiet keeps only the biggest call of the lap, said after the line.
    std::optional<CoachCall> m_quietBest;
    int m_quietLap = 0;
};

} // namespace genxrace
