#pragma once

#include "coach/RacingLine.h"
#include "content/FastLaneAi.h"
#include "store/SessionStore.h"

#include <QList>
#include <QMetaType>
#include <QString>

#include <optional>

namespace genxrace {

// One corner to coach, in metres from the line.
struct CoachCorner
{
    int cornerNo = 0;
    QString name;
    double startM = 0;
    double endM = 0;
    // Where the AI line starts braking for it, when the layout has an AI line with speeds.
    std::optional<double> aiBrakeM;
    // Sections named as straights ("Kemmel Straight") are stored but never coached.
    bool coached = true;
    // Turn-in, apex and exit on the AI line, when the layout has one.
    CornerLine line;
};

// The corners of a layout: from sections.ini when there is one, otherwise from the braking
// zones on the AI line, named "Turn 1", "Turn 2" and so on.
class CornerMap
{
public:
    CornerMap() = default;

    // corners are sections.ini corners (may be empty); ai is the layout's fast_lane.ai if any.
    static CornerMap build(const QList<CornerInfo> &sections, const std::optional<FastLaneAi> &ai,
                           double trackLengthM);

    // Braking zones on the AI line, as corners with normalised positions.
    static QList<CornerInfo> cornersFromAi(const FastLaneAi &ai);

    const QList<CoachCorner> &corners() const { return m_corners; }
    // The corners as the database stores them (sections.ini or fast_lane_ai source).
    const QList<CornerInfo> &infos() const { return m_infos; }
    double trackLengthM() const { return m_length; }
    bool isEmpty() const { return m_corners.isEmpty(); }

    // Braking points ahead of the car, used by the speech scheduler before a reference lap
    // exists: the AI brake point, or 120 m before the corner starts.
    QList<double> brakingPointsM() const;

private:
    QList<CoachCorner> m_corners;
    QList<CornerInfo> m_infos;
    double m_length = 0;
};

} // namespace genxrace

Q_DECLARE_METATYPE(genxrace::CornerMap)
