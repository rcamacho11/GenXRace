#pragma once

#include <QByteArray>
#include <QString>
#include <QVector>

#include <optional>

namespace genxrace {

// ai/fast_lane.ai, the AI racing line. Version 7 seen on Spa (4470 points):
//   int32 version, int32 pointCount, int32 lapTime, int32 sampleCount
//   pointCount x { float x, y, z, distance; int32 id }
//   int32 extraCount, then extraCount x 18 floats: speed (m/s), gas, brake, latG, radius,
//   sideLeft, sideRight, camber, direction, normal xyz, length, forward xyz, tag, grade
// Anything after that is not read. Other versions are refused rather than guessed at.
class FastLaneAi
{
public:
    struct Point
    {
        float x = 0;
        float z = 0;
        float distanceM = 0; // along the line from the start
        float speedKmh = 0;  // 0 when the file has no extra data
        float gas = 0;
        float brake = 0;
        float sideLeft = 0;  // metres from the line to the track edge on each side, 0 when unknown
        float sideRight = 0;
    };

    static constexpr int kVersion = 7;

    static std::optional<FastLaneAi> parse(const QByteArray &data, QString *error = nullptr);
    static std::optional<FastLaneAi> readFile(const QString &path, QString *error = nullptr);

    int version() const { return m_version; }
    const QVector<Point> &points() const { return m_points; }
    bool hasSpeeds() const { return m_hasExtra; }
    float lengthM() const { return m_points.isEmpty() ? 0.0f : m_points.last().distanceM; }

private:
    int m_version = 0;
    bool m_hasExtra = false;
    QVector<Point> m_points;
};

} // namespace genxrace
