#include "layereffects.h"
#include "easingcurve.h"
#include "positiontrack.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace {
using namespace LayerEffects;
constexpr Parameter gaussian[] = {{"radius", "半径 px", 0, 64, 8}};
constexpr Parameter tonal[] = {{"brightness", "亮度 %", -100, 100, 0},
                               {"contrast", "对比度 %", -100, 100, 0}};
constexpr Parameter glow[] = {{"radius", "半径 px", 0, 96, 16},
                              {"strength", "强度 %", 0, 200, 100},
                              {"color", "颜色", 0, 0xffffff, 0xffe6a0, true}};
constexpr Parameter motion[] = {{"shutter", "快门角度", 0, 360, 180}, {"samples", "采样数", 4, 24, 12}};
constexpr Parameter shake[] = {{"horizontal", "横向幅度 px", 0, 160, 10}, {"vertical", "纵向幅度 px", 0, 160, 8},
                              {"frequency", "频率 Hz", 0, 32, 8}, {"seed", "随机种子", 0, 65535, 1}};
constexpr Parameter wave[] = {{"amplitude", "幅度 px", 0, 128, 14}, {"wavelength", "波长 px", 8, 512, 80},
                             {"speed", "速度 圈/秒", -8, 8, 1}, {"direction", "方向 °", -360, 360, 0}};
constexpr Definition definitions[] = {{"gaussianBlur", "高斯模糊", GaussianBlur, gaussian},
                                      {"brightnessContrast", "亮度／对比度", BrightnessContrast, tonal},
                                      {"glow", "发光", Glow, glow},
                                      {"motionBlur", "运动模糊", MotionBlur, motion},
                                      {"autoShake", "自动抖动", AutoShake, shake, true},
                                      {"waveWarp", "波浪变形", WaveWarp, wave, true}};

double rateArea(const QVector<PositionKeyframe> &keys, const Parameter &parameter, double begin, double end) {
    const double sign = end < begin ? -1. : 1.;
    if (sign < 0) std::swap(begin, end);
    if (end <= keys.first().timeMs) return sign * (end - begin) * keys.first().position.x();
    double area = 0;
    if (begin < keys.first().timeMs) {
        area = (keys.first().timeMs - begin) * keys.first().position.x();
        begin = keys.first().timeMs;
    }
    auto next = std::upper_bound(keys.cbegin(), keys.cend(), begin,
        [](double time, const PositionKeyframe &key) { return time < key.timeMs; });
    // Four-point Gauss-Legendre integration also handles custom easing curves.
    constexpr double nodes[] = {-0.861136311594, -0.339981043585, 0.339981043585, 0.861136311594};
    constexpr double weights[] = {0.347854845137, 0.652145154863, 0.652145154863, 0.347854845137};
    for (; begin < end && next != keys.cend(); ++next) {
        const auto &previous = *(next - 1);
        const double to = qMin(end, next->timeMs);
        const double span = next->timeMs - previous.timeMs;
        const double base = previous.position.x();
        const double change = next->position.x() - base;
        if (change == 0 || next->easing == "linear") {
            const double ratio = ((begin + to) / 2 - previous.timeMs) / span;
            area += (base + change * ratio) * (to - begin);
        } else {
            const auto integrate = [&](double left, double right) {
                const double half = (right - left) / 2;
                const double midpoint = left + half;
                for (int sample = 0; sample < 4; ++sample) {
                    const double ratio = (midpoint + nodes[sample] * half - previous.timeMs) / span;
                    const double rate = base + change * PositionTrack::easedProgress(next->easing, ratio);
                    area += weights[sample] * qBound(parameter.minimum, rate, parameter.maximum) * half;
                }
            };
            if (next->easing.startsWith(QLatin1String("bezier-chain:"))) {
                // Integrate each cubic separately to preserve short sections and abrupt tangent changes.
                double left = begin;
                for (const auto &segment : EasingCurve::decoded(next->easing)) {
                    const double boundary = previous.timeMs + segment[2].x() * span;
                    if (boundary <= left) continue;
                    if (boundary >= to) break;
                    integrate(left, boundary);
                    left = boundary;
                }
                integrate(left, to);
            } else {
                const bool oscillating = next->easing.startsWith(QLatin1String("elastic-"))
                    || next->easing.startsWith(QLatin1String("bounce-"));
                const int intervals = oscillating ? 8 : 1;
                for (int i = 0; i < intervals; ++i) {
                    const double from = std::lerp(begin, to, double(i) / intervals);
                    const double until = std::lerp(begin, to, double(i + 1) / intervals);
                    integrate(from, until);
                }
            }
        }
        begin = to;
    }
    if (begin < end) area += (end - begin) * keys.last().position.x();
    return sign * area;
}

double phaseAt(const Layer &layer, const LayerEffect &effect, const Definition &type, double timeMs) {
    constexpr int rateSlot = 2;
    const double origin = double(effect.timeOriginMs.value_or(layer.startMs));
    const auto &parameter = type.parameters[rateSlot];
    const auto keys = layer.animation.constFind(propertyName(effect.id, parameter.name));
    const double area = keys == layer.animation.cend() || keys->isEmpty()
        ? (timeMs - origin) * effect.values[rateSlot] : rateArea(*keys, parameter, origin, timeMs);
    return area / 1000;
}

double noiseAt(quint32 index, quint32 seed) {
    quint32 value = index + 0x9e3779b9u * (seed + 1u);
    value ^= value >> 16;
    value *= 0x7feb352du;
    value ^= value >> 15;
    value *= 0x846ca68bu;
    value ^= value >> 16;
    return 2 * double(value >> 8) / 16777215. - 1;
}

QPointF shakeByPhase(double phase, double horizontal, double vertical, quint32 seed) {
    const double cell = std::floor(phase);
    const quint32 index = quint32(qint64(cell));
    const double t = phase - cell;
    const double smooth = t * t * (3 - 2 * t);
    const auto channel = [&](quint32 salt) {
        const double lo = noiseAt(index, salt), hi = noiseAt(index + 1u, salt);
        return lo + (hi - lo) * smooth;
    };
    return {horizontal * channel(seed), vertical * channel(seed ^ 0xc2b2ae35u)};
}
}

bool LayerEffects::Parameter::accepts(const QPointF &value) const {
    return std::isfinite(value.x()) && value.y() == 0 && value.x() >= minimum && value.x() <= maximum
        && (!color || std::floor(value.x()) == value.x());
}

const LayerEffects::Definition *LayerEffects::definition(const QString &type) {
    for (const auto &effect : definitions)
        if (type == QLatin1String(effect.type)) return &effect;
    return nullptr;
}

QString LayerEffects::propertyName(const QString &effectId, const char *parameter) {
    return QStringLiteral("fx/") + effectId + '/' + QLatin1String(parameter);
}

LayerEffects::Track LayerEffects::resolveTrack(const Layer &layer, const QString &property) {
    if (!property.startsWith(QLatin1String("fx/")) || property.size() <= 36) return {};
    const auto id = QStringView(property).mid(3, 32);
    if (property.at(35) != u'/') return {};
    const auto name = QStringView(property).mid(36);
    for (int row = 0; row < layer.layerEffects.size(); ++row) {
        const auto &effect = layer.layerEffects.at(row);
        if (effect.id != id) continue;
        const auto *type = definition(effect.type);
        if (!type) return {};
        for (int slot = 0; slot < int(type->parameters.size()); ++slot)
            if (name == QLatin1String(type->parameters[slot].name))
                return {row, slot, &type->parameters[slot]};
        return {};
    }
    return {};
}

bool LayerEffects::validId(const QString &id) {
    return id.size() == 32 && std::all_of(id.cbegin(), id.cend(), [](QChar ch) {
        return (ch >= u'0' && ch <= u'9') || (ch >= u'a' && ch <= u'f');
    });
}

QVariantList LayerEffects::catalog() {
    QVariantList result;
    for (const auto &effect : definitions)
        result.append(QVariantMap{{"type", QString::fromLatin1(effect.type)}, {"label", QString::fromUtf8(effect.label)}});
    return result;
}

QVariantList LayerEffects::inspectorData(const Layer &layer) {
    QVariantList result;
    for (const auto &effect : layer.layerEffects) {
        const auto *type = definition(effect.type);
        if (!type) continue;
        QVariantList fields;
        for (const auto &parameter : type->parameters) {
            fields.append(QVariantMap{{"property", propertyName(effect.id, parameter.name)}, {"label", QString::fromUtf8(parameter.label)},
                {"minimum", parameter.minimum}, {"maximum", parameter.maximum}, {"color", parameter.color}});
        }
        result.append(QVariantMap{{"id", effect.id}, {"label", QString::fromUtf8(type->label)},
            {"enabled", effect.enabled}, {"parameters", fields}});
    }
    return result;
}

QVariantList LayerEffects::evaluated(const Layer &layer, double timeMs) {
    QVariantList result;
    for (const auto &effect : layer.layerEffects) {
        if (!effect.enabled) continue;
        const auto *type = definition(effect.type);
        if (!type) continue;
        auto values = effect.values;
        for (int slot = 0; slot < int(type->parameters.size()); ++slot) {
            const auto &parameter = type->parameters[slot];
            const auto property = propertyName(effect.id, parameter.name);
            const auto keys = layer.animation.constFind(property);
            if (keys == layer.animation.cend() || keys->isEmpty()) continue;
            values[slot] = parameter.color ? PositionTrack::value(layer, property, timeMs).x()
                : PositionTrack::evaluate(*keys, timeMs, {values[slot], 0}).x();
        }
        QVariantMap data{{"id", effect.id}, {"mode", type->renderer}, {"a", values[0]}, {"b", values[1]}};
        if (type->renderer == Glow) data.insert("color", PositionTrack::colorFromValue({values[2], 0}));
        if (type->renderer == AutoShake) {
            const auto phase = phaseAt(layer, effect, *type, timeMs);
            data.insert("offset", shakeByPhase(phase, values[0], values[1], quint32(qRound(values[3]))));
        }
        if (type->renderer == WaveWarp) {
            const double phase = phaseAt(layer, effect, *type, timeMs);
            data.insert("cycles", phase - std::floor(phase));
            data.insert("direction", values[3] * std::numbers::pi / 180.);
        }
        result.append(std::move(data));
    }
    return result;
}

QPointF LayerEffects::shakeOffsetAt(const Layer &layer, const LayerEffect &effect, double timeMs) {
    const auto *type = definition(effect.type);
    if (!effect.enabled || !type || type->renderer != AutoShake) return {};
    const auto value = [&](int slot) {
        return PositionTrack::value(layer, propertyName(effect.id, type->parameters[slot].name), timeMs).x();
    };
    return shakeByPhase(phaseAt(layer, effect, *type, timeMs), value(0), value(1), quint32(qRound(value(3))));
}
