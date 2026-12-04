#include "app/TrackMapData.h"

#include <cstdlib>

namespace genxrace::trackmap {

QString rate(std::optional<int> ms, std::optional<int> bestMs, bool validLap)
{
    if (!ms || !bestMs)
        return QStringLiteral("none");
    const int off = *ms - *bestMs;
    if (validLap && off <= 0)
        return QStringLiteral("fastest");
    if (off <= 100)
        return QStringLiteral("good");
    if (off <= 300)
        return QStringLiteral("okay");
    return QStringLiteral("bad");
}

QString rateLabel(const QString &rating)
{
    if (rating == QLatin1String("fastest"))
        return QStringLiteral("Fastest");
    if (rating == QLatin1String("good"))
        return QStringLiteral("Good");
    if (rating == QLatin1String("okay"))
        return QStringLiteral("Okay");
    if (rating == QLatin1String("bad"))
        return QStringLiteral("Bad");
    return QStringLiteral("No time");
}

QString seconds(int ms)
{
    return QStringLiteral("%1 s").arg(QString::number(ms / 1000.0, 'f', 3));
}

QString delta(int ms)
{
    if (ms == 0)
        return QStringLiteral("0.00 s");
    return QStringLiteral("%1%2 s").arg(ms < 0 ? QStringLiteral("-") : QStringLiteral("+"),
                                        QString::number(std::abs(ms) / 1000.0, 'f', 2));
}

double positionAtTime(const LapSamples &samples, double ms)
{
    const int n = samples.sampleCount();
    if (n < 2)
        return 0;
    for (int i = 0; i < n; ++i) {
        if (samples.value(LapSamples::LapTimeMs, i) >= ms)
            return double(i) / (n - 1);
    }
    return 1;
}

} // namespace genxrace::trackmap
