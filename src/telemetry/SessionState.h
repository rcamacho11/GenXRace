#pragma once

#include "telemetry/TelemetryFrame.h"

#include <QString>

namespace genxrace {

// Where the driver is, from graphics.status and the pit flags (the states diagram in the design
// doc). Calls only happen on a flying lap with the race engineer switched on.
enum class SessionState {
    WaitingForAc, // the shared memory pages are not there: AC is closed
    InMenu,       // status OFF
    Replay,
    InPits,
    OutLap,       // on track, but the lap did not start at the line
    FlyingLap,
    Paused
};

struct SessionStateMachine
{
    static SessionState from(bool acRunning, const TelemetryFrame &f, bool lapStartedAtLine);
    static QString key(SessionState s);   // "waiting", "menu", "replay", "pits", "outlap", "flying", "paused"
    static QString label(SessionState s); // what the Live header chip says
    static bool onTrack(SessionState s) { return s == SessionState::OutLap || s == SessionState::FlyingLap; }
};

} // namespace genxrace
