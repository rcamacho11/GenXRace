// The racing line: turn-in, apex and exit found on the real Spa AI line, how far a lap is from it,
// and the calls that come of it. Laps are driven along the AI line and pushed off it on purpose.

#include "coach/AnalysisWorker.h"
#include "coach/CoachEngine.h"
#include "coach/CornerMap.h"
#include "coach/RacingLine.h"
#include "content/FastLaneAi.h"
#include "content/SectionsIni.h"

#include <QFile>
#include <QtTest>

#include <cmath>
#include <functional>

using namespace genxrace;

namespace {

QByteArray fixture(const QString &path)
{
    QFile f(QStringLiteral(GENXRACE_FIXTURES "/ac/") + path);
    if (!f.open(QIODevice::ReadOnly))
        qFatal("Missing fixture %s", qPrintable(path));
    return f.readAll();
}

struct Spa
{
    FastLaneAi ai;
    double length = 0;
    CornerMap map;
};

const Spa &spa()
{
    static const Spa s = [] {
        Spa out;
        out.ai = *FastLaneAi::parse(fixture(QStringLiteral("tracks/spa/ai/fast_lane.ai")));
        out.length = out.ai.lengthM();
        out.map = CornerMap::build(SectionsIni::parse(fixture(QStringLiteral("tracks/spa/data/sections.ini"))), out.ai,
                                   out.length);
        return out;
    }();
    return s;
}

// A lap along the AI line at the AI's speeds, moved sideways by shift(metres along the lap)
// towards the inside of the corner (negative: the outside). slowMs is added to the lap time
// evenly over [slowFromM, slowToM].
LapSamples aiLap(const std::function<double(double, const LineCheck *)> &shift = {}, double slowMs = 0,
                 double slowFromM = 0, double slowToM = 0, const LineCheck *inside = nullptr)
{
    const auto &pts = spa().ai.points();
    const int n = int(spa().length / LapSamples::kStepM) + 1;
    LapSamples lap(n);
    int j = 0;
    double t = 0;
    double prevV = 0;
    for (int i = 0; i < n; ++i) {
        const double m = i * double(LapSamples::kStepM);
        while (j < int(pts.size()) - 2 && pts[j + 1].distanceM < m)
            ++j;
        const auto &a = pts[j];
        const auto &b = pts[j + 1];
        const double span = std::max(1e-6, double(b.distanceM - a.distanceM));
        const double u = std::clamp((m - a.distanceM) / span, 0.0, 1.0);
        double x = a.x + (b.x - a.x) * u;
        double z = a.z + (b.z - a.z) * u;
        const double dx = b.x - a.x;
        const double dz = b.z - a.z;
        const double len = std::max(1e-6, std::hypot(dx, dz));
        if (shift && inside) {
            const double d = shift(m, inside) * inside->inside;
            x += -dz / len * d;
            z += dx / len * d;
        }
        const double v = std::max(5.0, (a.speedKmh + (b.speedKmh - a.speedKmh) * u) / 3.6);
        if (i > 0)
            t += LapSamples::kStepM / ((v + prevV) / 2);
        if (slowMs > 0 && m > slowFromM && m <= slowToM)
            t += slowMs / 1000.0 / ((slowToM - slowFromM) / LapSamples::kStepM);
        prevV = v;
        lap.set(LapSamples::PosX, i, float(x));
        lap.set(LapSamples::PosZ, i, float(z));
        lap.set(LapSamples::Speed, i, float(v * 3.6));
        lap.set(LapSamples::Throttle, i, 1.0f);
        lap.set(LapSamples::LapTimeMs, i, float(t * 1000));
    }
    return lap;
}

// d metres around atM, faded in and out over 30 m.
std::function<double(double, const LineCheck *)> bump(double atM, double d)
{
    return [atM, d](double m, const LineCheck *) {
        const double gap = std::abs(m - atM);
        if (gap > 60)
            return 0.0;
        return gap < 30 ? d : d * (60 - gap) / 30;
    };
}

// The first coached corner with all three checks.
int checkedCorner()
{
    const auto &corners = spa().map.corners();
    for (int i = 0; i < corners.size(); ++i) {
        const CornerLine &l = corners.at(i).line;
        if (corners.at(i).coached && l.turnIn && l.apex && l.exit
            && l.exit->atM - l.turnIn->atM > 150)
            return i;
    }
    return -1;
}

} // namespace

class TestLine : public QObject
{
    Q_OBJECT

private slots:
    void edgesOfTheTrackAreRead()
    {
        const auto &pts = spa().ai.points();
        int withWidth = 0;
        for (const auto &p : pts)
            withWidth += (p.sideLeft + p.sideRight > 4) ? 1 : 0;
        QVERIFY2(withWidth > int(pts.size()) * 9 / 10, qPrintable(QString::number(withWidth)));
    }

    void turnInApexAndExitAreFoundInOrder()
    {
        int checked = 0;
        for (const CoachCorner &c : spa().map.corners()) {
            if (!c.line.apex)
                continue;
            ++checked;
            if (c.line.turnIn)
                QVERIFY2(c.line.turnIn->atM < c.line.apex->atM, qPrintable(c.name));
            if (c.line.exit)
                QVERIFY2(c.line.exit->atM > c.line.apex->atM, qPrintable(c.name));
            QVERIFY2(c.line.apex->widthM > 4, qPrintable(c.name));
        }
        QVERIFY2(checked >= 10, qPrintable(QString::number(checked)));
        QVERIFY(checkedCorner() >= 0);
    }

    void lapOnTheAiLineIsOnTheLine()
    {
        const LapSamples lap = aiLap();
        int measured = 0;
        for (const CoachCorner &c : spa().map.corners()) {
            for (const auto *check : {&c.line.turnIn, &c.line.apex, &c.line.exit}) {
                if (!*check)
                    continue;
                const auto off = RacingLine::offset(lap, **check);
                QVERIFY2(off, qPrintable(c.name));
                QVERIFY2(std::abs(*off) < 0.3, qPrintable(c.name + QStringLiteral(" ") + QString::number(*off)));
                ++measured;
            }
        }
        QVERIFY(measured >= 25);
    }

    void wideAtTheApexIsMeasuredAsTheOutside()
    {
        const CoachCorner &c = spa().map.corners().at(checkedCorner());
        const LapSamples lap = aiLap(bump(c.line.apex->atM, -4), 0, 0, 0, &*c.line.apex);
        const auto off = RacingLine::offset(lap, *c.line.apex);
        QVERIFY(off);
        QVERIFY2(std::abs(*off + 4) < 0.3, qPrintable(QString::number(*off)));
        const auto inside = RacingLine::offset(aiLap(bump(c.line.apex->atM, 4), 0, 0, 0, &*c.line.apex), *c.line.apex);
        QVERIFY2(inside && std::abs(*inside - 4) < 0.3, qPrintable(QString::number(inside.value_or(-99))));
    }

    // No best lap: clearly wide at the apex is a call, about 1 m off is not.
    void withoutBestLapOnlyClearlyOffIsCalled()
    {
        const int index = checkedCorner();
        const CoachCorner &c = spa().map.corners().at(index);
        CoachEngine coach;
        coach.setCorners(spa().map);
        const double limit = RacingLine::limitM(*c.line.apex);

        const LapSamples wide = aiLap(bump(c.line.apex->atM, -(2 * limit + 1)), 0, 0, 0, &*c.line.apex);
        const CornerAnalysis a = coach.analyzeCorner(wide, nullptr, index);
        QVERIFY(a.call);
        QCOMPARE(a.call->cause, QStringLiteral("line_apex"));
        QVERIFY2(a.call->text.startsWith(c.name + QStringLiteral(": ")), qPrintable(a.call->text));
        QVERIFY(CoachEngine::wordings(QStringLiteral("line_apex"), QString::number(int(std::lround(2 * limit + 1))))
                    .contains(a.call->text.mid(c.name.size() + 2)));
        QVERIFY(a.call->detail.startsWith(QLatin1String("Apex ")));
        QVERIFY(a.metrics.lineApexM && *a.metrics.lineApexM < -2 * limit);

        const LapSamples close = aiLap(bump(c.line.apex->atM, -1), 0, 0, 0, &*c.line.apex);
        QVERIFY(!coach.analyzeCorner(close, nullptr, index).call);
    }

    // With a best lap on the AI line, a slower lap that turns in tight is called at turn-in, and
    // one that does not use the track on exit is called at the exit.
    void againstBestLapTurnInAndExitAreCalled()
    {
        const int index = checkedCorner();
        const CoachCorner &c = spa().map.corners().at(index);
        CoachEngine coach;
        coach.setCorners(spa().map);
        const LapSamples best = aiLap();
        const double d = RacingLine::limitM(*c.line.turnIn) + 2;

        const LapSamples tight = aiLap(bump(c.line.turnIn->atM, d), 200, c.line.turnIn->atM, c.line.exit->atM,
                                       &*c.line.turnIn);
        CornerAnalysis a = coach.analyzeCorner(tight, &best, index);
        QVERIFY2(a.result.timeLostMs >= CoachEngine::kCallThresholdMs, qPrintable(QString::number(a.result.timeLostMs)));
        QVERIFY(a.call);
        QCOMPARE(a.call->cause, QStringLiteral("line_turn_in"));

        const double e = RacingLine::limitM(*c.line.exit) + 2;
        const LapSamples narrow = aiLap(bump(c.line.exit->atM, e), 200, c.line.turnIn->atM, c.line.exit->atM,
                                        &*c.line.exit);
        a = coach.analyzeCorner(narrow, &best, index);
        QVERIFY(a.call);
        QCOMPARE(a.call->cause, QStringLiteral("line_exit"));
        QVERIFY(a.call->detail.startsWith(QLatin1String("Exit ")));

        // The best lap was just as far off: being off is not what cost the time.
        a = coach.analyzeCorner(narrow, &narrow, index);
        QVERIFY(!a.call);
    }

    // Claude gets the three distances for a corner that was off the line, and nothing for one on it.
    void claudeGetsTheDistancesForCornersOffTheLine()
    {
        const int index = checkedCorner();
        const CoachCorner &c = spa().map.corners().at(index);
        CoachEngine coach;
        coach.setCorners(spa().map);
        const LapSamples wide = aiLap(bump(c.line.apex->atM, -4), 0, 0, 0, &*c.line.apex);
        const QVariantMap off = AnalysisWorker::lineSummary(c.line, coach.measure(wide, index));
        QVERIFY(off.contains(QStringLiteral("turn_in_m")) && off.contains(QStringLiteral("exit_m")));
        QVERIFY2(std::abs(off.value(QStringLiteral("apex_m")).toDouble() + 4) < 0.3, qPrintable(off.value(QStringLiteral("apex_m")).toString()));
        QVERIFY(AnalysisWorker::lineSummary(c.line, coach.measure(aiLap(), index)).isEmpty());
    }

    // A layout with no fast_lane.ai has no line checks and no line calls.
    void noAiLineMeansNoLineChecks()
    {
        const CornerMap map = CornerMap::build(SectionsIni::parse(fixture(QStringLiteral("tracks/spa/data/sections.ini"))),
                                               std::nullopt, spa().length);
        for (const CoachCorner &c : map.corners())
            QVERIFY(c.line.isEmpty());
        CoachEngine coach;
        coach.setCorners(map);
        const LapSamples lap = aiLap();
        for (int i = 0; i < map.corners().size(); ++i) {
            const CornerMetrics m = coach.measure(lap, i);
            QVERIFY(!m.lineTurnInM && !m.lineApexM && !m.lineExitM);
        }
    }

    // The Review map gets the AI line, and a part of it for one corner.
    void outlineCoversTheLapOrOneCorner()
    {
        const RacingLine line = RacingLine::fromAi(spa().ai, spa().length);
        const QVariantList all = line.outline();
        QVERIFY(all.size() > 300 && all.size() <= 700);
        const QVariantList part = line.outline(1000, 1300, 100);
        QVERIFY(part.size() >= 50);
        const double first = part.first().toMap().value(QStringLiteral("pos")).toDouble() * spa().length;
        const double last = part.last().toMap().value(QStringLiteral("pos")).toDouble() * spa().length;
        QVERIFY(first >= 995 && last <= 1305);
    }
};

QTEST_GUILESS_MAIN(TestLine)
#include "tst_line.moc"
