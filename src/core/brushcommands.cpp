#include "editorcontroller.h"
#include "vectorpath.h"

#include <QPainterPath>
#include <QTransform>
#include <cmath>

namespace {
struct BrushProjection {
    double width;
    double height;
    QTransform toCanvas;

    explicit BrushProjection(const QVariantMap &projection, const Layer &layer)
        : width(projection.value("width").toDouble()), height(projection.value("height").toDouble()) {
        const double scale = projection.value("scale").toDouble();
        toCanvas.translate(projection.value("x").toDouble(), projection.value("y").toDouble());
        toCanvas.rotate(projection.value("rotation").toDouble());
        toCanvas.scale(scale, scale);
        toCanvas.translate(-layer.anchorX * width, -layer.anchorY * height);
    }
};

QPainterPath polygonPath(const QPolygonF &polygon) {
    QPainterPath path;
    path.setFillRule(Qt::WindingFill);
    path.addPolygon(polygon);
    path.closeSubpath();
    return path;
}

std::optional<QPolygonF> selectionPolygon(const QVariantList &points) {
    if (points.isEmpty()) return QPolygonF{};
    if (points.size() < 3 || points.size() > 2048) return std::nullopt;
    QPolygonF polygon;
    polygon.reserve(points.size());
    for (const auto &entry : points) {
        const auto point = entry.toMap();
        bool validX = false, validY = false;
        const double x = point.value("x").toDouble(&validX), y = point.value("y").toDouble(&validY);
        if (!validX || !validY || !std::isfinite(x) || !std::isfinite(y)) return std::nullopt;
        polygon.append({x, y});
    }
    return polygon;
}

QPainterPath roundStroke(const QPainterPath &line, double width) {
    QPainterPathStroker stroker;
    stroker.setWidth(width);
    stroker.setCapStyle(Qt::RoundCap);
    stroker.setJoinStyle(Qt::RoundJoin);
    return stroker.createStroke(line);
}

QPainterPath brushInk(const Layer &layer, double width, double height, double strokeWidth,
                      const QVariantList &edited = {}, double progress = 100) {
    if (strokeWidth <= 0 || layer.pathPoints.size() < 2) return {};
    return roundStroke(VectorPath::prefix(VectorPath::centerline(layer, {width, height}, edited), progress), strokeWidth);
}

QPainterPath brushCutouts(const Layer &layer, const QTransform &fromNormalized) {
    QPainterPath path;
    for (const auto &ring : layer.brushErasures) {
        path.addPolygon(fromNormalized.map(ring));
        path.closeSubpath();
    }
    return path;
}

QPainterPath applyBrushClips(const QPainterPath &ink, const Layer &layer, const QTransform &fromNormalized,
                            const QPainterPath &cutouts) {
    auto clipped = layer.maskPoints.isEmpty() ? ink : ink.intersected(polygonPath(fromNormalized.map(QPolygonF(layer.maskPoints))));
    if (!layer.brushSelection.isEmpty())
        clipped = clipped.intersected(polygonPath(fromNormalized.map(layer.brushSelection)));
    return cutouts.isEmpty() ? clipped : clipped.subtracted(cutouts);
}

}

bool EditorController::createClippedBrushStroke(const QVariantList &points, const QVariantList &selection) {
    const auto clip = selectionPolygon(selection);
    const auto toWorld = canvasToDrawingPlane();
    if (!clip || !toWorld) return false;
    QPolygonF world;
    world.reserve(clip->size());
    for (const auto &point : *clip) world.append(toWorld->map(point));
    return createPathLayer(points, false, true, world);
}

bool EditorController::prepareBrushSelection(Layer &layer, const QPolygonF &worldSelection) const {
    const auto local = QTransform::fromTranslate(layer.width / 2 - layer.x, layer.height / 2 - layer.y).map(worldSelection);
    if (!brushInk(layer, layer.width, layer.height, layer.strokeWidth).intersects(polygonPath(local))) return false;
    for (const auto &point : local) {
        // Use the same coordinate range as an ordinary layer mask.
        const QPointF normalized(point.x() / layer.width, point.y() / layer.height);
        if (std::abs(normalized.x()) > 10000 || std::abs(normalized.y()) > 10000) return false;
        layer.brushSelection.append(normalized);
    }
    return true;
}

QString EditorController::clippedBrushOutline(const QString &id, double width, double height, double strokeWidth,
                                              const QVariantList &editedPoints, double progress) const {
    const int index = m_layerIndices.value(id, -1);
    if (index < 0 || width <= 0 || height <= 0 || !std::isfinite(width) || !std::isfinite(height)
        || !std::isfinite(strokeWidth) || !std::isfinite(progress)) return {};
    const auto &layer = m_project.layers.at(index);
    if (!layer.isVectorBrush() || (!editedPoints.isEmpty() && editedPoints.size() != layer.pathPoints.size())) return {};
    const auto scale = QTransform::fromScale(width, height);
    const auto ink = brushInk(layer, width, height, strokeWidth, editedPoints, progress);
    auto outline = applyBrushClips(ink, layer, scale, {}).simplified();
    const auto cutouts = brushCutouts(layer, scale);
    if (!cutouts.isEmpty()) {
        // The QML shape fills this outline with the odd-even rule. Keeping the
        // clipped erasures as separate contours avoids merging touching edges.
        const auto holes = outline.intersected(cutouts).simplified();
        outline.addPath(holes);
    }
    return VectorPath::toSvg(outline);
}

bool EditorController::eraseBrushSegment(const QString &id, QPointF from, QPointF to, double radius,
                                          const QVariantList &selection) {
    auto *layer = findLayer(id);
    if (!layer || !layer->isVectorBrush() || isEffectivelyLocked(*layer) || radius <= 0 || radius > 10000
        || !std::isfinite(from.x()) || !std::isfinite(from.y()) || !std::isfinite(to.x()) || !std::isfinite(to.y())
        || !std::isfinite(radius)) return false;
    const auto projected = projectedLayer(id, m_currentFrame);
    if (!projected.value("visible").toBool()) return false;
    const BrushProjection geometry(projected, *layer);
    const double width = geometry.width, height = geometry.height;
    bool invertible = false;
    const auto inverse = geometry.toCanvas.inverted(&invertible);
    if (!invertible || width <= 0 || height <= 0) return false;
    QPainterPath sweep;
    if (from == to) sweep.addEllipse(from, radius, radius);
    else {
        QPainterPath centerline(from);
        centerline.lineTo(to);
        sweep = roundStroke(centerline, radius * 2);
    }
    sweep = inverse.map(sweep);
    const auto ink = brushInk(*layer, width, height, projected.value("strokeWidth", layer->strokeWidth).toDouble(),
                              {}, projected.value("drawProgress", 100).toDouble());
    if (!ink.boundingRect().intersects(sweep.boundingRect())) return false;
    const auto clip = selectionPolygon(selection);
    if (!clip) return false;
    if (!clip->isEmpty()) sweep = sweep.intersected(polygonPath(inverse.map(*clip)));
    const auto fromNormalized = QTransform::fromScale(width, height);
    const auto cutouts = brushCutouts(*layer, fromNormalized);
    const auto removed = applyBrushClips(ink, *layer, fromNormalized, cutouts).intersected(sweep);
    if (removed.isEmpty()) return false;
    const auto normalize = QTransform::fromScale(1 / width, 1 / height);
    QVector<QPolygonF> erasures;
    qsizetype vertices = 0;
    for (const auto &ring : cutouts.united(removed).simplified().toSubpathPolygons()) {
        if (ring.size() < 3) continue;
        vertices += ring.size();
        if (vertices > Layer::MaxBrushEraseVertices) return false;
        const auto mapped = normalize.map(ring);
        for (const auto &point : mapped)
            if (!std::isfinite(point.x()) || !std::isfinite(point.y())
                || std::abs(point.x()) > Layer::MaxBrushEraseCoordinate || std::abs(point.y()) > Layer::MaxBrushEraseCoordinate)
                return false;
        erasures.append(mapped);
    }
    if (erasures.isEmpty() || erasures == layer->brushErasures) return false;
    remember();
    findLayer(id)->brushErasures = std::move(erasures);
    notifyLayerUpdate(id);
    return true;
}

bool EditorController::eraseBrushAt(double x, double y, double radius) {
    if (!std::isfinite(x) || !std::isfinite(y) || !std::isfinite(radius) || radius < 0 || radius > 10000) return false;
    const QPointF center(x, y);
    QPainterPath cursor;
    if (radius > 0) cursor.addEllipse(center, radius, radius);
    for (int i = int(m_project.layers.size()) - 1; i >= 0; --i) {
        const auto &layer = m_project.layers.at(i);
        if (!layer.isVectorBrush() || isEffectivelyLocked(layer)) continue;
        const auto projection = projectedLayer(layer.id, m_currentFrame);
        if (!projection.value("visible").toBool()) continue;
        const BrushProjection geometry(projection, layer);
        const auto normalized = QTransform::fromScale(geometry.width, geometry.height);
        const auto ink = brushInk(layer, geometry.width, geometry.height, projection.value("strokeWidth", layer.strokeWidth).toDouble(),
                                  {}, projection.value("drawProgress", 100).toDouble());
        if (!geometry.toCanvas.mapRect(ink.boundingRect()).adjusted(-radius, -radius, radius, radius).contains(center)) continue;
        const auto visible = geometry.toCanvas.map(applyBrushClips(ink, layer, normalized, brushCutouts(layer, normalized)));
        if (!visible.contains(center) && (cursor.isEmpty() || !visible.intersects(cursor))) continue;
        const QString removedId = layer.id;
        remember();
        detachChildrenOf({removedId});
        clearMatteReferencesTo({removedId});
        clearPathReferencesTo({removedId});
        m_project.layers.removeAt(i);
        reindexLayers();
        pruneSelection();
        emit projectChanged();
        return true;
    }
    return false;
}
