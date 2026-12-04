#pragma once

#include "store/LapSamples.h"

#include <QString>

#include <optional>

namespace genxrace::trackmap {

// How a corner or sector of the selected lap went against your best this session, for the
// Review track map colours: "fastest", "good" (within 0.10 s), "okay" (0.10 to 0.30 s), "bad"
// (over 0.30 s), or "none" when there is no time to compare. The best comes from valid laps only,
// so only a valid lap can be the fastest.
QString rate(std::optional<int> ms, std::optional<int> bestMs, bool validLap);

// "Fastest", "Good", "Okay", "Bad", "No time"
QString rateLabel(const QString &rating);

// 9812 -> "9.812 s"
QString seconds(int ms);

// 340 -> "+0.34 s", -20 -> "-0.02 s", 0 -> "0.00 s"
QString delta(int ms);

// Where on the lap (0 to 1) the lap time first reaches ms, from the lap's own samples.
double positionAtTime(const LapSamples &samples, double ms);

} // namespace genxrace::trackmap
