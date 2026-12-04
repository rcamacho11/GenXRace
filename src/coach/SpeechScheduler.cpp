#include "coach/SpeechScheduler.h"

#include <algorithm>
#include <cmath>

namespace genxrace {

void SpeechScheduler::setEnabled(bool on)
{
    m_enabled = on;
    if (!on)
        clear();
}

void SpeechScheduler::setBrakingPoints(const QList<double> &metres, double trackLengthM)
{
    m_braking = metres;
    std::sort(m_braking.begin(), m_braking.end());
    m_length = trackLengthM;
}

qint64 SpeechScheduler::enqueue(SpeechItem item)
{
    if (!m_enabled || item.text.trimmed().isEmpty())
        return 0;
    item.id = m_nextId++;
    m_queue.append(item);
    return item.id;
}

void SpeechScheduler::clear()
{
    m_queue.clear();
}

QList<SpeechItem> SpeechScheduler::takeDropped()
{
    QList<SpeechItem> out;
    out.swap(m_dropped);
    return out;
}

double SpeechScheduler::secondsToBraking(const DriveState &s) const
{
    if (m_braking.isEmpty() || m_length <= 0)
        return 1e9;
    double ahead = 1e18;
    for (double b : m_braking) {
        double d = b - s.posM;
        if (d < 0)
            d += m_length;
        ahead = std::min(ahead, d);
    }
    const double v = std::max(5.0, double(s.speedKmh) / 3.6);
    return ahead / v;
}

std::optional<SpeechItem> SpeechScheduler::tick(const DriveState &s)
{
    // Drop calls older than one lap: made on an earlier lap, and the car has passed that point.
    if (s.onTrack) {
        for (int i = int(m_queue.size()) - 1; i >= 0; --i) {
            const SpeechItem &item = m_queue.at(i);
            if (!item.answer && item.lapNo > 0 && item.lapNo < s.lapNo
                && (s.lapNo - item.lapNo > 1 || s.posM >= item.posM)) {
                m_dropped.prepend(item);
                m_queue.removeAt(i);
            }
        }
    }
    if (!m_enabled || m_speaking || m_queue.isEmpty())
        return std::nullopt;

    if (s.onTrack) {
        if (s.brake > kBrakeLimit || std::abs(s.steerDeg) > kSteerLimitDeg)
            return std::nullopt;
    }

    // Answers first: the driver asked and is waiting.
    int pick = -1;
    for (int i = 0; i < m_queue.size(); ++i) {
        if (m_queue.at(i).answer) {
            pick = i;
            break;
        }
    }
    if (pick < 0) {
        if (s.onTrack && secondsToBraking(s) < kLeadS)
            return std::nullopt;
        pick = 0;
    }
    SpeechItem item = m_queue.takeAt(pick);
    m_speaking = true;
    return item;
}

} // namespace genxrace
