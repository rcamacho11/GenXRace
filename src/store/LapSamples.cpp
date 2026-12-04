#include "store/LapSamples.h"

#include <QtEndian>

#include <cstring>

namespace genxrace {

LapSamples::LapSamples(int sampleCount, float stepM)
    : m_count(sampleCount > 0 ? sampleCount : 0)
    , m_step(stepM)
    , m_data(qsizetype(kChannels) * m_count, 0.0f)
{
}

QByteArray LapSamples::encode() const
{
    QByteArray raw(qsizetype(m_data.size()) * 4, Qt::Uninitialized);
    char *out = raw.data();
    for (float f : m_data) {
        quint32 bits;
        std::memcpy(&bits, &f, 4);
        qToLittleEndian(bits, out);
        out += 4;
    }
    return qCompress(raw);
}

std::optional<LapSamples> LapSamples::decode(int format, float stepM, int sampleCount,
                                             const QByteArray &blob)
{
    if (format != kFormat || sampleCount < 0)
        return std::nullopt;
    const QByteArray raw = sampleCount == 0 && blob.isEmpty() ? QByteArray() : qUncompress(blob);
    if (raw.size() != qsizetype(kChannels) * sampleCount * 4)
        return std::nullopt;

    LapSamples samples(sampleCount, stepM);
    const char *in = raw.constData();
    for (float &f : samples.m_data) {
        const quint32 bits = qFromLittleEndian<quint32>(in);
        std::memcpy(&f, &bits, 4);
        in += 4;
    }
    return samples;
}

bool LapSamples::operator==(const LapSamples &other) const
{
    // Bit for bit, so NaN and -0 round trips count too.
    return m_count == other.m_count && m_step == other.m_step && m_data.size() == other.m_data.size()
        && std::memcmp(m_data.constData(), other.m_data.constData(), size_t(m_data.size()) * 4) == 0;
}

} // namespace genxrace
