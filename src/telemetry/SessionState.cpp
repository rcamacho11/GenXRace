#include "telemetry/SessionState.h"

#include "telemetry/AcSharedMemory.h"

namespace genxrace {

SessionState SessionStateMachine::from(bool acRunning, const TelemetryFrame &f, bool lapStartedAtLine)
{
    if (!acRunning)
        return SessionState::WaitingForAc;
    switch (f.status) {
    case ac::Off:
        return SessionState::InMenu;
    case ac::Replay:
        return SessionState::Replay;
    case ac::Pause:
        return SessionState::Paused;
    default:
        break;
    }
    if (f.inPit || f.inPitLane)
        return SessionState::InPits;
    return lapStartedAtLine ? SessionState::FlyingLap : SessionState::OutLap;
}

QString SessionStateMachine::key(SessionState s)
{
    switch (s) {
    case SessionState::WaitingForAc:
        return QStringLiteral("waiting");
    case SessionState::InMenu:
        return QStringLiteral("menu");
    case SessionState::Replay:
        return QStringLiteral("replay");
    case SessionState::InPits:
        return QStringLiteral("pits");
    case SessionState::OutLap:
        return QStringLiteral("outlap");
    case SessionState::FlyingLap:
        return QStringLiteral("flying");
    case SessionState::Paused:
        return QStringLiteral("paused");
    }
    return QString();
}

QString SessionStateMachine::label(SessionState s)
{
    switch (s) {
    case SessionState::WaitingForAc:
        return QStringLiteral("Waiting for Assetto Corsa");
    case SessionState::InMenu:
        return QStringLiteral("Assetto Corsa in menu");
    case SessionState::Replay:
        return QStringLiteral("Assetto Corsa replay");
    case SessionState::InPits:
        return QStringLiteral("Assetto Corsa in pits");
    case SessionState::OutLap:
    case SessionState::FlyingLap:
        return QStringLiteral("Assetto Corsa on track");
    case SessionState::Paused:
        return QStringLiteral("Assetto Corsa paused");
    }
    return QString();
}

} // namespace genxrace
