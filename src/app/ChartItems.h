#pragma once

#include <QColor>
#include <QQuickItem>
#include <QPointF>
#include <QVariantList>
#include <QtQml/qqmlregistration.h>

#include <vector>

namespace genxrace {

// Lap times as bars (docs/frontend.md, "Charts"). A scene graph item, so there is no Charts
// module; it redraws only when its data or colours change.
class LapChartItem : public QQuickItem
{
    Q_OBJECT
    QML_ELEMENT
    // [{lap, ms, kind}] with kind best, valid, cut or outin
    Q_PROPERTY(QVariantList laps READ laps WRITE setLaps NOTIFY changed)
    Q_PROPERTY(double minS READ minS WRITE setMinS NOTIFY changed)
    Q_PROPERTY(double maxS READ maxS WRITE setMaxS NOTIFY changed)
    Q_PROPERTY(int selectedLap READ selectedLap WRITE setSelectedLap NOTIFY changed)
    Q_PROPERTY(QColor bestColor MEMBER m_best NOTIFY changed)
    Q_PROPERTY(QColor validColor MEMBER m_valid NOTIFY changed)
    Q_PROPERTY(QColor cutColor MEMBER m_cut NOTIFY changed)
    Q_PROPERTY(QColor outInColor MEMBER m_outIn NOTIFY changed)
    Q_PROPERTY(QColor gridColor MEMBER m_grid NOTIFY changed)
    Q_PROPERTY(QColor selectedColor MEMBER m_selected NOTIFY changed)

public:
    explicit LapChartItem(QQuickItem *parent = nullptr);

    QVariantList laps() const { return m_laps; }
    void setLaps(const QVariantList &laps);
    double minS() const { return m_minS; }
    void setMinS(double v);
    double maxS() const { return m_maxS; }
    void setMaxS(double v);
    int selectedLap() const { return m_selectedLap; }
    void setSelectedLap(int lap);

    // The lap under x, or -1.
    Q_INVOKABLE int lapAt(double x) const;
    // Where the bar of lap index i is centred, for the axis labels.
    Q_INVOKABLE double barCenter(int index) const;
    Q_INVOKABLE double yFor(double seconds) const;

signals:
    void changed();

protected:
    QSGNode *updatePaintNode(QSGNode *old, UpdatePaintNodeData *) override;
    void geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry) override;

private:
    QVariantList m_laps;
    double m_minS = 0;
    double m_maxS = 1;
    int m_selectedLap = -1;
    QColor m_best, m_valid, m_cut, m_outIn, m_grid, m_selected;
};

// One channel of a lap against the best lap, against distance.
class TraceChartItem : public QQuickItem
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QVariantList reference READ reference WRITE setReference NOTIFY changed)
    Q_PROPERTY(QVariantList values READ values WRITE setValues NOTIFY changed)
    Q_PROPERTY(double minValue MEMBER m_min NOTIFY changed)
    Q_PROPERTY(double maxValue MEMBER m_max NOTIFY changed)
    Q_PROPERTY(QVariantList marks MEMBER m_marks NOTIFY changed) // normalised positions
    Q_PROPERTY(QColor referenceColor MEMBER m_refColor NOTIFY changed)
    Q_PROPERTY(QColor valueColor MEMBER m_valueColor NOTIFY changed)
    Q_PROPERTY(QColor gridColor MEMBER m_grid NOTIFY changed)
    Q_PROPERTY(double lineWidth MEMBER m_lineWidth NOTIFY changed)
    // Points across the full width; 0 spreads each list over the whole width. The HUD sets it
    // so this lap so far fills only the part of the lap driven.
    Q_PROPERTY(int pointCount MEMBER m_pointCount NOTIFY changed)
    Q_PROPERTY(bool referenceDashed MEMBER m_refDashed NOTIFY changed)

public:
    explicit TraceChartItem(QQuickItem *parent = nullptr);

    QVariantList reference() const { return m_reference; }
    void setReference(const QVariantList &v);
    QVariantList values() const { return m_values; }
    void setValues(const QVariantList &v);

    Q_INVOKABLE double yFor(double value) const;

signals:
    void changed();

protected:
    QSGNode *updatePaintNode(QSGNode *old, UpdatePaintNodeData *) override;
    void geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry) override;

private:
    QVariantList m_reference;
    QVariantList m_values;
    QVariantList m_marks;
    double m_min = 0;
    double m_max = 1;
    double m_lineWidth = 2;
    int m_pointCount = 0;
    bool m_refDashed = false;
    QColor m_refColor, m_valueColor, m_grid;
};

// The Review track map: the selected lap's own line, with each corner or sector drawn over it in
// its rating colour. outline is a list of {x, z, pos} (metres, lap position 0 to 1); segments is a
// list of {start, end, rating}. reference, when given, is the AI racing line ({x, z}), drawn thin
// on top; marks are {x, z} points where the car was off that line. The line keeps the track's
// shape: it is scaled to fit, and turned a quarter turn when that fills the item better.
class TrackMapItem : public QQuickItem
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QVariantList outline READ outline WRITE setOutline NOTIFY changed)
    Q_PROPERTY(QVariantList segments READ segments WRITE setSegments NOTIFY changed)
    Q_PROPERTY(QVariantList reference READ reference WRITE setReference NOTIFY changed)
    Q_PROPERTY(QVariantList marks READ marks WRITE setMarks NOTIFY changed)
    Q_PROPERTY(QColor referenceColor MEMBER m_referenceColor NOTIFY changed)
    Q_PROPERTY(QColor markColor MEMBER m_markColor NOTIFY changed)
    // False for a stretch of the lap (one corner), which is not joined back to its start.
    Q_PROPERTY(bool closed MEMBER m_closed NOTIFY changed)
    Q_PROPERTY(int hoveredIndex MEMBER m_hovered NOTIFY changed)
    Q_PROPERTY(QColor baseColor MEMBER m_base NOTIFY changed)
    Q_PROPERTY(QColor fastestColor MEMBER m_fastest NOTIFY changed)
    Q_PROPERTY(QColor goodColor MEMBER m_good NOTIFY changed)
    Q_PROPERTY(QColor okayColor MEMBER m_okay NOTIFY changed)
    Q_PROPERTY(QColor badColor MEMBER m_bad NOTIFY changed)
    Q_PROPERTY(double lineWidth MEMBER m_lineWidth NOTIFY changed)
    // Goes up each time the line is laid out again, so labels placed with pointFor follow it.
    Q_PROPERTY(int revision READ revision NOTIFY changed)

public:
    explicit TrackMapItem(QQuickItem *parent = nullptr);

    QVariantList outline() const { return m_outline; }
    void setOutline(const QVariantList &v);
    QVariantList segments() const { return m_segments; }
    void setSegments(const QVariantList &v);
    QVariantList reference() const { return m_reference; }
    void setReference(const QVariantList &v);
    QVariantList marks() const { return m_marks; }
    void setMarks(const QVariantList &v);

    // The segment under a point in item coordinates, or -1.
    Q_INVOKABLE int segmentAt(double x, double y) const;
    // Where a lap position (0 to 1) is drawn, in item coordinates.
    Q_INVOKABLE QPointF pointFor(double pos) const;
    // The middle of a segment's stretch of line, for its label.
    Q_INVOKABLE QPointF segmentCenter(int index) const;
    int revision() const { return m_revision; }

signals:
    void changed();

protected:
    QSGNode *updatePaintNode(QSGNode *old, UpdatePaintNodeData *) override;
    void geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry) override;

private:
    struct Point
    {
        QPointF at;
        double pos = 0;
    };
    void layOut();
    bool inSegment(double pos, int index) const;
    // World metres to item coordinates, as laid out for the outline.
    QPointF place(double x, double z) const;

    QVariantList m_outline;
    QVariantList m_segments;
    QVariantList m_reference;
    QVariantList m_marks;
    std::vector<Point> m_points;
    bool m_turn = false;
    double m_scale = 1;
    double m_cx = 0;
    double m_cz = 0;
    QColor m_referenceColor, m_markColor;
    bool m_closed = true;
    int m_hovered = -1;
    int m_revision = 0;
    double m_lineWidth = 6;
    QColor m_base, m_fastest, m_good, m_okay, m_bad;
};

} // namespace genxrace
