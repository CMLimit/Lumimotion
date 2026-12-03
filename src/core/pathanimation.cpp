#include "editorcontroller.h"
#include "positiontrack.h"
#include "projection.h"
#include "vectorpath.h"

#include <QtMath>
#include <algorithm>
#include <cmath>

namespace {
bool servesAsGuide(const QVector<Layer> &layers, const QString &id) {
    return std::any_of(layers.cbegin(), layers.cend(), [&](const Layer &layer) { return layer.pathGuideId == id; });
}
}

QVariantList EditorController::layerPathGuideOptions(const QString &id) const {
    QVariantList options{QVariantMap{{"id", QString{}}, {"name", QStringLiteral("无")}}};
    if (servesAsGuide(m_project.layers, id)) return options;
    for (const auto &layer : m_project.layers)
        if (layer.id != id && layer.type == "path" && layer.pathGuideId.isEmpty())
            options.append(QVariantMap{{"id", layer.id}, {"name", layer.name}});
    return options;
}

bool EditorController::setLayerPathGuide(const QString &id, const QString &guideId, bool orient) {
    const auto *layer = findLayer(id);
    if (!layer || !layer->hasArtwork() || isEffectivelyLocked(*layer)) return false;
    if (guideId.isEmpty()) {
        orient = false;
    } else if (layer->pathGuideId != guideId) {
        const auto *guide = findLayer(guideId);
        if (!guide || id == guideId || guide->type != "path" || !guide->pathGuideId.isEmpty()
            || servesAsGuide(m_project.layers, id)) return false;
    }
    if (layer->pathGuideId == guideId && orient == layer->orientToPath) return false;
    remember();
    auto *updated = findLayer(id);
    if (updated->pathGuideId != guideId)
        updated->pathBindingPosition = guideId.isEmpty() ? QPointF{} : PositionTrack::evaluate(*updated, frameTimeMs(m_currentFrame));
    updated->pathGuideId = guideId;
    updated->orientToPath = orient;
    notifyLayerUpdate(id);
    return true;
}

void EditorController::clearPathReferencesTo(const QSet<QString> &ids) {
    for (auto &layer : m_project.layers) {
        if (layer.pathGuideId.isEmpty() || !ids.contains(layer.pathGuideId)) continue;
        layer.pathGuideId.clear();
        layer.pathBindingPosition = {};
        layer.orientToPath = false;
    }
}

std::optional<EditorController::PathPose> EditorController::pathPoseAt(const Layer &layer, double time) const {
    if (layer.pathGuideId.isEmpty()) return std::nullopt;
    const auto index = m_layerIndices.value(layer.pathGuideId, -1);
    if (index < 0) return std::nullopt;
    const auto &guide = m_project.layers.at(index);
    const auto size = PositionTrack::value(guide, "scale", time);
    const auto path = VectorPath::centerline(guide, {size.x(), size.y()});
    const auto placement = placementFor(guide, time);
    const double rotation = PositionTrack::value(guide, "rotation", time).x();
    const auto anchor = QPointF(guide.anchorX * size.x(), guide.anchorY * size.y());
    const auto origin = PositionTrack::evaluate(guide, time);
    const double length = path.length();
    const double progress = PositionTrack::value(layer, "pathProgress", time).x();
    const double distance = length * progress / 100;
    const auto atDistance = [&](double offset) {
        return path.pointAtPercent(length > 0 ? path.percentAtLength(qBound(0., offset, length)) : 0);
    };
    const auto point = placement.map(origin + Projection::rotate(atDistance(distance) - anchor, rotation));
    double angle = 0;
    if (layer.orientToPath && length > 0) {
        const double step = length * 0.001;
        auto derivative = atDistance(distance + step) - atDistance(distance);
        if (derivative.isNull()) derivative = atDistance(distance) - atDistance(distance - step);
        if (!derivative.isNull())
            angle = qRadiansToDegrees(std::atan2(derivative.y(), derivative.x())) + rotation + placement.angle;
    }
    return PathPose{point, angle};
}

QString EditorController::partialVectorOutline(const QString &id, double width, double height,
                                                const QVariantList &editedPoints, double progress) const {
    const auto index = m_layerIndices.value(id, -1);
    if (index < 0 || width <= 0 || height <= 0 || !std::isfinite(width) || !std::isfinite(height)
        || !std::isfinite(progress) || progress <= 0) return {};
    const auto &layer = m_project.layers.at(index);
    if (layer.type != "path") return {};
    return VectorPath::toSvg(VectorPath::prefix(VectorPath::centerline(layer, {width, height}, editedPoints), progress));
}
