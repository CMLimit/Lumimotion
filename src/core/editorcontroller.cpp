#include "editorcontroller.h"
#include "projectstore.h"
#include "mediasafety.h"
#include "mediasource.h"
#include "recoverystore.h"
#include "positiontrack.h"
#include "layereffects.h"
#include "projection.h"
#include "svgpathimporter.h"
#include "textlayout.h"
#include "platform/cursorwarp.h"

#include <QDir>
#include <QDirIterator>
#include <QFutureWatcher>
#include <QGuiApplication>
#include <QFileInfo>
#include <QPainterPath>
#include <QStandardPaths>
#include <QSettings>
#include <QTimer>
#include <QUuid>
#include <QtConcurrentRun>
#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>
#include <utility>

namespace {
constexpr int MaxRecentProjects = 20;
constexpr auto RecentProjectsKey = "projects/recentPaths";

void fitTextBounds(Layer &layer) {
    if (!layer.autoTextBounds || !qobject_cast<QGuiApplication *>(QCoreApplication::instance())) return;
    QFont font(layer.fontFamily.isEmpty() ? TextLayout::DefaultFamily : layer.fontFamily);
    font.setPixelSize(qRound(layer.textReferenceSize()));
    font.setLetterSpacing(QFont::AbsoluteSpacing, layer.letterSpacing);
    QTextLayout layout;
    const auto bounds = TextLayout::prepare(layout, layer.text, font, 0, layer.lineSpacing).frame;
    layer.width = bounds.width();
    layer.height = bounds.height();
}

QVariantList vectorPoints(const Layer &layer) {
    QVariantList points;
    for (int i = 0; i < layer.pathPoints.size(); ++i) {
        const QPointF point = layer.pathPoints.at(i), in = layer.pathInHandles.value(i), out = layer.pathOutHandles.value(i);
        points.append(QVariantMap{{"x", point.x()}, {"y", point.y()}, {"inX", in.x()}, {"inY", in.y()}, {"outX", out.x()}, {"outY", out.y()}});
    }
    return points;
}
}

EditorController::EditorController(QObject *parent, const QString &recoveryRoot)
    : QObject(parent), m_recoveryRoot(recoveryRoot) {
    connect(this, &EditorController::projectReplaced, this, [this] {
        if (m_copiedKeyframes.isEmpty()) return;
        m_copiedKeyframes.clear();
        emit copiedKeyframesChanged();
    });
    connect(this, &EditorController::projectChanged, this, [this] {
        ++m_projectRevision;
        m_cameraCacheTime = -1;
        m_parentPoseTime = -1;
        m_parentPoses.clear();
        const int row = std::exchange(m_changedLayerRow, -1);
        if (m_layerCache && row >= 0) {
            const auto &layer = m_project.layers.at(row);
            const QVariantMap values = layerViewData(layer, linkedLayerView(layer));
            (*m_layerCache)[row] = values;
            m_layerView.updateRow(row, values);
            updateTimelineRow(*m_layerCache, m_project.layers.at(row));
        } else {
            m_layerCache.reset();
            const auto values = layers();
            m_layerView.update(values);
            refreshTimelineRows(values);
        }
        emit frameSceneChanged();
        emit selectionChanged();
    });
    m_cursorWarp = new CursorWarp(this);
    m_persistSettings = recoveryRoot.isEmpty();
    if (m_persistSettings) {
        QSettings settings;
        m_autoSaveEnabled = settings.value(QStringLiteral("autosave/enabled"), true).toBool();
        m_autoSaveMinutes = qBound(1, settings.value(QStringLiteral("autosave/minutes"), 2).toInt(), 60);
        m_recentProjectPaths = settings.value(QLatin1String(RecentProjectsKey)).toStringList().mid(0, MaxRecentProjects);
    }
    if (m_recoveryRoot.isEmpty())
        m_recoveryRoot = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation) + QStringLiteral("/recovery");
    m_recoverySession = QUuid::createUuid().toString(QUuid::WithoutBraces);
    m_recoveryTimer = new QTimer(this);
    m_recoveryTimer->setObjectName(QStringLiteral("autoSaveTimer"));
    m_recoveryTimer->setInterval(m_autoSaveMinutes * 60000);
    connect(m_recoveryTimer, &QTimer::timeout, this, [this] {
        if (!m_autoSaveEnabled || !m_dirty || m_recoveryBusy || m_recoveredRevision == m_editRevision) return;
        m_recoveryBusy = true;
        const Project snapshot = m_project;
        const auto revision = m_editRevision;
        const auto session = m_recoverySession;
        const QString directory = QDir(m_recoveryRoot).filePath(session);
        auto *watcher = new QFutureWatcher<QString>(this);
        connect(watcher, &QFutureWatcher<QString>::finished, this, [this, watcher, revision, session] {
            m_recoveryBusy = false;
            const QString error = watcher->result();
            watcher->deleteLater();
            if (session != m_recoverySession) return;
            if (error.isEmpty()) {
                m_recoveredRevision = qMax(revision, m_recoveredRevision.value_or(0));
            } else {
                m_error = QStringLiteral("自动保存失败：") + error;
                emit projectChanged();
                emit autoSaveFailed();
            }
        });
        watcher->setFuture(QtConcurrent::run([directory, snapshot] {
            QString error;
            return RecoveryStore::writeSnapshot(directory, snapshot, &error) ? QString() : error;
        }));
    });
    m_recoveryTimer->start();
    m_playbackTimer = new QTimer(this);
    m_playbackTimer->setTimerType(Qt::PreciseTimer);
    m_playbackTimer->setInterval(10);
    connect(m_playbackTimer, &QTimer::timeout, this, [this] {
        const qint64 elapsedFrames = m_playbackClock.elapsed() * qint64(m_project.fps) / 1000;
        const int frame = int(qMin(qint64(maxFrame()), qint64(m_playbackStartFrame) + elapsedFrames));
        if (frame != m_currentFrame) { m_currentFrame = frame; emit playbackChanged(); }
        if (m_currentFrame >= maxFrame()) { m_playbackTimer->stop(); m_playing = false; emit playbackChanged(); }
    });
}

QObject *EditorController::cursorWarp() const { return m_cursorWarp; }
void EditorController::setDrawingColor(const QColor &color) { if (color.isValid() && color != m_drawingColor) { m_drawingColor = color; emit drawingSettingsChanged(); } }
void EditorController::setDrawingStrokeColor(const QColor &color) {
    if (!color.isValid() || color == m_drawingStrokeColor) return;
    m_drawingStrokeColor = color;
    emit drawingSettingsChanged();
}
void EditorController::setDrawingStrokeWidth(double width) {
    if (!PositionTrack::validValue("strokeWidth", {width, 0}) || width == m_drawingStrokeWidth) return;
    m_drawingStrokeWidth = width;
    emit drawingSettingsChanged();
}
void EditorController::setBrushWidth(int width) { width = qBound(1, width, 500); if (width != m_brushWidth) { m_brushWidth = width; emit drawingSettingsChanged(); } }
void EditorController::beginContinuousEdit() { if (!m_continuousEdit) { m_continuousEdit = true; m_continuousRemembered = false; } }
void EditorController::endContinuousEdit() {
    m_continuousEdit = false;
    m_continuousRemembered = false;
    if (std::exchange(m_cacheForMediaGesture, false)) {
        m_layerCache.reset();
        emit projectChanged();
    }
}

void EditorController::appendArtwork(Layer layer, bool registerAsAsset, int insertIndex) {
    remember();
    layer.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    layer.endMs = layer.isMedia() ? qMin(m_project.durationMs, layer.mediaOriginMs + layer.mediaDurationMs) : m_project.durationMs;
    bool changed = false;
    if (registerAsAsset) layer.assetId = m_project.registerAsset(layer, &changed);
    selectOnly(layer.id);
    if (insertIndex < 0) {
        const int index = int(m_project.layers.size());
        m_layerIndices.insert(layer.id, index);
        m_project.layers.append(std::move(layer));
        indexAppendedTrack(index);
        m_project.syncTrackNames();
    } else {
        m_project.layers.insert(insertIndex, std::move(layer));
        reindexLayers();
    }
    if (changed) emit assetsChanged();
    emit projectChanged();
}

void EditorController::addCamera() {
    remember();
    Layer camera;
    camera.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    camera.name = QStringLiteral("摄像机 ") + QString::number(m_project.layers.size() + 1);
    camera.type = QStringLiteral("camera");
    camera.endMs = m_project.durationMs;
    camera.x = m_project.width / 2.0; camera.y = m_project.height / 2.0;
    camera.depth = -double(qMax(m_project.width, m_project.height)) / (2 * std::tan(std::numbers::pi / 6));
    m_project.layers.append(camera);
    m_layerIndices.insert(camera.id, int(m_project.layers.size()) - 1);
    indexAppendedTrack(int(m_project.layers.size()) - 1);
    m_project.syncTrackNames();
    m_cameraIndices.append(int(m_project.layers.size()) - 1);
    selectOnly(camera.id); emit projectChanged();
}

bool EditorController::addImage(const QUrl &url) {
    Layer layer;
    if (!readLinkedArtwork(url, QStringLiteral("image"), layer)) { emit projectChanged(); return false; }
    m_error.clear();
    appendArtwork(std::move(layer));
    return true;
}

bool EditorController::addSvg(const QUrl &url) {
    Layer layer;
    if (!readLinkedArtwork(url, QStringLiteral("svg"), layer)) { emit projectChanged(); return false; }
    m_error.clear();
    appendArtwork(std::move(layer));
    return true;
}

bool EditorController::addMedia(const QUrl &url) {
    if (!url.isLocalFile()) {
        m_error = QStringLiteral("请选择本机上的音视频素材。");
        emit projectChanged();
        return false;
    }
    using Import = QPair<MediaSource, QString>;
    const auto generation = m_recoverySession;
    auto *watcher = new QFutureWatcher<Import>(this);
    connect(watcher, &QFutureWatcher<Import>::finished, this, [this, watcher, generation] {
        const auto result = watcher->result();
        watcher->deleteLater();
        if (generation != m_recoverySession) return;
        const auto &source = result.first;
        if (source.path.isEmpty()) {
            m_error = result.second;
            emit projectChanged();
            emit mediaImportFailed();
            return;
        }
        Layer asset;
        asset.type = source.videoSize.isEmpty() ? QStringLiteral("audio") : QStringLiteral("video");
        asset.name = QFileInfo(source.path).fileName();
        asset.sourcePath = source.path;
        asset.mediaDurationMs = source.durationMs;
        asset.mediaHasAudio = source.audio;
        if (!source.videoSize.isEmpty()) {
            const double scale = qMin(1.0, qMin(m_project.width * 0.8 / source.videoSize.width(),
                                              m_project.height * 0.8 / source.videoSize.height()));
            asset.width = source.videoSize.width() * scale;
            asset.height = source.videoSize.height() * scale;
        }
        const auto exists = std::any_of(m_project.assets.cbegin(), m_project.assets.cend(), [&asset](const Layer &item) {
            return item.type == asset.type && item.sourcePath == asset.sourcePath;
        });
        if (!exists) {
            remember();
            m_project.registerAsset(asset);
            emit assetsChanged();
        }
        m_error.clear();
        emit projectChanged();
    });
    watcher->setFuture(QtConcurrent::run([path = url.toLocalFile()] {
        QString error;
        auto media = MediaSource::probe(path, &error);
        return Import(std::move(media), std::move(error));
    }));
    return true;
}

bool EditorController::readLinkedArtwork(const QUrl &url, const QString &type, Layer &layer) {
    const QString safePath = url.isLocalFile() ? MediaSafety::localPath(url.toLocalFile()) : QString();
    const QFileInfo file(safePath);
    if (safePath.isEmpty() || !file.isFile()) {
        m_error = QStringLiteral("找不到素材文件：") + url.toDisplayString(QUrl::PreferLocalFile);
        return false;
    }
    const QString path = file.absoluteFilePath();
    const QSize size = MediaSafety::imageSize(path, type == QLatin1String("svg"));
    if (size.isEmpty()) {
        m_error = QStringLiteral("素材格式、图片尺寸或 SVG 引用不受支持。");
        return false;
    }
    const double scale = qMin(1.0, qMin(m_project.width * 0.8 / size.width(), m_project.height * 0.8 / size.height()));
    layer.type = type;
    layer.sourcePath = path;
    layer.name = file.fileName();
    layer.x = m_project.width / 2.0;
    layer.y = m_project.height / 2.0;
    layer.width = size.width() * scale;
    layer.height = size.height() * scale;
    return true;
}

bool EditorController::addAssetToCanvas(const QString &id) {
    return placeAsset(id, QPointF(m_project.width / 2.0, m_project.height / 2.0));
}

bool EditorController::addAssetAtCanvasPosition(const QString &id, double x, double y) {
    const QVariantMap position = worldFromCanvas(x, y);
    if (position.isEmpty()) {
        m_error = QStringLiteral("当前摄像机无法定位放置点");
        emit projectChanged();
        return false;
    }
    return placeAsset(id, QPointF(position.value("x").toDouble(), position.value("y").toDouble()));
}

bool EditorController::addAssetToTimeline(const QString &id, int frame) {
    frame = qBound(0, frame, maxFrame());
    // Keep the layer visible from the selected frame when its timestamp is fractional.
    const int startMs = int(qint64(frame) * 1000 / m_project.fps);
    return placeAsset(id, QPointF(m_project.width / 2.0, m_project.height / 2.0), startMs);
}

bool EditorController::addAssetToTrack(const QString &id, int frame, const QString &trackId) {
    if (trackId.isEmpty() || frame < 0 || frame > maxFrame()) return false;
    const int startMs = int(qint64(frame) * 1000 / m_project.fps);
    return placeAsset(id, QPointF(m_project.width / 2.0, m_project.height / 2.0), startMs, trackId);
}

bool EditorController::removeAsset(const QString &id) {
    const auto &assets = std::as_const(m_project.assets);
    const auto entry = std::find_if(assets.cbegin(), assets.cend(), [&id](const Layer &asset) {
        return asset.id == id;
    });
    if (entry == assets.cend()) return false;
    const qsizetype index = entry - assets.cbegin();
    // The caller may be passing an ID from the library being edited.
    const QString assetId = entry->id;
    QSet<QString> instances;
    for (const auto &layer : std::as_const(m_project.layers))
        if (layer.assetId == assetId) instances.insert(layer.id);
    remember();
    detachChildrenOf(instances);
    clearMatteReferencesTo(instances);
    clearPathReferencesTo(instances);
    m_project.assets.removeAt(index);
    m_project.layers.removeIf([&assetId](const Layer &layer) { return layer.assetId == assetId; });
    reindexLayers();
    pruneSelection();
    emit assetsChanged();
    emit projectChanged();
    return true;
}

bool EditorController::placeAsset(const QString &id, const QPointF &center, int startMs, const QString &trackId) {
    const auto &assets = std::as_const(m_project.assets);
    const auto item = std::find_if(assets.cbegin(), assets.cend(), [&id](const Layer &asset) {
        return asset.id == id;
    });
    if (item == assets.cend()) {
        m_error = QStringLiteral("素材库中找不到该素材");
        emit projectChanged();
        return false;
    }
    Layer layer = *item;
    if (item->isMedia()) {
        if (MediaSource::identify(item->sourcePath).path.isEmpty()) {
            m_error = QStringLiteral("无法访问原始音视频文件。");
            emit projectChanged();
            return false;
        }
        layer.mediaOriginMs = startMs;
    } else if (item->hasLinkedFile()) {
        layer = Layer{};
        if (!readLinkedArtwork(QUrl::fromLocalFile(item->sourcePath), item->type, layer)) {
            emit projectChanged();
            return false;
        }
    }
    layer.assetId = item->id;
    QTransform rotation;
    rotation.rotate(layer.rotation);
    const QPointF offset((layer.anchorX - 0.5) * layer.width, (layer.anchorY - 0.5) * layer.height);
    const QPointF anchor = center + rotation.map(offset);
    layer.x = anchor.x();
    layer.y = anchor.y();
    layer.startMs = startMs;
    int insertIndex = -1;
    if (!trackId.isEmpty()) {
        const auto target = m_trackRanges.value(trackId);
        const int endMs = layer.isMedia() ? qMin(durationMs(), startMs + layer.mediaDurationMs) : durationMs();
        if (!isCompatibleTrack(layer, target) || !canUseTrackTime(target, {}, startMs, endMs)) return false;
        const auto &first = m_project.layers.at(target.first);
        layer.trackId = trackId;
        layer.groupId = first.groupId;
        if (!layer.groupId.isEmpty())
            layer.placement = PositionTrack::groupPlacementAt(
                m_project.layers.at(m_layerIndices.value(layer.groupId)), startMs).inverted();
        if (!layer.placement.valid()) return false;
        insertIndex = target.end;
    }
    m_error.clear();
    appendArtwork(std::move(layer), false, insertIndex);
    return true;
}

bool EditorController::convertSvgToPath(const QString &id) {
    Layer *layer = findLayer(id);
    if (!layer || isEffectivelyLocked(*layer) || layer->type != QLatin1String("svg")) return false;
    ImportedSvgPath imported;
    if (!SvgPathImporter::load(MediaSafety::localPath(layer->sourcePath), &imported, &m_error)) { emit projectChanged(); return false; }
    remember(); layer = findLayer(id);
    layer->type = QStringLiteral("path"); layer->pathPoints = imported.points;
    layer->pathInHandles = imported.inHandles; layer->pathOutHandles = imported.outHandles;
    layer->pathClosed = imported.closed; layer->color = imported.fill; layer->strokeWidth = 0;
    bool created = false;
    layer->assetId = m_project.registerAsset(*layer, &created);
    if (created) emit assetsChanged();
    m_error.clear(); emit projectChanged(); return true;
}

bool EditorController::relinkImage(const QString &id, const QUrl &url, bool fromLibrary) {
    const auto &assets = std::as_const(m_project.assets);
    const Layer *layer = fromLibrary ? nullptr : std::as_const(*this).findLayer(id);
    const auto assetId = fromLibrary ? id : layer ? layer->assetId : QString();
    const auto entry = std::find_if(assets.cbegin(), assets.cend(), [&](const Layer &asset) { return asset.id == assetId; });
    const Layer *source = fromLibrary ? (entry == assets.cend() ? nullptr : &*entry) : layer;
    if (!source || (layer && isEffectivelyLocked(*layer)) || (source->type != "image" && source->type != "svg") || !url.isLocalFile()) {
        m_error = QStringLiteral("请选择本地图片"); emit projectChanged(); return false;
    }
    const QString path = MediaSafety::localPath(url.toLocalFile());
    if (path.isEmpty()) { m_error = QStringLiteral("请选择本机上的素材文件"); emit projectChanged(); return false; }
    if (MediaSafety::imageSize(path, source->type == "svg").isEmpty()) {
        m_error = QStringLiteral("素材格式、图片尺寸或 SVG 引用不受支持。"); emit projectChanged(); return false;
    }
    const QString absolutePath = QFileInfo(path).absoluteFilePath();
    if (source->sourcePath == absolutePath) { m_error.clear(); emit assetsChanged(); emit projectChanged(); return true; }
    if (entry != assets.cend() && (fromLibrary || MediaSafety::localPath(source->sourcePath).isEmpty())) {
        const qsizetype assetIndex = entry - assets.cbegin();
        const auto existing = std::find_if(assets.cbegin(), assets.cend(), [&](const Layer &asset) {
            return asset.type == source->type && asset.sourcePath == absolutePath;
        });
        const auto replacement = existing == assets.cend() ? assetId : existing->id;
        remember();
        for (auto &clip : m_project.layers) {
            if (clip.assetId != assetId) continue;
            clip.assetId = replacement;
            clip.sourcePath = absolutePath;
        }
        if (replacement == assetId) m_project.assets[assetIndex].sourcePath = absolutePath;
        else m_project.assets.removeAt(assetIndex);
        m_error.clear();
        emit assetsChanged();
        emit projectChanged();
        return true;
    }
    remember();
    auto *updated = findLayer(id);
    updated->sourcePath = absolutePath;
    Layer asset = *updated;
    asset.name = QFileInfo(absolutePath).fileName();
    bool created = false;
    updated->assetId = m_project.registerAsset(asset, &created);
    if (created) emit assetsChanged();
    m_error.clear(); emit projectChanged(); return true;
}

bool EditorController::configureProject(int width, int height, int fps, int durationMs) {
    if (!m_hasOpenProject) return false;
    if (!Project::validSettings(width, height, fps, durationMs)) {
        m_error = QStringLiteral("项目设置超出允许范围。"); emit projectChanged(); return false;
    }
    for (const Layer &layer : m_project.layers) {
        if (layer.type != QLatin1String("group") && layer.endMs > durationMs) {
            m_error = QStringLiteral("项目时长短于现有图层。请先调整图层结束时间，避免丢失内容。");
            emit projectChanged(); return false;
        }
        if (layer.type != "group" && fps != m_project.fps
            && (qint64(layer.startMs) * fps + 999) / 1000 >= (qint64(layer.endMs) * fps + 999) / 1000) {
            m_error = QStringLiteral("此帧率下片段「%1」不会出现在任何一帧。请先延长该片段或选择其他帧率。").arg(layer.name);
            emit projectChanged();
            return false;
        }
    }
    if (width == m_project.width && height == m_project.height && fps == m_project.fps && durationMs == m_project.durationMs) return true;
    const double time = double(m_currentFrame) / m_project.fps;
    remember();
    m_project.width = width; m_project.height = height; m_project.fps = fps; m_project.durationMs = durationMs;
    auto &markers = m_project.beatMarkers;
    const auto firstOutside = std::lower_bound(markers.cbegin(), markers.cend(), durationMs);
    if (firstOutside != markers.cend()) markers.resize(firstOutside - markers.cbegin());
    for (Layer &layer : m_project.layers) {
        if (layer.type == QLatin1String("group")) layer.endMs = durationMs;
    }
    m_playbackTimer->stop(); m_playing = false;
    m_currentFrame = qBound(0, int(std::round(time * fps)), maxFrame());
    m_error.clear(); emit projectChanged(); emit playbackChanged(); return true;
}

QVariantList EditorController::beatMarkers() const {
    QVariantList result;
    result.reserve(m_project.beatMarkers.size());
    for (int timeMs : m_project.beatMarkers) result.append(timeMs);
    return result;
}

bool EditorController::addBeatMarker() {
    const int timeMs = int(frameTimeMs(m_currentFrame));
    auto &markers = m_project.beatMarkers;
    const auto position = std::lower_bound(markers.cbegin(), markers.cend(), timeMs);
    if (position != markers.cend() && *position == timeMs) return false;
    const qsizetype index = position - markers.cbegin();
    remember();
    markers.insert(index, timeMs);
    emit projectChanged();
    return true;
}

bool EditorController::removeBeatMarker(int timeMs) {
    auto &markers = m_project.beatMarkers;
    const auto position = std::lower_bound(markers.cbegin(), markers.cend(), timeMs);
    if (position == markers.cend() || *position != timeMs) return false;
    const qsizetype index = position - markers.cbegin();
    remember();
    markers.removeAt(index);
    emit projectChanged();
    return true;
}

bool EditorController::moveBeatMarker(int timeMs, int frame) {
    if (frame < 0 || frame > maxFrame()) return false;
    const int targetMs = int(frameTimeMs(frame));
    auto &markers = m_project.beatMarkers;
    const auto source = std::lower_bound(markers.cbegin(), markers.cend(), timeMs);
    const auto target = std::lower_bound(markers.cbegin(), markers.cend(), targetMs);
    if (source == markers.cend() || *source != timeMs || (target != markers.cend() && *target == targetMs))
        return false;

    const qsizetype sourceIndex = source - markers.cbegin();
    const qsizetype targetIndex = target - markers.cbegin() - (target > source ? 1 : 0);
    remember();
    markers.removeAt(sourceIndex);
    markers.insert(targetIndex, targetMs);
    emit projectChanged();
    return true;
}

bool EditorController::setLayerTiming(const QString &id, int startMs, int endMs) {
    Layer *layer = findLayer(id);
    if (!layer || isEffectivelyLocked(*layer) || layer->type == QLatin1String("group")
        || !canUseTrackTime(m_trackRanges.value(layer->timelineTrackId()), id, startMs, endMs)) return false;
    if (layer->isMedia() && (startMs < layer->mediaOriginMs || endMs > layer->mediaOriginMs + layer->mediaDurationMs))
        return false;
    if (layer->startMs == startMs && layer->endMs == endMs) return false;
    remember(); layer = findLayer(id); layer->startMs = startMs; layer->endMs = endMs; selectOnly(id);
    emit projectChanged(); return true;
}

bool EditorController::moveLayerInTime(const QString &id, int startMs) {
    Layer *layer = findLayer(id);
    if (!layer || isEffectivelyLocked(*layer) || layer->type == QLatin1String("group")) return false;
    if (layer->startMs == startMs || !canPlaceClipOnTrack(id, layer->timelineTrackId(), startMs)) return false;
    remember();
    shiftClipInTime(*findLayer(id), startMs);
    selectOnly(id);
    emit projectChanged();
    return true;
}

int EditorController::movedClipEnd(const Layer &layer, int startMs) const {
    const qint64 frames = firstFrameAtOrAfter(layer.endMs) - firstFrameAtOrAfter(layer.startMs);
    const qint64 last = firstFrameAtOrAfter(startMs) + frames - 1;
    if (frames < 1) return -1;
    const int earliestEnd = int(last * 1000 / m_project.fps + 1);
    const int latestEnd = int((last + 1) * 1000 / m_project.fps);
    const int sourceEnd = layer.isMedia()
        ? layer.mediaOriginMs + layer.mediaDurationMs + startMs - layer.startMs : durationMs();
    const int availableEnd = qMin(latestEnd, qMin(sourceEnd, durationMs()));
    if (availableEnd < earliestEnd) return -1;
    return qBound(earliestEnd, layer.endMs + startMs - layer.startMs, availableEnd);
}

void EditorController::shiftClipInTime(Layer &layer, int startMs) const {
    const int delta = startMs - layer.startMs;
    layer.endMs = movedClipEnd(layer, startMs);
    layer.startMs = startMs;
    if (layer.isMedia()) layer.mediaOriginMs += delta;
    for (auto &effect : layer.layerEffects)
        if (effect.timeOriginMs) *effect.timeOriginMs += delta;
    for (PositionKeyframe &key : layer.positionKeys) key.timeMs += delta;
    for (auto &track : layer.animation)
        for (auto &key : track) key.timeMs += delta;
}

bool EditorController::canSplitLayer(const QString &id, int frame) const {
    const int index = m_layerIndices.value(id, -1);
    if (index < 0 || frame < 0 || frame > maxFrame()) return false;
    const Layer &layer = m_project.layers.at(index);
    const int cutMs = int(qint64(frame) * 1000 / m_project.fps);
    return layer.type != QLatin1String("group") && !isEffectivelyLocked(layer)
        && cutMs > layer.startMs && cutMs < layer.endMs
        && frame > firstFrameAtOrAfter(layer.startMs) && frame < firstFrameAtOrAfter(layer.endMs);
}

bool EditorController::splitSelectedLayer() {
    return splitLayer(m_selectedId, m_currentFrame);
}

bool EditorController::splitLayer(const QString &id, int frame) {
    if (!canSplitLayer(id, frame)) return false;
    const int index = m_layerIndices.value(id);
    if (std::any_of(m_project.layers.cbegin(), m_project.layers.cend(),
                    [&](const Layer &layer) { return layer.matteId == id; })) {
        emit editRejected(QStringLiteral("此片段正在用作图层蒙版。请先移除引用它的图层蒙版，再拆分源片段。"));
        return false;
    }
    if (!canAddKeyframes(Project::keyframeCount(m_project.layers.at(index)))) return false;
    const int cutMs = int(qint64(frame) * 1000 / m_project.fps);
    // Retain the original keyframes on each piece so interpolation across the cut is unchanged.
    Layer continuation = m_project.layers.at(index);
    continuation.trackId = continuation.timelineTrackId();
    continuation.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    continuation.startMs = cutMs;
    remember();
    m_project.layers[index].endMs = cutMs;
    selectOnly(continuation.id);
    m_project.layers.insert(index + 1, std::move(continuation));
    reindexLayers();
    emit projectChanged();
    return true;
}

bool EditorController::canAddKeyframes(qsizetype count) {
    if (count == 0 || m_project.keyframeCount() + count <= Project::MaxKeyframes) return true;
    emit editRejected(QStringLiteral("此操作将超过工程可保存的 20 万个关键帧。请先减少关键帧。"));
    return false;
}

bool EditorController::setPolygonSides(const QString &id, int sides) {
    Layer *layer = findLayer(id);
    if (!layer || isEffectivelyLocked(*layer) || layer->type != QLatin1String("polygon") || sides < 3 || sides > 64 || sides == layer->polygonSides) return false;
    remember(); layer = findLayer(id); layer->polygonSides = sides; syncArtworkAsset(*layer); notifyLayerUpdate(id); return true;
}

bool EditorController::setVectorPoint(const QString &id, int index, double x, double y) {
    Layer *layer = findLayer(id);
    if (!layer || isEffectivelyLocked(*layer) || layer->type != QLatin1String("path") || index < 0 || index >= layer->pathPoints.size()
        || !std::isfinite(x) || !std::isfinite(y) || std::abs(x) > 8 || std::abs(y) > 8
        || layer->pathPoints.at(index) == QPointF(x, y)) return false;
    const QPointF in = layer->pathInHandles.at(index), out = layer->pathOutHandles.at(index);
    if (std::abs(x + in.x()) > 8 || std::abs(y + in.y()) > 8 || std::abs(x + out.x()) > 8 || std::abs(y + out.y()) > 8) return false;
    remember(); layer = findLayer(id); layer->pathPoints[index] = QPointF(x, y); syncArtworkAsset(*layer); notifyLayerUpdate(id); return true;
}

bool EditorController::setVectorHandle(const QString &id, int index, bool incoming, double x, double y) {
    Layer *layer = findLayer(id);
    if (!layer || isEffectivelyLocked(*layer) || layer->type != QLatin1String("path") || index < 0 || index >= layer->pathPoints.size()
        || !std::isfinite(x) || !std::isfinite(y) || std::abs(x) > 8 || std::abs(y) > 8) return false;
    const QPointF offset = QPointF(x, y) - layer->pathPoints.at(index);
    if ((incoming ? layer->pathInHandles.at(index) : layer->pathOutHandles.at(index)) == offset) return false;
    remember(); layer = findLayer(id);
    (incoming ? layer->pathInHandles : layer->pathOutHandles)[index] = offset;
    syncArtworkAsset(*layer); notifyLayerUpdate(id); return true;
}

bool EditorController::setVectorSmooth(const QString &id, int index, bool smooth) {
    Layer *layer = findLayer(id);
    if (!layer || isEffectivelyLocked(*layer) || layer->type != QLatin1String("path") || index < 0 || index >= layer->pathPoints.size()) return false;
    QPointF in, out;
    if (smooth) {
        const int count = int(layer->pathPoints.size());
        const int previous = !layer->pathClosed && index == 0 ? index : (index + count - 1) % count;
        const int next = !layer->pathClosed && index == count - 1 ? index : (index + 1) % count;
        const QPointF tangent = (layer->pathPoints.at(next) - layer->pathPoints.at(previous)) / 6;
        const QPointF point = layer->pathPoints.at(index);
        const QPointF inPoint(qBound(-8.0, point.x() - tangent.x(), 8.0), qBound(-8.0, point.y() - tangent.y(), 8.0));
        const QPointF outPoint(qBound(-8.0, point.x() + tangent.x(), 8.0), qBound(-8.0, point.y() + tangent.y(), 8.0));
        in = inPoint - point; out = outPoint - point;
    }
    if (in == layer->pathInHandles.at(index) && out == layer->pathOutHandles.at(index)) return false;
    remember(); layer = findLayer(id); layer->pathInHandles[index] = in; layer->pathOutHandles[index] = out;
    syncArtworkAsset(*layer); notifyLayerUpdate(id); return true;
}

bool EditorController::insertVectorPoint(const QString &id, int afterIndex) {
    Layer *layer = findLayer(id);
    if (!layer || isEffectivelyLocked(*layer) || layer->type != QLatin1String("path") || afterIndex < 0 || afterIndex >= layer->pathPoints.size() || layer->pathPoints.size() >= 512 || (!layer->pathClosed && afterIndex == layer->pathPoints.size() - 1)) return false;
    const int next = (afterIndex + 1) % int(layer->pathPoints.size());
    const QPointF p0 = layer->pathPoints.at(afterIndex), p3 = layer->pathPoints.at(next);
    const QPointF p1 = p0 + layer->pathOutHandles.at(afterIndex), p2 = p3 + layer->pathInHandles.at(next);
    const QPointF a = (p0 + p1) / 2, b = (p1 + p2) / 2, c = (p2 + p3) / 2;
    const QPointF d = (a + b) / 2, e = (b + c) / 2, point = (d + e) / 2;
    remember(); layer = findLayer(id);
    layer->pathOutHandles[afterIndex] = a - p0; layer->pathInHandles[next] = c - p3;
    layer->pathPoints.insert(afterIndex + 1, point);
    layer->pathInHandles.insert(afterIndex + 1, d - point); layer->pathOutHandles.insert(afterIndex + 1, e - point);
    syncArtworkAsset(*layer); notifyLayerUpdate(id); return true;
}

bool EditorController::removeVectorPoint(const QString &id, int index) {
    Layer *layer = findLayer(id);
    if (!layer || isEffectivelyLocked(*layer) || layer->type != QLatin1String("path") || index < 0 || index >= layer->pathPoints.size() || layer->pathPoints.size() <= (layer->pathClosed ? 3 : 2)) return false;
    remember(); layer = findLayer(id);
    layer->pathPoints.removeAt(index); layer->pathInHandles.removeAt(index); layer->pathOutHandles.removeAt(index);
    syncArtworkAsset(*layer); notifyLayerUpdate(id); return true;
}

bool EditorController::setLayerAnchor(const QString &id, double x, double y) {
    Layer *layer = findLayer(id);
    if (!layer || isEffectivelyLocked(*layer) || layer->type == "camera" || layer->type == "group"
        || !std::isfinite(x) || !std::isfinite(y)) return false;
    const double time = frameTimeMs(m_currentFrame);
    const auto size = PositionTrack::artworkSizeAt(*layer, time);
    if (std::abs(x / size.x()) > 10000 || std::abs(y / size.y()) > 10000) return false;
    const double dx = x - layer->anchorX * size.x(), dy = y - layer->anchorY * size.y();
    if (dx == 0 && dy == 0) return false;
    const auto pathPose = pathPoseAt(*layer, time);
    const double rotation = PositionTrack::value(*layer, "rotation", time).x()
        + (pathPose ? pathPose->angle : 0);
    remember(); layer = findLayer(id);
    layer->anchorX = x / size.x(); layer->anchorY = y / size.y();
    const auto worldDelta = Projection::rotate({dx, dy}, rotation);
    layer->x += worldDelta.x(); layer->y += worldDelta.y();
    for (PositionKeyframe &key : layer->positionKeys) key.position += worldDelta;
    emit projectChanged(); return true;
}

void EditorController::setLayerDepth(const QString &id, double depth) {
    editAnimatedProperty(id, "depth", depth);
}

void EditorController::setCameraFov(const QString &id, double fov) {
    editAnimatedProperty(id, "fov", fov);
}

void EditorController::setCameraPerspective(const QString &id, bool perspective) {
    Layer *layer = findLayer(id);
    if (!layer || isEffectivelyLocked(*layer) || layer->type != QLatin1String("camera") || layer->perspective == perspective) return;
    remember(); findLayer(id)->perspective = perspective; emit projectChanged();
}

const Layer *EditorController::activeCamera(double timeMs) const {
    for (auto it = m_cameraIndices.crbegin(); it != m_cameraIndices.crend(); ++it) {
        const Layer &camera = m_project.layers.at(*it);
        if (timeMs >= camera.startMs && timeMs < camera.endMs) return &camera;
    }
    const int index = m_layerIndices.value(m_project.defaultCameraId, -1);
    if (index < 0) return nullptr;
    const Layer &fallback = m_project.layers.at(index);
    return isEffectivelyVisible(fallback) ? &fallback : nullptr;
}

CameraPose EditorController::cameraPoseAt(const Layer &camera, double time) const {
    // A default camera in a gap holds the pose and effects at its nearest clip boundary.
    time = qBound(double(camera.startMs), time, double(camera.endMs));
    const auto placement = placementFor(camera, time);
    const auto point = placement.map(PositionTrack::evaluate(camera, time));
    return {point.x(), point.y(), PositionTrack::value(camera, "depth", time).x() + placement.depth,
        PositionTrack::value(camera, "fov", time).x(), camera.perspective,
        PositionTrack::value(camera, "rotation", time).x() + placement.angle, PositionTrack::cameraEffectsAt(camera, time)};
}

const std::optional<CameraPose> &EditorController::evaluatedCamera(double time) const {
    if (m_cameraCacheTime != time) {
        m_cameraCacheTime = time;
        const Layer *camera = activeCamera(time);
        m_cameraCache = camera ? std::optional(cameraPoseAt(*camera, time)) : std::nullopt;
    }
    return m_cameraCache;
}

bool EditorController::setCameraEffect(const QString &id, const QString &key, double value) {
    Layer *layer = findLayer(id);
    return layer && layer->type == "camera" && PositionTrack::isCameraEffect(key) && key != "fogColor"
        && editAnimatedProperty(id, key, value);
}

bool EditorController::setFogColor(const QString &id, const QColor &color) {
    return color.isValid() && editAnimatedProperty(id, "fogColor", PositionTrack::colorValue(color).x());
}

QColor EditorController::fogColorAtFrame(const QString &id, int frame) const {
    const int index = m_layerIndices.value(id, -1);
    if (index < 0) return CameraEffects{}.fogColor;
    const auto &layer = m_project.layers.at(index);
    return PositionTrack::colorFromValue(
        PositionTrack::value(layer, "fogColor", frameTimeMs(qBound(0, frame, maxFrame()))));
}

bool EditorController::setDefaultCamera(const QString &id) {
    if (id == m_project.defaultCameraId) return false;
    const Layer *camera = id.isEmpty() ? nullptr : findLayer(id);
    if (!id.isEmpty() && (!camera || camera->type != "camera" || isEffectivelyLocked(*camera))) return false;
    remember();
    m_project.defaultCameraId = id;
    emit projectChanged();
    return true;
}

QVariantMap EditorController::activeCameraAtFrame(int frame) const {
    const double time = frameTimeMs(qBound(0, frame, maxFrame()));
    const Layer *camera = activeCamera(time);
    return camera ? QVariantMap{{"id", camera->id}, {"name", camera->name},
        {"fallback", time < camera->startMs || time >= camera->endMs}} : QVariantMap();
}

bool EditorController::startCameraHere(const QString &id) {
    const int index = m_layerIndices.value(id, -1);
    if (index < 0) return false;
    const Layer &camera = m_project.layers.at(index);
    const int start = int(qint64(m_currentFrame) * 1000 / m_project.fps);
    if (camera.type != "camera" || isEffectivelyLocked(camera) || !isEffectivelyVisible(camera)
        || start >= camera.endMs || (start == camera.startMs && activeCamera(frameTimeMs(m_currentFrame)) == &camera))
        return false;
    const auto track = m_trackRanges.value(camera.timelineTrackId());
    remember();
    m_project.layers[index].startMs = start;
    if (track.end - track.first > 1)
        m_project.layers[index].trackId = QUuid::createUuid().toString(QUuid::WithoutBraces);
    m_project.layers.move(index, m_project.layers.size() - 1);
    reindexLayers();
    selectOnly(id);
    emit projectChanged();
    return true;
}

QVariantMap EditorController::worldDeltaFromCanvas(double x, double y, double depthScale) const {
    if (!std::isfinite(depthScale) || depthScale <= 0) return {};
    const auto &camera = evaluatedCamera(previewTimeMs());
    const double roll = camera ? camera->roll : 0;
    const auto delta = Projection::rotate(QPointF(x, y) / depthScale, roll);
    return {{"x", delta.x()}, {"y", delta.y()}};
}

QVariantMap EditorController::projectedLayer(const QString &id, int frame) const {
    return projectedLayerAtTime(id, frameTimeMs(qBound(0, frame, maxFrame())));
}

QVariantMap EditorController::previewLayer(const QString &id) const {
    return projectedLayerAtTime(id, previewTimeMs());
}

double EditorController::previewTimeMs() const {
    return m_renderTime >= 0 ? m_renderTime : frameTimeMs(m_currentFrame);
}

void EditorController::setRenderTime(double timeMs) {
    m_renderTime = timeMs;
    emit playbackChanged();
}

QVector<Layer> EditorController::visibleMediaClips() const {
    QVector<Layer> clips;
    for (const Layer &layer : m_project.layers)
        if (layer.isMedia() && isEffectivelyVisible(layer)) clips.append(layer);
    return clips;
}

bool EditorController::isLinkedSourcePath(const QString &path) const {
#ifdef Q_OS_WIN
    constexpr auto comparison = Qt::CaseInsensitive;
#else
    constexpr auto comparison = Qt::CaseSensitive;
#endif
    const QFileInfo output(path);
    const auto absolute = output.absoluteFilePath();
    const auto canonical = output.canonicalFilePath();
    QSet<QString> checkedPaths;
    const auto matches = [&](const Layer &layer) {
        if (!layer.hasLinkedFile() || layer.sourcePath.isEmpty() || checkedPaths.contains(layer.sourcePath)) return false;
        checkedPaths.insert(layer.sourcePath);
        const auto source = QDir::cleanPath(QDir::fromNativeSeparators(layer.sourcePath));
        if (source.compare(absolute, comparison) == 0) return true;
        if (canonical.isEmpty()) return false;
        const auto localPath = MediaSafety::localPath(source);
        return !localPath.isEmpty() && QFileInfo(localPath).canonicalFilePath().compare(canonical, comparison) == 0;
    };
    return std::any_of(m_project.layers.cbegin(), m_project.layers.cend(), matches)
        || std::any_of(m_project.assets.cbegin(), m_project.assets.cend(), matches);
}

QString EditorController::missingSourceForExport(bool includeAudio, std::optional<double> stillTime) const {
    QSet<QPair<QString, bool>> checked;
    for (const auto &layer : m_project.layers) {
        if (!layer.hasLinkedFile() || (!includeAudio && layer.type == "audio") || !isEffectivelyVisible(layer)
            || (stillTime && (*stillTime < layer.startMs || *stillTime >= layer.endMs))) continue;
        const auto key = qMakePair(layer.sourcePath, layer.isMedia());
        if (checked.contains(key)) continue;
        checked.insert(key);
        const auto path = layer.isMedia() ? MediaSource::identify(layer.sourcePath).path : MediaSafety::localPath(layer.sourcePath);
        if (path.isEmpty()) return QStringLiteral("请先重新关联缺失素材：") + layer.name;
    }
    return {};
}

bool EditorController::requiresShaderRendering() const {
    return std::any_of(m_project.layers.cbegin(), m_project.layers.cend(), [this](const Layer &layer) {
        const auto positive = [&layer](const QString &property, double fallback) {
            const auto keys = layer.animation.constFind(property);
            if (keys == layer.animation.cend() || keys->isEmpty()) return fallback > 0;
            return std::any_of(keys->cbegin(), keys->cend(), [](const auto &key) { return key.position.x() > 0; });
        };
        // A matte reference reserves its source for masking even while the target is hidden.
        const bool effects = std::any_of(layer.layerEffects.cbegin(), layer.layerEffects.cend(),
            [](const LayerEffect &effect) { return effect.enabled; });
        return !layer.matteId.isEmpty() || (isEffectivelyVisible(layer) && (effects || (!layer.maskPoints.isEmpty() && !layer.isVectorBrush())
            || layer.blendMode != 0
            || (layer.type == "camera" && (positive("blur", layer.effects.blur) || positive("fog", layer.effects.fog)))));
    });
}

EditorController::LayerGeometry EditorController::layerGeometryAt(const Layer &layer, double time,
    const std::optional<CameraPose> &camera) const {
    const auto local = PositionTrack::evaluate(layer, time);
    const auto placement = placementFor(layer, time);
    auto point = placement.map(local);
    double pathAngle = 0;
    if (const auto pose = pathPoseAt(layer, time)) {
        point = pose->point + (point - placement.map(layer.pathBindingPosition));
        pathAngle = pose->angle;
    }
    const double depth = PositionTrack::value(layer, "depth", time).x() + placement.depth;
    const double rotation = PositionTrack::value(layer, "rotation", time).x();
    const auto size = PositionTrack::artworkSizeAt(layer, time);
    auto projected = camera ? Projection::project(m_project.width, m_project.height, *camera, point, depth)
        : ProjectionResult{point, 1.0, std::isfinite(point.x()) && std::isfinite(point.y())};
    projected.scale *= placement.scale;
    const double roll = camera ? camera->roll : 0;
    const double viewRotation = placement.angle + pathAngle - roll;
    return {local, point, size, projected, depth, rotation + viewRotation, -viewRotation};
}

QVariantMap EditorController::projectedLayerAtTime(const QString &id, double time, bool includeLayerEffects) const {
    const int index = m_layerIndices.value(id, -1);
    if (index < 0 || index >= m_project.layers.size()) return {};
    const Layer &layer = m_project.layers.at(index);
    if (layer.type == "camera" || layer.type == "group" || layer.type == "audio") return {{"visible", false}};
    if (time < layer.startMs || time >= layer.endMs) return {{"visible", false}};
    const auto &camera = evaluatedCamera(time);
    const auto geometry = layerGeometryAt(layer, time, camera);
    const auto &[local, point, size, projected, depth, rotation, roll] = geometry;
    QVariantMap result{{"x", projected.center.x()}, {"y", projected.center.y()}, {"scale", projected.scale},
        {"localX", local.x()}, {"localY", local.y()}, {"worldX", point.x()}, {"worldY", point.y()}, {"width", size.x()}, {"height", size.y()},
        {"rotation", rotation}, {"roll", roll},
        {"opacity", PositionTrack::value(layer, "opacity", time).x() / 100},
        {"visible", projected.visible && isEffectivelyVisible(layer)}};
    if (layer.type == "path")
        result.insert("drawProgress", PositionTrack::value(layer, "drawProgress", time).x());
    if (layer.type == "text")
        result.insert("fontSize", PositionTrack::value(layer, "fontSize", time).x());
    if (!layer.animation.isEmpty()) {
        for (const QString &property : {QStringLiteral("fillColor"), QStringLiteral("strokeColor")}) {
            if (!keysFor(layer, property).isEmpty())
                result.insert(property, PositionTrack::colorFromValue(PositionTrack::value(layer, property, time), true));
        }
        if (!keysFor(layer, QStringLiteral("strokeWidth")).isEmpty())
            result.insert("strokeWidth", PositionTrack::value(layer, QStringLiteral("strokeWidth"), time).x());
    }
    if (camera) {
        const auto &fx = camera->effects;
        const double distance = depth - camera->z;
        const double defocus = std::abs(distance - fx.focusDistance) - fx.focusRange / 2;
        const double blur = fx.blur * qBound(0., defocus / std::max(1., fx.focusRange), 1.);
        const double fog = qBound(0., (distance - fx.fogStart) / fx.fogRange, 1.) * fx.fog / 100;
        result.insert("blur", blur);
        result.insert("fog", fog);
        result.insert("fogColor", fx.fogColor);
    }
    if (layer.type == "null") {
        result.insert("controlVisible", result.value("visible"));
        result.insert("visible", false);
    }
    if (includeLayerEffects && !layer.layerEffects.isEmpty() && result.value("visible").toBool()) {
        auto effects = LayerEffects::evaluated(layer, time);
        QHash<double, QVariantMap> motion;
        QVector<const LayerEffect *> shakes;
        QPointF shakeOffset;
        for (QVariant &item : effects) {
            auto effect = item.toMap();
            const int mode = effect.value("mode").toInt();
            if (mode == LayerEffects::AutoShake) {
                const auto id = effect.value("id").toString();
                const auto source = std::find_if(layer.layerEffects.cbegin(), layer.layerEffects.cend(),
                    [&](const LayerEffect &candidate) { return candidate.id == id; });
                if (source != layer.layerEffects.cend()) {
                    shakes.append(&*source);
                    shakeOffset += effect.value("offset").toPointF();
                    motion.clear();
                }
            }
            if (mode != LayerEffects::MotionBlur) continue;
            const double shutter = effect.value("a").toDouble();
            auto cached = motion.constFind(shutter);
            if (cached == motion.cend())
                cached = motion.insert(shutter, motionBlurData(layer, time, geometry, shutter, shakes, shakeOffset));
            for (auto field = cached->cbegin(); field != cached->cend(); ++field)
                effect.insert(field.key(), field.value());
            item = std::move(effect);
        }
        result.insert("layerEffects", std::move(effects));
    }
    return result;
}

void EditorController::configureAutoSave(bool enabled, int minutes) {
    m_autoSaveEnabled = enabled;
    m_autoSaveMinutes = qBound(1, minutes, 60);
    m_recoveryTimer->setInterval(m_autoSaveMinutes * 60000);
    if (m_persistSettings) {
        QSettings settings;
        settings.setValue(QStringLiteral("autosave/enabled"), m_autoSaveEnabled);
        settings.setValue(QStringLiteral("autosave/minutes"), m_autoSaveMinutes);
    }
    emit projectChanged();
}

int EditorController::maxFrame() const {
    const qint64 count = (qint64(m_project.durationMs) * m_project.fps + 999) / 1000;
    return int(qBound(qint64(0), count - 1, qint64(std::numeric_limits<int>::max())));
}

void EditorController::seekFrame(int frame) {
    m_currentFrame = qBound(0, frame, maxFrame());
    if (m_playing) { m_playbackStartFrame = m_currentFrame; m_playbackClock.restart(); }
    emit playbackChanged();
}

void EditorController::togglePlayback() {
    if (m_playing) {
        m_playbackTimer->stop(); m_playing = false;
    } else {
        if (m_currentFrame >= maxFrame()) m_currentFrame = 0;
        m_playbackStartFrame = m_currentFrame; m_playbackClock.start();
        m_playing = true; m_playbackTimer->start();
    }
    emit playbackChanged();
}

double EditorController::frameTimeMs(int frame) const {
    return double(frame) * 1000.0 / m_project.fps;
}

qint64 EditorController::firstFrameAtOrAfter(int timeMs) const {
    return (qint64(timeMs) * m_project.fps + 999) / 1000;
}

int EditorController::keyIndexAtFrame(const Layer &layer, int frame) const {
    return keyIndexAtFrame(layer, layer.positionKeys, frame);
}

int EditorController::keyIndexAtFrame(const Layer &layer, const QVector<PositionKeyframe> &keys, int frame, double exactTime) const {
    const double sceneTimeMs = frameTimeMs(frame);
    if (frame < 0 || frame > maxFrame() || sceneTimeMs < layer.startMs || sceneTimeMs >= layer.endMs) return -1;
    int nearest = -1;
    double distance = std::numeric_limits<double>::max();
    const qint64 firstFrame = firstFrameAtOrAfter(layer.startMs);
    const qint64 lastFrame = qMin(qint64(maxFrame()), firstFrameAtOrAfter(layer.endMs) - 1);
    const double earliest = exactTime >= 0 ? std::max(double(layer.startMs), exactTime) :
        (frame == firstFrame ? layer.startMs : std::max(double(layer.startMs), frameTimeMs(frame) - 500.0 / m_project.fps - 1e-9));
    const auto start = std::lower_bound(keys.cbegin(), keys.cend(), earliest,
        [](const PositionKeyframe &key, double time) { return key.timeMs < time; });
    for (auto key = start; key != keys.cend() && key->timeMs < layer.endMs; ++key) {
        const double timeMs = key->timeMs;
        const double keyFrame = timeMs * m_project.fps / 1000;
        const auto snapped = qBound(firstFrame, qint64(std::round(keyFrame)), lastFrame);
        if (snapped > frame) break;
        if (snapped < frame) continue;
        if (exactTime >= 0) return timeMs == exactTime ? int(key - keys.cbegin()) : -1;
        const double candidate = std::abs(keyFrame - frame);
        if (candidate < distance) { distance = candidate; nearest = int(key - keys.cbegin()); }
    }
    return nearest;
}

void EditorController::addPositionKeyframe() {
    Layer *layer = findLayer(m_selectedId);
    if (!layer || isEffectivelyLocked(*layer) || layer->type == QLatin1String("group")) return;
    const double sceneTimeMs = frameTimeMs(m_currentFrame);
    if (sceneTimeMs < layer->startMs || sceneTimeMs >= layer->endMs) return;
    if (keyIndexAtFrame(*layer, m_currentFrame) >= 0) return;
    if (!canAddKeyframes(1)) return;
    const QPointF position = PositionTrack::evaluate(*layer, sceneTimeMs);
    remember();
    PositionTrack::setKey(*findLayer(m_selectedId), sceneTimeMs, position);
    emit projectChanged();
}

bool EditorController::hasPositionKeyframe(const QString &id, int frame) const {
    const int index = m_layerIndices.value(id, -1);
    if (index < 0 || index >= m_project.layers.size()) return false;
    const Layer &layer = m_project.layers.at(index);
    return keyIndexAtFrame(layer, frame) >= 0;
}

QString EditorController::positionKeyEasing(const QString &id, int frame) const {
    return propertyKeyEasing(id, "position", frame);
}

bool EditorController::setPositionKeyEasing(const QString &id, int frame, const QString &easing) {
    return setPropertyKeyEasing(id, "position", frame, easing);
}

void EditorController::removePositionKeyframe() {
    Layer *layer = findLayer(m_selectedId);
    if (!layer || isEffectivelyLocked(*layer)) return;
    const int index = keyIndexAtFrame(*layer, m_currentFrame);
    if (index < 0) return;
    const QPointF position = PositionTrack::evaluate(*layer, frameTimeMs(m_currentFrame));
    remember();
    layer = findLayer(m_selectedId);
    layer->positionKeys.removeAt(index);
    if (layer->positionKeys.isEmpty()) { layer->x = position.x(); layer->y = position.y(); }
    emit projectChanged();
}

QVariantMap EditorController::positionAtFrame(const QString &id, int frame) const {
    const int index = m_layerIndices.value(id, -1);
    if (index < 0 || index >= m_project.layers.size()) return {};
    const Layer &layer = m_project.layers.at(index);
    const QPointF point = PositionTrack::evaluate(layer, frameTimeMs(qBound(0, frame, maxFrame())));
    return {{"x", point.x()}, {"y", point.y()}};
}

bool EditorController::allowsTrack(const Layer &layer, const QString &property) {
    if (property.startsWith(QLatin1String("fx/"))) return layer.hasArtwork() && LayerEffects::resolveTrack(layer, property).parameter;
    if (property == "volume") return layer.isMedia() && layer.mediaHasAudio;
    if (property == "pathProgress") return layer.hasArtwork();
    if (property == "drawProgress") return layer.type == "path";
    if (layer.type == "group") return false;
    if (layer.type == "audio") return false;
    if (property == "position" || property == "depth" || property == "rotation") return true;
    if (layer.type == "camera") return property == "fov" || PositionTrack::isCameraEffect(property);
    if (layer.type == "null") return property == "uniformScale";
    return property == "scale" || property == "opacity" || PositionTrack::supportsAppearanceTrack(layer, property);
}

bool EditorController::setAudioMuted(const QString &id, bool muted) {
    const Layer *layer = findLayer(id);
    if (!layer || !layer->isMedia() || !layer->mediaHasAudio || isEffectivelyLocked(*layer) || layer->audioMuted == muted)
        return false;
    remember();
    findLayer(id)->audioMuted = muted;
    notifyLayerUpdate(id);
    return true;
}

bool EditorController::setAudioFades(const QString &id, int fadeInMs, int fadeOutMs) {
    const auto index = m_layerIndices.value(id, -1);
    if (index < 0 || fadeInMs < 0 || fadeInMs > AudioFades::MaxMs || fadeOutMs < 0 || fadeOutMs > AudioFades::MaxMs)
        return false;
    const auto &layer = m_project.layers.at(index);
    if (!layer.isMedia() || !layer.mediaHasAudio || isEffectivelyLocked(layer)) return false;
    const auto fades = fadeInMs || fadeOutMs
        ? AudioFades{fadeInMs, fadeOutMs, layer.startMs - layer.mediaOriginMs, layer.endMs - layer.mediaOriginMs}
        : AudioFades{};
    if (layer.audioFades == fades) return false;
    remember();
    m_project.layers[index].audioFades = fades;
    notifyLayerUpdate(id);
    return true;
}

double EditorController::audioGainAtTime(const QString &id, double timeMs) const {
    const int index = m_layerIndices.value(id, -1);
    if (index < 0) return 1;
    const auto &layer = m_project.layers.at(index);
    return PositionTrack::value(layer, QStringLiteral("volume"), timeMs).x() / 100
        * layer.audioFades.gain(timeMs - layer.mediaOriginMs);
}
const QVector<PositionKeyframe> &EditorController::keysFor(const Layer &layer, const QString &property) {
    if (property == "position") return layer.positionKeys;
    const auto track = layer.animation.constFind(property);
    static const QVector<PositionKeyframe> empty;
    return track == layer.animation.cend() ? empty : track.value();
}
QVector<PositionKeyframe> &EditorController::editKeys(Layer &layer, const QString &property) {
    return property == "position" ? layer.positionKeys : layer.animation[property];
}

QVariantMap EditorController::propertyAtFrame(const QString &id, const QString &property, int frame) const {
    const int index = m_layerIndices.value(id, -1);
    if (index < 0) return {};
    const QPointF value = PositionTrack::value(m_project.layers.at(index), property, frameTimeMs(qBound(0, frame, maxFrame())));
    return {{"x", value.x()}, {"y", value.y()}};
}

QColor EditorController::appearanceColorAtFrame(const QString &id, const QString &property, int frame) const {
    const int index = m_layerIndices.value(id, -1);
    if (index < 0 || !PositionTrack::isAppearanceColor(property)) return {};
    const auto &layer = m_project.layers.at(index);
    return PositionTrack::colorFromValue(PositionTrack::value(layer, property, frameTimeMs(qBound(0, frame, maxFrame()))), true);
}

std::optional<double> EditorController::propertyEditTime(const Layer &layer, const QVector<PositionKeyframe> &keys) const {
    const double time = frameTimeMs(m_currentFrame);
    if (keys.isEmpty()) return time;
    if (time < layer.startMs || time >= layer.endMs) return {};
    const int index = keyIndexAtFrame(layer, keys, m_currentFrame);
    return index >= 0 ? keys.at(index).timeMs : time;
}

void EditorController::writePropertyValue(Layer &layer, const QString &property, double time, const QPointF &value) {
    if (keysFor(layer, property).isEmpty()) PositionTrack::setBase(layer, property, value);
    else PositionTrack::setKey(editKeys(layer, property), time, value);
}

bool EditorController::editAnimatedProperty(const QString &id, const QString &property, double x, double y) {
    Layer *layer = findLayer(id);
    if (!layer || isEffectivelyLocked(*layer) || !allowsTrack(*layer, property)
        || !PositionTrack::validValue(*layer, property, {x, y})) return false;
    const auto time = propertyEditTime(*layer, keysFor(*layer, property));
    const QPointF value(x, y);
    if (!time || PositionTrack::value(*layer, property, *time) == value) return false;
    const auto &keys = keysFor(*layer, property);
    if (!keys.isEmpty() && keyIndexAtFrame(*layer, keys, m_currentFrame) < 0 && !canAddKeyframes(1)) return false;
    const bool changesArtwork = keysFor(*layer, property).isEmpty()
        && (PositionTrack::supportsAppearanceTrack(*layer, property) || property == "scale");
    remember();
    layer = findLayer(id);
    writePropertyValue(*layer, property, *time, value);
    if (changesArtwork) syncArtworkAsset(*layer);
    notifyLayerUpdate(id);
    return true;
}

bool EditorController::hasPropertyKey(const QString &id, const QString &property, int frame, double exactTime) const {
    const int index = m_layerIndices.value(id, -1);
    if (index < 0) return false;
    const Layer &layer = m_project.layers.at(index);
    return keyIndexAtFrame(layer, keysFor(layer, property), frame, exactTime) >= 0;
}

QVariantMap EditorController::propertyKeyValue(const QString &id, const QString &property, int frame, double exactTime) const {
    const auto index = m_layerIndices.value(id, -1);
    if (index < 0) return {};
    const auto &layer = m_project.layers.at(index);
    const auto &keys = keysFor(layer, property);
    const int key = keyIndexAtFrame(layer, keys, frame, exactTime);
    if (key < 0) return {};
    const auto value = keys.at(key).position;
    const bool alpha = PositionTrack::isAppearanceColor(property);
    const auto effect = LayerEffects::resolveTrack(layer, property);
    if (alpha || property == "fogColor" || (effect.parameter && effect.parameter->color))
        return {{"color", PositionTrack::colorFromValue(value, alpha)}, {"alpha", alpha}};
    return {{"x", value.x()}, {"y", value.y()}, {"vector", property == "position" || property == "scale"}};
}

bool EditorController::setPropertyKeyValue(const QString &id, const QString &property, int frame, double exactTime,
                                           const QPointF &value) {
    const auto *layer = findLayer(id);
    if (!layer || isEffectivelyLocked(*layer) || !allowsTrack(*layer, property)
        || !PositionTrack::validValue(*layer, property, value)) return false;
    const auto &keys = keysFor(*layer, property);
    const int key = keyIndexAtFrame(*layer, keys, frame, exactTime);
    if (key < 0) return false;
    if (keys.at(key).position == value) return true;
    remember();
    editKeys(*findLayer(id), property)[key].position = value;
    notifyLayerUpdate(id);
    return true;
}

bool EditorController::setPropertyKeyColor(const QString &id, const QString &property, int frame, double exactTime,
                                           const QColor &color) {
    return color.isValid() && propertyKeyValue(id, property, frame, exactTime).contains("color")
        && setPropertyKeyValue(id, property, frame, exactTime,
            PositionTrack::colorValue(color, PositionTrack::isAppearanceColor(property)));
}

QString EditorController::propertyKeyEasing(const QString &id, const QString &property, int frame, double exactTime) const {
    const int index = m_layerIndices.value(id, -1);
    if (index < 0) return {};
    const Layer &layer = m_project.layers.at(index);
    const auto &track = keysFor(layer, property);
    const int key = keyIndexAtFrame(layer, track, frame, exactTime);
    return key >= 0 ? track.at(key).easing : QString();
}

bool EditorController::setPropertyKeyEasing(const QString &id, const QString &property, int frame, const QString &easing,
                                            double exactTime) {
    Layer *layer = findLayer(id);
    if (!layer || isEffectivelyLocked(*layer) || !allowsTrack(*layer, property) || !PositionTrack::validEasing(easing))
        return false;
    const auto &track = keysFor(*layer, property);
    const int key = keyIndexAtFrame(*layer, track, frame, exactTime);
    if (key < 0) return false;
    if (track.at(key).easing == easing) return true;
    remember();
    editKeys(*findLayer(id), property)[key].easing = easing;
    notifyLayerUpdate(id);
    return true;
}

double EditorController::easingProgress(const QString &easing, double progress) const {
    return PositionTrack::easedProgress(easing, qBound(0.0, progress, 1.0));
}

QVariantList EditorController::easingPresets() const {
    return PositionTrack::easingPresets();
}

QVariantList EditorController::propertyCurveSamples(const QString &id, const QString &property,
                                                     double startMs, double endMs, int steps) const {
    const int index = m_layerIndices.value(id, -1);
    if (index < 0 || !std::isfinite(startMs) || !std::isfinite(endMs)) return {};
    const Layer &layer = m_project.layers.at(index);
    const auto &keys = keysFor(layer, property);
    if (keys.size() < 2 || !allowsTrack(layer, property)) return {};
    startMs = qMax(startMs, double(layer.startMs));
    endMs = qMin(endMs, double(layer.endMs));
    if (startMs >= endMs) return {};

    steps = qBound(2, steps, 512);
    QList<double> times;
    times.reserve(2 * steps + 1);
    for (int i = 0; i <= steps; ++i) times.append(startMs + (endMs - startMs) * i / steps);
    const auto first = std::lower_bound(keys.cbegin(), keys.cend(), startMs,
        [](const PositionKeyframe &key, double time) { return key.timeMs < time; });
    const auto last = std::lower_bound(first, keys.cend(), endMs,
        [](const PositionKeyframe &key, double time) { return key.timeMs < time; });
    // Keep visible corners exact at normal densities. At very dense zoom levels, cap work by pixel width.
    if (last - first <= steps) {
        for (auto key = first; key != last; ++key) times.append(key->timeMs);
        std::sort(times.begin(), times.end());
        times.erase(std::unique(times.begin(), times.end()), times.end());
    }

    const auto effect = LayerEffects::resolveTrack(layer, property);
    const bool withAlpha = PositionTrack::isAppearanceColor(property);
    const bool color = withAlpha || property == "fogColor" || (effect.parameter && effect.parameter->color);
    const bool vector = property == "position" || property == "scale";
    QVariantList samples;
    samples.reserve(times.size());
    for (double time : times) {
        const auto value = PositionTrack::value(layer, property, time);
        QVariantList point{time};
        if (color) {
            const auto rgba = PositionTrack::colorFromValue(value, withAlpha);
            point.append(rgba.red()); point.append(rgba.green()); point.append(rgba.blue());
            if (withAlpha) point.append(rgba.alpha());
        } else {
            point.append(value.x());
            if (vector) point.append(value.y());
        }
        samples.append(QVariant::fromValue(point));
    }
    return samples;
}

bool EditorController::togglePropertyKey(const QString &id, const QString &property, int frame) {
    Layer *layer = findLayer(id);
    const double time = frameTimeMs(frame);
    if (!layer || isEffectivelyLocked(*layer) || !allowsTrack(*layer, property) || frame < 0 || frame > maxFrame()
        || time < layer->startMs || time >= layer->endMs) return false;
    const auto &keys = keysFor(*layer, property);
    const int index = keyIndexAtFrame(*layer, keys, frame);
    const QPointF value = PositionTrack::value(*layer, property, time);
    if (index < 0 && !PositionTrack::validValue(*layer, property, value)) return false;
    if (index < 0 && !canAddKeyframes(1)) return false;
    remember();
    layer = findLayer(id);
    auto &track = editKeys(*layer, property);
    if (index < 0) PositionTrack::setKey(track, time, value);
    else {
        track.removeAt(index);
        if (track.isEmpty()) {
            PositionTrack::setBase(*layer, property, value);
            if (PositionTrack::supportsAppearanceTrack(*layer, property) || property == "scale")
                syncArtworkAsset(*layer);
        }
    }
    emit projectChanged();
    return true;
}

bool EditorController::movePropertyKey(const QString &id, const QString &property, double fromMs, int frame) {
    Layer *layer = findLayer(id);
    const double time = frameTimeMs(frame);
    if (!layer || isEffectivelyLocked(*layer) || !allowsTrack(*layer, property) || frame < 0 || frame > maxFrame()
        || !std::isfinite(fromMs) || fromMs < layer->startMs || fromMs >= layer->endMs
        || time < layer->startMs || time >= layer->endMs) return false;
    const auto &keys = keysFor(*layer, property);
    const int toIndex = keyIndexAtFrame(*layer, keys, frame);
    const auto from = std::lower_bound(keys.cbegin(), keys.cend(), fromMs,
        [](const PositionKeyframe &key, double value) { return key.timeMs < value; });
    if (from == keys.cend() || from->timeMs != fromMs || toIndex >= 0) return false;
    const int index = int(from - keys.cbegin());
    PositionKeyframe moved = *from;
    moved.timeMs = time;
    remember();
    auto &track = editKeys(*findLayer(id), property);
    track.removeAt(index);
    auto target = std::lower_bound(track.begin(), track.end(), time,
        [](const PositionKeyframe &key, double value) { return key.timeMs < value; });
    track.insert(target, moved);
    emit projectChanged();
    return true;
}

bool EditorController::removePropertyKey(const QString &id, const QString &property, int frame, double exactTime) {
    const Layer *layer = findLayer(id);
    if (!layer || isEffectivelyLocked(*layer) || !allowsTrack(*layer, property)) return false;
    const auto &keys = keysFor(*layer, property);
    const int key = keyIndexAtFrame(*layer, keys, frame, exactTime);
    if (key < 0) return false;
    const auto value = keys.at(key).position;
    remember();
    auto &updated = *findLayer(id);
    auto &track = editKeys(updated, property);
    track.removeAt(key);
    if (track.isEmpty()) {
        PositionTrack::setBase(updated, property, value);
        if (PositionTrack::supportsAppearanceTrack(updated, property) || property == "scale")
            syncArtworkAsset(updated);
    }
    notifyLayerUpdate(id);
    return true;
}

bool EditorController::copyPropertyKey(const QString &id, const QString &property, int frame, double exactTime) {
    const int index = m_layerIndices.value(id, -1);
    if (index < 0) return false;
    const Layer &layer = m_project.layers.at(index);
    const auto &keys = keysFor(layer, property);
    const int key = keyIndexAtFrame(layer, keys, frame, exactTime);
    if (key < 0) return false;
    const bool propertyChanged = m_copiedProperty != property;
    m_copiedProperty = property;
    m_copiedKey = keys.at(key);
    if (propertyChanged) emit copiedKeyPropertyChanged();
    return true;
}

bool EditorController::pastePropertyKey(const QString &id, const QString &property, int frame, double exactTime) {
    Layer *layer = findLayer(id);
    const double time = frameTimeMs(frame);
    if (!layer || isEffectivelyLocked(*layer) || property != m_copiedProperty || !allowsTrack(*layer, property)
        || frame < 0 || frame > maxFrame() || time < layer->startMs || time >= layer->endMs) return false;
    const int index = keyIndexAtFrame(*layer, keysFor(*layer, property), frame, exactTime);
    if (exactTime >= 0 && index < 0) return false;
    if (index < 0 && !canAddKeyframes(1)) return false;
    remember();
    auto &track = editKeys(*findLayer(id), property);
    if (index >= 0) { track[index].position = m_copiedKey.position; track[index].easing = m_copiedKey.easing; }
    else {
        const auto target = std::lower_bound(track.begin(), track.end(), time,
            [](const PositionKeyframe &key, double value) { return key.timeMs < value; });
        track.insert(target, PositionKeyframe{time, m_copiedKey.position, m_copiedKey.easing});
    }
    emit projectChanged();
    return true;
}

bool EditorController::takeRecoverySnapshot() {
    if (!m_autoSaveEnabled) return false;
    const bool ok = RecoveryStore::writeSnapshot(QDir(m_recoveryRoot).filePath(m_recoverySession), m_project, &m_error);
    if (ok) m_recoveredRevision = m_editRevision;
    emit projectChanged();
    return ok;
}

QVariantList EditorController::recoveryEntries() const {
    struct Entry { QString path; QDateTime modified; };
    QVector<Entry> entries;
    QDirIterator it(m_recoveryRoot, {QStringLiteral("recovery-*.luma")}, QDir::Files, QDirIterator::Subdirectories);
    while (it.hasNext()) { const QString path = it.next(); entries.append({path, QFileInfo(path).lastModified()}); }
    std::sort(entries.begin(), entries.end(), [](const Entry &a, const Entry &b) { return a.modified > b.modified; });
    QVariantList result;
    for (const Entry &entry : entries) result.append(QVariantMap{{"path", entry.path},
        {"label", entry.modified.toString(QStringLiteral("yyyy-MM-dd hh:mm:ss"))}});
    return result;
}

bool EditorController::restoreRecovery(const QString &path) {
    Project restored;
    if (!ProjectStore::load(path, &restored, &m_error)) { emit projectChanged(); return false; }
    replaceProject(std::move(restored), {}, true, true);
    return true;
}

void EditorController::syncArtworkAsset(const Layer &layer) {
    if (layer.assetId.isEmpty() || layer.hasLinkedFile() || !layer.hasArtwork()) return;
    const auto &assets = std::as_const(m_project.assets);
    const auto found = std::find_if(assets.cbegin(), assets.cend(),
        [&layer](const Layer &asset) { return asset.id == layer.assetId; });
    if (found == assets.cend()) return;
    Layer &asset = m_project.assets[found - assets.cbegin()];
    asset.color = layer.color;
    asset.strokeColor = layer.strokeColor;
    asset.strokeWidth = layer.strokeWidth;
    asset.width = layer.width;
    asset.height = layer.height;
    asset.polygonSides = layer.polygonSides;
    asset.pathPoints = layer.pathPoints;
    asset.pathInHandles = layer.pathInHandles;
    asset.pathOutHandles = layer.pathOutHandles;
    asset.text = layer.text;
    asset.fontSize = layer.fontSize;
    asset.textLayoutSize = layer.textLayoutSize;
    asset.autoTextBounds = layer.autoTextBounds;
    asset.fontFamily = layer.fontFamily;
    asset.letterSpacing = layer.letterSpacing;
    asset.lineSpacing = layer.lineSpacing;
    asset.bitmap = layer.bitmap;
    asset.bitmapBounds = layer.bitmapBounds;
    emit assetsChanged();
}

QVariantList EditorController::assets() const {
    QVariantList result;
    result.reserve(m_project.assets.size());
    for (const Layer &asset : m_project.assets) {
        const bool linkedFile = asset.hasLinkedFile();
        const QString safePath = asset.isMedia() ? MediaSource::identify(asset.sourcePath).path
            : linkedFile ? MediaSafety::localPath(asset.sourcePath) : QString();
        result.append(QVariantMap{{"id", asset.id}, {"name", asset.name}, {"type", asset.type},
            {"color", asset.pathClosed ? asset.color : asset.strokeColor},
            {"isFile", linkedFile}, {"sourceUrl", QUrl::fromLocalFile(safePath)},
            {"previewUrl", asset.type == "video" ? MediaSource::thumbnailUrl(safePath)
                             : asset.isMedia() ? QString() : MediaSafety::previewUrl(safePath, asset.type == "svg")},
            {"missing", linkedFile && (safePath.isEmpty() || !QFileInfo(safePath).isFile())},
            {"brushStroke", asset.brushStroke}, {"polygonSides", asset.polygonSides},
            {"width", asset.width}, {"height", asset.height}, {"pathClosed", asset.pathClosed},
            {"pathPoints", vectorPoints(asset)}, {"strokeColor", asset.strokeColor}, {"strokeWidth", asset.strokeWidth},
            {"text", asset.text}, {"bitmapId", asset.bitmap ? asset.bitmap->id : QString()},
            {"bitmapWidth", asset.bitmap ? asset.bitmap->thumbnail.width() : 0},
            {"bitmapHeight", asset.bitmap ? asset.bitmap->thumbnail.height() : 0}});
    }
    return result;
}

QVariantList EditorController::layers() const {
    if (m_layerCache) return *m_layerCache;
    QVariantList result;
    result.reserve(m_project.layers.size());
    QHash<QPair<QString, QString>, LinkedLayerView> linkedSources;
    for (const auto &layer : m_project.layers) {
        if (!layer.hasLinkedFile()) {
            result.append(layerViewData(layer, {}));
            continue;
        }
        const auto key = qMakePair(layer.type, layer.sourcePath);
        auto source = linkedSources.constFind(key);
        if (source == linkedSources.cend()) source = linkedSources.insert(key, linkedLayerView(layer));
        result.append(layerViewData(layer, source.value()));
    }
    const bool hasMedia = !linkedSources.isEmpty();
    if (!hasMedia || m_continuousEdit) {
        m_layerCache = result;
        m_cacheForMediaGesture = hasMedia;
    }
    return result;
}

EditorController::LinkedLayerView EditorController::linkedLayerView(const Layer &layer) {
    if (!layer.hasLinkedFile()) return {};
    const QString safePath = layer.isMedia() ? MediaSource::identify(layer.sourcePath).path
        : MediaSafety::localPath(layer.sourcePath);
    return {
        QUrl::fromLocalFile(safePath),
        layer.isMedia() ? QString() : MediaSafety::previewUrl(safePath, layer.type == QLatin1String("svg")),
        layer.type == QLatin1String("video") ? MediaSource::thumbnailUrl(safePath) : QString(),
        safePath.isEmpty() || !QFileInfo(safePath).isFile()
    };
}

QVariantMap EditorController::layerViewData(const Layer &layer, const LinkedLayerView &source) const {
    QVariantList keyTimes;
    QVariantMap propertyKeys;
    QVariantList maskPoints;
    for (const QPointF &point : layer.maskPoints) maskPoints.append(QVariantMap{{"x", point.x()}, {"y", point.y()}});
    if (layer.type != "group")
        for (const PositionKeyframe &key : layer.positionKeys) keyTimes.append(key.timeMs);
    propertyKeys.insert("position", keyTimes);
    for (auto track = layer.animation.cbegin(); layer.type != "group" && track != layer.animation.cend(); ++track) {
        QVariantList times;
        for (const auto &key : track.value()) times.append(key.timeMs);
        propertyKeys.insert(track.key(), times);
    }
    return {{"id", layer.id}, {"name", layer.name}, {"type", layer.type}, {"groupId", layer.groupId}, {"parentId", layer.parentId},
        {"trackId", layer.timelineTrackId()}, {"trackName", m_project.trackNames.value(layer.timelineTrackId(), layer.name)},
        {"collapsed", layer.collapsed}, {"hiddenInTimeline", hiddenInTimeline(layer)},
        {"x", layer.x}, {"y", layer.y}, {"width", layer.width}, {"height", layer.height},
        {"hasEditableFill", layer.hasEditableFill()}, {"hasEditableStroke", layer.hasEditableStroke()},
        {"color", layer.color}, {"strokeColor", layer.strokeColor}, {"strokeWidth", layer.strokeWidth}, {"pathClosed", layer.pathClosed}, {"visible", layer.visible}, {"effectiveVisible", isEffectivelyVisible(layer)}, {"locked", isEffectivelyLocked(layer)}, {"ownLocked", layer.locked}, {"rotation", layer.rotation}, {"text", layer.text}, {"fontSize", layer.fontSize}, {"positionKeys", keyTimes},
        {"fontFamily", layer.fontFamily}, {"letterSpacing", layer.letterSpacing}, {"lineSpacing", layer.lineSpacing},
        {"textLayoutSize", layer.textReferenceSize()}, {"autoTextBounds", layer.autoTextBounds},
        {"depth", layer.depth}, {"fov", layer.fov}, {"perspective", layer.perspective},
        {"focusDistance", layer.effects.focusDistance}, {"focusRange", layer.effects.focusRange},
        {"blur", layer.effects.blur}, {"fogStart", layer.effects.fogStart}, {"fogRange", layer.effects.fogRange},
        {"fog", layer.effects.fog}, {"fogColor", layer.effects.fogColor},
        {"anchorX", layer.anchorX * layer.width}, {"anchorY", layer.anchorY * layer.height},
        {"anchorRelativeX", layer.anchorX}, {"anchorRelativeY", layer.anchorY},
        {"maskPoints", maskPoints},
        {"matteId", layer.matteId}, {"matteInverted", layer.matteInverted}, {"matteFeather", layer.matteFeather},
        {"blendMode", layer.blendMode}, {"hasArtwork", layer.hasArtwork()},
        {"pathGuideId", layer.pathGuideId}, {"orientToPath", layer.orientToPath},
        {"layerEffects", LayerEffects::inspectorData(layer)},
        {"vectorBrush", layer.isVectorBrush()},
        {"clippedBrush", layer.isVectorBrush() && (!layer.maskPoints.isEmpty() || !layer.brushSelection.isEmpty() || !layer.brushErasures.isEmpty())},
        {"brushSelection", QVariant::fromValue(layer.brushSelection)},
        {"brushErasures", QVariant::fromValue(layer.brushErasures)},
        {"polygonSides", layer.polygonSides}, {"pathPoints", vectorPoints(layer)},
        {"bitmapId", layer.bitmap ? layer.bitmap->id : QString()}, {"bitmapBounds", layer.bitmapBounds},
        {"propertyKeys", propertyKeys}, {"opacity", layer.opacity},
        {"sourceUrl", source.sourceUrl},
        {"previewUrl", source.previewUrl},
        {"videoThumbnail", source.thumbnailUrl},
        {"isMedia", layer.isMedia()}, {"mediaOriginMs", layer.mediaOriginMs}, {"mediaDurationMs", layer.mediaDurationMs},
        {"mediaHasAudio", layer.mediaHasAudio}, {"audioMuted", layer.audioMuted}, {"volume", layer.volume},
        {"fadeInMs", layer.audioFades.fadeInMs}, {"fadeOutMs", layer.audioFades.fadeOutMs},
        {"missing", source.missing},
        {"startMs", layer.startMs}, {"endMs", layer.endMs}};
}

void EditorController::notifyLayerUpdate(const QString &id) {
    m_changedLayerRow = m_layerIndices.value(id, -1);
    emit projectChanged();
}

Layer *EditorController::findLayer(const QString &id) {
    const int index = m_layerIndices.value(id, -1);
    return index >= 0 && index < m_project.layers.size() ? &m_project.layers[index] : nullptr;
}

const Layer *EditorController::findLayer(const QString &id) const {
    const int index = m_layerIndices.value(id, -1);
    return index >= 0 && index < m_project.layers.size() ? &m_project.layers.at(index) : nullptr;
}

bool EditorController::isEffectivelyLocked(const Layer &layer) const {
    if (layer.locked) return true;
    const int index = m_layerIndices.value(layer.groupId, -1);
    return index >= 0 && index < m_project.layers.size() && m_project.layers.at(index).locked;
}

bool EditorController::isEffectivelyVisible(const Layer &layer) const {
    if (!layer.visible) return false;
    const int index = m_layerIndices.value(layer.groupId, -1);
    return index < 0 || index >= m_project.layers.size() || m_project.layers.at(index).visible;
}

void EditorController::reindexLayers() {
    m_layerIndices.clear();
    m_cameraIndices.clear();
    m_trackRanges.clear();
    for (int i = 0; i < m_project.layers.size(); ++i) {
        const Layer &layer = m_project.layers.at(i);
        m_layerIndices.insert(layer.id, i);
        indexAppendedTrack(i);
    }
    for (int i = 0; i < m_project.layers.size(); ++i)
        if (m_project.layers.at(i).type == QLatin1String("camera") && isEffectivelyVisible(m_project.layers.at(i))) m_cameraIndices.append(i);
    m_project.syncTrackNames();
}

void EditorController::indexAppendedTrack(int layerIndex) {
    const auto &id = m_project.layers.at(layerIndex).timelineTrackId();
    const auto it = m_trackRanges.find(id);
    if (it == m_trackRanges.end()) m_trackRanges.insert(id, {layerIndex, layerIndex + 1});
    else {
        Q_ASSERT(it->end == layerIndex);
        it->end = layerIndex + 1;
    }
}

void EditorController::remember() {
    m_dirty = true;
    ++m_editRevision;
    if (m_continuousEdit && m_continuousRemembered) return;
    if (m_continuousEdit) m_continuousRemembered = true;
    m_undo.append({m_project, m_selectedIds, m_selectedId, m_selectionAnchor});
    if (m_undo.size() > 100) m_undo.removeFirst();
    m_redo.clear();
}

void EditorController::addShape(const QString &type) {
    if (type != QLatin1String("rectangle") && type != QLatin1String("ellipse") && type != QLatin1String("polygon") && type != QLatin1String("path")) return;
    Layer layer;
    layer.type = type;
    layer.color = m_drawingColor;
    layer.strokeColor = m_drawingStrokeColor;
    layer.strokeWidth = m_drawingStrokeWidth;
    const QString name = type == QLatin1String("rectangle") ? QStringLiteral("矩形 ") : type == QLatin1String("ellipse") ? QStringLiteral("圆形 ") : type == QLatin1String("polygon") ? QStringLiteral("多边形 ") : QStringLiteral("矢量路径 ");
    layer.name = name
        + QString::number(m_project.layers.size() + 1);
    layer.x = m_project.width / 2.0;
    layer.y = m_project.height / 2.0;
    if (type == QLatin1String("ellipse")) layer.height = layer.width;
    if (type == QLatin1String("polygon")) layer.height = layer.width;
    if (type == QLatin1String("path")) {
        layer.pathPoints = {{0.5, 0.05}, {0.95, 0.9}, {0.05, 0.9}};
        layer.pathInHandles.resize(3); layer.pathOutHandles.resize(3);
    }
    appendArtwork(std::move(layer));
}

bool EditorController::setLayerStroke(const QString &id, const QColor &color, double width) {
    Layer *layer = findLayer(id);
    const QString colorTrack = QStringLiteral("strokeColor"), widthTrack = QStringLiteral("strokeWidth");
    const QPointF thickness(width, 0);
    if (!layer || isEffectivelyLocked(*layer) || !layer->hasEditableStroke() || !color.isValid()
        || !PositionTrack::validValue(widthTrack, thickness)) return false;
    const auto colorTime = propertyEditTime(*layer, keysFor(*layer, colorTrack));
    const auto widthTime = propertyEditTime(*layer, keysFor(*layer, widthTrack));
    if (!colorTime || !widthTime) return false;
    const auto rgba = PositionTrack::colorValue(color, true);
    const bool colorChanged = PositionTrack::value(*layer, colorTrack, *colorTime) != rgba;
    const bool widthChanged = PositionTrack::value(*layer, widthTrack, *widthTime) != thickness;
    if (!colorChanged && !widthChanged) return false;
    remember();
    layer = findLayer(id);
    if (colorChanged) writePropertyValue(*layer, colorTrack, *colorTime, rgba);
    if (widthChanged) writePropertyValue(*layer, widthTrack, *widthTime, thickness);
    if ((colorChanged && keysFor(*layer, colorTrack).isEmpty()) || (widthChanged && keysFor(*layer, widthTrack).isEmpty()))
        syncArtworkAsset(*layer);
    notifyLayerUpdate(id);
    return true;
}

bool EditorController::setLayerStrokeColor(const QString &id, const QColor &color) {
    if (!color.isValid()) return false;
    const auto rgba = PositionTrack::colorValue(color, true);
    return editAnimatedProperty(id, QStringLiteral("strokeColor"), rgba.x(), rgba.y());
}

bool EditorController::setLayerStrokeWidth(const QString &id, double width) {
    return editAnimatedProperty(id, QStringLiteral("strokeWidth"), width);
}

bool EditorController::createPath(const QVariantList &points, bool closed) {
    return createPathLayer(points, closed, false);
}

bool EditorController::createPathLayer(const QVariantList &points, bool closed, bool brushStroke, const QPolygonF &worldSelection) {
    if (points.size() < (closed ? 3 : 2) || points.size() > 512) return false;
    QVector<QPointF> positions, in, out;
    double minX = std::numeric_limits<double>::max(), minY = minX, maxX = -minX, maxY = -minX;
    for (const QVariant &value : points) {
        const QVariantMap point = value.toMap();
        if (!point.contains("x") || !point.contains("y")) return false;
        const QPointF p(point.value("x").toDouble(), point.value("y").toDouble());
        const QPointF a(point.value("inX", 0).toDouble(), point.value("inY", 0).toDouble());
        const QPointF b(point.value("outX", 0).toDouble(), point.value("outY", 0).toDouble());
        for (const QPointF &v : {p, p + a, p + b}) {
            if (!std::isfinite(v.x()) || !std::isfinite(v.y()) || std::abs(v.x()) > 1000000 || std::abs(v.y()) > 1000000) return false;
            minX = std::min(minX, v.x()); minY = std::min(minY, v.y()); maxX = std::max(maxX, v.x()); maxY = std::max(maxY, v.y());
        }
        positions.append(p); in.append(a); out.append(b);
    }
    const double width = std::max(1.0, maxX - minX), height = std::max(1.0, maxY - minY);
    if (width > 1000000 || height > 1000000) return false;
    Layer layer; layer.type = QStringLiteral("path");
    layer.name = QStringLiteral("矢量路径 ") + QString::number(m_project.layers.size() + 1);
    layer.width = width; layer.height = height; layer.x = minX + width / 2; layer.y = minY + height / 2;
    layer.pathClosed = closed; layer.color = m_drawingColor;
    layer.strokeColor = brushStroke ? m_drawingColor : m_drawingStrokeColor;
    layer.brushStroke = brushStroke;
    layer.strokeWidth = brushStroke ? m_brushWidth : (closed || m_drawingStrokeWidth > 0 ? m_drawingStrokeWidth : 4);
    for (int i = 0; i < positions.size(); ++i) {
        layer.pathPoints.append(QPointF((positions[i].x() - minX) / width, (positions[i].y() - minY) / height));
        layer.pathInHandles.append(QPointF(in[i].x() / width, in[i].y() / height));
        layer.pathOutHandles.append(QPointF(out[i].x() / width, out[i].y() / height));
    }
    if (!worldSelection.isEmpty() && !prepareBrushSelection(layer, worldSelection)) return false;
    appendArtwork(std::move(layer));
    return true;
}

bool EditorController::createBrushStroke(const QVariantList &points) {
    return createPathLayer(points, false, true);
}

std::optional<LayerPlacement> EditorController::canvasToDrawingPlane() const {
    const auto &camera = evaluatedCamera(frameTimeMs(m_currentFrame));
    if (!camera) return LayerPlacement{};
    const QPointF position(camera->x, camera->y);
    const auto projected = Projection::project(m_project.width, m_project.height, *camera, position, 0);
    if (!projected.visible || projected.scale <= 0) return std::nullopt;
    const auto offset = position - Projection::rotate(projected.center / projected.scale, camera->roll);
    const LayerPlacement toWorld{offset, 1 / projected.scale, camera->roll};
    if (!toWorld.valid()) return std::nullopt;
    return toWorld;
}

QVariantMap EditorController::worldFromCanvas(double x, double y) const {
    const auto toWorld = canvasToDrawingPlane();
    if (!toWorld || !std::isfinite(x) || !std::isfinite(y)) return {};
    const auto world = toWorld->map({x, y});
    return {{"x", world.x()}, {"y", world.y()}};
}

bool EditorController::createShapeAtCanvasPosition(const QString &type, double x1, double y1, double x2, double y2) {
    const auto toWorld = canvasToDrawingPlane();
    return toWorld && createDragShape(type, {x1, y1}, {x2, y2}, *toWorld);
}

bool EditorController::createShapeAt(const QString &type, double x1, double y1, double x2, double y2) {
    if (type != QLatin1String("line") && (std::abs(x2 - x1) < 1 || std::abs(y2 - y1) < 1)) return false;
    return createDragShape(type, {x1, y1}, {x2, y2}, {});
}

bool EditorController::createDragShape(const QString &type, QPointF start, QPointF end, const LayerPlacement &toWorld) {
    if (!std::isfinite(start.x()) || !std::isfinite(start.y()) || !std::isfinite(end.x()) || !std::isfinite(end.y())) return false;
    if (type == QLatin1String("line")) {
        const auto a = toWorld.map(start), b = toWorld.map(end);
        return createPath({QVariantMap{{"x", a.x()}, {"y", a.y()}}, QVariantMap{{"x", b.x()}, {"y", b.y()}}}, false);
    }
    if (type != QLatin1String("rectangle") && type != QLatin1String("ellipse") && type != QLatin1String("polygon") && type != QLatin1String("triangle")) return false;
    const double width = std::abs(end.x() - start.x()) * toWorld.scale;
    const double height = std::abs(end.y() - start.y()) * toWorld.scale;
    if (width <= 0 || height <= 0 || width > 1000000 || height > 1000000) return false;
    const auto center = toWorld.map(start + (end - start) / 2);
    if (!std::isfinite(center.x()) || !std::isfinite(center.y())) return false;
    Layer layer;
    layer.type = type == QLatin1String("triangle") ? QStringLiteral("polygon") : type;
    layer.name = (type == QLatin1String("rectangle") ? QStringLiteral("矩形 ") : type == QLatin1String("ellipse") ? QStringLiteral("椭圆 ") : type == QLatin1String("triangle") ? QStringLiteral("三角形 ") : QStringLiteral("多边形 ")) + QString::number(m_project.layers.size() + 1);
    layer.polygonSides = type == QLatin1String("triangle") ? 3 : 5;
    layer.color = m_drawingColor;
    layer.strokeColor = m_drawingStrokeColor;
    layer.strokeWidth = m_drawingStrokeWidth;
    layer.width = width; layer.height = height; layer.x = center.x(); layer.y = center.y();
    layer.rotation = toWorld.angle;
    appendArtwork(std::move(layer));
    return true;
}

bool EditorController::createTextAt(double x, double y) {
    if (!std::isfinite(x) || !std::isfinite(y) || std::abs(x) > 1000000 || std::abs(y) > 1000000) return false;
    Layer layer; layer.type = QStringLiteral("text");
    layer.name = QStringLiteral("文字 ") + QString::number(m_project.layers.size() + 1);
    layer.autoTextBounds = true;
    layer.textLayoutSize = layer.fontSize;
    layer.width = 400;
    layer.height = 120;
    fitTextBounds(layer);
    layer.x = x + layer.width * layer.anchorX;
    layer.y = y + layer.height * layer.anchorY;
    layer.color = m_drawingColor;
    appendArtwork(std::move(layer));
    return true;
}

bool EditorController::sampleDrawingColor(const QImage &image, double x, double y) {
    if (image.isNull() || !std::isfinite(x) || !std::isfinite(y) || x < 0 || y < 0 || x >= 1 || y >= 1) return false;
    const QColor color = image.pixelColor(qBound(0, int(x * image.width()), image.width() - 1), qBound(0, int(y * image.height()), image.height() - 1));
    setDrawingColor(color); return true;
}

bool EditorController::setLayerText(const QString &id, const QString &text, double fontSize) {
    Layer *layer = findLayer(id);
    if (!layer || isEffectivelyLocked(*layer) || layer->type != QLatin1String("text") || text.size() > maximumLayerTextLength() || !std::isfinite(fontSize) || fontSize < 1 || fontSize > 10000 || (layer->text == text && layer->fontSize == fontSize)) return false;
    remember();
    layer = findLayer(id);
    layer->text = text;
    PositionTrack::setBase(*layer, "fontSize", {fontSize, 0});
    fitTextBounds(*layer);
    syncArtworkAsset(*layer);
    notifyLayerUpdate(id);
    return true;
}

bool EditorController::setLayerTextContent(const QString &id, const QString &text) {
    const auto *layer = findLayer(id);
    return layer && setLayerText(id, text, layer->fontSize);
}

bool EditorController::setLayerTypography(const QString &id, const QString &family, double letters, double lines) {
    auto *layer = findLayer(id);
    if (!layer || layer->type != "text" || isEffectivelyLocked(*layer) || family.size() > 256
        || !std::isfinite(letters) || std::abs(letters) > Layer::MaxTextSpacing
        || !std::isfinite(lines) || std::abs(lines) > Layer::MaxTextSpacing
        || (family == layer->fontFamily && letters == layer->letterSpacing && lines == layer->lineSpacing)) return false;
    remember();
    layer = findLayer(id);
    layer->fontFamily = family;
    layer->letterSpacing = letters;
    layer->lineSpacing = lines;
    fitTextBounds(*layer);
    syncArtworkAsset(*layer);
    notifyLayerUpdate(id);
    return true;
}

bool EditorController::setLayerRotation(const QString &id, double rotation) {
    return editAnimatedProperty(id, "rotation", rotation);
}

bool EditorController::setLayerMask(const QString &id, const QVariantList &canvasPoints) {
    Layer *layer = findLayer(id);
    if (!layer || isEffectivelyLocked(*layer) || !layer->hasArtwork() || canvasPoints.size() < 3 || canvasPoints.size() > 2048) return false;
    const QVariantMap projected = projectedLayer(id, m_currentFrame);
    if (!projected.value("visible").toBool()) return false;
    const double scale = projected.value("scale").toDouble();
    const double width = projected.value("width").toDouble(), height = projected.value("height").toDouble();
    if (!std::isfinite(scale) || scale <= 0) return false;
    QTransform transform;
    transform.translate(projected.value("x").toDouble(), projected.value("y").toDouble());
    transform.rotate(projected.value("rotation").toDouble()); transform.scale(scale, scale);
    transform.translate(-layer->anchorX * width, -layer->anchorY * height);
    bool invertible = false;
    const QTransform inverse = transform.inverted(&invertible);
    if (!invertible) return false;
    QVector<QPointF> mask;
    for (const QVariant &value : canvasPoints) {
        const QVariantMap point = value.toMap();
        if (!point.contains("x") || !point.contains("y")) return false;
        const QPointF input(point.value("x").toDouble(), point.value("y").toDouble());
        const QPointF local = inverse.map(input);
        const QPointF p(local.x() / width, local.y() / height);
        if (!std::isfinite(p.x()) || !std::isfinite(p.y()) || std::abs(p.x()) > 10000 || std::abs(p.y()) > 10000) return false;
        mask.append(p);
    }
    if (layer->maskPoints == mask) return false;
    remember(); findLayer(id)->maskPoints = std::move(mask); notifyLayerUpdate(id); return true;
}

bool EditorController::clearLayerMask(const QString &id) {
    Layer *layer = findLayer(id);
    if (!layer || isEffectivelyLocked(*layer) || layer->maskPoints.isEmpty()) return false;
    remember(); findLayer(id)->maskPoints.clear(); notifyLayerUpdate(id); return true;
}

void EditorController::toggleLock(const QString &id) {
    Layer *layer = findLayer(id);
    if (!layer) return;
    remember(); layer = findLayer(id); layer->locked = !layer->locked; emit projectChanged();
}

void EditorController::toggleVisibility(const QString &id) {
    Layer *layer = findLayer(id);
    if (!layer) return;
    remember(); layer = findLayer(id); layer->visible = !layer->visible; reindexLayers(); emit projectChanged();
}

void EditorController::moveLayer(const QString &id, double x, double y) {
    if (editAnimatedProperty(id, "position", x, y)) selectLayer(id);
}

bool EditorController::setLayerGeometry(const QString &id, double x, double y, double width, double height) {
    Layer *layer = findLayer(id);
    if (!layer || isEffectivelyLocked(*layer) || layer->type == QLatin1String("group") || !std::isfinite(x) || !std::isfinite(y) || !std::isfinite(width) || !std::isfinite(height)
        || width <= 0 || height <= 0 || width > 1000000 || height > 1000000) return false;
    const double sceneTimeMs = frameTimeMs(m_currentFrame);
    if (!layer->positionKeys.isEmpty() && (sceneTimeMs < layer->startMs || sceneTimeMs >= layer->endMs)) return false;
    const QPointF size(width, height);
    const bool sizeChanged = PositionTrack::value(*layer, "scale", sceneTimeMs) != size;
    const auto &scaleKeys = keysFor(*layer, "scale");
    if (sizeChanged && !scaleKeys.isEmpty() && (sceneTimeMs < layer->startMs || sceneTimeMs >= layer->endMs)) return false;
    const int positionIndex = keyIndexAtFrame(*layer, m_currentFrame);
    const int scaleIndex = keyIndexAtFrame(*layer, scaleKeys, m_currentFrame);
    const double positionTime = positionIndex >= 0 ? layer->positionKeys.at(positionIndex).timeMs : sceneTimeMs;
    const double scaleTime = scaleIndex >= 0 ? scaleKeys.at(scaleIndex).timeMs : sceneTimeMs;
    const QPointF position(x, y);
    const bool positionChanged = PositionTrack::evaluate(*layer, sceneTimeMs) != position;
    const qsizetype newKeys = (positionChanged && !layer->positionKeys.isEmpty() && positionIndex < 0 ? 1 : 0)
        + (sizeChanged && !scaleKeys.isEmpty() && scaleIndex < 0 ? 1 : 0);
    if (!canAddKeyframes(newKeys)) return false;
    const bool hasScaleAnimation = !scaleKeys.isEmpty();
    if (!positionChanged && !sizeChanged) return false;
    remember();
    layer = findLayer(id);
    if (positionChanged) {
        if (layer->positionKeys.isEmpty()) PositionTrack::setBase(*layer, "position", position);
        else PositionTrack::setKey(*layer, positionTime, position);
    }
    if (sizeChanged) {
        if (hasScaleAnimation) PositionTrack::setKey(editKeys(*layer, "scale"), scaleTime, size);
        else {
            PositionTrack::setBase(*layer, "scale", size);
            syncArtworkAsset(*layer);
        }
    }
    notifyLayerUpdate(id);
    return true;
}

void EditorController::setLayerColor(const QString &id, const QColor &color) {
    Layer *layer = findLayer(id);
    if (!layer || isEffectivelyLocked(*layer) || layer->type == QLatin1String("group") || !color.isValid()) return;
    if (layer->hasEditableFill()) {
        const auto rgba = PositionTrack::colorValue(color, true);
        editAnimatedProperty(id, QStringLiteral("fillColor"), rgba.x(), rgba.y());
        return;
    }
    if (layer->color == color) return;
    remember();
    findLayer(id)->color = color;
    emit projectChanged();
}

void EditorController::undo() {
    if (m_undo.isEmpty()) return;
    m_continuousRemembered = false;
    const double time = double(m_currentFrame) / m_project.fps;
    const int oldFps = m_project.fps, oldDuration = m_project.durationMs;
    m_redo.append({m_project, m_selectedIds, m_selectedId, m_selectionAnchor}); 
    auto state = m_undo.takeLast();
    m_project = std::move(state.project);
    m_selectedIds = state.selection; m_selectedId = state.active; m_selectionAnchor = state.anchor;
    reindexLayers();
    emit assetsChanged();
    pruneSelection();
    if (oldFps != m_project.fps || oldDuration != m_project.durationMs) {
        m_playbackTimer->stop(); m_playing = false;
        m_currentFrame = qBound(0, int(std::round(time * m_project.fps)), maxFrame()); emit playbackChanged();
    }
    ++m_editRevision;
    m_dirty = true; emit projectChanged();
}

void EditorController::redo() {
    if (m_redo.isEmpty()) return;
    m_continuousRemembered = false;
    const double time = double(m_currentFrame) / m_project.fps;
    const int oldFps = m_project.fps, oldDuration = m_project.durationMs;
    m_undo.append({m_project, m_selectedIds, m_selectedId, m_selectionAnchor}); 
    auto state = m_redo.takeLast();
    m_project = std::move(state.project);
    m_selectedIds = state.selection; m_selectedId = state.active; m_selectionAnchor = state.anchor;
    reindexLayers();
    emit assetsChanged();
    pruneSelection();
    if (oldFps != m_project.fps || oldDuration != m_project.durationMs) {
        m_playbackTimer->stop(); m_playing = false;
        m_currentFrame = qBound(0, int(std::round(time * m_project.fps)), maxFrame()); emit playbackChanged();
    }
    ++m_editRevision;
    m_dirty = true; emit projectChanged();
}

void EditorController::newProject() {
    replaceProject(Project{}, {}, false, true);
}

QVariantMap EditorController::defaultProjectSettings() const {
    const Project defaults;
    return {{"width", defaults.width}, {"height", defaults.height}, {"fps", defaults.fps}, {"durationMs", defaults.durationMs}};
}

bool EditorController::createProject(int width, int height, int fps, int durationMs) {
    if (!Project::validSettings(width, height, fps, durationMs)) {
        m_error = QStringLiteral("项目设置超出允许范围。");
        emit projectChanged();
        return false;
    }
    Project project;
    project.width = width;
    project.height = height;
    project.fps = fps;
    project.durationMs = durationMs;
    replaceProject(std::move(project), {}, true, true);
    return true;
}

void EditorController::closeProject() {
    if (m_hasOpenProject) replaceProject(Project{}, {}, false, false);
}

void EditorController::replaceProject(Project project, const QString &path, bool dirty, bool open) {
    m_playbackTimer->stop(); m_playing = false; m_currentFrame = 0;
    m_project = std::move(project);
    m_path = path;
    m_hasOpenProject = open;
    m_dirty = dirty;
    m_error.clear();
    m_continuousEdit = false;
    m_continuousRemembered = false;
    m_cacheForMediaGesture = false;
    m_renderTime = -1;
    reindexLayers(); selectOnly({});
    m_undo.clear(); m_redo.clear();
    m_recoverySession = QUuid::createUuid().toString(QUuid::WithoutBraces);
    m_recoveredRevision.reset();
    emit assetsChanged();
    emit playbackChanged();
    emit projectChanged();
    emit projectReplaced();
}

QVariantList EditorController::recentProjects() const {
    QVariantList result;
    result.reserve(m_recentProjectPaths.size());
    for (const QString &path : m_recentProjectPaths) {
        if (!QDir::isAbsolutePath(path)) continue;
        result.append(QVariantMap{{"name", QFileInfo(path).completeBaseName()},
                                  {"path", QDir::toNativeSeparators(path)}, {"url", QUrl::fromLocalFile(path)}});
    }
    return result;
}

void EditorController::recordRecentProject(const QString &path) {
    const QFileInfo file(path);
    const QString canonical = file.canonicalFilePath();
    const QString entry = canonical.isEmpty() ? file.absoluteFilePath() : canonical;
#ifdef Q_OS_WIN
    constexpr auto comparison = Qt::CaseInsensitive;
#else
    constexpr auto comparison = Qt::CaseSensitive;
#endif
    m_recentProjectPaths.removeIf([&](const QString &previous) { return previous.compare(entry, comparison) == 0; });
    m_recentProjectPaths.prepend(entry);
    if (m_recentProjectPaths.size() > MaxRecentProjects) m_recentProjectPaths.resize(MaxRecentProjects);
    if (m_persistSettings) QSettings().setValue(QLatin1String(RecentProjectsKey), m_recentProjectPaths);
    emit recentProjectsChanged();
}

bool EditorController::save() {
    if (m_path.isEmpty()) return false;
    return saveAs(QUrl::fromLocalFile(m_path));
}

bool EditorController::saveAs(const QUrl &url) {
    if (!m_hasOpenProject) return false;
    if (!url.isLocalFile() || !ProjectStore::save(url.toLocalFile(), m_project, &m_error)) {
        if (m_error.isEmpty()) m_error = QStringLiteral("请选择本地文件");
        emit projectChanged(); return false;
    }
    m_path = url.toLocalFile();
    m_dirty = false;
    m_continuousRemembered = false;
    recordRecentProject(m_path);
    emit projectChanged();
    return true;
}

bool EditorController::openProject(const QUrl &url) {
    Project loaded;
    if (!url.isLocalFile() || !ProjectStore::load(url.toLocalFile(), &loaded, &m_error)) {
        if (m_error.isEmpty()) m_error = QStringLiteral("请选择本地文件");
        emit projectChanged(); return false;
    }
    replaceProject(std::move(loaded), url.toLocalFile(), false, true);
    recordRecentProject(m_path);
    return true;
}
