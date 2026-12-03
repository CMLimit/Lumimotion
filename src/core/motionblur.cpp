#include "editorcontroller.h"
#include "layereffects.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace {
constexpr double MaxMotionExtent = 512;
constexpr double MotionThreshold = 1e-6;

struct ShutterEndpoint {
    QPointF displacement;
    QPointF scale{1, 1};
    double angle = 0;
    double extent = 0;
};
}

QVariantMap EditorController::motionBlurData(const Layer &layer, double time,
    const LayerGeometry &current, double shutter, const QVector<const LayerEffect *> &shakes,
    const QPointF &shakeOffset) const {
    if (shutter <= 0) return {};

    const auto *camera = activeCamera(time);
    const bool insideCamera = camera && time >= camera->startMs && time < camera->endMs;
    double start = layer.startMs;
    double end = layer.endMs;
    const int priority = insideCamera ? m_layerIndices.value(camera->id, -1) : -1;
    if (insideCamera) {
        start = qMax(start, double(camera->startMs));
        end = qMin(end, double(camera->endMs));
    }
    // The current shot can only change at its own edges or at a higher-priority camera.
    // Look for both boundaries, including a short cut wholly inside the shutter interval.
    for (auto it = m_cameraIndices.crbegin(); it != m_cameraIndices.crend() && *it > priority; ++it) {
        const auto &candidate = m_project.layers.at(*it);
        if (candidate.endMs <= time) start = qMax(start, double(candidate.endMs));
        if (candidate.startMs > time) end = qMin(end, double(candidate.startMs));
    }
    const double half = 1000.0 / m_project.fps * shutter / 720.0;
    const double before = qMax(start, time - half);
    const double after = qMin(std::nextafter(end, start), time + half);
    if (after - before <= MotionThreshold) return {};

    const auto size = current.size * current.projected.scale;
    if (!std::isfinite(size.x()) || !std::isfinite(size.y()) || size.x() < MotionThreshold || size.y() < MotionThreshold)
        return {};
    const double farX = size.x() * qMax(std::abs(layer.anchorX), std::abs(1 - layer.anchorX));
    const double farY = size.y() * qMax(std::abs(layer.anchorY), std::abs(1 - layer.anchorY));
    const double radius = std::hypot(farX, farY);

    const auto sample = [&](double sampleTime) -> ShutterEndpoint {
        if (std::abs(sampleTime - time) <= MotionThreshold) return {};
        const auto pose = camera ? std::optional(cameraPoseAt(*camera, sampleTime)) : std::nullopt;
        const auto geo = layerGeometryAt(layer, sampleTime, pose);
        if (!geo.projected.visible) return {};
        const auto otherSize = geo.size * geo.projected.scale;
        const QPointF scale(otherSize.x() / size.x(), otherSize.y() / size.y());
        QPointF delta = Projection::rotate(geo.projected.center - current.projected.center, -current.rotation);
        const double degrees = std::remainder(geo.rotation - current.rotation, 360.);
        const double angle = degrees * (std::numbers::pi / 180.);
        if (!shakes.isEmpty()) {
            QPointF sampleOffset;
            for (const auto *shake : shakes) sampleOffset += LayerEffects::shakeOffsetAt(layer, *shake, sampleTime);
            const QPointF oldShift(shakeOffset.x() * scale.x(), shakeOffset.y() * scale.y());
            delta += Projection::rotate(sampleOffset * geo.projected.scale - oldShift * current.projected.scale, degrees);
        }
        // Arc length bounds the rotation and scales linearly with the other motion terms.
        const double travel = qMax(std::abs(delta.x()), std::abs(delta.y()))
            + std::hypot(farX * (scale.x() - 1), farY * (scale.y() - 1)) + radius * std::abs(angle);
        if (!std::isfinite(travel) || travel < MotionThreshold || scale.x() <= 0 || scale.y() <= 0) return {};
        // Limit extreme motion before allocating the padded effect texture.
        const double fraction = qMin(1., MaxMotionExtent / travel);
        const QPointF zoom = QPointF(1, 1) + (scale - QPointF(1, 1)) * fraction;
        const QPointF offset = delta * fraction;
        const double turn = angle * fraction;
        return {offset, zoom, turn, travel * fraction};
    };
    const auto leading = sample(before), trailing = sample(after);
    const double padding = qMax(leading.extent, trailing.extent);
    if (padding <= MotionThreshold) return {};
    return {{"before", leading.displacement}, {"after", trailing.displacement},
        {"scaleBefore", leading.scale}, {"scaleAfter", trailing.scale}, {"angleBefore", leading.angle},
        {"angleAfter", trailing.angle}, {"centerMix", (time - before) / (after - before)}, {"extent", padding}};
}
