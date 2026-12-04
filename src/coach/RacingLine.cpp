#include "coach/RacingLine.h"

#include <QVariantMap>

#include <algorithm>
#include <cmath>

namespace genxrace {

namespace {

// Direction and curvature are taken over this many metres either side, so the AI line's small
// wobbles are not corners.
constexpr double kTangentM = 5;
constexpr double kCurveM = 12;
// Turn-in and exit: where the curvature falls under this share of the apex's.
constexpr double kEdgeShare = 0.3;
constexpr double kMaxEntryM = 200;
constexpr double kMaxExitM = 250;
// A crossing further than this from the check is another part of the track.
constexpr double kMaxOffsetM = 25;

} // namespace

RacingLine RacingLine::fromAi(const FastLaneAi &ai, double trackLengthM)
{
    RacingLine line;
    const auto &pts = ai.points();
    const int n = int(pts.size());
    if (n < 20 || ai.lengthM() <= 0 || trackLengthM <= 0)
        return line;
    const double scale = trackLengthM / ai.lengthM();
    line.m_length = trackLengthM;
    line.m_speeds = ai.hasSpeeds();
    line.m_points.resize(n);
    for (int i = 0; i < n; ++i) {
        Point &p = line.m_points[i];
        p.x = pts[i].x;
        p.z = pts[i].z;
        p.m = pts[i].distanceM * scale;
        p.speed = pts[i].speedKmh;
        p.width = std::max(0.0f, pts[i].sideLeft) + std::max(0.0f, pts[i].sideRight);
    }
    auto &P = line.m_points;
    // The point a distance before or after i, wrapping round the lap.
    auto offsetIndex = [&](int i, double metres) {
        int j = i;
        double done = 0;
        const int step = metres >= 0 ? 1 : -1;
        for (int k = 0; k < n && done < std::abs(metres); ++k) {
            const int next = (j + step + n) % n;
            done += std::hypot(P[next].x - P[j].x, P[next].z - P[j].z);
            j = next;
        }
        return j;
    };
    for (int i = 0; i < n; ++i) {
        const int a = offsetIndex(i, -kTangentM);
        const int b = offsetIndex(i, kTangentM);
        const double dx = P[b].x - P[a].x;
        const double dz = P[b].z - P[a].z;
        const double len = std::hypot(dx, dz);
        if (len > 0) {
            P[i].tx = dx / len;
            P[i].tz = dz / len;
        }
    }
    for (int i = 0; i < n; ++i) {
        const int a = offsetIndex(i, -kCurveM);
        const int b = offsetIndex(i, kCurveM);
        const double cross = P[a].tx * P[b].tz - P[a].tz * P[b].tx;
        const double dot = P[a].tx * P[b].tx + P[a].tz * P[b].tz;
        const double angle = std::atan2(cross, dot);
        P[i].curve = angle / (2 * kCurveM);
    }
    return line;
}

int RacingLine::indexAt(double m) const
{
    if (m_points.empty())
        return -1;
    const auto it = std::lower_bound(m_points.begin(), m_points.end(), m,
                                     [](const Point &p, double v) { return p.m < v; });
    if (it == m_points.end())
        return int(m_points.size()) - 1;
    return int(it - m_points.begin());
}

LineCheck RacingLine::checkAt(int i, double insideSign) const
{
    const Point &p = m_points[size_t(i)];
    LineCheck c;
    c.atM = p.m;
    c.x = p.x;
    c.z = p.z;
    c.tx = p.tx;
    c.tz = p.tz;
    c.inside = insideSign;
    c.widthM = p.width;
    return c;
}

CornerLine RacingLine::checksFor(double startM, double endM) const
{
    CornerLine out;
    if (m_points.empty() || endM <= startM)
        return out;
    const int from = indexAt(startM);
    const int to = indexAt(endM);
    if (from < 0 || to <= from)
        return out;

    // Apex: the AI's slowest point in the corner, or its tightest without speeds.
    int apex = from;
    for (int i = from; i <= to; ++i) {
        const Point &p = m_points[size_t(i)];
        const Point &best = m_points[size_t(apex)];
        if (m_speeds ? p.speed < best.speed : std::abs(p.curve) > std::abs(best.curve))
            apex = i;
    }
    // The tightest point near the apex gives the corner's direction.
    int tight = apex;
    for (int i = std::max(from, apex - 20); i <= std::min(to, apex + 20); ++i) {
        if (std::abs(m_points[size_t(i)].curve) > std::abs(m_points[size_t(tight)].curve))
            tight = i;
    }
    const double k = m_points[size_t(tight)].curve;
    if (std::abs(k) < 1.0 / kMaxRadiusM)
        return out;
    const double sign = k > 0 ? 1.0 : -1.0;
    const int n = int(m_points.size());
    auto turning = [&](int i) { return m_points[size_t(i)].curve * sign >= kEdgeShare * std::abs(k); };

    int in = tight;
    while (in > 0 && turning(in - 1) && m_points[size_t(tight)].m - m_points[size_t(in - 1)].m < kMaxEntryM)
        --in;
    int ex = tight;
    while (ex < n - 1 && turning(ex + 1) && m_points[size_t(ex + 1)].m - m_points[size_t(tight)].m < kMaxExitM)
        ++ex;

    out.apex = checkAt(apex, sign);
    if (in < apex)
        out.turnIn = checkAt(in, sign);
    if (ex > apex)
        out.exit = checkAt(ex, sign);
    return out;
}

std::optional<double> RacingLine::offset(const LapSamples &lap, const LineCheck &c, int filled)
{
    const int count = lap.sampleCount();
    if (count < 2)
        return std::nullopt;
    if (filled < 0 || filled > count)
        filled = count;
    const double step = lap.stepM();
    const int a = std::clamp(int((c.atM - 80) / step), 0, filled - 1);
    const int b = std::clamp(int((c.atM + 80) / step), 0, filled - 1);
    auto along = [&](int i) {
        return (lap.value(LapSamples::PosX, i) - c.x) * c.tx + (lap.value(LapSamples::PosZ, i) - c.z) * c.tz;
    };
    std::optional<double> best;
    double bestGap = 1e18;
    for (int i = a; i < b; ++i) {
        const double x0 = lap.value(LapSamples::PosX, i);
        const double z0 = lap.value(LapSamples::PosZ, i);
        const double x1 = lap.value(LapSamples::PosX, i + 1);
        const double z1 = lap.value(LapSamples::PosZ, i + 1);
        if ((x0 == 0 && z0 == 0) || (x1 == 0 && z1 == 0))
            continue; // no position recorded
        const double f0 = along(i);
        const double f1 = along(i + 1);
        if (!(f0 <= 0 && f1 > 0))
            continue;
        const double t = f0 == f1 ? 0 : -f0 / (f1 - f0);
        const double x = x0 + (x1 - x0) * t;
        const double z = z0 + (z1 - z0) * t;
        const double lateral = ((x - c.x) * -c.tz + (z - c.z) * c.tx) * c.inside;
        if (std::abs(lateral) > kMaxOffsetM)
            continue;
        const double gap = std::abs((i + t) * step - c.atM);
        if (gap < bestGap) {
            bestGap = gap;
            best = lateral;
        }
    }
    return best;
}

double RacingLine::limitM(const LineCheck &c)
{
    return c.widthM > 0 ? std::max(1.0, 0.12 * c.widthM) : 1.5;
}

QVariantList RacingLine::outline(double fromM, double toM, int maxPoints) const
{
    QVariantList out;
    if (m_points.empty() || m_length <= 0)
        return out;
    if (toM < 0)
        toM = m_length;
    const int a = std::max(0, indexAt(fromM));
    const int b = std::max(a, indexAt(toM));
    const int stepI = std::max(1, (b - a + 1) / std::max(2, maxPoints));
    for (int i = a; i <= b; i += stepI) {
        const Point &p = m_points[size_t(i)];
        out.append(QVariantMap{{QStringLiteral("x"), p.x}, {QStringLiteral("z"), p.z},
                               {QStringLiteral("pos"), p.m / m_length}});
    }
    return out;
}

} // namespace genxrace
