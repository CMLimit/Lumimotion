#include "positiontrack.h"
#include "easingcurve.h"
#include "layereffects.h"
#include "projection.h"
#include <QEasingCurve>
#include <QHash>
#include <QVariantMap>
#include <algorithm>
#include <cmath>
#include <limits>

namespace {
struct EasingPresets {
    QVariantList options;
    QHash<QString, QEasingCurve> curves;

    EasingPresets() {
        using Q = QEasingCurve;
        constexpr struct {
            const char *id;
            const char *label;
            Q::Type types[3];
        } families[] = {
            {"ease", "Quad", {Q::InQuad, Q::OutQuad, Q::InOutQuad}},
            {"sine", "Sine", {Q::InSine, Q::OutSine, Q::InOutSine}},
            {"cubic", "Cubic", {Q::InCubic, Q::OutCubic, Q::InOutCubic}},
            {"quart", "Quart", {Q::InQuart, Q::OutQuart, Q::InOutQuart}},
            {"quint", "Quint", {Q::InQuint, Q::OutQuint, Q::InOutQuint}},
            {"expo", "Expo", {Q::InExpo, Q::OutExpo, Q::InOutExpo}},
            {"circ", "Circ", {Q::InCirc, Q::OutCirc, Q::InOutCirc}},
            {"elastic", "Elastic", {Q::InElastic, Q::OutElastic, Q::InOutElastic}},
            {"back", "Back", {Q::InBack, Q::OutBack, Q::InOutBack}},
            {"bounce", "Bounce", {Q::InBounce, Q::OutBounce, Q::InOutBounce}},
        };
        const auto add = [this](const QString &id, const QString &name, Q::Type type) {
            options.append(QVariantMap{{"id", id}, {"label", name}});
            curves.insert(id, Q(type));
        };
        add(QStringLiteral("linear"), QStringLiteral("Linear（线性）"), Q::Linear);
        constexpr const char *suffixes[] = {"-in", "-out", "-in-out"};
        constexpr const char *labels[] = {" In", " Out", " In-Out"};
        for (const auto &family : families)
            for (int i = 0; i < 3; ++i)
                add(QLatin1String(family.id) + QLatin1String(suffixes[i]),
                    QLatin1String(family.label) + QLatin1String(labels[i]), family.types[i]);
    }
};

const EasingPresets &presets() {
    static const EasingPresets catalog;
    return catalog;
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
    {"blur", &CameraEffects::blur, 0, CameraEffects::MaxBlur},
    {"fogStart", &CameraEffects::fogStart, 0, 1000000},
    {"fogRange", &CameraEffects::fogRange, 1, 1000000},
    {"fog", &CameraEffects::fog, 0, 100},
};

const CameraScalar *cameraScalar(const QString &property) {
    for (const auto &field : cameraScalars)
        if (property == QLatin1String(field.name)) return &field;
    return nullptr;
}

enum class ColorChannels { None, Rgb, Rgba };

QPointF interpolateColor(const QPointF &from, const QPointF &to, double progress, bool withAlpha) {
    const QColor a = PositionTrack::colorFromValue(from, withAlpha);
    const QColor b = PositionTrack::colorFromValue(to, withAlpha);
    const auto channel = [progress](int low, int high) { return qBound(0, qRound(low + (high - low) * progress), 255); };
    return PositionTrack::colorValue(QColor(channel(a.red(), b.red()), channel(a.green(), b.green()),
                                           channel(a.blue(), b.blue()), channel(a.alpha(), b.alpha())), withAlpha);
}
}

bool PositionTrack::validEasing(const QString &easing) {
    return presets().curves.contains(easing) || !EasingCurve::decoded(easing).isEmpty();
}

QVariantList PositionTrack::easingPresets() {
    return presets().options;
}

double PositionTrack::easedProgress(const QString &easing, double progress) {
    if (progress <= 0 || progress >= 1 || easing == "linear") return progress;
    const auto &curves = presets().curves;
    if (const auto preset = curves.constFind(easing); preset != curves.cend()) return preset->valueForProgress(progress);
    return EasingCurve::value(EasingCurve::decoded(easing), progress);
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
QPointF evaluateKeys(const QVector<PositionKeyframe> &keys, double timeMs, const QPointF &fallback,
                     ColorChannels color = ColorChannels::None) {
    if (keys.isEmpty() || !std::isfinite(timeMs)) return fallback;
    const auto after = std::lower_bound(keys.cbegin(), keys.cend(), timeMs,
                                        [](const PositionKeyframe &key, double value) { return key.timeMs < value; });
    if (after == keys.cbegin()) return after->position;
    if (after == keys.cend()) return keys.last().position;
    const auto before = after - 1;
    const double span = after->timeMs - before->timeMs;
    if (span <= 0) return before->position;
    const double progress = PositionTrack::easedProgress(after->easing, (timeMs - before->timeMs) / span);
    if (color != ColorChannels::None)
        return interpolateColor(before->position, after->position, progress, color == ColorChannels::Rgba);
    return before->position + (after->position - before->position) * progress;
}
}

QPointF PositionTrack::evaluate(const QVector<PositionKeyframe> &keys, double timeMs, const QPointF &fallback) {
    return evaluateKeys(keys, timeMs, fallback);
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
    if (property == "fillColor") return colorValue(layer.color, true);
    if (property == "strokeColor") return colorValue(layer.strokeColor, true);
    if (property == "strokeWidth") return {layer.strokeWidth, 0};
    if (property == "fontSize") return {layer.fontSize, 0};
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
    else if (property == "fillColor") layer.color = colorFromValue(value, true);
    else if (property == "strokeColor") layer.strokeColor = colorFromValue(value, true);
    else if (property == "strokeWidth") layer.strokeWidth = value.x();
    else if (property == "fontSize") {
        layer.textLayoutSize = layer.textReferenceSize();
        layer.fontSize = value.x();
    }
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
    auto channels = ColorChannels::None;
    if (isAppearanceColor(property)) channels = ColorChannels::Rgba;
    else if (property == "fogColor" || (effect.parameter && effect.parameter->color)) channels = ColorChannels::Rgb;
    auto result = evaluateKeys(*track, timeMs, fallback, channels);
    // Overshooting presets can leave the supported range of a bounded property.
    if (effect.parameter && !effect.parameter->color)
        result.setX(qBound(effect.parameter->minimum, result.x(), effect.parameter->maximum));
    else if (property == "scale") {
        constexpr double minimum = std::numeric_limits<double>::denorm_min();
        result = {qBound(minimum, result.x(), 1000000.0), qBound(minimum, result.y(), 1000000.0)};
    }
    else if (property == "opacity" || property == "volume" || property == "pathProgress" || property == "drawProgress")
        result.setX(qBound(0.0, result.x(), 100.0));
    else if (property == "uniformScale") result.setX(qBound(0.001, result.x(), 1000.0));
    else if (property == "fov") result.setX(qBound(1.0, result.x(), 179.0));
    else if (property == "strokeWidth") result.setX(qBound(0.0, result.x(), Layer::MaxStrokeWidth));
    else if (property == "fontSize") result.setX(qBound(1., result.x(), 10000.));
    else if (const auto *field = cameraScalar(property)) result.setX(qBound(field->minimum, result.x(), field->maximum));
    return result;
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
    if (property == "strokeWidth") return value.x() >= 0 && value.x() <= Layer::MaxStrokeWidth && value.y() == 0;
    if (property == "fontSize") return value.x() >= 1 && value.x() <= 10000 && value.y() == 0;
    const bool withAlpha = isAppearanceColor(property);
    if (property == "fogColor" || withAlpha)
        return value.x() >= 0 && value.x() <= 0xffffff && value.x() == std::floor(value.x())
            && value.y() >= 0 && value.y() <= (withAlpha ? 255 : 0) && value.y() == std::floor(value.y());
    if (const auto *field = cameraScalar(property))
        return value.y() == 0 && value.x() >= field->minimum && value.x() <= field->maximum;
    return false;
}

bool PositionTrack::isCameraEffect(const QString &property) {
    return property == "fogColor" || cameraScalar(property);
}

bool PositionTrack::isAppearanceColor(const QString &property) {
    return property == "fillColor" || property == "strokeColor";
}

bool PositionTrack::supportsAppearanceTrack(const Layer &layer, const QString &property) {
    if (property == "fillColor") return layer.hasEditableFill();
    if (property == "strokeColor" || property == "strokeWidth") return layer.hasEditableStroke();
    if (property == "fontSize") return layer.type == "text";
    return false;
}

double PositionTrack::textScaleAt(const Layer &layer, double timeMs) {
    return layer.type == "text" ? value(layer, QStringLiteral("fontSize"), timeMs).x() / layer.textReferenceSize() : 1;
}

QPointF PositionTrack::artworkSizeAt(const Layer &layer, double timeMs) {
    return value(layer, QStringLiteral("scale"), timeMs) * textScaleAt(layer, timeMs);
}

bool PositionTrack::validValue(const Layer &layer, const QString &property, const QPointF &value) {
    const auto effect = LayerEffects::resolveTrack(layer, property);
    return effect.parameter ? effect.parameter->accepts(value) : validValue(property, value);
}

QPointF PositionTrack::colorValue(const QColor &color, bool withAlpha) {
    // RGB-only tracks leave Y at zero. Appearance tracks use it for straight alpha.
    return {double(color.rgb() & 0xffffff), withAlpha ? double(color.alpha()) : 0.0};
}

QColor PositionTrack::colorFromValue(const QPointF &value, bool withAlpha) {
    const QRgb alpha = withAlpha ? QRgb(value.y()) : 255u;
    return QColor::fromRgba(QRgb(value.x()) | (alpha << 24));
}

CameraEffects PositionTrack::cameraEffectsAt(const Layer &camera, double timeMs) {
    CameraEffects effects = camera.effects;
    for (const auto &field : cameraScalars) {
        const auto property = QString::fromLatin1(field.name);
        if (camera.animation.contains(property)) effects.*(field.member) = value(camera, property, timeMs).x();
    }
    const auto color = camera.animation.constFind(QStringLiteral("fogColor"));
    if (color != camera.animation.cend())
        effects.fogColor = colorFromValue(evaluateKeys(*color, timeMs, colorValue(effects.fogColor), ColorChannels::Rgb));
    return effects;
}

LayerPlacement PositionTrack::groupPlacementAt(const Layer &group, double timeMs) {
    if (group.positionKeys.isEmpty() && group.animation.isEmpty()) return group.placement;
    LayerPlacement pose{{}, value(group, "uniformScale", timeMs).x(), value(group, "rotation", timeMs).x()};
    pose.offset = evaluate(group, timeMs) - pose.map({group.x, group.y});
    return pose;
}
