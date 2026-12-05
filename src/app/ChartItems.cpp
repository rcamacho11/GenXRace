#include "app/ChartItems.h"

#include <QSGFlatColorMaterial>
#include <QSGGeometryNode>
#include <QSGNode>

#include <algorithm>
#include <optional>
#include <cmath>
#include <vector>

namespace genxrace {

namespace {

// One flat-coloured triangle list. Wide lines are not available on every graphics backend, so
// lines are drawn as thin quads too.
class Mesh
{
public:
    void rect(float x, float y, float w, float h)
    {
        if (w <= 0 || h <= 0)
            return;
        quad(x, y, x + w, y, x + w, y + h, x, y + h);
    }
    void line(float x1, float y1, float x2, float y2, float width)
    {
        const float dx = x2 - x1;
        const float dy = y2 - y1;
        const float len = std::sqrt(dx * dx + dy * dy);
        if (len < 1e-4f)
            return;
        const float nx = -dy / len * width / 2;
        const float ny = dx / len * width / 2;
        quad(x1 + nx, y1 + ny, x2 + nx, y2 + ny, x2 - nx, y2 - ny, x1 - nx, y1 - ny);
    }
    // A polyline with round-ish joins (a small square at each joint).
    void polyline(const std::vector<QPointF> &pts, float width)
    {
        for (size_t i = 1; i < pts.size(); ++i)
            line(float(pts[i - 1].x()), float(pts[i - 1].y()), float(pts[i].x()), float(pts[i].y()), width);
        for (size_t i = 1; i + 1 < pts.size(); ++i)
            rect(float(pts[i].x()) - width / 2, float(pts[i].y()) - width / 2, width, width);
    }
    QSGGeometryNode *node(const QColor &color) const
    {
        auto *geometry = new QSGGeometry(QSGGeometry::defaultAttributes_Point2D(), int(m_points.size() / 2));
        geometry->setDrawingMode(QSGGeometry::DrawTriangles);
        auto *v = geometry->vertexDataAsPoint2D();
        for (size_t i = 0; i < m_points.size() / 2; ++i)
            v[i].set(m_points[2 * i], m_points[2 * i + 1]);
        auto *n = new QSGGeometryNode;
        n->setGeometry(geometry);
        n->setFlag(QSGNode::OwnsGeometry);
        auto *m = new QSGFlatColorMaterial;
        m->setColor(color);
        n->setMaterial(m);
        n->setFlag(QSGNode::OwnsMaterial);
        return n;
    }
    bool empty() const { return m_points.empty(); }

private:
    void quad(float ax, float ay, float bx, float by, float cx, float cy, float dx, float dy)
    {
        for (float f : {ax, ay, bx, by, cx, cy, ax, ay, cx, cy, dx, dy})
            m_points.push_back(f);
    }
    std::vector<float> m_points;
};

void replaceChildren(QSGNode *root, const QList<QSGNode *> &children)
{
    root->removeAllChildNodes();
    for (QSGNode *c : children)
        root->appendChildNode(c);
}

} // namespace

// ---------------------------------------------------------------------------
// LapChartItem
// ---------------------------------------------------------------------------

LapChartItem::LapChartItem(QQuickItem *parent)
    : QQuickItem(parent)
{
    setFlag(ItemHasContents, true);
    connect(this, &LapChartItem::changed, this, &QQuickItem::update);
}

void LapChartItem::setLaps(const QVariantList &laps)
{
    m_laps = laps;
    emit changed();
}

void LapChartItem::setMinS(double v)
{
    m_minS = v;
    emit changed();
}

void LapChartItem::setMaxS(double v)
{
    m_maxS = v;
    emit changed();
}

void LapChartItem::setSelectedLap(int lap)
{
    if (lap == m_selectedLap)
        return;
    m_selectedLap = lap;
    emit changed();
}

void LapChartItem::geometryChange(const QRectF &n, const QRectF &o)
{
    QQuickItem::geometryChange(n, o);
    update();
}

double LapChartItem::barCenter(int index) const
{
    const int n = std::max(1, int(m_laps.size()));
    const double slot = width() / n;
    return slot * (index + 0.5);
}

double LapChartItem::yFor(double seconds) const
{
    const double span = std::max(0.001, m_maxS - m_minS);
    return height() - (seconds - m_minS) / span * height();
}

int LapChartItem::lapAt(double x) const
{
    if (m_laps.isEmpty() || width() <= 0)
        return -1;
    const int i = std::clamp(int(x / (width() / m_laps.size())), 0, int(m_laps.size()) - 1);
    return m_laps.at(i).toMap().value(QStringLiteral("lap")).toInt();
}

QSGNode *LapChartItem::updatePaintNode(QSGNode *old, UpdatePaintNodeData *)
{
    QSGNode *root = old ? old : new QSGNode;
    Mesh grid, best, valid, cut, outIn, selected;
    const float w = float(width());
    const float h = float(height());
    // Grid lines every half second... at most five of them.
    const double span = m_maxS - m_minS;
    const double step = span <= 3 ? 0.5 : span <= 6 ? 1.0 : span <= 15 ? 2.5 : 5.0;
    for (double s = std::ceil(m_minS / step) * step; s <= m_maxS + 1e-6; s += step)
        grid.rect(0, float(yFor(s)), w, 1);

    const int n = int(m_laps.size());
    const float slot = n > 0 ? w / n : w;
    const float barW = std::min(28.0f, slot * 0.62f);
    for (int i = 0; i < n; ++i) {
        const QVariantMap lap = m_laps.at(i).toMap();
        const QString kind = lap.value(QStringLiteral("kind")).toString();
        const double secs = lap.value(QStringLiteral("ms")).toDouble() / 1000.0;
        const float x = slot * (i + 0.5f) - barW / 2;
        float top;
        if (kind == QLatin1String("outin"))
            top = h - 4; // out and in laps sit on the axis as a stub
        else
            top = float(std::clamp(yFor(secs), 2.0, double(h) - 4.0));
        Mesh &m = kind == QLatin1String("best") ? best
            : kind == QLatin1String("cut")       ? cut
            : kind == QLatin1String("outin")     ? outIn
                                                 : valid;
        if (kind == QLatin1String("cut"))
            top = std::max(top, h - 12); // a cut lap is a small marker, not a full bar
        m.rect(x, top, barW, h - top);
        if (lap.value(QStringLiteral("lap")).toInt() == m_selectedLap)
            selected.rect(x - 2, h + 3, barW + 4, 3);
    }
    QList<QSGNode *> nodes;
    for (auto [mesh, color] : {std::pair<Mesh *, QColor>{&grid, m_grid}, {&outIn, m_outIn}, {&valid, m_valid},
                               {&cut, m_cut}, {&best, m_best}, {&selected, m_selected}}) {
        if (!mesh->empty())
            nodes.append(mesh->node(color));
    }
    replaceChildren(root, nodes);
    return root;
}

// ---------------------------------------------------------------------------
// TraceChartItem
// ---------------------------------------------------------------------------

TraceChartItem::TraceChartItem(QQuickItem *parent)
    : QQuickItem(parent)
{
    setFlag(ItemHasContents, true);
    connect(this, &TraceChartItem::changed, this, &QQuickItem::update);
}

void TraceChartItem::setReference(const QVariantList &v)
{
    m_reference = v;
    emit changed();
}

void TraceChartItem::setValues(const QVariantList &v)
{
    m_values = v;
    emit changed();
}

void TraceChartItem::geometryChange(const QRectF &n, const QRectF &o)
{
    QQuickItem::geometryChange(n, o);
    update();
}

double TraceChartItem::yFor(double value) const
{
    const double span = std::max(1e-6, m_max - m_min);
    return height() - (value - m_min) / span * height();
}

QSGNode *TraceChartItem::updatePaintNode(QSGNode *old, UpdatePaintNodeData *)
{
    QSGNode *root = old ? old : new QSGNode;
    const float w = float(width());
    const float h = float(height());
    Mesh grid, ref, val;
    for (int i = 0; i <= 2; ++i)
        grid.rect(0, float(yFor(m_min + (m_max - m_min) * i / 2.0)), w, 1);
    for (const QVariant &mark : m_marks)
        grid.rect(float(mark.toDouble() * w), 0, 1, h);

    auto points = [&](const QVariantList &list) {
        std::vector<QPointF> pts;
        const int n = int(list.size());
        const int span = std::max(m_pointCount > 1 ? m_pointCount : n, 2) - 1;
        pts.reserve(n);
        for (int i = 0; i < n; ++i)
            pts.emplace_back(double(w) * std::min(i, span) / span,
                             std::clamp(yFor(list.at(i).toDouble()), 0.0, double(h)));
        return pts;
    };
    if (m_refDashed) {
        // Dashes of about 6 px with 4 px gaps, along x.
        const std::vector<QPointF> all = points(m_reference);
        std::vector<QPointF> dash;
        for (const QPointF &p : all) {
            const bool on = std::fmod(p.x(), 10.0) < 6.0;
            if (on) {
                dash.push_back(p);
            } else if (!dash.empty()) {
                dash.push_back(p);
                ref.polyline(dash, float(m_lineWidth) * 0.75f);
                dash.clear();
            }
        }
        if (dash.size() > 1)
            ref.polyline(dash, float(m_lineWidth) * 0.75f);
    } else {
        ref.polyline(points(m_reference), float(m_lineWidth) * 0.75f);
    }
    val.polyline(points(m_values), float(m_lineWidth));
    QList<QSGNode *> nodes;
    if (!grid.empty())
        nodes.append(grid.node(m_grid));
    if (!ref.empty())
        nodes.append(ref.node(m_refColor));
    if (!val.empty())
        nodes.append(val.node(m_valueColor));
    replaceChildren(root, nodes);
    return root;
}

TrackMapItem::TrackMapItem(QQuickItem *parent)
    : QQuickItem(parent)
{
    setFlag(ItemHasContents, true);
    connect(this, &TrackMapItem::changed, this, &QQuickItem::update);
}

void TrackMapItem::setOutline(const QVariantList &v)
{
    m_outline = v;
    layOut();
    emit changed();
}

void TrackMapItem::setSegments(const QVariantList &v)
{
    m_segments = v;
    emit changed();
}

void TrackMapItem::setReference(const QVariantList &v)
{
    m_reference = v;
    emit changed();
}

void TrackMapItem::setMarks(const QVariantList &v)
{
    m_marks = v;
    emit changed();
}

QPointF TrackMapItem::place(double x, double z) const
{
    const double w = width();
    const double h = height();
    x -= m_cx;
    z -= m_cz;
    // Seen from above: x to the right, z down the screen.
    return m_turn ? QPointF(w / 2 - z * m_scale, h / 2 + x * m_scale) : QPointF(w / 2 + x * m_scale, h / 2 + z * m_scale);
}

void TrackMapItem::geometryChange(const QRectF &n, const QRectF &o)
{
    QQuickItem::geometryChange(n, o);
    if (n.size() != o.size()) {
        layOut();
        emit changed();
    }
}

void TrackMapItem::layOut()
{
    ++m_revision;
    m_points.clear();
    const double w = width();
    const double h = height();
    if (m_outline.isEmpty() || w <= 0 || h <= 0)
        return;
    double minX = 1e12, maxX = -1e12, minZ = 1e12, maxZ = -1e12;
    for (const QVariant &v : m_outline) {
        const QVariantMap p = v.toMap();
        const double x = p.value(QStringLiteral("x")).toDouble();
        const double z = p.value(QStringLiteral("z")).toDouble();
        minX = std::min(minX, x);
        maxX = std::max(maxX, x);
        minZ = std::min(minZ, z);
        maxZ = std::max(maxZ, z);
    }
    const double margin = m_lineWidth * 2 + 8;
    const double dx = std::max(1.0, maxX - minX);
    const double dz = std::max(1.0, maxZ - minZ);
    const double availW = std::max(1.0, w - 2 * margin);
    const double availH = std::max(1.0, h - 2 * margin);
    const double flat = std::min(availW / dx, availH / dz);
    const double turned = std::min(availW / dz, availH / dx);
    const bool turn = turned > flat * 1.05;
    const double scale = turn ? turned : flat;
    m_turn = turn;
    m_scale = scale;
    m_cx = (minX + maxX) / 2;
    m_cz = (minZ + maxZ) / 2;
    m_points.reserve(size_t(m_outline.size()));
    for (const QVariant &v : m_outline) {
        const QVariantMap p = v.toMap();
        m_points.push_back({place(p.value(QStringLiteral("x")).toDouble(), p.value(QStringLiteral("z")).toDouble()),
                            p.value(QStringLiteral("pos")).toDouble()});
    }
}

bool TrackMapItem::inSegment(double pos, int index) const
{
    if (index < 0 || index >= m_segments.size())
        return false;
    const QVariantMap s = m_segments.at(index).toMap();
    const double a = s.value(QStringLiteral("start")).toDouble();
    const double b = s.value(QStringLiteral("end")).toDouble();
    // A corner across the start line runs from near 1 round to near 0.
    return a <= b ? (pos >= a && pos <= b) : (pos >= a || pos <= b);
}

int TrackMapItem::segmentAt(double x, double y) const
{
    const double reach = std::max(14.0, m_lineWidth * 2.5);
    double bestDist = reach * reach;
    int best = -1;
    for (const Point &p : m_points) {
        const double d = (p.at.x() - x) * (p.at.x() - x) + (p.at.y() - y) * (p.at.y() - y);
        if (d > bestDist)
            continue;
        for (int i = 0; i < m_segments.size(); ++i) {
            if (inSegment(p.pos, i)) {
                bestDist = d;
                best = i;
                break;
            }
        }
    }
    return best;
}

QPointF TrackMapItem::pointFor(double pos) const
{
    if (m_points.empty())
        return {};
    const Point *best = &m_points.front();
    for (const Point &p : m_points) {
        if (std::abs(p.pos - pos) < std::abs(best->pos - pos))
            best = &p;
    }
    return best->at;
}

QPointF TrackMapItem::segmentCenter(int index) const
{
    std::vector<QPointF> in;
    for (const Point &p : m_points) {
        if (inSegment(p.pos, index))
            in.push_back(p.at);
    }
    if (in.empty())
        return {};
    return in[in.size() / 2];
}

QSGNode *TrackMapItem::updatePaintNode(QSGNode *old, UpdatePaintNodeData *)
{
    QSGNode *root = old ? old : new QSGNode;
    const float lw = float(m_lineWidth);
    Mesh base;
    std::vector<QPointF> all;
    for (const Point &p : m_points)
        all.push_back(p.at);
    if (!all.empty() && m_closed)
        all.push_back(all.front()); // a lap is a loop
    base.polyline(all, lw);

    auto colorFor = [&](const QString &rating) -> std::optional<QColor> {
        if (rating == QLatin1String("fastest"))
            return m_fastest;
        if (rating == QLatin1String("good"))
            return m_good;
        if (rating == QLatin1String("okay"))
            return m_okay;
        if (rating == QLatin1String("bad"))
            return m_bad;
        return std::nullopt;
    };
    QList<QSGNode *> nodes;
    if (!base.empty())
        nodes.append(base.node(m_base));
    QSGNode *hovered = nullptr;
    for (int i = 0; i < m_segments.size(); ++i) {
        const auto color = colorFor(m_segments.at(i).toMap().value(QStringLiteral("rating")).toString());
        if (!color)
            continue;
        Mesh seg;
        std::vector<QPointF> run;
        auto flush = [&] {
            seg.polyline(run, i == m_hovered ? lw * 1.6f : lw);
            run.clear();
        };
        for (const Point &p : m_points) {
            if (inSegment(p.pos, i))
                run.push_back(p.at);
            else if (!run.empty())
                flush();
        }
        if (!run.empty())
            flush();
        if (seg.empty())
            continue;
        QSGNode *n = seg.node(*color);
        if (i == m_hovered)
            hovered = n; // drawn last, on top
        else
            nodes.append(n);
    }
    if (hovered)
        nodes.append(hovered);
    // The AI line, thin over the lap, and the places the car was off it.
    if (!m_points.empty() && !m_reference.isEmpty()) {
        Mesh ref;
        std::vector<QPointF> pts;
        pts.reserve(size_t(m_reference.size()));
        for (const QVariant &v : m_reference) {
            const QVariantMap p = v.toMap();
            pts.push_back(place(p.value(QStringLiteral("x")).toDouble(), p.value(QStringLiteral("z")).toDouble()));
        }
        ref.polyline(pts, std::max(1.5f, lw * 0.3f));
        if (!ref.empty())
            nodes.append(ref.node(m_referenceColor));
    }
    if (!m_points.empty() && !m_marks.isEmpty()) {
        Mesh marks;
        const float size = lw * 1.6f;
        for (const QVariant &v : m_marks) {
            const QVariantMap p = v.toMap();
            const QPointF at = place(p.value(QStringLiteral("x")).toDouble(), p.value(QStringLiteral("z")).toDouble());
            marks.rect(float(at.x()) - size / 2, float(at.y()) - size / 2, size, size);
        }
        nodes.append(marks.node(m_markColor));
    }
    replaceChildren(root, nodes);
    return root;
}

} // namespace genxrace
