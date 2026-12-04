// CoachEngine and SpeechScheduler: a lap with a known early brake point and a lap with a known
// slow release give exactly the right call; nothing is said under braking or too close to the
// next braking zone.

#include "coach/CoachEngine.h"
#include "coach/CornerMap.h"
#include "coach/SpeechScheduler.h"
#include "content/SectionsIni.h"

#include <QFile>
#include <QtTest>

#include <cmath>

using namespace genxrace;

namespace {

constexpr double kLength = 1200;
constexpr double kVmax = 200 / 3.6;

// One corner, named from a real sections.ini so names are never typed into the test.
QString firstSpaCorner()
{
    QFile f(QStringLiteral(GENXRACE_FIXTURES "/ac/tracks/spa/data/sections.ini"));
    if (!f.open(QIODevice::ReadOnly))
        qFatal("Missing Spa sections.ini fixture");
    return SectionsIni::parse(f.readAll()).first().name;
}

// The call names the corner first, then says the cause in one of its wordings.
bool saidAs(const QString &text, const QString &cause, const QString &number = QString())
{
    const QString prefix = firstSpaCorner() + QStringLiteral(": ");
    return text.startsWith(prefix) && CoachEngine::wordings(cause, number).contains(text.mid(prefix.size()));
}

CornerMap oneCorner()
{
    CornerInfo c;
    c.cornerNo = 0;
    c.name = firstSpaCorner();
    c.startPos = 500 / kLength;
    c.endPos = 560 / kLength;
    return CornerMap::build({c}, std::nullopt, kLength);
}

struct LapShape
{
    double brakeStartM = 422; // braking at 12 m/s2 from top speed reaches the apex speed at 530 m
    double apexKmh = 80;
    bool snapRelease = false;  // brake dropped at once instead of trailed to the apex
    double throttleDelayM = 0; // extra metres before going back to the throttle
    int gear = 3;              // the gear held all lap
    double apexRpm = 5000;     // RPM at the apex; it rises with speed, held under the limiter
    bool limiter = false;      // on the 8000 rpm limiter for 40 m after the apex
};

constexpr int kMaxRpm = 8000;

// A lap as LapSamples, with speed, brake, throttle and lap time worked out from the shape.
LapSamples makeLap(const LapShape &shape)
{
    const int n = int(kLength / 5) + 1;
    LapSamples s(n);
    const double vMin = shape.apexKmh / 3.6;
    const double apex = 530;
    const double decel = 12;
    const double accel = 5;
    std::vector<double> v(n);
    std::vector<double> brake(n, 0), throttle(n, 1);
    for (int i = 0; i < n; ++i) {
        const double d = i * 5.0;
        double speed = kVmax;
        if (d >= shape.brakeStartM && d <= apex) {
            const double fromStart = d - shape.brakeStartM;
            speed = std::max(vMin, std::sqrt(std::max(0.0, kVmax * kVmax - 2 * decel * fromStart)));
            const double toApex = apex - d;
            throttle[i] = 0;
            if (shape.snapRelease)
                brake[i] = speed > vMin + 0.5 ? 0.9 : 0.0;
            else
                brake[i] = std::clamp(0.2 + toApex / 120.0, 0.0, 0.9);
        } else if (d > apex) {
            const double from = d - apex - shape.throttleDelayM;
            speed = from <= 0 ? vMin : std::min(kVmax, std::sqrt(vMin * vMin + 2 * accel * from));
            if (from <= 0)
                throttle[i] = 0.1;
        }
        v[i] = speed;
    }
    double t = 0;
    for (int i = 0; i < n; ++i) {
        if (i > 0)
            t += 5.0 / ((v[i] + v[i - 1]) / 2);
        s.set(LapSamples::Speed, i, float(v[i] * 3.6));
        s.set(LapSamples::Brake, i, float(brake[i]));
        s.set(LapSamples::Throttle, i, float(throttle[i]));
        s.set(LapSamples::LapTimeMs, i, float(t * 1000));
        s.set(LapSamples::Gear, i, float(shape.gear));
        const double d = i * 5.0;
        double rpm = std::min(7000.0, shape.apexRpm * v[i] / vMin);
        if (shape.limiter && d > 530 && d <= 570)
            rpm = kMaxRpm;
        s.set(LapSamples::Rpm, i, float(rpm));
    }
    return s;
}

DriveState onTrack(float posM, float speedKmh = 200, float brake = 0, float steer = 0, int lap = 2)
{
    DriveState d;
    d.onTrack = true;
    d.lapNo = lap;
    d.posM = posM;
    d.speedKmh = speedKmh;
    d.brake = brake;
    d.steerDeg = steer;
    return d;
}

} // namespace

class TestCoach : public QObject
{
    Q_OBJECT

private slots:
    void sameLapGivesNoCall()
    {
        CoachEngine coach;
        coach.setCorners(oneCorner());
        const LapSamples ref = makeLap({});
        const CornerAnalysis a = coach.analyzeCorner(ref, &ref, 0);
        QCOMPARE(a.result.timeLostMs, 0);
        QVERIFY(!a.call);
    }

    // The corner's own time is saved for the Review track map: the time through the corner window.
    void cornerTimeIsTheWindowTime()
    {
        CoachEngine coach;
        coach.setCorners(oneCorner());
        const LapSamples ref = makeLap({});
        LapShape early;
        early.brakeStartM = 392;
        const CornerAnalysis a = coach.analyzeCorner(makeLap(early), &ref, 0);
        QVERIFY(a.metrics.windowS);
        QVERIFY(a.result.timeMs);
        QCOMPARE(*a.result.timeMs, int(std::lround(*a.metrics.windowS * 1000)));
        const CornerAnalysis same = coach.analyzeCorner(ref, &ref, 0);
        QVERIFY(same.result.timeMs);
        // Slower than the reference by the time lost, give or take the rounding of each.
        QVERIFY(std::abs(*a.result.timeMs - *same.result.timeMs - a.result.timeLostMs) <= 1);
    }

    void earlyBrakePointGivesBrakeLaterCall()
    {
        CoachEngine coach;
        coach.setCorners(oneCorner());
        const LapSamples ref = makeLap({});
        LapShape early;
        early.brakeStartM = 392; // 30 m early
        const CornerAnalysis a = coach.analyzeCorner(makeLap(early), &ref, 0);
        QVERIFY2(a.result.timeLostMs >= CoachEngine::kCallThresholdMs, qPrintable(QString::number(a.result.timeLostMs)));
        QCOMPARE(a.result.cause, QStringLiteral("brake_point"));
        QVERIFY(a.call);
        QVERIFY2(saidAs(a.call->text, QStringLiteral("brake_point"), QStringLiteral("30")), qPrintable(a.call->text));
        QCOMPARE(a.call->detail, QStringLiteral("Braking 30 m before your best lap"));
    }

    void slowReleaseGivesReleaseCall()
    {
        CoachEngine coach;
        coach.setCorners(oneCorner());
        CoachProfile profile;
        profile.carClass = QStringLiteral("Street");
        coach.setProfile(profile);
        const LapSamples ref = makeLap({});
        LapShape snap;
        snap.snapRelease = true;
        snap.apexKmh = 70;
        // Full pressure until the speed is gone, then off at once: 70 km/h by 525 m, 10 km/h under
        // the reference at the apex.
        snap.brakeStartM = 412;
        const CornerAnalysis a = coach.analyzeCorner(makeLap(snap), &ref, 0);
        QVERIFY2(a.result.timeLostMs >= CoachEngine::kCallThresholdMs, qPrintable(QString::number(a.result.timeLostMs)));
        QCOMPARE(a.result.cause, QStringLiteral("release"));
        QVERIFY2(saidAs(a.call->text, QStringLiteral("release")), qPrintable(a.call->text));
    }

    void lateThrottleGivesThrottleCall()
    {
        CoachEngine coach;
        coach.setCorners(oneCorner());
        const LapSamples ref = makeLap({});
        LapShape late;
        late.throttleDelayM = 40;
        const CornerAnalysis a = coach.analyzeCorner(makeLap(late), &ref, 0);
        QCOMPARE(a.result.cause, QStringLiteral("throttle"));
        QVERIFY2(saidAs(a.call->text, QStringLiteral("throttle"), QStringLiteral("40")), qPrintable(a.call->text));
    }

    // The same advice is said in different words from lap to lap, picked at random.
    void sameAdviceVariesInWording()
    {
        CoachEngine coach;
        coach.setCorners(oneCorner());
        coach.seedWordings(7);
        const LapSamples ref = makeLap({});
        LapShape early;
        early.brakeStartM = 392;
        const LapSamples lap = makeLap(early);
        QSet<QString> heard;
        for (int i = 0; i < 40; ++i) {
            const QString text = coach.analyzeCorner(lap, &ref, 0).call->text;
            QVERIFY2(saidAs(text, QStringLiteral("brake_point"), QStringLiteral("30")), qPrintable(text));
            heard.insert(text);
        }
        QVERIFY2(heard.size() >= 3, qPrintable(QString::number(heard.size())));
    }

    // Every cause has 3 to 6 wordings; each is one sentence, fills in its number, and has no em
    // dash. The corner name goes first, added by the engine.
    void everyCauseHasThreeToSixWordings()
    {
        const QStringList withNumber = {QStringLiteral("brake_point"), QStringLiteral("throttle"),
                                        QStringLiteral("coast"), QStringLiteral("min_speed"),
                                        QStringLiteral("gear_down"), QStringLiteral("gear_up")};
        const QStringList withoutNumber = {QStringLiteral("release"), QStringLiteral("lockup"),
                                           QStringLiteral("wheelspin")};
        for (const QString &cause : withNumber + withoutNumber) {
            const bool numbered = withNumber.contains(cause);
            const QStringList list = CoachEngine::wordings(cause, QStringLiteral("12"));
            QVERIFY2(list.size() >= 3 && list.size() <= 6, qPrintable(cause));
            QCOMPARE(QSet<QString>(list.begin(), list.end()).size(), list.size());
            for (const QString &w : list) {
                QVERIFY2(w.endsWith(u'.'), qPrintable(w));
                QVERIFY2(!w.contains(QStringLiteral("%1")), qPrintable(w));
                QVERIFY2(!w.contains(QChar(0x2014)), qPrintable(w));
                QVERIFY2(w.contains(QLatin1String("12")) == numbered, qPrintable(w));
                QVERIFY2(w.at(0).isLower() || w.at(0).isDigit(), qPrintable(w)); // follows "Name: "
            }
        }
    }

    // A gear higher than the best lap at the apex, and slower there: one gear lower.
    void higherGearThanBestLapGivesGearDown()
    {
        CoachEngine coach;
        coach.setCorners(oneCorner());
        const LapSamples ref = makeLap({});
        LapShape tall;
        tall.gear = 4;
        tall.apexKmh = 74;
        const CornerAnalysis a = coach.analyzeCorner(makeLap(tall), &ref, 0);
        QVERIFY2(a.result.timeLostMs >= CoachEngine::kCallThresholdMs, qPrintable(QString::number(a.result.timeLostMs)));
        QCOMPARE(a.result.cause, QStringLiteral("gear_down"));
        QVERIFY2(saidAs(a.call->text, QStringLiteral("gear_down"), QStringLiteral("one gear")), qPrintable(a.call->text));
        QCOMPARE(a.call->detail, QStringLiteral("Gear 4 at the apex, 3 on your best lap"));
        QCOMPARE(*a.metrics.apexGear, 4);
    }

    void lowerGearThanBestLapGivesGearUp()
    {
        CoachEngine coach;
        coach.setCorners(oneCorner());
        const LapSamples ref = makeLap({});
        LapShape shortGear;
        shortGear.gear = 2;
        shortGear.apexKmh = 74;
        const CornerAnalysis a = coach.analyzeCorner(makeLap(shortGear), &ref, 0);
        QCOMPARE(a.result.cause, QStringLiteral("gear_up"));
        QVERIFY2(saidAs(a.call->text, QStringLiteral("gear_up"), QStringLiteral("one gear")), qPrintable(a.call->text));
    }

    // Same gear as the best lap: no gear call, the time lost is called as before.
    void sameGearAsBestLapIsNotAGearCall()
    {
        CoachEngine coach;
        coach.setCorners(oneCorner());
        const LapSamples ref = makeLap({});
        LapShape early;
        early.brakeStartM = 392;
        const CornerAnalysis a = coach.analyzeCorner(makeLap(early), &ref, 0);
        QVERIFY(a.call);
        QCOMPARE(a.result.cause, QStringLiteral("brake_point"));
        QVERIFY(!a.second || !a.second->cause.startsWith(QLatin1String("gear_")));
    }

    // No best lap yet: lugging at the apex is one gear lower, the limiter on the way out one higher.
    void withoutBestLapGearComesFromRpm()
    {
        CoachEngine coach;
        coach.setCorners(oneCorner());
        CoachProfile profile;
        profile.maxRpm = kMaxRpm;
        coach.setProfile(profile);

        LapShape lugging;
        lugging.gear = 4;
        lugging.apexRpm = 3000; // 37 percent of the limit
        CornerAnalysis a = coach.analyzeCorner(makeLap(lugging), nullptr, 0);
        QVERIFY(a.call);
        QCOMPARE(a.call->cause, QStringLiteral("gear_down"));
        QVERIFY2(a.call->detail.startsWith(QLatin1String("Gear 4 at 300")), qPrintable(a.call->detail));
        QVERIFY2(a.call->detail.endsWith(QLatin1String("rpm at the apex, 38 percent of the limit")), qPrintable(a.call->detail));

        LapShape revving;
        revving.gear = 2;
        revving.limiter = true;
        a = coach.analyzeCorner(makeLap(revving), nullptr, 0);
        QVERIFY(a.call);
        QCOMPARE(a.call->cause, QStringLiteral("gear_up"));
        QVERIFY2(saidAs(a.call->text, QStringLiteral("gear_up"), QStringLiteral("one gear")), qPrintable(a.call->text));

        // A healthy RPM is no call; nor is anything without the car's max RPM.
        QVERIFY(!coach.analyzeCorner(makeLap({}), nullptr, 0).call);
        coach.setProfile(CoachProfile());
        QVERIFY(!coach.analyzeCorner(makeLap(lugging), nullptr, 0).call);
    }

    void lapInProgressWaitsForTheCornerToEnd()
    {
        CoachEngine coach;
        coach.setCorners(oneCorner());
        const LapSamples ref = makeLap({});
        LapShape early;
        early.brakeStartM = 392;
        const CornerAnalysis a = coach.analyzeCorner(makeLap(early), &ref, 0, 100); // only 500 m driven
        QVERIFY(!a.call);
        QVERIFY(!a.metrics.windowS);
        QVERIFY(!a.result.timeMs);
    }

    void lockupNotCalledForAbsCars()
    {
        CoachEngine coach;
        coach.setCorners(oneCorner());
        LapSamples lap = makeLap({});
        for (int i = 86; i < 104; ++i) {
            lap.set(LapSamples::SlipFL, i, 0.9f);
            lap.set(LapSamples::SlipFL + 1, i, 0.9f);
            lap.set(LapSamples::Brake, i, 0.9f);
        }
        CoachProfile abs;
        abs.hasAbs = true;
        coach.setProfile(abs);
        QVERIFY(!coach.analyzeCorner(lap, nullptr, 0).call);
        CoachProfile noAbs;
        coach.setProfile(noAbs);
        const CornerAnalysis a = coach.analyzeCorner(lap, nullptr, 0);
        QVERIFY(a.call);
        QCOMPARE(a.result.cause, QStringLiteral("lockup"));
    }

    // SpeechScheduler

    void nothingSpokenUnderBraking()
    {
        SpeechScheduler s;
        s.setBrakingPoints({422}, kLength);
        s.enqueue({0, QStringLiteral("call")});
        QVERIFY(!s.tick(onTrack(700, 120, 0.6f)));
        QVERIFY(!s.tick(onTrack(700, 120, 0, 45)));
        QVERIFY(s.tick(onTrack(700, 120)));
    }

    void waitsForThreeSecondsToTheNextBrakingZone()
    {
        SpeechScheduler s;
        s.setBrakingPoints({422}, kLength);
        s.enqueue({0, QStringLiteral("call")});
        // 100 m at 200 km/h is 1.8 s: wait.
        QVERIFY(!s.tick(onTrack(322, 200)));
        // 400 m away is 7 s: speak.
        QVERIFY(s.tick(onTrack(22, 200)));
    }

    void answersSkipTheThreeSecondRuleButNotBraking()
    {
        SpeechScheduler s;
        s.setBrakingPoints({422}, kLength);
        SpeechItem a;
        a.text = QStringLiteral("answer");
        a.answer = true;
        s.enqueue(a);
        QVERIFY(!s.tick(onTrack(400, 200, 0.5f)));
        QVERIFY(s.tick(onTrack(322, 200)));
    }

    void oneAtATime()
    {
        SpeechScheduler s;
        s.enqueue({0, QStringLiteral("one")});
        s.enqueue({0, QStringLiteral("two")});
        DriveState pits;
        QCOMPARE(s.tick(pits)->text, QStringLiteral("one"));
        QVERIFY(!s.tick(pits));
        s.finished();
        QCOMPARE(s.tick(pits)->text, QStringLiteral("two"));
    }

    void callsOlderThanOneLapAreDropped()
    {
        SpeechScheduler s;
        s.setBrakingPoints({422}, kLength);
        SpeechItem item;
        item.text = QStringLiteral("old");
        item.lapNo = 2;
        item.posM = 600;
        s.enqueue(item);
        // Next lap, past where it was made, and braking so it cannot be said first.
        QVERIFY(!s.tick(onTrack(650, 100, 0.8f, 0, 3)));
        QCOMPARE(s.queued(), 0);
        QCOMPARE(s.takeDropped().size(), 1);
    }

    void offClearsAndBlocks()
    {
        SpeechScheduler s;
        s.enqueue({0, QStringLiteral("call")});
        s.setEnabled(false);
        QCOMPARE(s.queued(), 0);
        QCOMPARE(s.enqueue({0, QStringLiteral("more")}), 0);
        QVERIFY(!s.tick(DriveState()));
    }
};

QTEST_GUILESS_MAIN(TestCoach)
#include "tst_coach.moc"
