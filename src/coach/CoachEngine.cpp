#include "coach/CoachEngine.h"

#include <algorithm>
#include <cmath>

namespace genxrace {

namespace {

// Wheel slip in AC units that counts as a locked front or a spinning rear (normal grip sits
// well under 0.1), held for at least this many 5 m points.
constexpr float kSlipLimit = 0.4f;
constexpr int kSlipPoints = 3;

int roundTo5(double metres)
{
    return std::max(5, int(std::lround(metres / 5.0)) * 5);
}

QString oneDecimal(double v)
{
    return QString::number(v, 'f', 1);
}

struct Candidate
{
    QString cause;
    double estMs;
    QString number; // the number the call gives, if any, as spoken
    QString detail;
};

} // namespace

QStringList CoachEngine::wordings(const QString &cause, const QString &n)
{
    auto fill = [&n](std::initializer_list<const char *> list) {
        QStringList out;
        for (const char *w : list) {
            const QString t = QString::fromLatin1(w);
            out.append(t.contains(QLatin1String("%1")) ? t.arg(n) : t);
        }
        return out;
    };
    if (cause == QLatin1String("brake_point"))
        return fill({"brake %1 metres later.", "you can brake %1 metres later.", "braking early, go %1 metres deeper.",
                     "brake later, about %1 metres.", "hold off the brake %1 metres longer."});
    if (cause == QLatin1String("throttle"))
        return fill({"throttle %1 metres earlier.", "get on the power %1 metres sooner.",
                     "pick up the throttle %1 metres earlier.", "late on the power, %1 metres earlier."});
    if (cause == QLatin1String("coast"))
        return fill({"less coasting, %1 seconds off both pedals.", "cut the coasting, %1 seconds off both pedals.",
                     "go from brake to throttle, %1 seconds coasting.",
                     "coasting %1 seconds, get to the throttle sooner."});
    if (cause == QLatin1String("min_speed"))
        return fill({"carry %1 km/h more to the apex.", "slow at the apex, carry %1 km/h more.",
                     "more speed to the apex, %1 km/h.", "roll %1 km/h more into the apex."});
    if (cause == QLatin1String("release"))
        return fill({"release the brake more slowly into the apex.", "trail the brake to the apex.",
                     "ease off the brake more gradually.", "letting go of the brake too soon, trail it in."});
    if (cause == QLatin1String("gear_down"))
        return fill({"%1 lower through the apex.", "wrong gear, go down %1.", "too high a gear, drop %1 for the apex.",
                     "shift down %1 before you turn in."});
    if (cause == QLatin1String("gear_up"))
        return fill({"%1 higher through the apex.", "wrong gear, go up %1.", "too low a gear, take %1 higher.",
                     "shift up %1 before you turn in."});
    if (cause == QLatin1String("line_turn_in"))
        return fill({"turn in from further out, %1 metres.", "start the corner from the outside, %1 metres wider.",
                     "use more track on the way in, %1 metres to the outside.",
                     "go wider before you turn in, %1 metres."});
    if (cause == QLatin1String("line_apex"))
        return fill({"tighter to the apex, %1 metres.", "get %1 metres closer to the apex.",
                     "missing the apex by %1 metres, tighten it up.", "hug the inside, %1 metres tighter at the apex."});
    if (cause == QLatin1String("line_exit"))
        return fill({"use all the track on exit, %1 metres more.", "let it run out %1 metres wider on exit.",
                     "open the exit, %1 metres more to the outside.",
                     "unwind and use %1 metres more track on exit."});
    if (cause == QLatin1String("lockup"))
        return fill({"ease the brake, the fronts are locking.", "fronts locking, less pressure at the top of the stop.",
                     "too much brake, the fronts are locking.", "lockup, back off the first hit of brake."});
    if (cause == QLatin1String("wheelspin"))
        return fill({"smoother on the throttle, the rears are spinning.", "wheelspin, roll on as you unwind the wheel.",
                     "rears spinning, squeeze the throttle in.", "gentler on the power, the rears are spinning."});
    return {};
}

bool CoachProfile::downforce() const
{
    return carClass == QLatin1String("GT3") || carClass == QLatin1String("GT2") || carClass == QLatin1String("LMP")
        || carClass == QLatin1String("F1");
}

std::pair<int, int> CoachEngine::window(int cornerIndex, int sampleCount) const
{
    const auto &corners = m_map.corners();
    const CoachCorner &c = corners.at(cornerIndex);
    double prevEnd = 0;
    double nextStart = m_map.trackLengthM();
    for (int i = cornerIndex - 1; i >= 0; --i) {
        if (corners.at(i).coached) {
            prevEnd = corners.at(i).endM;
            break;
        }
    }
    for (int i = cornerIndex + 1; i < corners.size(); ++i) {
        if (corners.at(i).coached) {
            nextStart = corners.at(i).startM;
            break;
        }
    }
    double from = std::max({0.0, c.startM - 250.0, prevEnd});
    if (c.aiBrakeM)
        from = std::max(prevEnd, std::min(from, *c.aiBrakeM - 30.0));
    double to = std::min({m_map.trackLengthM(), c.endM + 150.0, std::max(c.endM + 20.0, nextStart - 60.0)});
    const int a = std::clamp(int(std::floor(from / LapSamples::kStepM)), 0, std::max(0, sampleCount - 1));
    const int b = std::clamp(int(std::ceil(to / LapSamples::kStepM)), 0, std::max(0, sampleCount - 1));
    return {a, std::max(a, b)};
}

CornerMetrics CoachEngine::measure(const LapSamples &lap, int cornerIndex, int filled) const
{
    CornerMetrics m;
    const int count = lap.sampleCount();
    if (count == 0 || cornerIndex < 0 || cornerIndex >= m_map.corners().size())
        return m;
    if (filled < 0)
        filled = count;
    const auto [from, to] = window(cornerIndex, count);
    if (to >= filled || to <= from)
        return m;

    const CoachCorner &c = m_map.corners().at(cornerIndex);
    const float step = LapSamples::kStepM;
    auto at = [&](int ch, int i) { return lap.value(ch, i); };
    auto timeS = [&](int i) { return at(LapSamples::LapTimeMs, i) / 1000.0; };

    // Minimum speed inside the corner.
    const int cornerFrom = std::clamp(int((c.startM - 30) / step), from, to);
    const int cornerTo = std::clamp(int((c.endM + 30) / step), from, to);
    int minIdx = cornerFrom;
    for (int i = cornerFrom; i <= cornerTo; ++i) {
        if (at(LapSamples::Speed, i) < at(LapSamples::Speed, minIdx))
            minIdx = i;
    }
    m.minSpeedKmh = at(LapSamples::Speed, minIdx);
    m.minSpeedAtM = minIdx * double(step);

    // Braking: the first point over 10 percent before the apex, then its peak and release.
    int brakeIdx = -1;
    for (int i = from; i <= minIdx; ++i) {
        if (at(LapSamples::Brake, i) > 0.1f) {
            brakeIdx = i;
            break;
        }
    }
    int brakeOffIdx = -1;
    if (brakeIdx >= 0) {
        m.brakePointM = brakeIdx * double(step);
        m.brakeSpeedKmh = at(LapSamples::Speed, brakeIdx);
        int peakIdx = brakeIdx;
        for (int i = brakeIdx; i <= minIdx; ++i) {
            if (at(LapSamples::Brake, i) > at(LapSamples::Brake, peakIdx))
                peakIdx = i;
        }
        m.peakBrake = at(LapSamples::Brake, peakIdx);
        for (int i = peakIdx; i <= to; ++i) {
            if (at(LapSamples::Brake, i) < 0.05f) {
                brakeOffIdx = i;
                break;
            }
        }
        // The release is the time from the last point near peak pressure to off the brake: long
        // when the brake is trailed into the apex, short when it is let go at once.
        if (brakeOffIdx >= 0) {
            int releaseFrom = peakIdx;
            for (int i = peakIdx; i < brakeOffIdx; ++i) {
                if (at(LapSamples::Brake, i) >= 0.9f * *m.peakBrake)
                    releaseFrom = i;
            }
            m.releaseS = timeS(brakeOffIdx) - timeS(releaseFrom);
        }

        int run = 0;
        for (int i = brakeIdx; i <= minIdx; ++i) {
            const float front = (at(LapSamples::SlipFL, i) + at(LapSamples::SlipFL + 1, i)) / 2;
            run = (at(LapSamples::Brake, i) > 0.3f && front > kSlipLimit) ? run + 1 : 0;
            if (run >= kSlipPoints)
                m.lockup = true;
        }
    }

    // Exit: throttle pick-up and full throttle after the apex.
    int throttleIdx = -1;
    for (int i = minIdx; i <= to; ++i) {
        if (at(LapSamples::Throttle, i) >= 0.3f) {
            throttleIdx = i;
            break;
        }
    }
    if (throttleIdx >= 0)
        m.throttlePointM = throttleIdx * double(step);
    for (int i = minIdx; i <= to; ++i) {
        if (at(LapSamples::Throttle, i) >= 0.95f) {
            m.fullThrottleS = timeS(i) - timeS(minIdx);
            break;
        }
    }
    int run = 0;
    for (int i = minIdx; i <= to; ++i) {
        const float rear = (at(LapSamples::SlipFL + 2, i) + at(LapSamples::SlipFL + 3, i)) / 2;
        run = (at(LapSamples::Throttle, i) > 0.5f && rear > kSlipLimit) ? run + 1 : 0;
        if (run >= kSlipPoints)
            m.wheelspin = true;
    }

    // Gear and RPM at the apex, and whether the engine hits the limiter on the way out.
    const int apexGear = int(std::lround(at(LapSamples::Gear, minIdx)));
    if (apexGear > 0) {
        m.apexGear = apexGear;
        m.apexRpm = at(LapSamples::Rpm, minIdx);
        if (m_profile.maxRpm > 0) {
            int onLimiter = 0;
            for (int i = minIdx; i <= cornerTo; ++i) {
                const bool hit = at(LapSamples::Throttle, i) > 0.9f
                    && at(LapSamples::Rpm, i) >= kLimiterShare * m_profile.maxRpm;
                onLimiter = hit ? onLimiter + 1 : 0;
                if (onLimiter >= kSlipPoints)
                    m.limiter = true;
            }
        }
    }

    // Coasting: off both pedals between the end of braking and the throttle.
    const int coastFrom = brakeOffIdx >= 0 ? brakeOffIdx : (brakeIdx >= 0 ? brakeIdx : cornerFrom);
    const int coastTo = throttleIdx >= 0 ? throttleIdx : to;
    for (int i = coastFrom; i < coastTo; ++i) {
        if (at(LapSamples::Throttle, i) < 0.05f && at(LapSamples::Brake, i) < 0.05f
            && at(LapSamples::Speed, i) > 20.0f)
            m.coastS += std::max(0.0, timeS(i + 1) - timeS(i));
    }

    // Where the car crossed the AI line's turn-in, apex and exit.
    if (c.line.turnIn)
        m.lineTurnInM = RacingLine::offset(lap, *c.line.turnIn, filled);
    if (c.line.apex)
        m.lineApexM = RacingLine::offset(lap, *c.line.apex, filled);
    if (c.line.exit)
        m.lineExitM = RacingLine::offset(lap, *c.line.exit, filled);

    m.windowS = timeS(to) - timeS(from);
    return m;
}

CornerAnalysis CoachEngine::analyzeCorner(const LapSamples &lap, const LapSamples *reference, int cornerIndex,
                                          int filled)
{
    CornerAnalysis a;
    if (cornerIndex < 0 || cornerIndex >= m_map.corners().size())
        return a;
    const CoachCorner &corner = m_map.corners().at(cornerIndex);
    const CornerMetrics m = measure(lap, cornerIndex, filled);
    a.metrics = m;

    CornerResult &r = a.result;
    r.cornerNo = corner.cornerNo;
    r.brakePointM = m.brakePointM;
    r.peakBrake = m.peakBrake;
    r.minSpeedKmh = m.minSpeedKmh;
    r.minSpeedAtM = m.minSpeedAtM;
    r.throttlePointM = m.throttlePointM;
    r.fullThrottleS = m.fullThrottleS;
    if (m.coastS > 0)
        r.coastS = m.coastS;
    r.lockup = m.lockup;
    r.wheelspin = m.wheelspin;
    if (!m.windowS)
        return a;
    r.timeMs = int(std::lround(*m.windowS * 1000));

    const bool haveRef = reference && reference->sampleCount() == lap.sampleCount();
    CornerMetrics rm;
    if (haveRef) {
        rm = measure(*reference, cornerIndex);
        if (rm.windowS)
            r.timeLostMs = int(std::lround((*m.windowS - *rm.windowS) * 1000));
    }

    QList<Candidate> cands;
    double minSpeedEst = 0;
    if (haveRef && rm.windowS) {
        double dv = 0;
        if (m.minSpeedKmh && rm.minSpeedKmh)
            dv = *rm.minSpeedKmh - *m.minSpeedKmh;
        if (m.brakePointM && rm.brakePointM) {
            const double early = *rm.brakePointM - *m.brakePointM;
            if (early >= 5) {
                const double v = std::max(10.0, rm.brakeSpeedKmh.value_or(150) / 3.6);
                const int n = roundTo5(early);
                cands.append({QStringLiteral("brake_point"), early / v * 0.5 * 1000, QString::number(n),
                              QStringLiteral("Braking %1 m before your best lap").arg(int(std::lround(early)))});
            }
        }
        if (m.throttlePointM && rm.throttlePointM) {
            const double late = *m.throttlePointM - *rm.throttlePointM;
            if (late >= 8) {
                const double v = std::max(8.0, rm.minSpeedKmh.value_or(80) / 3.6);
                const int n = roundTo5(late);
                cands.append({QStringLiteral("throttle"), late / v * 0.5 * 1000, QString::number(n),
                              QStringLiteral("Throttle %1 m later than your best lap").arg(int(std::lround(late)))});
            }
        }
        const double extraCoast = m.coastS - rm.coastS;
        if (extraCoast >= 0.15) {
            cands.append({QStringLiteral("coast"), extraCoast * 0.5 * 1000, oneDecimal(extraCoast),
                          QStringLiteral("Coasting %1 s before the throttle").arg(oneDecimal(m.coastS))});
        }
        if (dv >= 3 && rm.minSpeedKmh) {
            const double est = dv / std::max(30.0, *rm.minSpeedKmh) * *rm.windowS * 1000 * 0.3;
            minSpeedEst = est;
            const int n = int(std::lround(dv));
            const bool fastCorner = *rm.minSpeedKmh > 150;
            const bool earlyRelease = m.releaseS && rm.releaseS && *m.releaseS < *rm.releaseS * 0.7;
            if (earlyRelease && !(m_profile.downforce() && fastCorner)) {
                cands.append({QStringLiteral("release"), est * 1.2 + 1, QString(),
                              QStringLiteral("Brake released %1 s sooner, %2 km/h slower at the apex")
                                  .arg(oneDecimal(*rm.releaseS - *m.releaseS))
                                  .arg(n)});
            }
            cands.append({QStringLiteral("min_speed"), est, QString::number(n),
                          QStringLiteral("Apex %1 km/h slower").arg(n)});
        }
    }
    // Gear: against the best lap's gear at the apex; with no best lap, from RPM.
    auto gearWords = [](int n) {
        return n == 1 ? QStringLiteral("one gear") : QStringLiteral("%1 gears").arg(n == 2 ? QStringLiteral("two") : QString::number(n));
    };
    bool rpmGear = false;
    if (haveRef && rm.windowS && m.apexGear && rm.apexGear && *m.apexGear != *rm.apexGear) {
        const int diff = *m.apexGear - *rm.apexGear; // above 0: in too high a gear
        const int n = std::abs(diff);
        cands.append({diff > 0 ? QStringLiteral("gear_down") : QStringLiteral("gear_up"),
                      // A slow apex in another gear is the gear's doing: it outranks the apex speed.
                      minSpeedEst > 0 ? minSpeedEst * 1.1 + 1 : 0.3 * std::max(0, r.timeLostMs) + 25.0 * n,
                      gearWords(n),
                      QStringLiteral("Gear %1 at the apex, %2 on your best lap").arg(*m.apexGear).arg(*rm.apexGear)});
    } else if (!haveRef && m.apexGear && m_profile.maxRpm > 0) {
        const double share = m.apexRpm.value_or(0) / m_profile.maxRpm;
        if (*m.apexGear > 1 && share > 0 && share < kLugShare) {
            rpmGear = true;
            cands.append({QStringLiteral("gear_down"), 60, gearWords(1),
                          QStringLiteral("Gear %1 at %2 rpm at the apex, %3 percent of the limit")
                              .arg(*m.apexGear)
                              .arg(int(std::lround(*m.apexRpm)))
                              .arg(int(std::lround(share * 100)))});
        } else if (m.limiter) {
            rpmGear = true;
            cands.append({QStringLiteral("gear_up"), 60, gearWords(1),
                          QStringLiteral("On the limiter in gear %1 on the way out").arg(*m.apexGear)});
        }
    }

    // The line against the AI line: inside at turn-in, wide at the apex, short of the track on
    // exit. With a best lap, only when this lap is further off than the best lap was, so the best
    // lap decides whether it cost time; with none, only when clearly off.
    bool lineCall = false;
    struct LineSide
    {
        const char *cause;
        const std::optional<LineCheck> &check;
        std::optional<double> lap;
        std::optional<double> ref;
        double sign; // +1: off means inside the line, -1: off means outside
        const char *detail;
    };
    const LineSide sides[] = {
        {"line_turn_in", corner.line.turnIn, m.lineTurnInM, rm.lineTurnInM, 1, "Turned in %1 m inside the AI line"},
        {"line_apex", corner.line.apex, m.lineApexM, rm.lineApexM, -1, "Apex %1 m wide of the AI line"},
        {"line_exit", corner.line.exit, m.lineExitM, rm.lineExitM, 1, "Exit %1 m short of the AI line's width"},
    };
    for (const LineSide &side : sides) {
        if (!side.check || !side.lap)
            continue;
        const double off = *side.lap * side.sign;
        const double limit = RacingLine::limitM(*side.check);
        const QString metres = QString::number(int(std::max(1L, std::lround(off))));
        const QString detail = QString::fromLatin1(side.detail).arg(oneDecimal(off));
        const QString cause = QString::fromLatin1(side.cause);
        if (haveRef && rm.windowS) {
            const double refOff = side.ref ? *side.ref * side.sign : 0.0;
            if (off < limit || off - std::max(0.0, refOff) < limit / 2)
                continue;
            const double ratio = off / limit;
            const double est = cause == QLatin1String("line_apex") && minSpeedEst > 0
                ? minSpeedEst * 1.05 + 1
                : 0.25 * std::max(0, r.timeLostMs) + 10.0 * ratio;
            cands.append({cause, est, metres, detail});
        } else if (!haveRef && off >= 2 * limit) {
            lineCall = true;
            cands.append({cause, 50 + off, metres, detail});
        }
    }

    // Lockups count only where ABS does not catch them.
    if (m.lockup && !m_profile.hasAbs && !(haveRef && rm.lockup)) {
        cands.append({QStringLiteral("lockup"), 80, QString(),
                      QStringLiteral("Front lockup under braking")});
    }
    if (m.wheelspin && !(haveRef && rm.wheelspin)) {
        cands.append({QStringLiteral("wheelspin"), 80, QString(),
                      QStringLiteral("Rear wheelspin on exit")});
    }
    std::stable_sort(cands.begin(), cands.end(),
                     [](const Candidate &x, const Candidate &y) { return x.estMs > y.estMs; });
    if (cands.isEmpty())
        return a;

    const bool noRefCall = cands.first().cause == QLatin1String("lockup") || cands.first().cause == QLatin1String("wheelspin")
        || (rpmGear && cands.first().cause.startsWith(QLatin1String("gear_")))
        || (lineCall && cands.first().cause.startsWith(QLatin1String("line_")));
    const bool worthIt = r.timeLostMs >= kCallThresholdMs || (!haveRef && noRefCall);
    if (!worthIt)
        return a;
    r.cause = cands.first().cause;

    auto toCall = [&](const Candidate &cand) {
        CoachCall call;
        call.cornerNo = corner.cornerNo;
        call.cause = cand.cause;
        const QStringList options = wordings(cand.cause, cand.number);
        call.text = corner.name + QStringLiteral(": ") + options.at(int(m_rng.bounded(quint32(options.size()))));
        call.detail = cand.detail;
        call.timeLostMs = r.timeLostMs;
        return call;
    };
    a.call = toCall(cands.first());
    if (cands.size() > 1)
        a.second = toCall(cands.at(1));
    return a;
}

QList<CornerAnalysis> CoachEngine::analyzeLap(const LapSamples &lap, const LapSamples *reference)
{
    QList<CornerAnalysis> list;
    for (int i = 0; i < m_map.corners().size(); ++i) {
        if (!m_map.corners().at(i).coached)
            continue;
        CornerAnalysis a = analyzeCorner(lap, reference, i, -1);
        if (a.metrics.windowS)
            list.append(a);
    }
    return list;
}

} // namespace genxrace
