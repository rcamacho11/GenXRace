#pragma once

#include <QMetaType>
#include <QString>

#include <array>

namespace genxrace {

// One telemetry tick, in GenXRace units, copied out of the AC pages. Plain values so it can
// cross threads in a queued signal and be built by hand in tests.
struct TelemetryFrame
{
    int status = 0;       // ac::Status
    int sessionType = -1; // ac::SessionType
    int physicsPacket = 0;
    int completedLaps = 0;
    int position = 0;
    int currentTimeMs = 0;
    int lastTimeMs = 0;
    int bestTimeMs = 0;
    int sectorIndex = 0;
    int lastSectorMs = 0;
    float sessionTimeLeftMs = 0;
    float normPos = 0;
    bool inPit = false;
    bool inPitLane = false;
    int tyresOut = 0;

    float speedKmh = 0;
    float throttle = 0;
    float brake = 0;
    float steerDeg = 0; // steering wheel degrees, assuming 900 degrees lock to lock
    int gear = 0;       // 0 neutral, -1 reverse
    float rpm = 0;
    std::array<float, 4> tyreCoreC{};
    std::array<float, 4> psi{};
    std::array<float, 4> slip{};
    std::array<float, 4> wear{}; // 0 to 1, 1 is new
    std::array<float, 4> tyreInnerC{};
    std::array<float, 4> tyreMidC{};
    std::array<float, 4> tyreOuterC{};
    float x = 0;
    float z = 0;
    float fuelL = 0;
    float airC = 0;
    float roadC = 0;
    float grip = 0;
    float abs = 0;
    float tc = 0;
    QString compound;
};

// What does not change during a session, from acpmf_static.
struct StaticInfo
{
    QString carId;
    QString trackId;
    QString layout;
    QString playerName;
    int sectorCount = 3;
    float trackLengthM = 0;
    int maxRpm = 0;
    float maxFuelL = 0;
    int numCars = 1;
    QString acVersion;

    bool operator==(const StaticInfo &o) const
    {
        return carId == o.carId && trackId == o.trackId && layout == o.layout;
    }
    bool operator!=(const StaticInfo &o) const { return !(*this == o); }
};

// What the speech scheduler needs, 10 times a second.
struct DriveState
{
    bool onTrack = false;
    int lapNo = 0;    // the lap being driven, counted from 1
    float posM = 0;   // distance from the line
    float speedKmh = 0;
    float brake = 0;
    float steerDeg = 0;
};

} // namespace genxrace

Q_DECLARE_METATYPE(genxrace::TelemetryFrame)
Q_DECLARE_METATYPE(genxrace::StaticInfo)
Q_DECLARE_METATYPE(genxrace::DriveState)
