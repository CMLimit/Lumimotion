#pragma once

#include "project.h"
#include "layerviewmodel.h"
#include "projection.h"
#include <optional>
#include <QObject>
#include <QUrl>
#include <QVariantList>
#include <QVector>
#include <QElapsedTimer>
#include <QHash>
#include <QImage>

class QTimer;
class CursorWarp;
class EditorController : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantList layers READ displayedLayers NOTIFY frameSceneChanged)
    Q_PROPERTY(QAbstractItemModel* layerModel READ layerModel CONSTANT)
    Q_PROPERTY(QAbstractItemModel* timelineModel READ timelineModel CONSTANT)
    Q_PROPERTY(quint64 projectRevision READ projectRevision NOTIFY frameSceneChanged)
    Q_PROPERTY(QString defaultCameraId READ defaultCameraId NOTIFY projectChanged)
    Q_PROPERTY(bool hasCopiedLayerEffects READ hasCopiedLayerEffects NOTIFY copiedLayerEffectsChanged)
    Q_PROPERTY(int maxLayerEffects READ maxLayerEffects CONSTANT)
    Q_PROPERTY(QVariantList assets READ assets NOTIFY assetsChanged)
    Q_PROPERTY(bool dirty READ dirty NOTIFY projectChanged)
    Q_PROPERTY(QString selectedId READ selectedId NOTIFY selectionChanged)
    Q_PROPERTY(QVariant selectedLayerData READ selectedLayerData NOTIFY selectionChanged)
    Q_PROPERTY(QStringList selectedIds READ selectedIds NOTIFY selectionChanged)
    Q_PROPERTY(QString projectName READ projectName NOTIFY projectChanged)
    Q_PROPERTY(bool hasOpenProject READ hasOpenProject NOTIFY projectChanged)
    Q_PROPERTY(QVariantList recentProjects READ recentProjects NOTIFY recentProjectsChanged)
    Q_PROPERTY(int projectWidth READ projectWidth NOTIFY projectChanged)
    Q_PROPERTY(int projectHeight READ projectHeight NOTIFY projectChanged)
    Q_PROPERTY(int maxProjectDurationMs READ maxProjectDurationMs CONSTANT)
    Q_PROPERTY(QString currentPath READ currentPath NOTIFY projectChanged)
    Q_PROPERTY(QString lastError READ lastError NOTIFY projectChanged)
    Q_PROPERTY(bool canUndo READ canUndo NOTIFY projectChanged)
    Q_PROPERTY(bool canRedo READ canRedo NOTIFY projectChanged)
    Q_PROPERTY(bool autoSaveEnabled READ autoSaveEnabled NOTIFY projectChanged)
    Q_PROPERTY(bool packaging READ packaging NOTIFY packageChanged)
    Q_PROPERTY(QString packagedProjectPath READ packagedProjectPath NOTIFY packageChanged)
    Q_PROPERTY(QString packageStatus READ packageStatus NOTIFY packageChanged)
    Q_PROPERTY(int autoSaveMinutes READ autoSaveMinutes NOTIFY projectChanged)
    Q_PROPERTY(int currentFrame READ currentFrame NOTIFY playbackChanged)
    Q_PROPERTY(QString copiedKeyProperty READ copiedKeyProperty NOTIFY copiedKeyPropertyChanged)
    Q_PROPERTY(int copiedKeyframeCount READ copiedKeyframeCount NOTIFY copiedKeyframesChanged)
    Q_PROPERTY(int maxFrame READ maxFrame NOTIFY playbackChanged)
    Q_PROPERTY(int fps READ fps NOTIFY projectChanged)
    Q_PROPERTY(int durationMs READ durationMs NOTIFY projectChanged)
    Q_PROPERTY(QVariantList beatMarkers READ beatMarkers NOTIFY projectChanged)
    Q_PROPERTY(bool playing READ playing NOTIFY playbackChanged)
    Q_PROPERTY(double previewTimeMs READ previewTimeMs NOTIFY playbackChanged)
    Q_PROPERTY(QObject* cursorWarp READ cursorWarp CONSTANT)
    Q_PROPERTY(QColor drawingColor READ drawingColor WRITE setDrawingColor NOTIFY drawingSettingsChanged)
    Q_PROPERTY(QColor drawingStrokeColor READ drawingStrokeColor WRITE setDrawingStrokeColor NOTIFY drawingSettingsChanged)
    Q_PROPERTY(double drawingStrokeWidth READ drawingStrokeWidth WRITE setDrawingStrokeWidth NOTIFY drawingSettingsChanged)
    Q_PROPERTY(int brushWidth READ brushWidth WRITE setBrushWidth NOTIFY drawingSettingsChanged)
    Q_PROPERTY(int maximumLayerTextLength READ maximumLayerTextLength CONSTANT)
public:
    explicit EditorController(QObject *parent = nullptr, const QString &recoveryRoot = {});
    QVariantList layers() const;
    QVariantList displayedLayers() const { return m_layerView.rows(); }
    QVariant selectedLayerData() const { return m_layerView.rows().value(m_layerIndices.value(m_selectedId, -1)); }
    QAbstractItemModel *layerModel() { return &m_layerView; }
    QAbstractItemModel *timelineModel() { return &m_timelineView; }
    Q_INVOKABLE QVariantList timelineRows() const { return m_timelineView.rows(); }
    Q_INVOKABLE QVariantMap groupSummary(const QString &id) const { return m_groupSummaries.value(id); }
    Q_INVOKABLE int adjacentKeyframe(int frame, bool forward) const;
    QStringList selectedIds() const { return m_selectedIds; }
    quint64 projectRevision() const { return m_projectRevision; }
    QString defaultCameraId() const { return m_project.defaultCameraId; }
    double previewTimeMs() const;
    void setRenderTime(double timeMs);
    QVector<Layer> visibleMediaClips() const;
    bool isLinkedSourcePath(const QString &path) const;
    QString missingSourceForExport(bool includeAudio, std::optional<double> stillTime = {}) const;
    bool requiresShaderRendering() const;
    QVariantList assets() const;
    bool dirty() const { return m_dirty; }
    bool packaging() const { return m_packaging; }
    QString packagedProjectPath() const { return m_packagedProjectPath; }
    QString packageStatus() const { return m_packageStatus; }
    QString selectedId() const { return m_selectedId; }
    QString projectName() const { return m_project.name; }
    bool hasOpenProject() const { return m_hasOpenProject; }
    QVariantList recentProjects() const;
    int projectWidth() const { return m_project.width; }
    int projectHeight() const { return m_project.height; }
    int maxProjectDurationMs() const { return Project::MaxDurationMs; }
    QString currentPath() const { return m_path; }
    QString lastError() const { return m_error; }
    bool canUndo() const { return !m_undo.isEmpty(); }
    bool canRedo() const { return !m_redo.isEmpty(); }
    bool autoSaveEnabled() const { return m_autoSaveEnabled; }
    int autoSaveMinutes() const { return m_autoSaveMinutes; }
    int currentFrame() const { return m_currentFrame; }
    QString copiedKeyProperty() const { return m_copiedProperty; }
    int copiedKeyframeCount() const;
    int maxFrame() const;
    int fps() const { return m_project.fps; }
    int durationMs() const { return m_project.durationMs; }
    QVariantList beatMarkers() const;
    bool playing() const { return m_playing; }
    QObject *cursorWarp() const;
    QColor drawingColor() const { return m_drawingColor; }
    QColor drawingStrokeColor() const { return m_drawingStrokeColor; }
    double drawingStrokeWidth() const { return m_drawingStrokeWidth; }
    int brushWidth() const { return m_brushWidth; }
    static constexpr int maximumLayerTextLength() { return 100000; }
    void setDrawingColor(const QColor &color);
    void setDrawingStrokeColor(const QColor &color);
    void setDrawingStrokeWidth(double width);
    void setBrushWidth(int width);
    Q_INVOKABLE void beginContinuousEdit();
    Q_INVOKABLE void endContinuousEdit();
    Q_INVOKABLE void addShape(const QString &type);
    Q_INVOKABLE bool createPath(const QVariantList &points, bool closed);
    Q_INVOKABLE bool createBrushStroke(const QVariantList &points);
    Q_INVOKABLE bool createClippedBrushStroke(const QVariantList &points, const QVariantList &selection);
    Q_INVOKABLE bool eraseBrushSegment(const QString &id, QPointF from, QPointF to, double radius, const QVariantList &selection);
    Q_INVOKABLE QString clippedBrushOutline(const QString &id, double width, double height, double strokeWidth,
                                            const QVariantList &editedPoints, double progress) const;
    Q_INVOKABLE QString partialVectorOutline(const QString &id, double width, double height,
                                              const QVariantList &editedPoints, double progress) const;
    Q_INVOKABLE QVariantList layerPathGuideOptions(const QString &id) const;
    Q_INVOKABLE bool setLayerPathGuide(const QString &id, const QString &guideId, bool orient);
    Q_INVOKABLE bool eraseBrushAt(double x, double y, double radius);
    Q_INVOKABLE bool createShapeAt(const QString &type, double x1, double y1, double x2, double y2);
    Q_INVOKABLE bool createShapeAtCanvasPosition(const QString &type, double x1, double y1, double x2, double y2);
    Q_INVOKABLE bool createTextAt(double x, double y);
    Q_INVOKABLE bool sampleDrawingColor(const QImage &image, double x, double y);
    Q_INVOKABLE bool setLayerText(const QString &id, const QString &text, double fontSize);
    Q_INVOKABLE bool setLayerTextContent(const QString &id, const QString &text);
    Q_INVOKABLE bool setLayerTypography(const QString &id, const QString &family, double letters, double lines);
    Q_INVOKABLE bool setLayerRotation(const QString &id, double rotation);
    Q_INVOKABLE bool setLayerMask(const QString &id, const QVariantList &canvasPoints);
    Q_INVOKABLE bool clearLayerMask(const QString &id);
    Q_INVOKABLE QVariantList layerMatteOptions(const QString &id) const;
    Q_INVOKABLE bool setLayerMatte(const QString &id, const QString &sourceId, bool inverted, double feather);
    Q_INVOKABLE bool setLayerBlendMode(const QString &id, int mode);
    Q_INVOKABLE QVariantList layerEffectCatalog() const;
    Q_INVOKABLE QString addLayerEffect(const QString &id, const QString &type);
    Q_INVOKABLE bool setLayerEffectEnabled(const QString &id, const QString &effectId, bool enabled);
    Q_INVOKABLE bool moveLayerEffect(const QString &id, const QString &effectId, int delta);
    Q_INVOKABLE bool removeLayerEffect(const QString &id, const QString &effectId);
    Q_INVOKABLE bool copyLayerEffects(const QString &id, const QString &effectId);
    Q_INVOKABLE bool pasteLayerEffects(const QString &id);
    Q_INVOKABLE bool duplicateLayerEffect(const QString &id, const QString &effectId);
    Q_INVOKABLE bool setLayerEffectColor(const QString &id, const QString &property, const QColor &color);
    bool hasCopiedLayerEffects() const { return !m_effectClipboard.effects.isEmpty(); }
    int maxLayerEffects() const { return Layer::MaxLayerEffects; }
    Q_INVOKABLE void toggleLock(const QString &id);
    Q_INVOKABLE bool createGroupForSelected();
    Q_INVOKABLE bool createGroupForLayer(const QString &id);
    Q_INVOKABLE bool setLayerGroup(const QString &id, const QString &groupId);
    Q_INVOKABLE bool setTrackGroup(const QString &trackId, const QString &groupId);
    Q_INVOKABLE bool ungroup(const QString &groupId);
    Q_INVOKABLE QVariantMap worldFromCanvas(double x, double y) const;
    Q_INVOKABLE bool setLayerStroke(const QString &id, const QColor &color, double width);
    Q_INVOKABLE bool setLayerStrokeColor(const QString &id, const QColor &color);
    Q_INVOKABLE bool setLayerStrokeWidth(const QString &id, double width);
    Q_INVOKABLE void addCamera();
    Q_INVOKABLE void addNullObject();
    Q_INVOKABLE QVariantList layerParentOptions(const QString &id) const;
    Q_INVOKABLE bool setLayerParent(const QString &id, const QString &parentId);
    Q_INVOKABLE bool addImage(const QUrl &url);
    Q_INVOKABLE bool rasterizeImage(const QString &id);
    Q_INVOKABLE QImage bitmapImage(const QString &id) const;
    Q_INVOKABLE QImage bitmapThumbnail(const QString &assetId) const;
    Q_INVOKABLE QString bitmapSelectionTarget(const QVariantList &points) const;
    Q_INVOKABLE QVariantMap bitmapSelectionPreview(const QString &id, const QVariantList &points);
    Q_INVOKABLE QImage bitmapSelectionPreviewImage(bool floating) const;
    Q_INVOKABLE void clearBitmapSelectionPreview();
    Q_INVOKABLE bool moveBitmapSelection(const QString &id, const QVariantList &points, double dx, double dy);
    Q_INVOKABLE bool deleteBitmapSelection(const QString &id, const QVariantList &points);
    Q_INVOKABLE bool addSvg(const QUrl &url);
    Q_INVOKABLE bool addMedia(const QUrl &url);
    Q_INVOKABLE bool addAssetToCanvas(const QString &id);
    Q_INVOKABLE bool addAssetAtCanvasPosition(const QString &id, double x, double y);
    Q_INVOKABLE bool addAssetToTimeline(const QString &id, int frame);
    Q_INVOKABLE bool addAssetToTrack(const QString &id, int frame, const QString &trackId);
    Q_INVOKABLE bool removeAsset(const QString &id);
    Q_INVOKABLE bool convertSvgToPath(const QString &id);
    Q_INVOKABLE bool relinkImage(const QString &id, const QUrl &url, bool fromLibrary = false);
    Q_INVOKABLE bool relinkMedia(const QString &id, const QUrl &url, bool fromLibrary);
    Q_INVOKABLE bool packageProject(const QUrl &parentFolder);
    Q_INVOKABLE bool setLayerTiming(const QString &id, int startMs, int endMs);
    Q_INVOKABLE bool setAudioMuted(const QString &id, bool muted);
    Q_INVOKABLE bool setAudioFades(const QString &id, int fadeInMs, int fadeOutMs);
    Q_INVOKABLE bool detachVideoAudio(const QString &id);
    Q_INVOKABLE double audioGainAtTime(const QString &id, double timeMs) const;
    Q_INVOKABLE bool moveLayerInTime(const QString &id, int startMs);
    Q_INVOKABLE QVariantMap clipTrimBounds(const QString &clipId) const;
    Q_INVOKABLE bool canPlaceClipOnTrack(const QString &clipId, const QString &trackId, int startMs) const;
    Q_INVOKABLE int timelineDropStart(const QString &clipId, const QString &trackId, int desiredMs, int approach) const;
    Q_INVOKABLE bool moveClipToTrack(const QString &clipId, const QString &trackId, int startMs);
    Q_INVOKABLE bool separateClipTrack(const QString &clipId);
    Q_INVOKABLE bool canSplitLayer(const QString &id, int frame) const;
    Q_INVOKABLE bool splitLayer(const QString &id, int frame);
    Q_INVOKABLE bool splitSelectedLayer();
    Q_INVOKABLE bool configureProject(int width, int height, int fps, int durationMs);
    Q_INVOKABLE bool addBeatMarker();
    Q_INVOKABLE bool removeBeatMarker(int timeMs);
    Q_INVOKABLE bool moveBeatMarker(int timeMs, int frame);
    Q_INVOKABLE bool setPolygonSides(const QString &id, int sides);
    Q_INVOKABLE bool setVectorPoint(const QString &id, int index, double x, double y);
    Q_INVOKABLE bool setVectorHandle(const QString &id, int index, bool incoming, double x, double y);
    Q_INVOKABLE bool setVectorSmooth(const QString &id, int index, bool smooth);
    Q_INVOKABLE bool insertVectorPoint(const QString &id, int afterIndex);
    Q_INVOKABLE bool removeVectorPoint(const QString &id, int index);
    Q_INVOKABLE bool setLayerAnchor(const QString &id, double x, double y);
    Q_INVOKABLE void setLayerDepth(const QString &id, double depth);
    Q_INVOKABLE void setCameraFov(const QString &id, double fov);
    Q_INVOKABLE void setCameraPerspective(const QString &id, bool perspective);
    Q_INVOKABLE QVariantMap projectedLayer(const QString &id, int frame) const;
    QVariantMap projectedLayerAtTime(const QString &id, double time, bool includeLayerEffects = true) const;
    Q_INVOKABLE QVariantMap previewLayer(const QString &id) const;
    Q_INVOKABLE void selectLayer(const QString &id);
    Q_INVOKABLE void selectAllLayers();
    Q_INVOKABLE void selectLayerRow(const QString &id, bool toggle, bool range);
    Q_INVOKABLE void selectTrackRow(const QString &trackId, bool toggle, bool range);
    Q_INVOKABLE void selectTracksForContext(const QString &trackId);
    Q_INVOKABLE void toggleTrackLock(const QString &trackId);
    Q_INVOKABLE void toggleTrackVisibility(const QString &trackId);
    Q_INVOKABLE bool renameLayer(const QString &id, const QString &name);
    Q_INVOKABLE bool renameTrack(const QString &trackId, const QString &name);
    Q_INVOKABLE bool reorderSelectedLayers(const QString &targetId, bool after);
    Q_INVOKABLE bool reorderSelectedTimelineRows(const QString &targetId, bool after);
    Q_INVOKABLE bool duplicateSelectedLayers();
    Q_INVOKABLE bool setGroupCollapsed(const QString &id, bool collapsed);
    Q_INVOKABLE QVariantMap layerDeltaFromCanvas(const QString &id, double x, double y, double scale) const;
    Q_INVOKABLE void removeSelected();
    Q_INVOKABLE void toggleVisibility(const QString &id);
    Q_INVOKABLE void moveLayer(const QString &id, double x, double y);
    Q_INVOKABLE bool setLayerGeometry(const QString &id, double x, double y, double width, double height);
    Q_INVOKABLE void setLayerColor(const QString &id, const QColor &color);
    Q_INVOKABLE void undo();
    Q_INVOKABLE void redo();
    Q_INVOKABLE void newProject();
    Q_INVOKABLE QVariantMap defaultProjectSettings() const;
    Q_INVOKABLE bool createProject(int width, int height, int fps, int durationMs);
    Q_INVOKABLE void closeProject();
    Q_INVOKABLE bool save();
    Q_INVOKABLE bool saveAs(const QUrl &url);
    Q_INVOKABLE bool openProject(const QUrl &url);
    Q_INVOKABLE bool takeRecoverySnapshot();
    Q_INVOKABLE QVariantList recoveryEntries() const;
    Q_INVOKABLE bool restoreRecovery(const QString &path);
    Q_INVOKABLE void configureAutoSave(bool enabled, int minutes);
    Q_INVOKABLE void seekFrame(int frame);
    Q_INVOKABLE void togglePlayback();
    Q_INVOKABLE void addPositionKeyframe();
    Q_INVOKABLE void removePositionKeyframe();
    Q_INVOKABLE bool hasPositionKeyframe(const QString &id, int frame) const;
    Q_INVOKABLE QString positionKeyEasing(const QString &id, int frame) const;
    Q_INVOKABLE bool setPositionKeyEasing(const QString &id, int frame, const QString &easing);
    Q_INVOKABLE QVariantMap positionAtFrame(const QString &id, int frame) const;
    Q_INVOKABLE QVariantMap propertyAtFrame(const QString &id, const QString &property, int frame) const;
    Q_INVOKABLE bool editAnimatedProperty(const QString &id, const QString &property, double x, double y = 0);
    Q_INVOKABLE bool togglePropertyKey(const QString &id, const QString &property, int frame);
    Q_INVOKABLE bool removePropertyKey(const QString &id, const QString &property, int frame, double exactTime = -1);
    Q_INVOKABLE bool movePropertyKey(const QString &id, const QString &property, double fromMs, int frame);
    Q_INVOKABLE bool copyPropertyKey(const QString &id, const QString &property, int frame, double exactTime = -1);
    Q_INVOKABLE bool pastePropertyKey(const QString &id, const QString &property, int frame, double exactTime = -1);
    Q_INVOKABLE bool hasPropertyKey(const QString &id, const QString &property, int frame, double exactTime = -1) const;
    Q_INVOKABLE QVariantMap propertyKeyValue(const QString &id, const QString &property, int frame, double exactTime) const;
    Q_INVOKABLE bool setPropertyKeyValue(const QString &id, const QString &property, int frame, double exactTime,
                                        const QPointF &value);
    Q_INVOKABLE bool setPropertyKeyColor(const QString &id, const QString &property, int frame, double exactTime,
                                        const QColor &color);
    Q_INVOKABLE QString propertyKeyEasing(const QString &id, const QString &property, int frame, double exactTime = -1) const;
    Q_INVOKABLE bool setPropertyKeyEasing(const QString &id, const QString &property, int frame, const QString &easing,
                                          double exactTime = -1);
    Q_INVOKABLE QVariantMap moveKeyframes(const QVariantList &keys, int frameDelta);
    Q_INVOKABLE bool copyKeyframes(const QVariantList &keys);
    Q_INVOKABLE QVariantMap pasteKeyframes(int anchorFrame);
    Q_INVOKABLE double easingProgress(const QString &easing, double progress) const;
    Q_INVOKABLE QVariantList easingPresets() const;
    Q_INVOKABLE QVariantList easingBezierSegments(const QString &easing) const;
    Q_INVOKABLE QString encodeBezierEasing(const QVariantList &segments) const;
    Q_INVOKABLE QString editableBezierEasing(const QString &easing, double insertAt = -1) const;
    Q_INVOKABLE QVariantList propertyCurveSamples(const QString &id, const QString &property,
                                                   double startMs, double endMs, int steps) const;
    Q_INVOKABLE QVariantMap activeCameraAtFrame(int frame) const;
    Q_INVOKABLE bool setDefaultCamera(const QString &id);
    Q_INVOKABLE QColor fogColorAtFrame(const QString &id, int frame) const;
    Q_INVOKABLE QColor appearanceColorAtFrame(const QString &id, const QString &property, int frame) const;
    Q_INVOKABLE bool startCameraHere(const QString &id);
    Q_INVOKABLE QVariantMap worldDeltaFromCanvas(double x, double y, double depthScale) const;
    Q_INVOKABLE bool setCameraEffect(const QString &id, const QString &key, double value);
    Q_INVOKABLE bool setFogColor(const QString &id, const QColor &color);
signals:
    void copiedLayerEffectsChanged();
    void copiedKeyframesChanged();
    void projectReplaced();
    void packageChanged();
    void recentProjectsChanged();
    void copiedKeyPropertyChanged();
    void drawingSettingsChanged();
    void assetsChanged();
    void projectChanged();
    void editRejected(const QString &message);
    void frameSceneChanged();
    void selectionChanged();
    void autoSaveFailed();
    void mediaImportFailed();
    void playbackChanged();
private:
    void replaceProject(Project project, const QString &path, bool dirty, bool open);
    void recordRecentProject(const QString &path);
    struct TrackRange { int first = -1; int end = -1; };
    void appendArtwork(Layer layer, bool registerAsAsset = true, int insertIndex = -1);
    bool readLinkedArtwork(const QUrl &url, const QString &type, Layer &layer);
    bool placeAsset(const QString &id, const QPointF &center, int startMs = 0, const QString &trackId = {});
    bool createPathLayer(const QVariantList &points, bool closed, bool brushStroke, const QPolygonF &worldSelection = {});
    bool prepareBrushSelection(Layer &layer, const QPolygonF &worldSelection) const;
    std::optional<LayerPlacement> canvasToDrawingPlane() const;
    bool createDragShape(const QString &type, QPointF start, QPointF end, const LayerPlacement &toWorld);
    void remember();
    void notifyLayerUpdate(const QString &id);
    struct LinkedLayerView {
        QUrl sourceUrl;
        QString previewUrl;
        QString thumbnailUrl;
        bool missing = false;
    };
    static LinkedLayerView linkedLayerView(const Layer &layer);
    QVariantMap layerViewData(const Layer &layer, const LinkedLayerView &source) const;
    void syncArtworkAsset(const Layer &layer);
    bool editBitmapSelection(const QString &id, const QVariantList &points, std::optional<QPointF> offset);
    QVariantMap timelineRow(const QVariantList &layers, TrackRange range) const;
    void refreshTimelineRows(const QVariantList &layers);
    void updateTimelineRow(const QVariantList &layers, const Layer &layer);
    bool isCompatibleTrack(const Layer &clip, TrackRange target) const;
    bool setClipGroups(const QVector<int> &indices, const QString &groupId);
    bool canUseTrackTime(TrackRange target, const QString &ignore, int startMs, int endMs) const;
    void shiftClipInTime(Layer &layer, int startMs) const;
    int movedClipEnd(const Layer &layer, int startMs) const;
    bool canAddKeyframes(qsizetype count);
    bool rejectAnimatedGroupChange(const QString &groupId);
    void indexAppendedTrack(int layerIndex);
    void reindexLayers();
    LayerPlacement placementFor(const Layer &layer, double timeMs) const;
    LayerPlacement groupedPlacement(const Layer &layer, double timeMs) const;
    LayerPlacement parentPose(const QString &id, double timeMs) const;
    void detachChildrenOf(const QSet<QString> &ids);
    void clearMatteReferencesTo(const QSet<QString> &ids);
    void clearPathReferencesTo(const QSet<QString> &ids);
    struct EffectClipboard {
        int startMs = 0;
        QVector<LayerEffect> effects;
        QMap<QString, QVector<PositionKeyframe>> keys;
    };
    EffectClipboard effectSnapshot(const QString &id, const QString &effectId) const;
    bool insertLayerEffects(const QString &id, const EffectClipboard &snapshot, int insertion = -1);
    EffectClipboard m_effectClipboard;
    void selectOnly(const QString &id);
    void pruneSelection();
    bool groupLayers(const QStringList &ids);
    bool hiddenInTimeline(const Layer &layer) const;
    double frameTimeMs(int frame) const;
    qint64 firstFrameAtOrAfter(int timeMs) const;
    int keyIndexAtFrame(const Layer &layer, int frame) const;
    int keyIndexAtFrame(const Layer &layer, const QVector<PositionKeyframe> &keys, int frame, double exactTime = -1) const;
    static bool allowsTrack(const Layer &layer, const QString &property);
    static const QVector<PositionKeyframe> &keysFor(const Layer &layer, const QString &property);
    std::optional<double> propertyEditTime(const Layer &layer, const QVector<PositionKeyframe> &keys) const;
    static void writePropertyValue(Layer &layer, const QString &property, double time, const QPointF &value);
    static QVector<PositionKeyframe> &editKeys(Layer &layer, const QString &property);
    struct KeyframeEntry {
        QString layerId;
        QString property;
        PositionKeyframe key;
    };
    QVector<KeyframeEntry> selectedKeyframes(const QVariantList &selection) const;
    QVariantMap applyKeyframes(const QVector<KeyframeEntry> &entries, double origin, double target, bool move);
    Layer *findLayer(const QString &id);
    const Layer *findLayer(const QString &id) const;
    bool isEffectivelyLocked(const Layer &layer) const;
    bool isEffectivelyVisible(const Layer &layer) const;
    const Layer *activeCamera(double timeMs) const;
    CameraPose cameraPoseAt(const Layer &camera, double timeMs) const;
    const std::optional<CameraPose> &evaluatedCamera(double timeMs) const;
    struct LayerGeometry {
        QPointF local;
        QPointF world;
        QPointF size;
        ProjectionResult projected;
        double depth;
        double rotation;
        double roll;
    };
    LayerGeometry layerGeometryAt(const Layer &layer, double time, const std::optional<CameraPose> &camera) const;
    struct PathPose { QPointF point; double angle = 0; };
    std::optional<PathPose> pathPoseAt(const Layer &layer, double time) const;
    QVariantMap motionBlurData(const Layer &layer, double time, const LayerGeometry &geometry, double shutter,
        const QVector<const LayerEffect *> &shakes, const QPointF &shakeOffset) const;
    Project m_project;
    QHash<QString, int> m_layerIndices;
    QHash<QString, TrackRange> m_trackRanges;
    QHash<QString, int> m_timelineRows;
    QHash<QString, QVariantMap> m_groupSummaries;
    mutable QVector<int> m_navigationKeyframes;
    mutable QStringList m_navigationSelection;
    mutable quint64 m_navigationRevision = 0;
    QVector<int> m_cameraIndices;
    struct EditState { Project project; QStringList selection; QString active; QString anchor; };
    QVector<EditState> m_undo;
    QVector<EditState> m_redo;
    QString m_selectedId;
    QStringList m_selectedIds;
    QString m_selectionAnchor;
    QString m_path;
    bool m_hasOpenProject = true;
    QStringList m_recentProjectPaths;
    QString m_error;
    QString m_recoveryRoot;
    QString m_recoverySession;
    bool m_dirty = false;
    bool m_recoveryBusy = false;
    bool m_packaging = false;
    QString m_packagedProjectPath, m_packageStatus;
    quint64 m_editRevision = 0;
    std::optional<quint64> m_recoveredRevision;
    bool m_autoSaveEnabled = true;
    int m_autoSaveMinutes = 2;
    bool m_persistSettings = false;
    QTimer *m_recoveryTimer = nullptr;
    QTimer *m_playbackTimer = nullptr;
    QElapsedTimer m_playbackClock;
    int m_playbackStartFrame = 0;
    int m_currentFrame = 0;
    bool m_playing = false;
    bool m_continuousEdit = false;
    bool m_continuousRemembered = false;
    CursorWarp *m_cursorWarp = nullptr;
    QColor m_drawingColor = QColor(QStringLiteral("#55dcc1"));
    QColor m_drawingStrokeColor = QColor(QStringLiteral("#1f806e"));
    QImage m_bitmapPreviewRemaining;
    QImage m_bitmapPreviewFloating;
    double m_drawingStrokeWidth = 0;
    int m_brushWidth = 8;
    QString m_copiedProperty;
    PositionKeyframe m_copiedKey;
    QVector<KeyframeEntry> m_copiedKeyframes;
    mutable double m_cameraCacheTime = -1;
    mutable double m_parentPoseTime = -1;
    mutable QHash<QString, LayerPlacement> m_parentPoses;
    mutable std::optional<CameraPose> m_cameraCache;
    mutable std::optional<QVariantList> m_layerCache;
    mutable bool m_cacheForMediaGesture = false;
    LayerViewModel m_layerView;
    LayerViewModel m_timelineView;
    quint64 m_projectRevision = 0;
    int m_changedLayerRow = -1;
    double m_renderTime = -1;
};
