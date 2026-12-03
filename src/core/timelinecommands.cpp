#include "editorcontroller.h"
#include "mediasource.h"
#include "positiontrack.h"

#include <QSet>
#include <QUuid>
#include <algorithm>

QVariantMap EditorController::timelineRow(const QVariantList &layers, TrackRange range) const {
    QVariantMap row = layers.at(range.first).toMap();
    QVariantList clips;
    if (row.value("type").toString() != QLatin1String("group")) {
        clips.reserve(range.end - range.first);
        bool anyVisible = false, anyEffectivelyVisible = false;
        bool allLocked = true, allOwnLocked = true, anyLocked = false;
        for (int i = range.first; i < range.end; ++i) {
            clips.append(layers.at(i));
            const auto &layer = m_project.layers.at(i);
            const bool locked = isEffectivelyLocked(layer);
            anyVisible |= layer.visible;
            anyEffectivelyVisible |= isEffectivelyVisible(layer);
            allLocked &= locked;
            allOwnLocked &= layer.locked;
            anyLocked |= locked;
        }
        row.insert("visible", anyVisible);
        row.insert("effectiveVisible", anyEffectivelyVisible);
        row.insert("locked", allLocked);
        row.insert("ownLocked", allOwnLocked);
        row.insert("dropLocked", anyLocked);
    }
    row.insert("clips", clips);
    return row;
}

void EditorController::refreshTimelineRows(const QVariantList &layers) {
    QVariantList rows;
    rows.reserve(m_trackRanges.size());
    m_timelineRows.clear();
    for (int i = 0; i < layers.size();) {
        const auto &layer = m_project.layers.at(i);
        const auto &trackId = layer.timelineTrackId();
        const auto range = m_trackRanges.value(trackId);
        Q_ASSERT(range.first == i && range.end > i);
        if (!hiddenInTimeline(layer)) {
            m_timelineRows.insert(trackId, int(rows.size()));
            rows.append(timelineRow(layers, range));
        }
        i = range.end;
    }
    m_timelineView.update(std::move(rows), "trackId");
}

void EditorController::updateTimelineRow(const QVariantList &layers, const Layer &layer) {
    const auto &trackId = layer.timelineTrackId();
    const int row = m_timelineRows.value(trackId, -1);
    if (row >= 0) m_timelineView.updateRow(row, timelineRow(layers, m_trackRanges.value(trackId)));
}

void EditorController::selectTrackRow(const QString &trackId, bool toggle, bool range) {
    const auto track = m_trackRanges.value(trackId);
    if (track.first < 0 || hiddenInTimeline(m_project.layers.at(track.first))) return;
    QString primary = m_project.layers.at(track.first).id;
    const double time = frameTimeMs(m_currentFrame);
    for (int i = track.first; i < track.end; ++i) {
        const auto &clip = m_project.layers.at(i);
        if (clip.startMs <= time && time < clip.endMs) { primary = clip.id; break; }
    }
    const int anchorIndex = m_layerIndices.value(m_selectionAnchor, -1);
    if (range && anchorIndex >= 0 && !hiddenInTimeline(m_project.layers.at(anchorIndex))) {
        const auto anchor = m_trackRanges.value(m_project.layers.at(anchorIndex).timelineTrackId());
        if (!toggle) m_selectedIds.clear();
        QSet<QString> included(m_selectedIds.begin(), m_selectedIds.end());
        for (int i = qMin(anchor.first, track.first); i < qMax(anchor.end, track.end); ++i) {
            const auto &clip = m_project.layers.at(i);
            if (!hiddenInTimeline(clip) && !included.contains(clip.id)) m_selectedIds.append(clip.id);
        }
        m_selectedId = primary;
    } else {
        QStringList members;
        for (int i = track.first; i < track.end; ++i) members.append(m_project.layers.at(i).id);
        const QSet<QString> ids(members.begin(), members.end());
        const QSet<QString> selected(m_selectedIds.begin(), m_selectedIds.end());
        if (!toggle) m_selectedIds = std::move(members);
        else if (selected.contains(ids)) {
            m_selectedIds.removeIf([&](const QString &id) { return ids.contains(id); });
            primary = m_selectedIds.isEmpty() ? QString{} : m_selectedIds.constLast();
        } else {
            for (const auto &id : members)
                if (!selected.contains(id)) m_selectedIds.append(id);
        }
        m_selectedId = primary;
        m_selectionAnchor = primary;
    }
    emit selectionChanged();
}

void EditorController::toggleTrackLock(const QString &trackId) {
    const auto range = m_trackRanges.value(trackId);
    if (range.first < 0) return;
    const auto first = m_project.layers.cbegin() + range.first;
    const auto last = m_project.layers.cbegin() + range.end;
    const bool lock = std::any_of(first, last, [](const Layer &layer) { return !layer.locked; });
    remember();
    for (int i = range.first; i < range.end; ++i) m_project.layers[i].locked = lock;
    emit projectChanged();
}

void EditorController::toggleTrackVisibility(const QString &trackId) {
    const auto range = m_trackRanges.value(trackId);
    if (range.first < 0) return;
    const auto first = m_project.layers.cbegin() + range.first;
    const auto last = m_project.layers.cbegin() + range.end;
    const bool show = std::none_of(first, last, [](const Layer &layer) { return layer.visible; });
    remember();
    for (int i = range.first; i < range.end; ++i) m_project.layers[i].visible = show;
    reindexLayers();
    emit projectChanged();
}

QVariantMap EditorController::clipTrimBounds(const QString &clipId) const {
    const int index = m_layerIndices.value(clipId, -1);
    if (index < 0) return {};
    const auto &clip = m_project.layers.at(index);
    if (clip.type == QLatin1String("group")) return {};
    const auto range = m_trackRanges.value(clip.timelineTrackId());
    int earlier = clip.isMedia() ? qMax(0, clip.mediaOriginMs) : 0;
    int later = clip.isMedia() ? qMin(durationMs(), clip.mediaOriginMs + clip.mediaDurationMs) : durationMs();
    for (int i = range.first; i < range.end; ++i) {
        if (i == index) continue;
        const auto &neighbor = m_project.layers.at(i);
        if (neighbor.endMs <= clip.startMs) earlier = qMax(earlier, neighbor.endMs);
        if (neighbor.startMs >= clip.endMs) later = qMin(later, neighbor.startMs);
    }
    return {{"minimumStartMs", earlier}, {"maximumEndMs", later}};
}

bool EditorController::isCompatibleTrack(const Layer &clip, TrackRange target) const {
    if (target.first < 0 || clip.type == QLatin1String("group")) return false;
    const auto &first = m_project.layers.at(target.first);
    if (first.type == QLatin1String("group") || hiddenInTimeline(first)
        || (first.type == QLatin1String("camera")) != (clip.type == QLatin1String("camera"))) return false;
    return std::none_of(m_project.layers.cbegin() + target.first, m_project.layers.cbegin() + target.end,
                        [&](const Layer &layer) { return isEffectivelyLocked(layer); });
}

bool EditorController::canUseTrackTime(TrackRange target, const QString &ignore, int startMs, int endMs) const {
    if (startMs < 0 || endMs > durationMs() || startMs >= endMs
        || firstFrameAtOrAfter(startMs) >= firstFrameAtOrAfter(endMs)) return false;
    for (int i = target.first; i < target.end; ++i) {
        const auto &clip = m_project.layers.at(i);
        if (clip.id != ignore && startMs < clip.endMs && clip.startMs < endMs) return false;
    }
    return true;
}

bool EditorController::canPlaceClipOnTrack(const QString &clipId, const QString &trackId, int startMs) const {
    const int index = m_layerIndices.value(clipId, -1);
    if (index < 0 || startMs < 0 || startMs >= durationMs()) return false;
    const auto &clip = m_project.layers.at(index);
    const auto target = m_trackRanges.value(trackId);
    return !isEffectivelyLocked(clip) && isCompatibleTrack(clip, target)
        && canUseTrackTime(target, clipId, startMs, startMs + clip.endMs - clip.startMs);
}

int EditorController::timelineDropStart(const QString &clipId, const QString &trackId, int desiredMs, int approach) const {
    const int index = m_layerIndices.value(clipId, -1);
    if (index < 0) return -1;
    const auto &clip = m_project.layers.at(index);
    const auto target = m_trackRanges.value(trackId);
    if (isEffectivelyLocked(clip) || !isCompatibleTrack(clip, target)) return -1;
    const int length = clip.endMs - clip.startMs;
    const int start = qBound(0, desiredMs, durationMs() - length);
    const int end = start + length;
    const bool fromRight = approach <= 0;
    const Layer *obstacle = nullptr;
    for (int i = target.first; i < target.end; ++i) {
        const auto &neighbor = m_project.layers.at(i);
        if (neighbor.id == clipId || start >= neighbor.endMs || neighbor.startMs >= end) continue;
        if (!obstacle || (fromRight ? neighbor.endMs > obstacle->endMs
                                    : neighbor.startMs < obstacle->startMs)) obstacle = &neighbor;
    }
    int result = start;
    if (obstacle) {
        const int overlap = qMin(end, obstacle->endMs) - qMax(start, obstacle->startMs);
        const bool placeAfter = fromRight == (2 * overlap <= length);
        result = placeAfter ? obstacle->endMs : obstacle->startMs - length;
    }
    return canUseTrackTime(target, clipId, result, result + length) ? result : -1;
}

bool EditorController::moveClipToTrack(const QString &clipId, const QString &trackId, int startMs) {
    if (!canPlaceClipOnTrack(clipId, trackId, startMs)) return false;
    const int index = m_layerIndices.value(clipId);
    const auto &source = m_project.layers.at(index);
    if (source.timelineTrackId() == trackId) return moveLayerInTime(clipId, startMs);

    auto clip = source;
    const auto target = m_trackRanges.value(trackId);
    const auto &destination = m_project.layers.at(target.first);
    if (clip.groupId != destination.groupId) {
        auto placement = groupedPlacement(source, previewTimeMs());
        if (!destination.groupId.isEmpty())
            placement = placement.followedBy(PositionTrack::groupPlacementAt(
                m_project.layers.at(m_layerIndices.value(destination.groupId)), previewTimeMs()).inverted());
        if (!placement.valid()) return false;
        clip.placement = placement;
        clip.groupId = destination.groupId;
    }
    clip.trackId = trackId;
    shiftClipInTime(clip, startMs);
    remember();
    m_project.layers.removeAt(index);
    m_project.layers.insert(target.end - (index < target.end ? 1 : 0), std::move(clip));
    reindexLayers();
    selectOnly(clipId);
    emit projectChanged();
    return true;
}

bool EditorController::separateClipTrack(const QString &clipId) {
    const int index = m_layerIndices.value(clipId, -1);
    if (index < 0) return false;
    const auto &clip = m_project.layers.at(index);
    const auto track = m_trackRanges.value(clip.timelineTrackId());
    if (track.end - track.first < 2 || isEffectivelyLocked(clip)) return false;
    remember();
    m_project.layers[index].trackId = QUuid::createUuid().toString(QUuid::WithoutBraces);
    m_project.layers.move(index, track.end - 1);
    reindexLayers();
    selectOnly(clipId);
    emit projectChanged();
    return true;
}

bool EditorController::detachVideoAudio(const QString &id) {
    const int index = m_layerIndices.value(id, -1);
    if (index < 0) return false;
    const auto &video = m_project.layers.at(index);
    if (video.type != "video" || !video.mediaHasAudio || isEffectivelyLocked(video)) return false;
    if (MediaSource::identify(video.sourcePath).path.isEmpty()) {
        m_error = QStringLiteral("请先重新关联原视频素材。");
        emit projectChanged();
        return false;
    }
    const int insertAt = m_trackRanges.value(video.timelineTrackId()).end;
    Layer audio;
    audio.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    audio.type = QStringLiteral("audio");
    audio.name = video.name + QStringLiteral(" · 音频");
    audio.groupId = video.groupId;
    audio.visible = video.visible;
    audio.sourcePath = video.sourcePath;
    audio.startMs = video.startMs;
    audio.endMs = video.endMs;
    audio.mediaOriginMs = video.mediaOriginMs;
    audio.mediaDurationMs = video.mediaDurationMs;
    audio.mediaHasAudio = true;
    audio.audioMuted = video.audioMuted;
    audio.volume = video.volume;
    audio.audioFades = video.audioFades;
    const auto &volumeKeys = keysFor(video, QStringLiteral("volume"));
    if (!volumeKeys.isEmpty()) audio.animation.insert(QStringLiteral("volume"), volumeKeys);

    remember();
    bool addedAsset = false;
    audio.assetId = video.assetId.isEmpty() ? m_project.registerAsset(video, &addedAsset) : video.assetId;
    auto &silent = m_project.layers[index];
    silent.assetId = audio.assetId;
    silent.mediaHasAudio = false;
    silent.audioMuted = true;
    silent.volume = 100;
    silent.audioFades = {};
    silent.animation.remove(QStringLiteral("volume"));
    const auto audioId = audio.id;
    m_project.layers.insert(insertAt, std::move(audio));
    reindexLayers();
    selectOnly(audioId);
    m_error.clear();
    if (addedAsset) emit assetsChanged();
    emit projectChanged();
    return true;
}
