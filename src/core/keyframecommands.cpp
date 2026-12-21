#include "editorcontroller.h"
#include "easingcurve.h"
#include "positiontrack.h"

#include <QSet>
#include <algorithm>
#include <cmath>
#include <tuple>

namespace {
constexpr double TimeToleranceMs = 1e-9;

QVariantMap keyframeError(const QString &message) {
    return {{"keys", QVariantList{}}, {"message", message}};
}

EasingCurve::Segments editableBezier(const QString &easing) {
    using EasingCurve::Segment;
    if (easing == "linear") return {Segment{QPointF(.25, .25), QPointF(.75, .75), QPointF(1, 1)}};
    if (easing == "ease-in") return {Segment{QPointF(1. / 3, 0), QPointF(2. / 3, 1. / 3), QPointF(1, 1)}};
    if (easing == "ease-out") return {Segment{QPointF(1. / 3, 2. / 3), QPointF(2. / 3, 1), QPointF(1, 1)}};
    if (easing == "ease-in-out") {
        return {Segment{QPointF(1. / 6, 0), QPointF(1. / 3, 1. / 6), QPointF(.5, .5)},
                Segment{QPointF(2. / 3, 5. / 6), QPointF(5. / 6, 1), QPointF(1, 1)}};
    }
    return EasingCurve::decoded(easing);
}
}

QVariantList EditorController::easingBezierSegments(const QString &easing) const {
    QVariantList rows;
    for (const auto &segment : editableBezier(easing)) {
        QVariantList points;
        for (const auto &point : segment) {
            points.append(point.x());
            points.append(point.y());
        }
        rows.append(QVariant::fromValue(points));
    }
    return rows;
}

QString EditorController::encodeBezierEasing(const QVariantList &rows) const {
    if (rows.size() > EasingCurve::MaxSegments) return {};
    EasingCurve::Segments segments;
    for (const auto &row : rows) {
        const auto points = row.toList();
        if (points.size() != 6) return {};
        EasingCurve::Segment segment;
        for (size_t i = 0; i < segment.size(); ++i) {
            bool xOk = false, yOk = false;
            const double x = points.at(2 * i).toDouble(&xOk);
            const double y = points.at(2 * i + 1).toDouble(&yOk);
            if (!xOk || !yOk) return {};
            segment[i] = {x, y};
        }
        segments.append(segment);
    }
    return EasingCurve::encode(segments);
}

QString EditorController::editableBezierEasing(const QString &easing, double insertAt) const {
    auto segments = editableBezier(easing);
    if (segments.isEmpty() && PositionTrack::validEasing(easing)) {
        segments = EasingCurve::approximate([&](double time) { return PositionTrack::easedProgress(easing, time); });
    }
    if (insertAt >= 0 && !EasingCurve::insertNode(segments, insertAt)) return {};
    return EasingCurve::encode(segments);
}

int EditorController::copiedKeyframeCount() const {
    return int(m_copiedKeyframes.size());
}

int EditorController::adjacentKeyframe(int frame, bool forward) const {
    if (m_navigationRevision != m_projectRevision || m_navigationSelection != m_selectedIds) {
        m_navigationRevision = m_projectRevision;
        m_navigationSelection = m_selectedIds;
        m_navigationKeyframes.clear();
        const QSet<QString> selected(m_selectedIds.cbegin(), m_selectedIds.cend());
        for (const auto &layer : m_project.layers) {
            if (layer.type == "group" || (!selected.isEmpty() && !selected.contains(layer.id) && !selected.contains(layer.groupId)))
                continue;
            const qint64 first = firstFrameAtOrAfter(layer.startMs);
            const qint64 last = qMin(qint64(maxFrame()), firstFrameAtOrAfter(layer.endMs) - 1);
            if (first > last) continue;
            const auto add = [&](const QVector<PositionKeyframe> &keys) {
                auto key = std::lower_bound(keys.cbegin(), keys.cend(), double(layer.startMs),
                    [](const PositionKeyframe &entry, double time) { return entry.timeMs < time; });
                for (; key != keys.cend() && key->timeMs < layer.endMs; ++key)
                    m_navigationKeyframes.append(int(qBound(first, qRound64(key->timeMs * m_project.fps / 1000), last)));
            };
            add(layer.positionKeys);
            for (const auto &keys : layer.animation) add(keys);
        }
        auto &frames = m_navigationKeyframes;
        std::sort(frames.begin(), frames.end());
        frames.erase(std::unique(frames.begin(), frames.end()), frames.end());
    }
    const auto &frames = m_navigationKeyframes;
    if (forward) {
        const auto next = std::upper_bound(frames.cbegin(), frames.cend(), frame);
        return next == frames.cend() ? -1 : *next;
    }
    const auto current = std::lower_bound(frames.cbegin(), frames.cend(), frame);
    return current == frames.cbegin() ? -1 : *std::prev(current);
}

QVector<EditorController::KeyframeEntry> EditorController::selectedKeyframes(const QVariantList &selection) const {
    if (selection.size() > Project::MaxKeyframes) return {};
    QVector<KeyframeEntry> result;
    result.reserve(selection.size());
    for (const auto &item : selection) {
        const auto entry = item.toMap();
        const auto id = entry.value("layerId").toString();
        const auto property = entry.value("property").toString();
        bool validTime = false;
        const double time = entry.value("timeMs").toDouble(&validTime);
        const int index = m_layerIndices.value(id, -1);
        if (index < 0 || !validTime || !std::isfinite(time)) return {};
        const auto &layer = m_project.layers.at(index);
        if (!allowsTrack(layer, property) || time < layer.startMs || time >= layer.endMs) return {};
        const auto &track = keysFor(layer, property);
        const auto key = std::lower_bound(track.cbegin(), track.cend(), time,
            [](const PositionKeyframe &candidate, double value) { return candidate.timeMs < value; });
        if (key == track.cend() || key->timeMs != time) return {};
        result.append({id, property, *key});
    }
    const auto identity = [](const KeyframeEntry &entry) {
        return std::tie(entry.layerId, entry.property, entry.key.timeMs);
    };
    std::sort(result.begin(), result.end(), [&](const auto &a, const auto &b) { return identity(a) < identity(b); });
    result.erase(std::unique(result.begin(), result.end(),
        [&](const auto &a, const auto &b) { return identity(a) == identity(b); }), result.end());
    return result;
}

bool EditorController::copyKeyframes(const QVariantList &keys) {
    auto selected = selectedKeyframes(keys);
    if (selected.isEmpty()) return false;
    m_copiedKeyframes = std::move(selected);
    emit copiedKeyframesChanged();
    return true;
}

QVariantMap EditorController::moveKeyframes(const QVariantList &keys, int frameDelta) {
    if (!frameDelta) return {};
    const auto selected = selectedKeyframes(keys);
    if (selected.isEmpty()) return keyframeError(QStringLiteral("选中的关键帧已变化，请重新选择。"));
    return applyKeyframes(selected, 0, frameTimeMs(frameDelta), true);
}

QVariantMap EditorController::pasteKeyframes(int anchorFrame) {
    if (m_copiedKeyframes.isEmpty()) return keyframeError(QStringLiteral("请先复制一组关键帧。"));
    if (anchorFrame < 0 || anchorFrame > maxFrame()) return keyframeError(QStringLiteral("播放头超出工程范围。"));
    qsizetype count = m_copiedKeyframes.size();
    for (const auto &layer : m_project.layers) {
        count += layer.positionKeys.size();
        for (const auto &track : layer.animation) count += track.size();
        if (count > Project::MaxKeyframes) return keyframeError(QStringLiteral("粘贴后将超过工程可保存的关键帧数量。"));
    }
    const auto first = std::min_element(m_copiedKeyframes.cbegin(), m_copiedKeyframes.cend(),
        [](const auto &a, const auto &b) { return a.key.timeMs < b.key.timeMs; });
    return applyKeyframes(m_copiedKeyframes, first->key.timeMs, frameTimeMs(anchorFrame), false);
}

QVariantMap EditorController::applyKeyframes(const QVector<KeyframeEntry> &entries, double origin, double target, bool move) {
    using TrackId = QPair<int, QString>;
    QMap<TrackId, QVector<PositionKeyframe>> edits;
    QMap<TrackId, QSet<double>> movingTimes;
    QVariantList result;
    result.reserve(entries.size());
    for (const auto &entry : entries) {
        const int index = m_layerIndices.value(entry.layerId, -1);
        if (index < 0) return keyframeError(QStringLiteral("某个目标图层已删除。"));
        const auto &layer = m_project.layers.at(index);
        if (isEffectivelyLocked(layer)) return keyframeError(QStringLiteral("某个目标图层已锁定。"));
        if (!allowsTrack(layer, entry.property)) return keyframeError(QStringLiteral("目标图层不支持所复制的属性。"));
        auto key = entry.key;
        key.timeMs = target + (key.timeMs - origin);
        // Frame arithmetic can land just below an exact, exclusive clip end.
        const double wholeMillisecond = std::round(key.timeMs);
        if (std::abs(key.timeMs - wholeMillisecond) < TimeToleranceMs) key.timeMs = wholeMillisecond;
        if (key.timeMs < layer.startMs || key.timeMs >= layer.endMs)
            return keyframeError(QStringLiteral("有关键帧会超出片段范围。"));
        const TrackId track{index, entry.property};
        edits[track].append(key);
        if (move) movingTimes[track].insert(entry.key.timeMs);
        result.append(QVariantMap{{"layerId", entry.layerId}, {"property", entry.property}, {"timeMs", key.timeMs}});
    }
    for (auto edit = edits.begin(); edit != edits.end(); ++edit) {
        const auto &[index, property] = edit.key();
        const auto &layer = m_project.layers.at(index);
        const int first = int(firstFrameAtOrAfter(layer.startMs));
        const int last = qMin(maxFrame(), int(firstFrameAtOrAfter(layer.endMs)) - 1);
        if (first > last) return keyframeError(QStringLiteral("目标片段没有可编辑的帧。"));
        const auto shownFrame = [&](double time) { return qBound(first, qRound(time * m_project.fps / 1000), last); };
        QSet<int> destinations;
        for (const auto &key : edit.value()) destinations.insert(shownFrame(key.timeMs));
        const auto &old = keysFor(layer, property);
        const auto replaced = movingTimes.constFind(edit.key());
        for (const auto &key : old) {
            if (replaced != movingTimes.cend() && replaced.value().contains(key.timeMs)) continue;
            if (key.timeMs >= layer.startMs && key.timeMs < layer.endMs && destinations.contains(shownFrame(key.timeMs)))
                return keyframeError(QStringLiteral("目标位置已有关键帧，整批操作已取消。"));
            edit.value().append(key);
        }
        std::sort(edit.value().begin(), edit.value().end(),
            [](const auto &a, const auto &b) { return a.timeMs < b.timeMs; });
        const auto duplicate = std::adjacent_find(edit.value().cbegin(), edit.value().cend(),
            [](const auto &a, const auto &b) { return b.timeMs - a.timeMs < TimeToleranceMs; });
        if (duplicate != edit.value().cend())
            return keyframeError(QStringLiteral("目标位置已有关键帧，整批操作已取消。"));
    }
    remember();
    for (auto edit = edits.begin(); edit != edits.end(); ++edit)
        editKeys(m_project.layers[edit.key().first], edit.key().second) = std::move(edit.value());
    emit projectChanged();
    return {{"keys", result}, {"message", QString()}};
}
