#include "editorcontroller.h"
#include "positiontrack.h"

#include <QRectF>
#include <QPolygonF>
#include <QSet>
#include <QUuid>
#include <algorithm>
#include <array>
#include <cmath>

namespace {
QString newId() { return QUuid::createUuid().toString(QUuid::WithoutBraces); }

QRectF layerBounds(QPointF origin, QPointF size, QPointF anchor, double angle) {
    const QPointF offset(anchor.x() * size.x(), anchor.y() * size.y());
    QPolygonF corners;
    for (const QPointF corner : {QPointF{}, QPointF(size.x(), 0), size, QPointF(0, size.y())})
        corners << origin + Projection::rotate(corner - offset, angle);
    return corners.boundingRect();
}
}

LayerPlacement EditorController::groupedPlacement(const Layer &layer, double timeMs) const {
    const int parent = m_layerIndices.value(layer.groupId, -1);
    return parent < 0 ? layer.placement
        : layer.placement.followedBy(PositionTrack::groupPlacementAt(m_project.layers.at(parent), timeMs));
}

LayerPlacement EditorController::placementFor(const Layer &layer, double timeMs) const {
    const auto group = groupedPlacement(layer, timeMs);
    if (layer.parentId.isEmpty() && layer.parentOffset == LayerPlacement{}) return group;
    const auto inherited = layer.parentId.isEmpty() ? layer.parentOffset
        : layer.parentOffset.followedBy(parentPose(layer.parentId, timeMs));
    return inherited.followedBy(group);
}

LayerPlacement EditorController::parentPose(const QString &id, double timeMs) const {
    if (m_parentPoseTime != timeMs) {
        m_parentPoseTime = timeMs;
        m_parentPoses.clear();
    }
    QVector<const Layer *> pending;
    QString current = id;
    while (!current.isEmpty() && !m_parentPoses.contains(current)) {
        const int index = m_layerIndices.value(current, -1);
        if (index < 0) break;
        const auto &layer = m_project.layers.at(index);
        pending.append(&layer);
        current = layer.parentId;
    }
    auto world = m_parentPoses.value(current);
    for (auto it = pending.crbegin(); it != pending.crend(); ++it) {
        const auto &layer = **it;
        const auto size = PositionTrack::value(layer, "scale", timeMs);
        const double scale = layer.type == "null" ? PositionTrack::value(layer, "uniformScale", timeMs).x()
            : layer.type == "camera" ? 1 : qBound(0.001, std::sqrt(size.x()) * std::sqrt(size.y()), 1000000.);
        const LayerPlacement local{PositionTrack::evaluate(layer, timeMs), scale,
                                   PositionTrack::value(layer, "rotation", timeMs).x()};
        // Group motion is applied once, after evaluating the independent rig.
        world = local.followedBy(layer.parentOffset).followedBy(world);
        m_parentPoses.insert(layer.id, world);
    }
    return world;
}

void EditorController::addNullObject() {
    Layer layer;
    layer.id = newId();
    layer.type = "null";
    layer.name = QStringLiteral("空对象 %1").arg(m_project.layers.size() + 1);
    layer.endMs = durationMs();
    layer.x = projectWidth() / 2.;
    layer.y = projectHeight() / 2.;
    layer.width = layer.height = 1;
    const auto center = worldFromCanvas(layer.x, layer.y);
    if (!center.isEmpty()) {
        layer.x = center.value("x").toDouble();
        layer.y = center.value("y").toDouble();
    }
    remember();
    m_project.layers.append(layer);
    reindexLayers();
    selectOnly(layer.id);
    emit projectChanged();
}

QVariantList EditorController::layerParentOptions(const QString &id) const {
    QVariantList options;
    const int index = m_layerIndices.value(id, -1);
    if (index < 0 || !m_project.layers.at(index).canBeParented()) return options;
    QMultiHash<QString, QString> children;
    for (const auto &layer : m_project.layers)
        if (!layer.parentId.isEmpty()) children.insert(layer.parentId, layer.id);
    QStringList pending{id};
    QSet<QString> excluded;
    while (!pending.isEmpty()) {
        const QString next = pending.takeLast();
        excluded.insert(next);
        pending.append(children.values(next));
    }
    options.append(QVariantMap{{"id", QString{}}, {"name", QStringLiteral("无")}});
    for (const auto &layer : m_project.layers)
        if (layer.canBeParented() && !excluded.contains(layer.id))
            options.append(QVariantMap{{"id", layer.id}, {"name", layer.name}});
    return options;
}

bool EditorController::setLayerParent(const QString &id, const QString &parentId) {
    const auto *layer = findLayer(id);
    if (!layer || !layer->canBeParented() || isEffectivelyLocked(*layer) || layer->parentId == parentId) return false;
    if (!parentId.isEmpty()) {
        auto *ancestor = findLayer(parentId);
        if (!ancestor || !ancestor->canBeParented()) return false;
        for (; ancestor; ancestor = findLayer(ancestor->parentId))
            if (ancestor->id == id) return false;
    }
    const double time = frameTimeMs(currentFrame());
    // Move the current world pose into the new parent's space without touching the child's keys.
    auto offset = layer->parentOffset;
    if (!layer->parentId.isEmpty()) offset = offset.followedBy(parentPose(layer->parentId, time));
    if (!parentId.isEmpty()) offset = offset.followedBy(parentPose(parentId, time).inverted());
    if (!offset.valid()) return false;
    remember();
    auto *updated = findLayer(id);
    updated->parentOffset = offset;
    updated->parentId = parentId;
    notifyLayerUpdate(id);
    return true;
}

void EditorController::detachChildrenOf(const QSet<QString> &ids) {
    const double time = frameTimeMs(currentFrame());
    QHash<QString, LayerPlacement> offsets;
    for (const auto &layer : std::as_const(m_project.layers))
        if (ids.contains(layer.parentId) && !ids.contains(layer.id))
            offsets.insert(layer.id, layer.parentOffset.followedBy(parentPose(layer.parentId, time)));
    for (auto it = offsets.cbegin(); it != offsets.cend(); ++it) {
        auto *child = findLayer(it.key());
        if (it.value().valid()) child->parentOffset = it.value();
        child->parentId.clear();
    }
    m_parentPoseTime = -1;
    m_parentPoses.clear();
}

bool EditorController::hiddenInTimeline(const Layer &layer) const {
    const int parent = m_layerIndices.value(layer.groupId, -1);
    return parent >= 0 && m_project.layers.at(parent).collapsed;
}

void EditorController::selectOnly(const QString &id) {
    m_selectedId = id;
    m_selectionAnchor = id;
    m_selectedIds = id.isEmpty() ? QStringList{} : QStringList{id};
}

void EditorController::pruneSelection() {
    m_selectedIds.removeIf([&](const QString &id) { return !m_layerIndices.contains(id); });
    if (!m_selectedIds.contains(m_selectedId)) m_selectedId = m_selectedIds.value(0);
    if (!m_layerIndices.contains(m_selectionAnchor)) m_selectionAnchor = m_selectedId;
}

void EditorController::selectLayer(const QString &id) {
    if (!id.isEmpty() && !m_layerIndices.contains(id)) return;
    if (id == m_selectedId && m_selectedIds.size() <= 1 && m_selectionAnchor == id) return;
    selectOnly(id);
    emit selectionChanged();
}

void EditorController::selectAllLayers() {
    m_selectedIds.clear();
    for (const auto &layer : std::as_const(m_project.layers))
        if (!hiddenInTimeline(layer)) m_selectedIds.append(layer.id);
    if (!m_selectedIds.contains(m_selectedId)) m_selectedId = m_selectedIds.value(0);
    m_selectionAnchor = m_selectedId;
    emit selectionChanged();
}

void EditorController::selectLayerRow(const QString &id, bool toggle, bool range) {
    const int index = m_layerIndices.value(id, -1);
    if (index < 0 || hiddenInTimeline(m_project.layers.at(index))) return;
    const int anchor = m_layerIndices.value(m_selectionAnchor, -1);
    if (range && anchor >= 0 && !hiddenInTimeline(m_project.layers.at(anchor))) {
        if (!toggle) m_selectedIds.clear();
        QSet<QString> included(m_selectedIds.begin(), m_selectedIds.end());
        for (int i = qMin(anchor, index); i <= qMax(anchor, index); ++i) {
            const auto &layer = m_project.layers.at(i);
            if (!hiddenInTimeline(layer) && !included.contains(layer.id)) m_selectedIds << layer.id;
        }
        m_selectedId = id;
    } else if (toggle) {
        if (m_selectedIds.removeOne(id)) m_selectedId = m_selectedIds.value(m_selectedIds.size() - 1);
        else { m_selectedIds << id; m_selectedId = id; }
        m_selectionAnchor = m_selectedId;
    } else {
        selectLayer(id);
        return;
    }
    emit selectionChanged();
}

bool EditorController::renameLayer(const QString &id, const QString &name) {
    Layer *layer = findLayer(id);
    const QString clean = name.trimmed();
    if (!layer || isEffectivelyLocked(*layer) || clean.isEmpty() || layer->name == clean) return false;
    remember();
    findLayer(id)->name = clean;
    notifyLayerUpdate(id);
    return true;
}

bool EditorController::createGroupForSelected() { return groupLayers(m_selectedIds); }
bool EditorController::createGroupForLayer(const QString &id) { return groupLayers({id}); }

bool EditorController::groupLayers(const QStringList &ids) {
    if (ids.isEmpty()) return false;
    const QSet<QString> members(ids.begin(), ids.end());
    QRectF bounds;
    const double time = previewTimeMs();
    int first = int(m_project.layers.size());
    for (const QString &id : members) {
        const int i = m_layerIndices.value(id, -1);
        if (i < 0) return false;
        const Layer &layer = m_project.layers.at(i);
        if (isEffectivelyLocked(layer) || !layer.groupId.isEmpty() || layer.type == "group") return false;
        first = qMin(first, i);
        if (layer.type == "audio" || layer.type == "camera" || layer.type == "null") continue;
        const auto placement = placementFor(layer, time);
        bounds |= layerBounds(placement.map(PositionTrack::evaluate(layer, time)),
                              PositionTrack::value(layer, "scale", time) * placement.scale,
                              {layer.anchorX, layer.anchorY}, PositionTrack::value(layer, "rotation", time).x() + placement.angle);
    }
    Layer group;
    group.id = newId(); group.type = "group"; group.endMs = durationMs();
    group.name = QStringLiteral("组 %1").arg(m_project.layers.size() + 1);
    const auto pivot = bounds.isEmpty() ? QPointF(projectWidth() / 2., projectHeight() / 2.) : bounds.center();
    group.x = pivot.x(); group.y = pivot.y();
    // Grouping itself preserves the compositing order, including interleaved unrelated artwork.
    remember();
    for (Layer &layer : m_project.layers) if (members.contains(layer.id)) layer.groupId = group.id;
    m_project.layers.insert(first, group);
    Project::splitTracksByGroup(m_project.layers);
    reindexLayers(); selectOnly(group.id); emit projectChanged();
    return true;
}

bool EditorController::setGroupCollapsed(const QString &id, bool collapsed) {
    auto *group = findLayer(id);
    if (!group || group->type != "group" || group->collapsed == collapsed) return false;
    remember();
    findLayer(id)->collapsed = collapsed;
    if (collapsed) {
        const auto removed = m_selectedIds.removeIf([&](const QString &s) {
            const auto *layer = findLayer(s);
            return layer && layer->groupId == id;
        });
        if (removed) {
            if (!m_selectedIds.contains(id)) m_selectedIds << id;
            m_selectedId = id; m_selectionAnchor = id;
        }
    }
    emit projectChanged();
    return true;
}

bool EditorController::setLayerGroup(const QString &id, const QString &groupId) {
    const int index = m_layerIndices.value(id, -1);
    return index >= 0 && setClipGroups({index}, groupId);
}

bool EditorController::setClipGroups(const QVector<int> &indices, const QString &groupId) {
    const double time = previewTimeMs();
    LayerPlacement destination;
    bool collapsed = false;
    if (!groupId.isEmpty()) {
        const auto *group = std::as_const(*this).findLayer(groupId);
        if (!group || group->type != "group" || group->locked) return false;
        destination = PositionTrack::groupPlacementAt(*group, time).inverted();
        collapsed = group->collapsed;
    }
    QVector<LayerPlacement> placements;
    placements.reserve(indices.size());
    for (int index : indices) {
        const auto &clip = m_project.layers.at(index);
        if (isEffectivelyLocked(clip) || clip.type == "group" || clip.groupId == groupId) return false;
        const auto placement = groupedPlacement(clip, time).followedBy(destination);
        if (!placement.valid()) return false;
        placements.append(placement);
    }
    if (placements.isEmpty()) return false;
    remember();
    bool selectionHidden = false;
    for (int i = 0; i < indices.size(); ++i) {
        auto &clip = m_project.layers[indices.at(i)];
        clip.placement = placements.at(i);
        clip.groupId = groupId;
        if (collapsed && m_selectedIds.contains(clip.id)) selectionHidden = true;
    }
    if (selectionHidden) selectOnly(groupId);
    Project::normalizeGroupHeaders(m_project.layers);
    Project::splitTracksByGroup(m_project.layers);
    reindexLayers(); emit projectChanged();
    return true;
}

bool EditorController::ungroup(const QString &groupId) {
    const auto *group = findLayer(groupId);
    if (!group || group->type != "group" || group->locked) return false;
    const int at = m_layerIndices.value(groupId);
    remember();
    for (auto &layer : m_project.layers) {
        if (layer.groupId != groupId) continue;
        layer.placement = groupedPlacement(layer, previewTimeMs()); layer.groupId.clear();
    }
    m_project.layers.removeAt(at);
    reindexLayers(); pruneSelection(); emit projectChanged();
    return true;
}

bool EditorController::setGroupTransform(const QString &id, double x, double y, double scale, double angle) {
    auto *group = findLayer(id);
    if (!group || group->type != "group" || group->locked || scale < 0.001 || scale > 1000
        || !std::isfinite(angle) || !std::isfinite(scale)) return false;
    if (!std::isfinite(x) || !std::isfinite(y)) return false;
    const std::array<std::pair<QString, QPointF>, 3> values{{
        {"position", {x, y}}, {"uniformScale", {scale, 0}}, {"rotation", {angle, 0}}
    }};
    const double time = frameTimeMs(m_currentFrame);
    bool changed = false;
    for (const auto &[property, value] : values) {
        if (!PositionTrack::validValue(property, value)) return false;
        changed |= PositionTrack::value(*group, property, time) != value;
    }
    if (!changed) return false;
    remember();
    group = findLayer(id);
    for (const auto &[property, value] : values) {
        if (PositionTrack::value(*group, property, time) == value) continue;
        const auto &keys = keysFor(*group, property);
        if (keys.isEmpty()) PositionTrack::setBase(*group, property, value);
        else {
            const int key = keyIndexAtFrame(*group, keys, m_currentFrame);
            const double keyTime = key < 0 ? time : keys.at(key).timeMs;
            PositionTrack::setKey(editKeys(*group, property), keyTime, value);
        }
    }
    notifyLayerUpdate(id);
    return true;
}

QVariantMap EditorController::layerDeltaFromCanvas(const QString &id, double x, double y, double scale) const {
    const int index = m_layerIndices.value(id, -1);
    if (index < 0 || scale <= 0) return {};
    const auto &camera = evaluatedCamera(previewTimeMs());
    const double angle = (camera ? camera->roll : 0.) - placementFor(m_project.layers.at(index), previewTimeMs()).angle;
    const auto delta = Projection::rotate(QPointF(x, y) / scale, angle);
    return {{"x", delta.x()}, {"y", delta.y()}};
}

QVariantMap EditorController::groupGizmo(const QString &id) const {
    const int index = m_layerIndices.value(id, -1);
    if (index < 0) return {};
    const Layer &group = m_project.layers.at(index);
    if (group.type != "group" || !group.visible) return {};
    const double time = previewTimeMs();
    QRectF bounds;
    double meanDepth = 0;
    int visibleCount = 0;
    for (const auto &layer : m_project.layers) {
        if (layer.groupId != id) continue;
        const auto p = projectedLayerAtTime(layer.id, time);
        if (!p.value("visible").toBool()) continue;
        const double depth = PositionTrack::value(layer, "depth", time).x();
        meanDepth += (depth - meanDepth) / ++visibleCount;
        const double scale = p.value("scale").toDouble();
        bounds |= layerBounds({p.value("x").toDouble(), p.value("y").toDouble()},
                              QPointF(p.value("width").toDouble(), p.value("height").toDouble()) * scale,
                              {layer.anchorX, layer.anchorY}, p.value("rotation").toDouble());
    }
    if (bounds.isEmpty()) return {};
    const auto world = PositionTrack::evaluate(group, time);
    const auto &camera = evaluatedCamera(time);
    const auto pivot = camera ? Projection::project(projectWidth(), projectHeight(), *camera, world, meanDepth)
                              : ProjectionResult{world, 1, true};
    if (!pivot.visible) return {};
    return {{"left", bounds.left()}, {"top", bounds.top()}, {"width", bounds.width()}, {"height", bounds.height()},
            {"pivotX", pivot.center.x()}, {"pivotY", pivot.center.y()}, {"projectionScale", pivot.scale},
            {"worldX", world.x()}, {"worldY", world.y()},
            {"groupScale", PositionTrack::value(group, "uniformScale", time).x()},
            {"groupAngle", PositionTrack::value(group, "rotation", time).x()}};
}

bool EditorController::duplicateSelectedLayers() {
    if (m_selectedIds.isEmpty()) return false;
    const QSet<QString> selected(m_selectedIds.begin(), m_selectedIds.end());
    QHash<QString, QString> copies;
    for (const auto &layer : std::as_const(m_project.layers))
        if (selected.contains(layer.id) || selected.contains(layer.groupId)) copies.insert(layer.id, newId());
    if (copies.isEmpty()) return false;
    QVector<Layer> duplicates;
    QHash<QString, QString> copiedTracks;
    int insert = 0;
    for (int i = 0; i < m_project.layers.size(); ++i) {
        const auto &original = m_project.layers.at(i);
        if (!copies.contains(original.id)) continue;
        Layer copy = original;
        copy.id = copies.value(original.id);
        if (original.type != QLatin1String("group")) {
            const auto &trackId = original.timelineTrackId();
            auto newTrack = copiedTracks.find(trackId);
            if (newTrack == copiedTracks.end()) newTrack = copiedTracks.insert(trackId, copy.id);
            copy.trackId = newTrack.value() == copy.id ? QString{} : newTrack.value();
        }
        if (copies.contains(original.groupId)) copy.groupId = copies.value(original.groupId);
        else copy.name += QStringLiteral(" 副本");
        if (copies.contains(original.parentId)) copy.parentId = copies.value(original.parentId);
        if (copies.contains(original.matteId)) copy.matteId = copies.value(original.matteId);
        if (copies.contains(original.pathGuideId)) copy.pathGuideId = copies.value(original.pathGuideId);
        duplicates.append(std::move(copy)); insert = m_trackRanges.value(original.timelineTrackId()).end;
    }
    remember();
    m_project.layers = m_project.layers.mid(0, insert) + duplicates + m_project.layers.mid(insert);
    for (auto &id : m_selectedIds) id = copies.value(id);
    m_selectedId = copies.value(m_selectedId); m_selectionAnchor = m_selectedId;
    reindexLayers(); emit projectChanged();
    return true;
}

bool EditorController::reorderSelectedLayers(const QString &targetId, bool after) {
    if (m_selectedIds.isEmpty() || !m_layerIndices.contains(targetId)) return false;
    const QSet<QString> selected(m_selectedIds.begin(), m_selectedIds.end());
    QSet<QString> selectedTracks;
    for (const auto &id : selected)
        selectedTracks.insert(m_project.layers.at(m_layerIndices.value(id)).timelineTrackId());
    const auto &target = m_project.layers.at(m_layerIndices.value(targetId));
    const auto targetTrack = m_trackRanges.value(target.timelineTrackId());
    if (selectedTracks.contains(target.timelineTrackId())) return false;
    const auto &targetBoundary = m_project.layers.at(after ? targetTrack.end - 1 : targetTrack.first).id;
    QVector<Layer> moving, remaining;
    int insert = -1;
    QString dropAfterGroup;
    for (const auto &layer : std::as_const(m_project.layers)) {
        const bool move = selectedTracks.contains(layer.timelineTrackId()) || selected.contains(layer.groupId);
        if (move) {
            if (layer.id == targetId || (selectedTracks.contains(layer.timelineTrackId()) && isEffectivelyLocked(layer))) return false;
            moving.append(layer);
        } else {
            if (layer.id == targetBoundary) {
                insert = int(remaining.size()) + (after ? 1 : 0);
                if (after && layer.type == "group" && layer.collapsed) dropAfterGroup = layer.id;
            } else if (!dropAfterGroup.isEmpty()) {
                if (layer.groupId == dropAfterGroup) insert = int(remaining.size()) + 1;
                else dropAfterGroup.clear();
            }
            remaining.append(layer);
        }
    }
    if (insert < 0 || moving.isEmpty()) return false;
    auto order = remaining.mid(0, insert) + moving + remaining.mid(insert);
    Project::normalizeGroupHeaders(order);
    if (std::equal(order.begin(), order.end(), m_project.layers.cbegin(),
                   [](const Layer &a, const Layer &b) { return a.id == b.id; })) return false;
    remember(); m_project.layers = std::move(order);
    reindexLayers(); emit projectChanged();
    return true;
}

void EditorController::removeSelected() {
    if (m_selectedIds.isEmpty()) return;
    const QSet<QString> selected(m_selectedIds.begin(), m_selectedIds.end());
    for (const auto &layer : std::as_const(m_project.layers))
        if (selected.contains(layer.id) && isEffectivelyLocked(layer)) return;
    remember();
    detachChildrenOf(selected);
    clearMatteReferencesTo(selected);
    clearPathReferencesTo(selected);
    for (auto &layer : m_project.layers) {
        if (!selected.contains(layer.groupId)) continue;
        layer.placement = groupedPlacement(layer, previewTimeMs()); layer.groupId.clear();
    }
    m_project.layers.removeIf([&](const Layer &layer) { return selected.contains(layer.id); });
    if (selected.contains(m_project.defaultCameraId)) m_project.defaultCameraId.clear();
    reindexLayers(); selectOnly({}); emit projectChanged();
}
