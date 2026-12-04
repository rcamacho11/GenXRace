#pragma once

#include "telemetry/TelemetryFrame.h"

#include <QList>
#include <QString>

#include <optional>

namespace genxrace {

// Something to say: a coach call, Claude's debrief or answer.
struct SpeechItem
{
    qint64 id = 0;
    QString text;
    QString source = QStringLiteral("coach"); // coach, engineer
    QString kind = QStringLiteral("call");    // call, debrief, answer
    std::optional<int> cornerNo;
    int lapNo = 0;     // lap it was made on
    double posM = 0;   // where on that lap
    bool answer = false; // push-to-talk answers skip the 3 s rule but still wait out braking
};

// Decides when to speak (docs/backend.md, "Speech scheduling"). Checked every 100 ms:
//   1. Nothing queued, or the race engineer is off: idle.
//   2. Braking, or steering above 30 degrees: wait.
//   3. Less than 3 s to the next braking zone: wait. A call older than one lap is dropped.
//   4. Otherwise speak one item. One at a time: the next waits until the last has finished.
class SpeechScheduler
{
public:
    static constexpr float kSteerLimitDeg = 30.0f;
    static constexpr float kBrakeLimit = 0.05f;
    static constexpr double kLeadS = 3.0;

    void setEnabled(bool on);
    bool isEnabled() const { return m_enabled; }

    // Where braking starts on this layout, metres from the line, from the reference lap or the
    // AI line.
    void setBrakingPoints(const QList<double> &metres, double trackLengthM);

    // Returns the id given to the item. Ignored (returns 0) while disabled.
    qint64 enqueue(SpeechItem item);
    void clear();

    // The item to speak now, if any. It counts as speaking until finished() is called.
    std::optional<SpeechItem> tick(const DriveState &state);
    void finished() { m_speaking = false; }
    bool isSpeaking() const { return m_speaking; }

    // Items dropped as stale since the last call.
    QList<SpeechItem> takeDropped();

    int queued() const { return int(m_queue.size()); }
    // Seconds to the next braking point from this state, or a large number when none.
    double secondsToBraking(const DriveState &state) const;

private:
    bool m_enabled = true;
    bool m_speaking = false;
    qint64 m_nextId = 1;
    QList<SpeechItem> m_queue;
    QList<SpeechItem> m_dropped;
    QList<double> m_braking;
    double m_length = 0;
};

} // namespace genxrace
