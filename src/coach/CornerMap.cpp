#include "coach/CornerMap.h"

#include <algorithm>
#include <cmath>
#include <vector>

namespace genxrace {

namespace {

// A slow point on the AI line: where braking for it starts, the apex, and where the speed is back.
struct SpeedZone
{
    double brakeM;
    double apexM;
    double endM;
};

// Corners from the AI line's speed: every local minimum at least 15 km/h under the fastest point
// in the 600 m before it. The brake and gas fields of fast_lane.ai are too sparse to use (at Spa
// fewer than 2 percent of points have either), the speeds are not.
QList<SpeedZone> speedZones(const FastLaneAi &ai)
{
    QList<SpeedZone> zones;
    const auto &pts = ai.points();
    const int n = int(pts.size());
    if (!ai.hasSpeeds() || n < 20)
        return zones;
    // Smooth over 5 points so a single noisy point is not a corner.
    std::vector<double> v(n);
    for (int i = 0; i < n; ++i) {
        double sum = 0;
        int k = 0;
        for (int j = std::max(0, i - 2); j <= std::min(n - 1, i + 2); ++j, ++k)
            sum += pts[j].speedKmh;
        v[i] = sum / k;
    }
    auto dist = [&](int i) { return double(pts[i].distanceM); };
    int i = 1;
    while (i < n - 1) {
        // Walk to the next local minimum.
        if (!(v[i] <= v[i - 1] && v[i] < v[i + 1])) {
            ++i;
            continue;
        }
        int peak = i;
        for (int j = i - 1; j >= 0 && dist(i) - dist(j) <= 600; --j) {
            if (v[j] > v[peak])
                peak = j;
        }
        if (v[peak] - v[i] < 15) {
            ++i;
            continue;
        }
        // Braking starts where the speed first falls away from that peak.
        int brake = peak;
        while (brake < i && v[brake + 1] >= v[peak] - 2)
            ++brake;
        // The corner ends when the speed has recovered most of the way, or 300 m on.
        int end = i;
        const double target = v[i] + 0.6 * (v[peak] - v[i]);
        while (end < n - 1 && v[end] < target && dist(end) - dist(i) < 300)
            ++end;
        const SpeedZone z{dist(brake), dist(i), dist(end)};
        // A second minimum close behind (a chicane) belongs to the same corner.
        if (!zones.isEmpty() && z.apexM - zones.last().apexM < 150) {
            zones.last().endM = std::max(zones.last().endM, z.endM);
        } else {
            zones.append(z);
        }
        i = std::max(i + 1, end);
    }
    return zones;
}

} // namespace

QList<CornerInfo> CornerMap::cornersFromAi(const FastLaneAi &ai)
{
    QList<CornerInfo> corners;
    const double length = ai.lengthM();
    if (length <= 0)
        return corners;
    int no = 0;
    for (const SpeedZone &z : speedZones(ai)) {
        // The corner runs from just before the apex to where the car is back on the power.
        const double start = std::max(z.brakeM, z.apexM - 60);
        if (z.endM - start < 20)
            continue;
        CornerInfo c;
        c.cornerNo = no;
        c.name = QStringLiteral("Turn %1").arg(no + 1);
        c.startPos = std::clamp(start / length, 0.0, 1.0);
        c.endPos = std::clamp(z.endM / length, 0.0, 1.0);
        c.source = QStringLiteral("fast_lane_ai");
        corners.append(c);
        ++no;
    }
    return corners;
}

CornerMap CornerMap::build(const QList<CornerInfo> &sections, const std::optional<FastLaneAi> &ai,
                           double trackLengthM)
{
    CornerMap map;
    map.m_length = trackLengthM;
    map.m_infos = sections;
    if (map.m_infos.isEmpty() && ai)
        map.m_infos = cornersFromAi(*ai);

    // AI braking points, in metres on the AI line scaled to the track length.
    QList<double> aiBrakes;
    if (ai && ai->lengthM() > 0) {
        const double scale = trackLengthM / ai->lengthM();
        for (const SpeedZone &z : speedZones(*ai))
            aiBrakes.append(z.brakeM * scale);
    }

    const RacingLine line = ai ? RacingLine::fromAi(*ai, trackLengthM) : RacingLine();

    for (const CornerInfo &info : std::as_const(map.m_infos)) {
        CoachCorner c;
        c.cornerNo = info.cornerNo;
        c.name = info.name;
        c.startM = info.startPos * trackLengthM;
        c.endM = info.endPos * trackLengthM;
        c.coached = !info.name.contains(QLatin1String("straight"), Qt::CaseInsensitive) && c.endM > c.startM;
        // The AI brake point that falls just before this corner (or in it).
        for (double b : std::as_const(aiBrakes)) {
            if (b >= c.startM - 250 && b <= c.startM + (c.endM - c.startM) / 2) {
                c.aiBrakeM = b;
                break;
            }
        }
        if (c.coached)
            c.line = line.checksFor(c.startM, c.endM);
        map.m_corners.append(c);
    }
    std::sort(map.m_corners.begin(), map.m_corners.end(),
              [](const CoachCorner &a, const CoachCorner &b) { return a.startM < b.startM; });
    return map;
}

QList<double> CornerMap::brakingPointsM() const
{
    QList<double> points;
    for (const CoachCorner &c : m_corners) {
        if (!c.coached)
            continue;
        points.append(c.aiBrakeM ? *c.aiBrakeM : std::max(0.0, c.startM - 120));
    }
    std::sort(points.begin(), points.end());
    return points;
}

} // namespace genxrace
