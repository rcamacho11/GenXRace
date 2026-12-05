#pragma once

#include "store/LapSamples.h"

#include <QHash>
#include <QList>
#include <QString>
#include <QVector>

#include <algorithm>
#include <cmath>
#include <limits>

namespace genxrace {

// What the HUD window shows, worked out without QML so it can be tested on its own (issue #13):
// the corner ahead, the last call made for each corner, this lap's speed, throttle and brake
// against the best lap, and the captions of what is being said.
class HudState
{
public:
    // ---------------------------------------------------------------- corners

    struct Corner
    {
        int cornerNo = 0;
        QString name;
        double startM = 0;
    };

    // Coached corners only, in any order; they are kept sorted by where they start.
    void setCorners(QList<Corner> corners, double lengthM)
    {
        std::sort(corners.begin(), corners.end(), [](const Corner &a, const Corner &b) { return a.startM < b.startM; });
        m_corners = corners;
        m_lengthM = lengthM;
    }
    const QList<Corner> &corners() const { return m_corners; }
    double lengthM() const { return m_lengthM; }

    // Index of the first corner that starts after posM, wrapping to the first corner past the
    // last one; -1 with no corners. A binary search, so a jump (pit exit, reset) costs O(log n).
    int nextCorner(double posM) const
    {
        if (m_corners.isEmpty())
            return -1;
        const auto it = std::upper_bound(m_corners.begin(), m_corners.end(), posM,
                                         [](double p, const Corner &c) { return p < c.startM; });
        return it == m_corners.end() ? 0 : int(it - m_corners.begin());
    }

    void setLastCall(int cornerNo, const QString &text) { m_lastCalls.insert(cornerNo, text); }
    QString lastCall(int cornerNo) const { return m_lastCalls.value(cornerNo); }
    void clearCalls() { m_lastCalls.clear(); }

    // ---------------------------------------------------------------- traces

    // A lap is drawn as this many points, whatever the track length: enough for a small chart,
    // few enough to send to QML ten times a second.
    static constexpr int kPoints = 300;

    void startLap()
    {
        for (QVector<float> *c : {&m_lapSpeed, &m_lapThrottle, &m_lapBrake})
            c->clear();
    }

    // One frame: lap position 0 to 1, speed in km/h, throttle and brake 0 to 1. Points the car
    // passed between two frames take the newer values. A position behind the last point (a spin,
    // a reset) is ignored. A lap is only drawn from the line: joined mid-lap (out of the pits, or
    // GenXRace started on track), it waits for the next lap. Returns whether a point was added.
    bool addFrame(double normPos, float speedKmh, float throttle, float brake)
    {
        if (!std::isfinite(normPos) || normPos < 0)
            return false;
        const int index = std::min(kPoints - 1, int(normPos * kPoints));
        if (m_lapSpeed.isEmpty() && index > 2)
            return false;
        if (index < m_lapSpeed.size())
            return false;
        while (m_lapSpeed.size() <= index) {
            m_lapSpeed.append(speedKmh);
            m_lapThrottle.append(throttle * 100.0f);
            m_lapBrake.append(brake * 100.0f);
        }
        return true;
    }

    const QVector<float> &lapSpeed() const { return m_lapSpeed; }
    const QVector<float> &lapThrottle() const { return m_lapThrottle; }
    const QVector<float> &lapBrake() const { return m_lapBrake; }

    // The best lap, from its stored samples, cut down to kPoints. Empty samples clear it.
    void setBest(const LapSamples &samples)
    {
        for (QVector<float> *c : {&m_bestSpeed, &m_bestThrottle, &m_bestBrake})
            c->clear();
        const int n = samples.sampleCount();
        if (n < 2)
            return;
        for (int i = 0; i < kPoints; ++i) {
            const int s = int(std::lround(double(i) * (n - 1) / (kPoints - 1)));
            m_bestSpeed.append(samples.value(LapSamples::Speed, s));
            m_bestThrottle.append(samples.value(LapSamples::Throttle, s) * 100.0f);
            m_bestBrake.append(samples.value(LapSamples::Brake, s) * 100.0f);
        }
    }

    const QVector<float> &bestSpeed() const { return m_bestSpeed; }
    const QVector<float> &bestThrottle() const { return m_bestThrottle; }
    const QVector<float> &bestBrake() const { return m_bestBrake; }

    // ---------------------------------------------------------------- captions

    // How long a line stays when there is no voice to say it: 0.4 s a word, at least 3 s.
    static qint64 readingMs(const QString &text)
    {
        const qsizetype words = text.split(QLatin1Char(' '), Qt::SkipEmptyParts).size();
        return std::max<qint64>(3000, words * 400);
    }
    // A question with no answer starting in this time goes away.
    static constexpr qint64 kAnswerWaitMs = 15000;

    void setEngineerOn(bool on)
    {
        m_engineerOn = on;
        if (!on)
            clearCaptions();
    }
    bool engineerOn() const { return m_engineerOn; }

    // Something starts being spoken: a call, a debrief or an answer.
    void speakStarted(qint64 id, const QString &text)
    {
        if (!m_engineerOn)
            return;
        m_engineer = text;
        m_speakingId = id;
        m_engineerUntil = 0;
        if (!m_driver.isEmpty() && m_answerId == 0) {
            // The first thing said after the question is its answer.
            m_answerId = id;
            m_driverUntil = 0;
        }
    }

    // The item with this id is done. Spoken: its caption goes now. Not spoken (no voice, or cut
    // short): it stays for the time it takes to read it.
    void speakDone(qint64 id, bool spoken, qint64 nowMs)
    {
        if (id == 0 || id != m_speakingId)
            return;
        m_speakingId = 0;
        const qint64 until = spoken ? 0 : nowMs + readingMs(m_engineer);
        if (until == 0)
            m_engineer.clear();
        else
            m_engineerUntil = until;
        if (id == m_answerId) {
            m_answerId = 0;
            if (until == 0)
                m_driver.clear();
            else
                m_driverUntil = until;
        }
    }

    // Push-to-talk heard a question. Holding the button stops the voice, so any line goes.
    void questionHeard(const QString &text, qint64 nowMs)
    {
        if (!m_engineerOn)
            return;
        m_engineer.clear();
        m_speakingId = 0;
        m_engineerUntil = 0;
        m_driver = text;
        m_answerId = 0;
        m_driverUntil = nowMs + kAnswerWaitMs;
    }

    // Lets timed lines go. Returns whether anything changed.
    bool tick(qint64 nowMs)
    {
        bool changed = false;
        if (m_engineerUntil > 0 && nowMs >= m_engineerUntil) {
            m_engineer.clear();
            m_engineerUntil = 0;
            changed = true;
        }
        if (m_driverUntil > 0 && nowMs >= m_driverUntil) {
            m_driver.clear();
            m_driverUntil = 0;
            m_answerId = 0;
            changed = true;
        }
        return changed;
    }

    // The next time tick() has something to do, or 0.
    qint64 nextDeadline() const
    {
        qint64 next = 0;
        for (qint64 t : {m_engineerUntil, m_driverUntil}) {
            if (t > 0 && (next == 0 || t < next))
                next = t;
        }
        return next;
    }

    QString engineerLine() const { return m_engineer; }
    QString driverLine() const { return m_driver; }

    void clearCaptions()
    {
        m_engineer.clear();
        m_driver.clear();
        m_speakingId = 0;
        m_answerId = 0;
        m_engineerUntil = 0;
        m_driverUntil = 0;
    }

private:
    QList<Corner> m_corners;
    double m_lengthM = 0;
    QHash<int, QString> m_lastCalls;

    QVector<float> m_lapSpeed, m_lapThrottle, m_lapBrake;
    QVector<float> m_bestSpeed, m_bestThrottle, m_bestBrake;

    bool m_engineerOn = true;
    QString m_engineer;
    QString m_driver;
    qint64 m_speakingId = 0;
    qint64 m_answerId = 0;
    qint64 m_engineerUntil = 0;
    qint64 m_driverUntil = 0;
};

} // namespace genxrace
