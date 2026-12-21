#pragma once
#include "project.h"
#include <QVariantList>

class PositionTrack {
public:
    static double textScaleAt(const Layer &layer, double timeMs);
    static QPointF artworkSizeAt(const Layer &layer, double timeMs);
    static QPointF evaluate(const Layer &layer, double timeMs);
    static QPointF evaluate(const QVector<PositionKeyframe> &keys, double timeMs, const QPointF &fallback);
    static QPointF value(const Layer &layer, const QString &property, double timeMs);
    static QPointF base(const Layer &layer, const QString &property);
    static bool validValue(const QString &property, const QPointF &value);
    static bool validValue(const Layer &layer, const QString &property, const QPointF &value);
    static bool isCameraEffect(const QString &property);
    static bool isAppearanceColor(const QString &property);
    static bool supportsAppearanceTrack(const Layer &layer, const QString &property);
    static CameraEffects cameraEffectsAt(const Layer &camera, double timeMs);
    static LayerPlacement groupPlacementAt(const Layer &group, double timeMs);
    static QPointF colorValue(const QColor &color, bool withAlpha = false);
    static QColor colorFromValue(const QPointF &value, bool withAlpha = false);
    static void setBase(Layer &layer, const QString &property, const QPointF &value);
    static void setKey(QVector<PositionKeyframe> &keys, double timeMs, const QPointF &position);
    static void setKey(Layer &layer, double timeMs, const QPointF &position);
    static bool setEasing(Layer &layer, double timeMs, const QString &easing);
    static bool validEasing(const QString &easing);
    static double easedProgress(const QString &easing, double progress);
    static QVariantList easingPresets();
};
