#include "coach/AnalysisWorker.h"

#include <cmath>

#include <QDateTime>

namespace genxrace {

AnalysisWorker::AnalysisWorker(QObject *parent)
    : QObject(parent)
{
}

QList<double> AnalysisWorker::brakingPoints(const LapSamples &lap)
{
    QList<double> points;
    bool braking = false;
    for (int i = 0; i < lap.sampleCount(); ++i) {
        const float b = lap.value(LapSamples::Brake, i);
        if (!braking && b > 0.1f)
            points.append(i * double(lap.stepM()));
        braking = b > 0.05f;
    }
    return points;
}

void AnalysisWorker::start()
{
    m_timer = new QTimer(this);
    m_timer->setInterval(100);
    connect(m_timer, &QTimer::timeout, this, &AnalysisWorker::tick);
    m_timer->start();
}

void AnalysisWorker::setup(const CornerMap &map, const CoachProfile &profile, const LapSamples &reference)
{
    m_coach.setCorners(map);
    m_coach.setProfile(profile);
    m_reference = reference;
    m_referenceMs = reference.isEmpty() ? 0 : int(reference.value(LapSamples::LapTimeMs, reference.sampleCount() - 1));
    m_scheduler.clear();
    m_quietBest.reset();
    refreshBraking();
    // Every call starts with its corner name: build those first, while the car leaves the pits.
    if (m_engineerOn && m_callsOn) {
        for (const CoachCorner &c : map.corners()) {
            if (c.coached)
                emit queued(c.name + QStringLiteral(":"));
        }
    }
}

void AnalysisWorker::refreshBraking()
{
    const QList<double> fromRef = brakingPoints(m_reference);
    m_scheduler.setBrakingPoints(fromRef.isEmpty() ? m_coach.cornerMap().brakingPointsM() : fromRef,
                                 m_coach.cornerMap().trackLengthM());
}

void AnalysisWorker::setEngineerOn(bool on)
{
    m_engineerOn = on;
    m_scheduler.setEnabled(on);
    m_quietBest.reset();
}

void AnalysisWorker::setCallsOn(bool on)
{
    m_callsOn = on;
}

void AnalysisWorker::setVerbosity(const QString &verbosity)
{
    m_verbosity = verbosity;
}

void AnalysisWorker::queueCall(const CoachCall &call, int lapNo, double posM)
{
    SpeechItem item;
    item.text = call.text;
    item.source = QStringLiteral("coach");
    item.kind = QStringLiteral("call");
    item.cornerNo = call.cornerNo;
    item.lapNo = lapNo;
    item.posM = posM;
    const qint64 id = m_scheduler.enqueue(item);
    if (id)
        emit queued(item.text);
    QString cornerName;
    for (const CoachCorner &c : m_coach.cornerMap().corners()) {
        if (c.cornerNo == call.cornerNo)
            cornerName = c.name;
    }
    emit callMade(QVariantMap{{QStringLiteral("id"), id},
                              {QStringLiteral("text"), call.text},
                              {QStringLiteral("cornerNo"), call.cornerNo},
                              {QStringLiteral("corner"), cornerName},
                              {QStringLiteral("cause"), call.cause},
                              {QStringLiteral("detail"), call.detail},
                              {QStringLiteral("lostMs"), call.timeLostMs},
                              {QStringLiteral("lapNo"), lapNo},
                              {QStringLiteral("at"), QDateTime::currentMSecsSinceEpoch()}});
}

void AnalysisWorker::onCornerDone(int lapNo, int cornerIndex, const LapSamples &samples, int filled)
{
    if (cornerIndex < 0 || cornerIndex >= m_coach.cornerMap().corners().size()
        || !m_coach.cornerMap().corners().at(cornerIndex).coached)
        return;
    CornerAnalysis a = m_coach.analyzeCorner(samples, m_reference.isEmpty() ? nullptr : &m_reference, cornerIndex,
                                             filled);
    if (!a.call || !m_engineerOn || !m_callsOn)
        return;
    const double posM = filled * double(LapSamples::kStepM);
    if (m_verbosity == QLatin1String("quiet")) {
        if (m_quietLap != lapNo) {
            m_quietLap = lapNo;
            m_quietBest.reset();
        }
        if (!m_quietBest || a.call->timeLostMs > m_quietBest->timeLostMs)
            m_quietBest = a.call;
        return;
    }
    queueCall(*a.call, lapNo, posM);
    if (m_verbosity == QLatin1String("detailed") && a.second)
        queueCall(*a.second, lapNo, posM);
}

QVariantMap AnalysisWorker::lineSummary(const CornerLine &line, const CornerMetrics &m)
{
    // Off at any of the three: inside at turn-in, wide at the apex, short of the track on exit.
    bool off = false;
    if (line.turnIn && m.lineTurnInM && *m.lineTurnInM > RacingLine::limitM(*line.turnIn))
        off = true;
    if (line.apex && m.lineApexM && -*m.lineApexM > RacingLine::limitM(*line.apex))
        off = true;
    if (line.exit && m.lineExitM && *m.lineExitM > RacingLine::limitM(*line.exit))
        off = true;
    if (!off)
        return {};
    auto metres = [](const std::optional<double> &v) { return v ? QVariant(std::round(*v * 10) / 10) : QVariant(); };
    QVariantMap out;
    if (m.lineTurnInM)
        out.insert(QStringLiteral("turn_in_m"), metres(m.lineTurnInM));
    if (m.lineApexM)
        out.insert(QStringLiteral("apex_m"), metres(m.lineApexM));
    if (m.lineExitM)
        out.insert(QStringLiteral("exit_m"), metres(m.lineExitM));
    return out;
}

void AnalysisWorker::onLap(const LapRecord &input)
{
    LapRecord lap = input;
    QVariantList corners;
    QVariantList line;
    const LapSamples *ref = m_reference.isEmpty() ? nullptr : &m_reference;
    for (const CornerAnalysis &a : m_coach.analyzeLap(lap.samples, ref)) {
        lap.corners.append(a.result);
        QString name;
        const CoachCorner *corner = nullptr;
        for (const CoachCorner &c : m_coach.cornerMap().corners()) {
            if (c.cornerNo == a.result.cornerNo) {
                name = c.name;
                corner = &c;
            }
        }
        if (corner) {
            const QVariantMap off = lineSummary(corner->line, a.metrics);
            if (!off.isEmpty()) {
                QVariantMap entry{{QStringLiteral("name"), name}};
                entry.insert(off);
                line.append(entry);
            }
        }
        if (a.call) {
            corners.append(QVariantMap{{QStringLiteral("name"), name},
                                       {QStringLiteral("lost_s"), a.result.timeLostMs / 1000.0},
                                       {QStringLiteral("cause"), a.result.cause},
                                       {QStringLiteral("detail"), a.call->detail}});
        }
    }

    // Quiet: the lap's one call, after the line.
    if (m_verbosity == QLatin1String("quiet") && m_quietBest && m_quietLap == lap.lapNo && m_engineerOn
        && m_callsOn) {
        queueCall(*m_quietBest, lap.lapNo + 1, 0);
        m_quietBest.reset();
    }

    // A faster valid lap becomes the reference for the rest of the session.
    if (lap.valid && !lap.samples.isEmpty() && (m_reference.isEmpty() || lap.timeMs < m_referenceMs)) {
        m_reference = lap.samples;
        m_referenceMs = lap.timeMs;
        refreshBraking();
    }
    emit lapAnalyzed(lap, corners, line);
}

void AnalysisWorker::onDriveState(const DriveState &state)
{
    m_drive = state;
}

void AnalysisWorker::say(const QString &text, const QString &source, const QString &kind, bool answer, int lapNo)
{
    SpeechItem item;
    item.text = text;
    item.source = source;
    item.kind = kind;
    item.answer = answer;
    item.lapNo = answer ? 0 : lapNo;
    item.posM = m_drive.posM;
    if (m_scheduler.enqueue(item))
        emit queued(item.text);
}

void AnalysisWorker::spokenDone(qint64 id, bool spoken)
{
    m_scheduler.finished();
    emit itemDone(id, spoken);
}

void AnalysisWorker::clear()
{
    m_scheduler.clear();
    m_quietBest.reset();
}

void AnalysisWorker::tick()
{
    if (auto item = m_scheduler.tick(m_drive))
        emit speakNow(item->id, item->text);
    for (const SpeechItem &dropped : m_scheduler.takeDropped())
        emit itemDone(dropped.id, false);
}

} // namespace genxrace
