#include "content/FastLaneAi.h"

#include <QFile>

#include <cstring>

namespace genxrace {

namespace {

template <typename T>
bool readAt(const QByteArray &data, qsizetype offset, T *out)
{
    if (offset < 0 || offset + qsizetype(sizeof(T)) > data.size())
        return false;
    std::memcpy(out, data.constData() + offset, sizeof(T));
    return true;
}

} // namespace

std::optional<FastLaneAi> FastLaneAi::parse(const QByteArray &data, QString *error)
{
    auto fail = [&](const QString &message) -> std::optional<FastLaneAi> {
        if (error)
            *error = message;
        return std::nullopt;
    };
    qint32 header[4];
    if (!readAt(data, 0, &header))
        return fail(QStringLiteral("fast_lane.ai is too short"));
    if (header[0] != kVersion)
        return fail(QStringLiteral("fast_lane.ai version %1 is not supported").arg(header[0]));
    const qint32 count = header[1];
    if (count <= 1 || count > 1000000)
        return fail(QStringLiteral("fast_lane.ai has %1 points").arg(count));

    FastLaneAi ai;
    ai.m_version = header[0];
    ai.m_points.resize(count);
    qsizetype off = 16;
    for (qint32 i = 0; i < count; ++i, off += 20) {
        float p[4];
        if (!readAt(data, off, &p))
            return fail(QStringLiteral("fast_lane.ai ends at point %1").arg(i));
        ai.m_points[i].x = p[0];
        ai.m_points[i].z = p[2];
        ai.m_points[i].distanceM = p[3];
    }
    qint32 extra = 0;
    if (readAt(data, off, &extra) && extra == count) {
        off += 4;
        if (off + qsizetype(extra) * 72 <= data.size()) {
            for (qint32 i = 0; i < count; ++i) {
                float e[18];
                readAt(data, off + qsizetype(i) * 72, &e);
                ai.m_points[i].speedKmh = e[0] * 3.6f;
                ai.m_points[i].gas = e[1];
                ai.m_points[i].brake = e[2];
                ai.m_points[i].sideLeft = e[5];
                ai.m_points[i].sideRight = e[6];
            }
            ai.m_hasExtra = true;
        }
    }
    return ai;
}

std::optional<FastLaneAi> FastLaneAi::readFile(const QString &path, QString *error)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        if (error)
            *error = QStringLiteral("Cannot read %1").arg(path);
        return std::nullopt;
    }
    return parse(f.readAll(), error);
}

} // namespace genxrace
