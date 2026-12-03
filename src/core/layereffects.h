#pragma once

#include "project.h"
#include <QVariantList>
#include <span>

namespace LayerEffects {
enum RenderMode { GaussianBlur = 1, BrightnessContrast, Glow, MotionBlur, AutoShake, WaveWarp };

struct Parameter {
    const char *name;
    const char *label;
    double minimum;
    double maximum;
    double initial;
    bool color = false;
    bool accepts(const QPointF &value) const;
};

struct Definition {
    const char *type;
    const char *label;
    int renderer;
    std::span<const Parameter> parameters;
    bool procedural = false;
};

struct Track {
    int row = -1;
    int slot = -1;
    const Parameter *parameter = nullptr;
};

const Definition *definition(const QString &type);
QString propertyName(const QString &effectId, const char *parameter);
Track resolveTrack(const Layer &layer, const QString &property);
bool validId(const QString &id);
QVariantList catalog();
QVariantList inspectorData(const Layer &layer);
QVariantList evaluated(const Layer &layer, double timeMs);
QPointF shakeOffsetAt(const Layer &layer, const LayerEffect &effect, double timeMs);
}
