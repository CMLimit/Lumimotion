#include "positiontrack.h"
#include "layereffects.h"
#include "projection.h"
#include <algorithm>
#include <cmath>
#include <array>
#include <QStringList>

namespace {
bool curvePoints(const QString &value, std::array<double, 4> &points) {
    if (!value.startsWith("bezier:") || value.size() > 96) return false;
    const QStringList values = value.mid(7).split(',');
    if (values.size() != 4) return false;
    for (int i = 0; i < 4; ++i) {
        bool ok = false;
        points[i] = values[i].toDouble(&ok);
        if (!ok || !std::isfinite(points[i]) || points[i] < 0 || points[i] > 1) return false;
    }
    return true;
}
double cubic(double t, double a, double b) {
    const double u = 1 - t;
    return 3 * u * u * t * a + 3 * u * t * t * b + t * t * t;
}

struct CameraScalar {
    const char *name;
    double CameraEffects::*member;
    double minimum;
    double maximum;
};
constexpr CameraScalar cameraScalars[] = {
    {"focusDistance", &CameraEffects::focusDistance, 0, 1000000},
    {"focusRange", &CameraEffects::focusRange, 0, 1000000},
    {"blur", &CameraEffects::blur, 0, 48},
    {"fogStart", &CameraEffects::fogStart, 0, 1000000},
    {"fogRange", &CameraEffects::fogRange, 1, 1000000},
    {"fog", &CameraEffects::fog, 0, 100},
};

const CameraScalar *cameraScalar(const QString &property) {
    for (const auto &field : cameraScalars)
        if (property == QLatin1String(field.name)) return &field;
    return nullptr;
}

QPointF interpolateColor(const QPointF &from, const QPointF &to, double progress) {
    const QColor a = PositionTrack::colorFromValue(from);
    const QColor b = PositionTrack::colorFromValue(to);
    const auto channel = [progress](int low, int high) { return qRound(low + (high - low) * progress); };
    return PositionTrack::colorValue(QColor(channel(a.red(), b.red()), channel(a.green(), b.green()),
                                           channel(a.blue(), b.blue())));
}
}

bool PositionTrack::validEasing(const QString &easing) {
    std::array<double, 4> points;
    return easing == "linear" || easing == "ease-in" || easing == "ease-out"
        || easing == "ease-in-out" || curvePoints(easing, points);
}

double PositionTrack::easedProgress(const QString &easing, double progress) {
    if (progress <= 0 || progress >= 1 || easing == "linear") return progress;
    if (easing == "ease-in") return progress * progress;
    if (easing == "ease-out") return 1 - (1 - progress) * (1 - progress);
    if (easing == "ease-in-out") return progress < 0.5
        ? 2 * progress * progress : 1 - 2 * (1 - progress) * (1 - progress);
    std::array<double, 4> points;
    if (!curvePoints(easing, points)) return progress;
    double low = 0;
    double high = 1;
    for (int i = 0; i < 24; ++i) {
        const double middle = (low + high) / 2;
        if (cubic(middle, points[0], points[2]) < progress) low = middle;
        else high = middle;
    }
    return cubic((low + high) / 2, points[1], points[3]);
}

bool PositionTrack::setEasing(Layer &layer, double timeMs, const QString &easing) {
    if (!validEasing(easing)) return false;
    for (PositionKeyframe &key : layer.positionKeys) {
        if (std::abs(key.timeMs - timeMs) < 1e-9) { key.easing = easing; return true; }
    }
    return false;
}

QPointF PositionTrack::evaluate(const Layer &layer, double timeMs) {
    return evaluate(layer.positionKeys, timeMs, base(layer, QStringLiteral("position")));
}

namespace {
QPointF evaluateKeys(const QVector<PositionKeyframe> &keys, double timeMs, const QPointF &fallback, bool color) {
    if (keys.isEmpty() || !std::isfinite(timeMs)) return fallback;
    const auto after = std::lower_bound(keys.cbegin(), keys.cend(), timeMs,
                                        [](const PositionKeyframe &key, double value) { return key.timeMs < value; });
    if (after == keys.cbegin()) return after->position;
    if (after == keys.cend()) return keys.last().position;
    const auto before = after - 1;
    const double span = after->timeMs - before->timeMs;
    if (span <= 0) return before->position;
    const double progress = PositionTrack::easedProgress(after->easing, (timeMs - before->timeMs) / span);
    if (color) return interpolateColor(before->position, after->position, progress);
    return before->position + (after->position - before->position) * progress;
}
}

QPointF PositionTrack::evaluate(const QVector<PositionKeyframe> &keys, double timeMs, const QPointF &fallback) {
    return evaluateKeys(keys, timeMs, fallback, false);
}

void PositionTrack::setKey(Layer &layer, double timeMs, const QPointF &position) {
    setKey(layer.positionKeys, timeMs, position);
}

void PositionTrack::setKey(QVector<PositionKeyframe> &keys, double timeMs, const QPointF &position) {
    if (!std::isfinite(timeMs) || !std::isfinite(position.x()) || !std::isfinite(position.y())) return;
    auto next = std::lower_bound(keys.begin(), keys.end(), timeMs,
                                 [](const PositionKeyframe &key, double value) { return key.timeMs < value; });
    if (next != keys.end() && std::abs(next->timeMs - timeMs) < 1e-9) next->position = position;
    else if (next != keys.begin() && std::abs((next - 1)->timeMs - timeMs) < 1e-9) (next - 1)->position = position;
    else keys.insert(next, PositionKeyframe{timeMs, position});
}

QPointF PositionTrack::base(const Layer &layer, const QString &property) {
    if (layer.type == "group") {
        if (property == "position") return layer.placement.map({layer.x, layer.y});
        if (property == "rotation") return {layer.placement.angle, 0};
        if (property == "uniformScale") return {layer.placement.scale, 0};
    }
    if (property == "position") return {layer.x, layer.y};
    if (property == "scale") return {layer.width, layer.height};
    if (property == "rotation") return {layer.rotation, 0};
    if (property == "opacity") return {layer.opacity, 0};
    if (property == "depth") return {layer.depth, 0};
    if (property == "fov") return {layer.fov, 0};
    if (property == "volume") return {layer.volume, 0};
    if (property == "pathProgress") return {layer.pathProgress, 0};
    if (property == "drawProgress") return {layer.drawProgress, 0};
    if (property == "uniformScale" && layer.type == "null") return {layer.width, 0};
    if (property == "fogColor") return colorValue(layer.effects.fogColor);
    if (const auto *field = cameraScalar(property)) return {layer.effects.*(field->member), 0};
    const auto effect = LayerEffects::resolveTrack(layer, property);
    if (effect.parameter) return {layer.layerEffects.at(effect.row).values[effect.slot], 0};
    return {};
}

void PositionTrack::setBase(Layer &layer, const QString &property, const QPointF &value) {
    if (layer.type == "group") {
        const QPointF pivot(layer.x, layer.y);
        const auto position = property == "position" ? value : layer.placement.map(pivot);
        if (property == "rotation") layer.placement.angle = std::remainder(value.x(), 360.);
        if (property == "uniformScale") layer.placement.scale = value.x();
        layer.placement.offset = position - Projection::rotate(pivot * layer.placement.scale, layer.placement.angle);
        return;
    }
    if (property == "position") { layer.x = value.x(); layer.y = value.y(); }
    else if (property == "scale") { layer.width = value.x(); layer.height = value.y(); }
    else if (property == "rotation") layer.rotation = value.x();
    else if (property == "opacity") layer.opacity = value.x();
    else if (property == "depth") layer.depth = value.x();
    else if (property == "fov") layer.fov = value.x();
    else if (property == "volume") layer.volume = value.x();
    else if (property == "pathProgress") layer.pathProgress = value.x();
    else if (property == "drawProgress") layer.drawProgress = value.x();
    else if (property == "uniformScale" && layer.type == "null") layer.width = layer.height = value.x();
    else if (property == "fogColor") layer.effects.fogColor = colorFromValue(value);
    else if (const auto *field = cameraScalar(property)) layer.effects.*(field->member) = value.x();
    else if (const auto effect = LayerEffects::resolveTrack(layer, property); effect.parameter)
        layer.layerEffects[effect.row].values[effect.slot] = value.x();
}

QPointF PositionTrack::value(const Layer &layer, const QString &property, double timeMs) {
    if (property == "position") return evaluate(layer, timeMs);
    const auto track = layer.animation.constFind(property);
    const QPointF fallback = base(layer, property);
    if (track == layer.animation.cend()) return fallback;
    const auto effect = LayerEffects::resolveTrack(layer, property);
    return evaluateKeys(*track, timeMs, fallback, property == "fogColor" || (effect.parameter && effect.parameter->color));
}

bool PositionTrack::validValue(const QString &property, const QPointF &value) {
    if (!std::isfinite(value.x()) || !std::isfinite(value.y())) return false;
    if (property == "position") return true;
    if (property == "scale") return value.x() > 0 && value.y() > 0
        && value.x() <= 1000000 && value.y() <= 1000000;
    if (property == "rotation") return std::abs(value.x()) <= 1000000;
    if (property == "opacity") return value.x() >= 0 && value.x() <= 100;
    if (property == "depth") return true;
    if (property == "fov") return value.x() >= 1 && value.x() <= 179;
    if (property == "volume" || property == "pathProgress" || property == "drawProgress")
        return value.x() >= 0 && value.x() <= 100 && value.y() == 0;
    if (property == "uniformScale") return value.x() >= 0.001 && value.x() <= 1000 && value.y() == 0;
    if (property == "fogColor") return value.x() >= 0 && value.x() <= 0xffffff
        && value.y() == 0 && value.x() == std::floor(value.x());
    if (const auto *field = cameraScalar(property))
        return value.y() == 0 && value.x() >= field->minimum && value.x() <= field->maximum;
    return false;
}

bool PositionTrack::isCameraEffect(const QString &property) {
    return property == "fogColor" || cameraScalar(property);
}

bool PositionTrack::validValue(const Layer &layer, const QString &property, const QPointF &value) {
    const auto effect = LayerEffects::resolveTrack(layer, property);
    return effect.parameter ? effect.parameter->accepts(value) : validValue(property, value);
}

QPointF PositionTrack::colorValue(const QColor &color) {
    // A packed RGB key keeps color edits in the same timeline and clipboard as numeric properties.
    return {double(color.rgb() & 0xffffff), 0};
}

QColor PositionTrack::colorFromValue(const QPointF &value) {
    return QColor::fromRgb(QRgb(value.x()) | 0xff000000);
}

CameraEffects PositionTrack::cameraEffectsAt(const Layer &camera, double timeMs) {
    CameraEffects effects = camera.effects;
    for (const auto &field : cameraScalars) {
        const auto track = camera.animation.constFind(QString::fromLatin1(field.name));
        if (track != camera.animation.cend())
            effects.*(field.member) = evaluate(*track, timeMs, {effects.*(field.member), 0}).x();
    }
    const auto color = camera.animation.constFind(QStringLiteral("fogColor"));
    if (color != camera.animation.cend())
        effects.fogColor = colorFromValue(evaluateKeys(*color, timeMs, colorValue(effects.fogColor), true));
    return effects;
}

LayerPlacement PositionTrack::groupPlacementAt(const Layer &group, double timeMs) {
    if (group.positionKeys.isEmpty() && group.animation.isEmpty()) return group.placement;
    LayerPlacement pose{{}, value(group, "uniformScale", timeMs).x(), value(group, "rotation", timeMs).x()};
    pose.offset = evaluate(group, timeMs) - pose.map({group.x, group.y});
    return pose;
}
