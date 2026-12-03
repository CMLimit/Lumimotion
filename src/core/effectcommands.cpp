#include "editorcontroller.h"
#include "layereffects.h"
#include "positiontrack.h"

#include <QUuid>
#include <algorithm>

namespace {
int effectIndex(const Layer &layer, const QString &id) {
    const auto found = std::find_if(layer.layerEffects.cbegin(), layer.layerEffects.cend(),
        [&](const LayerEffect &effect) { return effect.id == id; });
    return found == layer.layerEffects.cend() ? -1 : int(found - layer.layerEffects.cbegin());
}

QString newEffectId() { return QUuid::createUuid().toString(QUuid::Id128); }
}

QVariantList EditorController::layerEffectCatalog() const { return LayerEffects::catalog(); }

QString EditorController::addLayerEffect(const QString &id, const QString &type) {
    const auto *layer = findLayer(id);
    const auto *effect = LayerEffects::definition(type);
    if (!layer || !layer->hasArtwork() || isEffectivelyLocked(*layer)
        || layer->layerEffects.size() >= Layer::MaxLayerEffects || !effect) return {};
    LayerEffect item{newEffectId(), type};
    if (effect->procedural) item.timeOriginMs = layer->startMs;
    for (size_t slot = 0; slot < effect->parameters.size(); ++slot) item.values[slot] = effect->parameters[slot].initial;
    remember();
    findLayer(id)->layerEffects.append(item);
    notifyLayerUpdate(id);
    return item.id;
}

bool EditorController::setLayerEffectEnabled(const QString &id, const QString &effectId, bool enabled) {
    const auto *layer = findLayer(id);
    if (!layer || isEffectivelyLocked(*layer)) return false;
    const int row = effectIndex(*layer, effectId);
    if (row < 0 || layer->layerEffects.at(row).enabled == enabled) return false;
    remember();
    findLayer(id)->layerEffects[row].enabled = enabled;
    notifyLayerUpdate(id);
    return true;
}

bool EditorController::moveLayerEffect(const QString &id, const QString &effectId, int delta) {
    const auto *layer = findLayer(id);
    if (!layer || isEffectivelyLocked(*layer) || (delta != -1 && delta != 1)) return false;
    const int row = effectIndex(*layer, effectId);
    if (row < 0 || row + delta < 0 || row + delta >= layer->layerEffects.size()) return false;
    remember();
    findLayer(id)->layerEffects.move(row, row + delta);
    notifyLayerUpdate(id);
    return true;
}

bool EditorController::removeLayerEffect(const QString &id, const QString &effectId) {
    const auto *layer = findLayer(id);
    if (!layer || isEffectivelyLocked(*layer)) return false;
    const int row = effectIndex(*layer, effectId);
    if (row < 0) return false;
    const auto *type = LayerEffects::definition(layer->layerEffects.at(row).type);
    if (!type) return false;
    remember();
    auto *updated = findLayer(id);
    for (const auto &field : type->parameters)
        updated->animation.remove(LayerEffects::propertyName(effectId, field.name));
    updated->layerEffects.removeAt(row);
    notifyLayerUpdate(id);
    return true;
}

EditorController::EffectClipboard EditorController::effectSnapshot(const QString &id, const QString &effectId) const {
    const int index = m_layerIndices.value(id, -1);
    if (index < 0) return {};
    const auto &layer = m_project.layers.at(index);
    EffectClipboard snapshot;
    snapshot.startMs = layer.startMs;
    for (const auto &effect : layer.layerEffects) {
        if (!effectId.isEmpty() && effect.id != effectId) continue;
        const auto *type = LayerEffects::definition(effect.type);
        if (!type) continue;
        snapshot.effects.append(effect);
        for (const auto &field : type->parameters) {
            const auto property = LayerEffects::propertyName(effect.id, field.name);
            const auto keys = layer.animation.constFind(property);
            if (keys != layer.animation.cend() && !keys->isEmpty()) snapshot.keys.insert(property, *keys);
        }
    }
    return snapshot;
}

bool EditorController::insertLayerEffects(const QString &id, const EffectClipboard &snapshot, int insertion) {
    const auto *layer = findLayer(id);
    if (!layer || !layer->hasArtwork() || isEffectivelyLocked(*layer) || snapshot.effects.isEmpty()
        || layer->layerEffects.size() + snapshot.effects.size() > Layer::MaxLayerEffects) return false;
    qsizetype totalKeys = 0;
    for (const auto &keys : snapshot.keys) totalKeys += keys.size();
    for (const auto &item : std::as_const(m_project.layers)) {
        totalKeys += item.positionKeys.size();
        for (const auto &keys : item.animation) totalKeys += keys.size();
        if (totalKeys > Project::MaxKeyframes) return false;
    }
    remember();
    auto *target = findLayer(id);
    int row = insertion < 0 ? int(target->layerEffects.size()) : insertion;
    const double shift = target->startMs - snapshot.startMs;
    for (auto item : snapshot.effects) {
        const auto previousId = item.id;
        item.id = newEffectId();
        if (item.timeOriginMs) *item.timeOriginMs += qint64(shift);
        const auto *type = LayerEffects::definition(item.type);
        for (const auto &field : type->parameters) {
            auto keys = snapshot.keys.value(LayerEffects::propertyName(previousId, field.name));
            if (keys.isEmpty()) continue;
            if (shift != 0)
                for (auto &key : keys) key.timeMs += shift;
            target->animation.insert(LayerEffects::propertyName(item.id, field.name), std::move(keys));
        }
        target->layerEffects.insert(row++, std::move(item));
    }
    notifyLayerUpdate(id);
    return true;
}

bool EditorController::copyLayerEffects(const QString &id, const QString &effectId) {
    auto snapshot = effectSnapshot(id, effectId);
    if (snapshot.effects.isEmpty()) return false;
    m_effectClipboard = std::move(snapshot);
    emit copiedLayerEffectsChanged();
    return true;
}

bool EditorController::pasteLayerEffects(const QString &id) { return insertLayerEffects(id, m_effectClipboard); }

bool EditorController::duplicateLayerEffect(const QString &id, const QString &effectId) {
    const auto *layer = findLayer(id);
    if (!layer || effectId.isEmpty()) return false;
    const int row = effectIndex(*layer, effectId);
    return row >= 0 && insertLayerEffects(id, effectSnapshot(id, effectId), row + 1);
}

bool EditorController::setLayerEffectColor(const QString &id, const QString &property, const QColor &color) {
    const auto *layer = findLayer(id);
    if (!layer || !color.isValid()) return false;
    const auto field = LayerEffects::resolveTrack(*layer, property);
    return field.parameter && field.parameter->color
        && editAnimatedProperty(id, property, PositionTrack::colorValue(color).x());
}
