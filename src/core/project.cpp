#include "project.h"

#include <QUuid>
#include <QHash>
#include <QSet>
#include <algorithm>
#include <cmath>
#include "projection.h"

QPointF LayerPlacement::map(QPointF point) const {
    if (angle == 0) return offset + point * scale;
    return offset + Projection::rotate(point * scale, angle);
}

LayerPlacement LayerPlacement::followedBy(const LayerPlacement &outer) const {
    return {outer.map(offset), scale * outer.scale, std::remainder(angle + outer.angle, 360.), depth + outer.depth};
}

LayerPlacement LayerPlacement::inverted() const {
    return {Projection::rotate(-offset / scale, -angle), 1 / scale, -angle, -depth};
}

bool LayerPlacement::valid() const {
    return std::isfinite(offset.x()) && std::isfinite(offset.y()) && std::isfinite(angle) && std::isfinite(depth)
        && std::isfinite(scale) && scale > 0;
}

void Project::normalizeGroupHeaders(QVector<Layer> &rows) {
    QHash<QString, int> headerIndices;
    for (int i = 0; i < rows.size(); ++i)
        if (rows.at(i).type == QLatin1String("group")) headerIndices.insert(rows.at(i).id, i);
    // Moving only a header leaves the relative painting order of all artwork intact.
    QVector<Layer> normalized;
    QSet<QString> advanced;
    for (int i = 0; i < rows.size(); ++i) {
        const auto &layer = rows.at(i);
        const auto header = headerIndices.value(layer.groupId, -1);
        if (header > i && !advanced.contains(layer.groupId)) {
            if (advanced.isEmpty()) normalized = rows.mid(0, i);
            normalized.append(rows.at(header));
            advanced.insert(layer.groupId);
        }
        if (!advanced.isEmpty() && !advanced.contains(layer.id)) normalized.append(layer);
    }
    if (!advanced.isEmpty()) rows = std::move(normalized);
}

void Project::splitTracksByGroup(QVector<Layer> &rows) {
    QSet<QString> assigned;
    for (int first = 0; first < rows.size();) {
        const QString track = rows.at(first).timelineTrackId();
        const QString group = rows.at(first).groupId;
        int end = first + 1;
        while (end < rows.size() && rows.at(end).timelineTrackId() == track && rows.at(end).groupId == group) ++end;
        // Keep the original stack when a grouping operation cuts through a track.
        if (assigned.contains(track)) {
            const QString detachedTrack = QUuid::createUuid().toString(QUuid::WithoutBraces);
            for (int i = first; i < end; ++i) rows[i].trackId = detachedTrack;
        } else {
            assigned.insert(track);
        }
        first = end;
    }
}

void Project::syncTrackNames() {
    QSet<QString> active;
    for (const auto &layer : std::as_const(layers))
        if (layer.type != QLatin1String("group")) active.insert(layer.timelineTrackId());
    for (auto it = trackNames.begin(); it != trackNames.end();) {
        if (active.contains(it.key())) ++it;
        else it = trackNames.erase(it);
    }
    if (trackNames.size() == active.size()) return;

    QSet<QString> used(trackNames.cbegin(), trackNames.cend());
    int nextLayer = 1, nextCamera = 1;
    for (const auto &layer : std::as_const(layers)) {
        const auto &id = layer.timelineTrackId();
        if (layer.type == QLatin1String("group") || trackNames.contains(id)) continue;
        const bool camera = layer.type == QLatin1String("camera");
        const QString prefix = camera ? QStringLiteral("摄像机图层") : QStringLiteral("图层");
        int &next = camera ? nextCamera : nextLayer;
        QString name;
        do {
            name = prefix + QString::number(next++);
        } while (used.contains(name));
        trackNames.insert(id, name);
        used.insert(name);
    }
}

double AudioFades::gain(double sourceTimeMs) const {
    if (!active()) return 1;
    const double span = sourceEndMs - sourceStartMs;
    const double scale = qMin(1., span / (fadeInMs + fadeOutMs));
    const double rampIn = fadeInMs ? qBound(0., (sourceTimeMs - sourceStartMs) / (fadeInMs * scale), 1.) : 1.;
    const double rampOut = fadeOutMs ? qBound(0., (sourceEndMs - sourceTimeMs) / (fadeOutMs * scale), 1.) : 1.;
    return rampIn * rampOut;
}

qsizetype Project::keyframeCount(const Layer &layer) {
    qsizetype count = layer.positionKeys.size();
    for (const auto &track : layer.animation) count += track.size();
    return count;
}

qsizetype Project::keyframeCount() const {
    qsizetype count = 0;
    for (const auto &layer : layers) count += keyframeCount(layer);
    return count;
}

QString Project::registerAsset(const Layer &artwork, bool *created) {
    if (created) *created = false;
    if (artwork.type == QLatin1String("camera") || artwork.type == QLatin1String("group") || artwork.type == QLatin1String("null"))
        return {};

    if (artwork.hasLinkedFile()) {
        const auto existing = std::find_if(assets.cbegin(), assets.cend(), [&artwork](const Layer &asset) {
            return asset.type == artwork.type && asset.sourcePath == artwork.sourcePath;
        });
        if (existing != assets.cend()) return existing->id;
    }

    Layer asset = artwork;
    asset.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    asset.assetId.clear();
    asset.groupId.clear();
    asset.parentId.clear();
    asset.parentOffset = {};
    asset.inheritParentDepth = true;
    asset.matteId.clear();
    asset.matteInverted = false;
    asset.matteFeather = 0;
    asset.pathGuideId.clear();
    asset.pathBindingPosition = {};
    asset.pathProgress = 0;
    asset.drawProgress = 100;
    asset.orientToPath = false;
    asset.blendMode = 0;
    asset.layerEffects.clear();
    asset.trackId.clear();
    asset.placement = {};
    asset.visible = true;
    asset.locked = false;
    asset.depth = 0;
    asset.startMs = 0;
    asset.mediaOriginMs = 0;
    asset.positionKeys.clear();
    asset.animation.clear();
    asset.audioMuted = false;
    asset.volume = 100;
    asset.audioFades = {};
    if (!asset.hasLinkedFile()) asset.sourcePath.clear();
    assets.append(std::move(asset));
    if (created) *created = true;
    return assets.constLast().id;
}
