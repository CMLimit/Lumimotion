#include "vectorpath.h"
#include "project.h"
#include <QLineF>

QPainterPath VectorPath::centerline(const Layer &layer, const QSizeF &size, const QVariantList &edited) {
    if (layer.pathPoints.size() < 2 || (!edited.isEmpty() && edited.size() != layer.pathPoints.size())) return {};
    const auto point = [&](int index, const char *x, const char *y, QPointF fallback) {
        if (!edited.isEmpty()) {
            const auto item = edited.at(index).toMap();
            fallback = {item.value(x).toDouble(), item.value(y).toDouble()};
        }
        return QPointF(fallback.x() * size.width(), fallback.y() * size.height());
    };
    const int count = int(layer.pathPoints.size());
    const auto node = [&](int index) { return point(index, "x", "y", layer.pathPoints.at(index)); };
    QPainterPath path(node(0));
    for (int index = 0; index < count - (layer.pathClosed ? 0 : 1); ++index) {
        const int next = (index + 1) % count;
        const auto from = node(index), to = node(next);
        const auto out = point(index, "outX", "outY", layer.pathOutHandles.value(index));
        const auto in = point(next, "inX", "inY", layer.pathInHandles.value(next));
        if (out.isNull() && in.isNull()) path.lineTo(to);
        else path.cubicTo(from + out, to + in, to);
    }
    if (layer.pathClosed) path.closeSubpath();
    return path;
}

QPainterPath VectorPath::prefix(const QPainterPath &path, double progress) {
    if (path.isEmpty() || progress <= 0) return {};
    if (progress >= 100) return path;
    double remaining = path.length() * progress / 100;
    QPainterPath result(path.elementAt(0));
    for (int index = 1; index < path.elementCount() && remaining > 0; ++index) {
        const QPointF from = path.elementAt(index - 1);
        const auto element = path.elementAt(index);
        if (element.isLineTo()) {
            const QPointF to = element;
            const double length = QLineF(from, to).length();
            result.lineTo(length > remaining ? from + (to - from) * (remaining / length) : to);
            remaining -= length;
        } else if (element.isCurveTo()) {
            const QPointF first = element, second = path.elementAt(++index), to = path.elementAt(++index);
            QPainterPath segment(from);
            segment.cubicTo(first, second, to);
            const double length = segment.length();
            if (length <= remaining) {
                result.cubicTo(first, second, to);
            } else {
                const double t = segment.percentAtLength(remaining);
                const auto mix = [t](QPointF a, QPointF b) { return a + (b - a) * t; };
                const auto a = mix(from, first), b = mix(first, second), c = mix(second, to);
                const auto d = mix(a, b);
                result.cubicTo(a, d, mix(d, mix(b, c)));
            }
            remaining -= length;
        }
    }
    return result;
}

QString VectorPath::toSvg(const QPainterPath &path) {
    QString svg;
    const auto pair = [&svg](const QPainterPath::Element &point) {
        svg += QString::number(point.x, 'g', 12) + ' ' + QString::number(point.y, 'g', 12) + ' ';
    };
    for (int index = 0; index < path.elementCount(); ++index) {
        const auto element = path.elementAt(index);
        switch (element.type) {
        case QPainterPath::MoveToElement: svg += "M "; pair(element); break;
        case QPainterPath::LineToElement: svg += "L "; pair(element); break;
        case QPainterPath::CurveToElement:
            svg += "C "; pair(element); pair(path.elementAt(++index)); pair(path.elementAt(++index)); break;
        case QPainterPath::CurveToDataElement: break;
        }
    }
    return svg.trimmed();
}
