#pragma once

#include "content/FastLaneAi.h"
#include "store/LapSamples.h"

#include <QVariantList>

#include <optional>
#include <vector>

namespace genxrace {

// One place on the AI line where the car's line is checked: a point, the direction of travel,
// which side is the inside of the corner, and the track width there when the AI line has it.
struct LineCheck
{
    double atM = 0;     // metres from the line, on the track length
    double x = 0;
    double z = 0;
    double tx = 1;      // direction of travel, unit length
    double tz = 0;
    double inside = 1;  // +1 when the inside of the corner lies along (-tz, tx), -1 when opposite
    double widthM = 0;  // 0 when unknown
};

// Turn-in, apex and exit of one corner on the AI line.
struct CornerLine
{
    std::optional<LineCheck> turnIn;
    std::optional<LineCheck> apex;
    std::optional<LineCheck> exit;
    bool isEmpty() const { return !turnIn && !apex && !exit; }
};

// The AI racing line of a layout (fast_lane.ai), used to tell how far the car is from it. Left and
// right are never named: offsets are measured towards the inside of the corner, so the result does
// not depend on which way AC's axes run.
class RacingLine
{
public:
    // Corners tighter than this radius get line checks; flat-out kinks do not.
    static constexpr double kMaxRadiusM = 400;

    RacingLine() = default;
    static RacingLine fromAi(const FastLaneAi &ai, double trackLengthM);
    bool isEmpty() const { return m_points.empty(); }

    // Turn-in, apex and exit of the corner between startM and endM (track metres).
    CornerLine checksFor(double startM, double endM) const;

    // Where the lap crossed the check, in metres towards the inside of the corner (negative is
    // the outside). Empty when the lap has no position there or never came near it. filled limits
    // the samples that exist (a lap in progress).
    static std::optional<double> offset(const LapSamples &lap, const LineCheck &check, int filled = -1);

    // How far off counts as off the line: 12 percent of the track width, at least 1 m, or 1.5 m
    // when the width is unknown.
    static double limitM(const LineCheck &check);

    // The line for the Review map, between two track positions in metres: a list of {x, z, pos}.
    QVariantList outline(double fromM = 0, double toM = -1, int maxPoints = 600) const;

private:
    struct Point
    {
        double x = 0;
        double z = 0;
        double m = 0;       // track metres
        double speed = 0;   // km/h, 0 when unknown
        double tx = 1;
        double tz = 0;
        double curve = 0;   // signed curvature, 1/m; above 0 turns towards (-tz, tx)
        double width = 0;
    };
    int indexAt(double m) const;
    LineCheck checkAt(int i, double insideSign) const;

    std::vector<Point> m_points;
    double m_length = 0;
    bool m_speeds = false;
};

} // namespace genxrace
