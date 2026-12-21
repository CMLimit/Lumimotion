#include "editorcontroller.h"
#include "positiontrack.h"

#include <QSet>
#include <QUuid>
#include <algorithm>
#include <cmath>

namespace {
QString newId() { return QUuid::createUuid().toString(QUuid::WithoutBraces); }

}

LayerPlacement EditorController::groupedPlacement(const Layer &layer, double timeMs) const {
    const int parent = m_layerIndices.value(layer.groupId, -1);
    return parent < 0 ? layer.placement
        : layer.placement.followedBy(PositionTrack::groupPlacementAt(m_project.layers.at(parent), timeMs));
}

LayerPlacement EditorController::placementFor(const Layer &layer, double timeMs) const {
    const auto group = groupedPlacement(layer, timeMs);
    if (layer.parentId.isEmpty() && layer.parentOffset == LayerPlacement{}) return group;
    auto parent = parentPose(layer.parentId, timeMs);
    if (!layer.inheritParentDepth) parent.depth = 0;
    const auto inherited = layer.parentOffset.followedBy(parent);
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
        const auto size = PositionTrack::artworkSizeAt(layer, timeMs);
        const double scale = layer.type == "null" ? PositionTrack::value(layer, "uniformScale", timeMs).x()
            : layer.type == "camera" ? 1 : qBound(0.001, std::sqrt(size.x()) * std::sqrt(size.y()), 1000000.);
        const LayerPlacement local{PositionTrack::evaluate(layer, timeMs), scale,
                                   PositionTrack::value(layer, "rotation", timeMs).x(),
                                   PositionTrack::value(layer, "depth", timeMs).x()};
        // Group motion is applied once, after evaluating the independent rig.
        if (!layer.inheritParentDepth) world.depth = 0;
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
    if (!layer->parentId.isEmpty()) {
        auto previous = parentPose(layer->parentId, time);
        if (!layer->inheritParentDepth) previous.depth = 0;
        offset = offset.followedBy(previous);
    }
    if (!parentId.isEmpty()) offset = offset.followedBy(parentPose(parentId, time).inverted());
    if (!offset.valid()) return false;
    remember();
    auto *updated = findLayer(id);
    updated->parentOffset = offset;
    updated->parentId = parentId;
    updated->inheritParentDepth = true;
    notifyLayerUpdate(id);
    return true;
}

void EditorController::detachChildrenOf(const QSet<QString> &ids) {
    const double time = frameTimeMs(currentFrame());
    QHash<QString, LayerPlacement> offsets;
    for (const auto &layer : std::as_const(m_project.layers)) {
        if (!ids.contains(layer.parentId) || ids.contains(layer.id)) continue;
        auto parent = parentPose(layer.parentId, time);
        if (!layer.inheritParentDepth) parent.depth = 0;
        offsets.insert(layer.id, layer.parentOffset.followedBy(parent));
    }
    for (auto it = offsets.cbegin(); it != offsets.cend(); ++it) {
        auto *child = findLayer(it.key());
        if (it.value().valid()) child->parentOffset = it.value();
        child->parentId.clear();
        child->inheritParentDepth = true;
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
    const int firstRow = anchor < 0 ? -1 : m_timelineRows.value(m_project.layers.at(anchor).timelineTrackId(), -1);
    const int lastRow = m_timelineRows.value(m_project.layers.at(index).timelineTrackId(), -1);
    if (range && firstRow >= 0 && lastRow >= 0) {
        if (!toggle) m_selectedIds.clear();
        QSet<QString> included(m_selectedIds.begin(), m_selectedIds.end());
        for (int i = 0; i < m_project.layers.size(); ++i) {
            const auto &layer = m_project.layers.at(i);
            const int row = m_timelineRows.value(layer.timelineTrackId(), -1);
            if (row < qMin(firstRow, lastRow) || row > qMax(firstRow, lastRow)) continue;
            if (firstRow == lastRow && (i < qMin(anchor, index) || i > qMax(anchor, index))) continue;
            if (!included.contains(layer.id)) m_selectedIds << layer.id;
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
    int front = -1;
    for (const QString &id : members) {
        const int i = m_layerIndices.value(id, -1);
        if (i < 0) return false;
        const Layer &layer = m_project.layers.at(i);
        if (isEffectivelyLocked(layer) || !layer.groupId.isEmpty() || layer.type == "group") return false;
        front = qMax(front, i);
    }
    Layer group;
    group.id = newId(); group.type = "group"; group.endMs = durationMs();
    group.name = QStringLiteral("组 %1").arg(m_project.layers.size() + 1);
    // Keep the selected clips in paint order and place the group at the frontmost selected clip.
    remember();
    QVector<Layer> remaining;
    QVector<Layer> grouped{group};
    int insertAt = 0;
    for (int i = 0; i < m_project.layers.size(); ++i) {
        Layer layer = m_project.layers.at(i);
        if (members.contains(layer.id)) {
            layer.groupId = group.id;
            grouped.append(std::move(layer));
        } else {
            remaining.append(std::move(layer));
        }
        if (i == front) insertAt = int(remaining.size());
    }
    // A partially selected track may also have clips above the insertion point.
    if (insertAt > 0 && insertAt < remaining.size()) {
        const QString track = remaining.at(insertAt - 1).timelineTrackId();
        while (insertAt < remaining.size() && remaining.at(insertAt).timelineTrackId() == track) ++insertAt;
    }
    m_project.layers = remaining.mid(0, insertAt) + grouped + remaining.mid(insertAt);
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
        if (rejectAnimatedGroupChange(clip.groupId)) return false;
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
    if (rejectAnimatedGroupChange(groupId)) return false;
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

QVariantMap EditorController::layerDeltaFromCanvas(const QString &id, double x, double y, double scale) const {
    const int index = m_layerIndices.value(id, -1);
    if (index < 0 || scale <= 0) return {};
    const auto &camera = evaluatedCamera(previewTimeMs());
    const double angle = (camera ? camera->roll : 0.) - placementFor(m_project.layers.at(index), previewTimeMs()).angle;
    const auto delta = Projection::rotate(QPointF(x, y) / scale, angle);
    return {{"x", delta.x()}, {"y", delta.y()}};
}

bool EditorController::duplicateSelectedLayers() {
    if (m_selectedIds.isEmpty()) return false;
    const QSet<QString> selected(m_selectedIds.begin(), m_selectedIds.end());
    QHash<QString, QString> copies;
    for (const auto &layer : std::as_const(m_project.layers))
        if (selected.contains(layer.id) || selected.contains(layer.groupId)) copies.insert(layer.id, newId());
    if (copies.isEmpty()) return false;
    qsizetype extra = 0;
    for (const auto &layer : std::as_const(m_project.layers))
        if (copies.contains(layer.id)) extra += Project::keyframeCount(layer);
    if (!canAddKeyframes(extra)) return false;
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
    for (const auto &layer : std::as_const(m_project.layers)) {
        if (selected.contains(layer.groupId) && !selected.contains(layer.id)
            && rejectAnimatedGroupChange(layer.groupId)) return;
    }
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

bool EditorController::rejectAnimatedGroupChange(const QString &groupId) {
    const auto *group = std::as_const(*this).findLayer(groupId);
    if (!group || group->type != "group" || Project::keyframeCount(*group) == 0) return false;
    emit editRejected(QStringLiteral("此旧工程的图层组包含动画。为保留各帧的运动，目前不能解散该组或移动成员到组外。"));
    return true;
}
