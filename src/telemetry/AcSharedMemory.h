#pragma once

// Assetto Corsa shared memory pages (acpmf_physics, acpmf_graphics, acpmf_static), laid out
// from the published AC shared memory reference (shared memory version 1.7, AC 1.16). The AC
// sdk folder ships no header for this. pack(4) and wchar_t (2 bytes on Windows) matter: a wrong
// offset reads plausible-looking garbage, so these are checked against the in-game HUD by hand.
//
// AC may publish a shorter page than these structs (older versions), so the reader copies
// min(sizeof, mapped size) and zero-fills the rest.

#include <cstddef>
#include <cstdint>

namespace genxrace::ac {

enum Status : int32_t { Off = 0, Replay = 1, Live = 2, Pause = 3 };

enum SessionType : int32_t {
    UnknownSession = -1,
    Practice = 0,
    Qualify = 1,
    Race = 2,
    Hotlap = 3,
    TimeAttack = 4,
    Drift = 5,
    Drag = 6
};

#pragma pack(push, 4)

struct Physics
{
    int32_t packetId;
    float gas;
    float brake;
    float fuel;
    int32_t gear; // 0 reverse, 1 neutral, 2 first
    int32_t rpms;
    float steerAngle;
    float speedKmh;
    float velocity[3];
    float accG[3];
    float wheelSlip[4];
    float wheelLoad[4];
    float wheelsPressure[4];
    float wheelAngularSpeed[4];
    float tyreWear[4];
    float tyreDirtyLevel[4];
    float tyreCoreTemperature[4];
    float camberRAD[4];
    float suspensionTravel[4];
    float drs;
    float tc;
    float heading;
    float pitch;
    float roll;
    float cgHeight;
    float carDamage[5];
    int32_t numberOfTyresOut;
    int32_t pitLimiterOn;
    float abs;
    float kersCharge;
    float kersInput;
    int32_t autoShifterOn;
    float rideHeight[2];
    float turboBoost;
    float ballast;
    float airDensity;
    float airTemp;
    float roadTemp;
    float localAngularVel[3];
    float finalFF;
    float performanceMeter;
    int32_t engineBrake;
    int32_t ersRecoveryLevel;
    int32_t ersPowerLevel;
    int32_t ersHeatCharging;
    int32_t ersIsCharging;
    float kersCurrentKJ;
    int32_t drsAvailable;
    int32_t drsEnabled;
    float brakeTemp[4];
    float clutch;
    float tyreTempI[4];
    float tyreTempM[4];
    float tyreTempO[4];
    int32_t isAIControlled;
    float tyreContactPoint[4][3];
    float tyreContactNormal[4][3];
    float tyreContactHeading[4][3];
    float brakeBias;
    float localVelocity[3];
};

struct Graphics
{
    int32_t packetId;
    int32_t status;  // Status
    int32_t session; // SessionType
    wchar_t currentTime[15];
    wchar_t lastTime[15];
    wchar_t bestTime[15];
    wchar_t split[15];
    int32_t completedLaps;
    int32_t position;
    int32_t iCurrentTime;
    int32_t iLastTime;
    int32_t iBestTime;
    float sessionTimeLeft; // ms
    float distanceTraveled;
    int32_t isInPit;
    int32_t currentSectorIndex;
    int32_t lastSectorTime;
    int32_t numberOfLaps;
    wchar_t tyreCompound[33];
    float replayTimeMultiplier;
    float normalizedCarPosition;
    float carCoordinates[3];
    float penaltyTime;
    int32_t flag;
    int32_t idealLineOn;
    int32_t isInPitLane;
    float surfaceGrip;
    int32_t mandatoryPitDone;
    float windSpeed;
    float windDirection;
};

struct Static
{
    wchar_t smVersion[15];
    wchar_t acVersion[15];
    int32_t numberOfSessions;
    int32_t numCars;
    wchar_t carModel[33];
    wchar_t track[33];
    wchar_t playerName[33];
    wchar_t playerSurname[33];
    wchar_t playerNick[33];
    int32_t sectorCount;
    float maxTorque;
    float maxPower;
    int32_t maxRpm;
    float maxFuel;
    float suspensionMaxTravel[4];
    float tyreRadius[4];
    float maxTurboBoost;
    float deprecated1; // airTemp in old versions
    float deprecated2; // roadTemp in old versions
    int32_t penaltiesEnabled;
    float aidFuelRate;
    float aidTireRate;
    float aidMechanicalDamage;
    int32_t aidAllowTyreBlankets;
    float aidStability;
    int32_t aidAutoClutch;
    int32_t aidAutoBlip;
    int32_t hasDRS;
    int32_t hasERS;
    int32_t hasKERS;
    float kersMaxJ;
    int32_t engineBrakeSettingsCount;
    int32_t ersPowerControllerCount;
    float trackSPlineLength;
    wchar_t trackConfiguration[33];
    float ersMaxJ;
    int32_t isTimedRace;
    int32_t hasExtraLap;
    wchar_t carSkin[33];
    int32_t reversedGridPositions;
    int32_t pitWindowStart;
    int32_t pitWindowEnd;
};

#pragma pack(pop)

// Offsets from the reference, checked at compile time so an accidental edit cannot shift them.
static_assert(sizeof(wchar_t) == 2, "AC strings are UTF-16");
static_assert(offsetof(Physics, speedKmh) == 28, "physics.speedKmh");
static_assert(offsetof(Physics, tyreCoreTemperature) == 152, "physics.tyreCoreTemperature");
static_assert(offsetof(Graphics, completedLaps) == 132, "graphics.completedLaps");
static_assert(offsetof(Graphics, normalizedCarPosition) == 248, "graphics.normalizedCarPosition");
static_assert(offsetof(Static, sectorCount) == 400, "static.sectorCount");

} // namespace genxrace::ac
