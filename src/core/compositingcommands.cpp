#include "editorcontroller.h"
#include <algorithm>
#include <cmath>

QVariantList EditorController::layerMatteOptions(const QString &id) const {
    QVariantList options{QVariantMap{{"id", QString{}}, {"name", QStringLiteral("无")}}};
    const auto &layers = m_project.layers;
    if (std::any_of(layers.cbegin(), layers.cend(), [&](const Layer &layer) { return layer.matteId == id; }))
        return options;
    for (const Layer &layer : layers)
        if (layer.id != id && layer.hasArtwork() && layer.matteId.isEmpty())
            options.append(QVariantMap{{"id", layer.id}, {"name", layer.name}});
    return options;
}

bool EditorController::setLayerMatte(const QString &id, const QString &sourceId, bool inverted, double feather) {
    const auto *layer = findLayer(id);
    if (!layer || !layer->hasArtwork() || isEffectivelyLocked(*layer)
        || !std::isfinite(feather) || feather < 0 || feather > Layer::MaxMatteFeather) return false;
    if (!sourceId.isEmpty()) {
        const auto *source = findLayer(sourceId);
        const auto &layers = std::as_const(m_project.layers);
        if (!source || sourceId == id || !source->hasArtwork() || !source->matteId.isEmpty()
            || std::any_of(layers.cbegin(), layers.cend(), [&](const Layer &candidate) { return candidate.matteId == id; }))
            return false;
    } else {
        inverted = false;
        feather = 0;
    }
    if (layer->matteId == sourceId && layer->matteInverted == inverted && layer->matteFeather == feather) return false;
    remember();
    auto *updated = findLayer(id);
    updated->matteId = sourceId;
    updated->matteInverted = inverted;
    updated->matteFeather = feather;
    notifyLayerUpdate(id);
    return true;
}

bool EditorController::setLayerBlendMode(const QString &id, int mode) {
    const auto *layer = findLayer(id);
    if (!layer || !layer->hasArtwork() || isEffectivelyLocked(*layer)
        || mode < 0 || mode > Layer::MaxBlendMode || layer->blendMode == mode) return false;
    remember();
    findLayer(id)->blendMode = mode;
    notifyLayerUpdate(id);
    return true;
}

void EditorController::clearMatteReferencesTo(const QSet<QString> &ids) {
    if (ids.isEmpty()) return;
    for (Layer &layer : m_project.layers) {
        if (!ids.contains(layer.matteId)) continue;
        layer.matteId.clear();
        layer.matteInverted = false;
        layer.matteFeather = 0;
    }
}
