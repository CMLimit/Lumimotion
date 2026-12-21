#include <QtTest>
#include <QFile>
#include <QTemporaryDir>
#include <QTimer>
#include <QDataStream>
#include <QSettings>
#include <QScopeGuard>
#include <QStandardPaths>
#include <functional>

#include "core/projectstore.h"
#include "core/editorcontroller.h"
#include "core/recoverystore.h"
#include "core/positiontrack.h"
#include "core/projection.h"
#include "core/mediasafety.h"

static bool openWithLegacyGroup(EditorController &editor, const QTemporaryDir &dir, const QString &id,
                                const std::function<void(Layer &)> &configure) {
    const auto path = dir.filePath("legacy-group-fixture.luma");
    const auto url = QUrl::fromLocalFile(path);
    Project project;
    if (!editor.saveAs(url) || !ProjectStore::load(path, &project)) return false;
    for (auto &layer : project.layers) {
        if (layer.id != id || layer.type != "group") continue;
        configure(layer);
        return ProjectStore::save(path, project) && editor.openProject(url);
    }
    return false;
}

class ProjectTests : public QObject {
    Q_OBJECT
private slots:
    void projectRoundTripPreservesLayerAndCanvas();
    void invalidFileDoesNotReplaceOpenProject();
    void recentProjectsPersistAndDeduplicate();
    void addingAndMovingShapesCanBeUndone();
    void editingCanBeSavedAndOpened();
    void recoveryKeepsIndependentOlderVersions();
    void recoveryRestoresEditsWithoutOverwritingOriginal();
    void autoSaveCanBeDisabledAndEnabled();
    void timerWritesRecoveryInBackground();
    void timerPreservesDistinctRecoveryVersions();
    void geometryAndColorCanBeEditedAndUndone();
    void playheadSeeksAndPlaysWithoutChangingProject();
    void positionKeyframesInterpolateAndHold();
    void editingPositionAcrossTimeCreatesPlayableKeyframes();
    void perspectiveMovesDistantLayersLessThanNearLayers();
    void cameraAndDepthAffectPreviewAndSurviveSaving();
    void removingLastPositionKeyframeKeepsCurrentPosition();
    void movingLayerNotifiesViewsOnce();
    void insertingAndRemovingLayersPreservesExistingModelIndices();
    void missingImageCanBeRelinkedWithoutLosingEdits();
    void relinkingRestoredOriginalPathRefreshesViews();
    void layerTimingLimitsVisibilityAndSurvivesReopening();
    void aSingleFrameLayerIsAllowed();
    void splitClipsShareOneTrackAndKeepTheirBoundary();
    void trackNamesSurviveClipChangesAndProjectReopen();
    void groupingTrackKeepsAllItsClipsOnOneTrack();
    void trackDropResolvesCollisionsAndKeepsAnimation();
    void trackOperationsKeepMembersTogether();
    void legacyTimelineRowsAndInvalidTracks();
    void easingChangesTheIntervalLeadingToAKeyframe();
    void easingEditsCanBeUndone();
    void trimmingKeepsHiddenKeysAndEasing();
    void legacyLayerTimingKeepsItsAnimation();
    void deletingAssetPreservesUnrelatedSameNamedShape();
    void projectSettingsPreserveContentAndUndo();
    void beatMarkerEditsFollowPlayheadAndUndo();
    void beatMarkersKeepTheirTimeAcrossFpsChanges();
    void beatMarkersSurviveSaveAndRecovery();
    void projectFilesRejectInvalidBeatMarkers();
    void groupHeadersFollowProjectDuration();
    void legacyGroupTimingDoesNotLimitProjectDuration();
    void vectorAssetsAndAnchorSurviveSaveAndUndo();
    void continuousPropertyEditsUndoAsOneAction();
    void saveAndHistoryRestartContinuousBrushUndo();
    void batchKeysMoveAndRepeatAnEntireBlink();
    void batchKeysRejectConflictsAndMissingLayersAtomically();
    void batchKeysKeepSubframeSpacingAfterFpsChange();
    void batchKeysRespectExclusiveClipEndAtFractionalFrames();
    void splittingBezierPathPreservesCurve();
    void openPathsAndStrokesSurviveSaveAndUndo();
    void vectorPathAnimationPersistsAndPreservesAuthoredPosition();
    void svgImportRetainsSourceAndProject();
    void canvasToolsCreateShapesAtDrawnBounds();
    void rolledCameraDrawingPersistsWorldGeometry();
    void textRotationAndLockSurviveReopening();
    void eyedropperSamplesPixels();
    void strokeEraserRemovesOnlyUnlockedBrushStrokes();
    void simpleSvgCanBecomeEditablePathSafely();
    void selectionMaskPersistsInLayerCoordinates();
    void groupControlsMembersAndPersists();
    void groupRowsKeepTheirPlaceWhenExpanded();
    void characterGroupPreservesAnimationAndStacking();
    void characterGroupAnimatesAlongsideMembers();
    void nullControlsArmHierarchyWithoutPoseJumps();
    void layerMatteAndBlendPersistAndUndo();
    void orderedLayerEffectsAnimateCopyAndReopen();
    void motionBlurSamplesOnlyInsideTheCurrentShot();
    void proceduralEffectsKeepPhaseThroughClipEdits();
    void reparentingAndLoadingKeepHeadersAboveArtwork();
    void undoCanvasMoveRestoresRangeSelection();
    void groupedMediaRefreshesFileStatusAfterGesture();
    void linkedArtworkUsesLocalValidatedBytes();
    void projectSaveLimitPreservesExistingFile();
    void splitAndDuplicateRespectSaveBudget();
    void fractionalFrameMovesKeepVisibleDuration();
    void matteSourceSplitRequiresRemovingReferences();
    void nonAdjacentGroupingMatchesCanvasOrder();
    void removingLastFillKeyUpdatesLibrary();
    void bulkKeyframeLoadIsSortedAndRejectsDuplicates();
    void versionTwoDoesNotInferShapeOwnershipFromNames();
    void versionThreeKeepsExplicitAssetLinks();
    void storageAndEditorShareProjectLimits();
    void propertyTracksSurviveTrimSplitAndReopen();
    void customEasingChangesOnlyIncomingInterval();
    void easingPresetsAnimateAndReopen();
    void appearanceKeysKeepFillAndStrokeIndependent();
    void rasterizedImageEditsAreScopedAndPersistent();
    void segmentedEasingEvaluatesAndReopens();
    void cameraCutAndAnimatedLensUseTheSameFrame();
    void defaultCameraFillsGapsAndPreservesOldProjects();
    void cameraEffectsFollowDepthAndPersist();
    void parentDepthMovesCameraWithoutJump();
    void oldParentLinksPreserveDepthUntilRebound();
    void textFontSizeKeysScaleAroundTheAnchor();
    void audioSourceTimeSurvivesEditingAndReopen();
    void previewEditsStayConsistentAcrossManyFrames();
    void selectedLayerDataUsesPublishedModelRows();
    void relinkingMediaPreservesSplitClipTiming_data();
    void relinkingMediaPreservesSplitClipTiming();
    void detachedVideoAudioKeepsTimingAnimationAndAssetLink();
    void audioFadesKeepSourceTimeThroughClipEdits();
    void packagedProjectSurvivesMovingItsDirectory();
};

void ProjectTests::recentProjectsPersistAndDeduplicate() {
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const auto previousFormat = QSettings::defaultFormat();
    const auto previousOrganization = QCoreApplication::organizationName();
    const auto iniProbe = QSettings(QSettings::IniFormat, QSettings::UserScope, "probe", "probe").fileName();
    const auto previousIniDirectory = QFileInfo(QFileInfo(iniProbe).absolutePath()).absolutePath();
    const auto resetSettings = qScopeGuard([&] {
        QSettings::setDefaultFormat(previousFormat);
        QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, previousIniDirectory);
        QCoreApplication::setOrganizationName(previousOrganization);
    });
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, directory.path());
    QCoreApplication::setOrganizationName("LumiMotionRecentProjectTest");
    const auto a = QUrl::fromLocalFile(directory.filePath("Project A.luma"));
    const auto b = QUrl::fromLocalFile(directory.filePath("Project B.luma"));
    {
        EditorController editor;
        editor.closeProject();
        QVERIFY(!editor.hasOpenProject());
        QVERIFY(!editor.saveAs(a));
        QVERIFY(editor.createProject(800, 600, 24, 8250));
        QVERIFY(editor.hasOpenProject());
        QVERIFY(editor.dirty());
        QVERIFY(!editor.canUndo());
        QVERIFY(editor.saveAs(a));
        QVERIFY(editor.saveAs(b));
        QVERIFY(editor.openProject(a));
        QVERIFY(!editor.openProject(QUrl::fromLocalFile(directory.filePath("missing.luma"))));
        QCOMPARE(editor.currentPath(), a.toLocalFile());
    }
    QSettings().sync();
    EditorController nextSession;
    const auto projects = nextSession.recentProjects();
    QCOMPARE(projects.size(), 2);
    QCOMPARE(projects.at(0).toMap().value("url").toUrl(), a);
    QCOMPARE(projects.at(1).toMap().value("url").toUrl(), b);
}

void ProjectTests::splitClipsShareOneTrackAndKeepTheirBoundary() {
    QTemporaryDir directory;
    EditorController editor(nullptr, directory.path());
    editor.addShape("rectangle");
    const auto left = editor.selectedId();
    editor.seekFrame(30);
    QVERIFY(editor.splitSelectedLayer());
    const auto right = editor.selectedId();
    QVERIFY(right != left);
    auto *model = editor.timelineModel();
    QCOMPARE(model->rowCount(), 1);
    const auto row = model->index(0, 0).data(Qt::UserRole).toMap();
    QCOMPARE(row.value("trackId").toString(), left);
    QCOMPARE(row.value("name").toString(), QStringLiteral("图层1"));
    QCOMPARE(row.value("clips").toList().size(), 2);
    QVERIFY(!editor.setLayerTiming(left, 0, 1100));
    QVERIFY(!editor.setLayerTiming(right, 900, 5000));
    QVERIFY(editor.setLayerTiming(right, 1200, 5000));
    QVERIFY(editor.setLayerTiming(left, 0, 1200));
    const auto url = QUrl::fromLocalFile(directory.filePath("split-track.luma"));
    QVERIFY(editor.saveAs(url));
    QVERIFY(editor.openProject(url));
    QCOMPARE(model->rowCount(), 1);
    QCOMPARE(model->index(0, 0).data(Qt::UserRole).toMap().value("clips").toList().size(), 2);
    QVERIFY(editor.projectedLayer(left, 35).value("visible").toBool());
    QVERIFY(!editor.projectedLayer(left, 36).value("visible").toBool());
    QVERIFY(editor.projectedLayer(right, 36).value("visible").toBool());
}

void ProjectTests::trackNamesSurviveClipChangesAndProjectReopen() {
    QTemporaryDir directory;
    EditorController editor(nullptr, directory.path());
    editor.addShape("rectangle");
    const auto track = editor.selectedId();
    QVERIFY(editor.splitLayer(track, 30));
    const auto secondClip = editor.selectedId();
    QCOMPARE(editor.timelineRows().first().toMap().value("name").toString(), QStringLiteral("图层1"));
    editor.addCamera();
    QCOMPARE(editor.timelineRows().first().toMap().value("name").toString(), QStringLiteral("摄像机图层1"));
    editor.addShape("ellipse");
    QCOMPARE(editor.timelineRows().first().toMap().value("name").toString(), QStringLiteral("图层2"));
    const auto rowName = [&](const QString &id) {
        for (const auto &value : editor.timelineRows())
            if (value.toMap().value("trackId") == id) return value.toMap().value("name").toString();
        return QString{};
    };
    QVERIFY(editor.renameTrack(track, QStringLiteral("前景动作")));
    QVERIFY(editor.renameLayer(secondClip, QStringLiteral("后半段")));
    QCOMPARE(rowName(track), QStringLiteral("前景动作"));
    QCOMPARE(editor.layers().first().toMap().value("name").toString(), QStringLiteral("矩形 1"));
    QCOMPARE(editor.layers().at(1).toMap().value("name").toString(), QStringLiteral("后半段"));
    QVERIFY(editor.separateClipTrack(track));
    QCOMPARE(rowName(track), QStringLiteral("前景动作"));
    const auto separated = editor.layers().at(1).toMap().value("trackId").toString();
    QCOMPARE(rowName(separated), QStringLiteral("图层1"));
    editor.undo();
    QCOMPARE(editor.timelineRows().size(), 3);
    QCOMPARE(rowName(track), QStringLiteral("前景动作"));
    const auto url = QUrl::fromLocalFile(directory.filePath("track-names.luma"));
    QVERIFY(editor.saveAs(url));
    QVERIFY(editor.openProject(url));
    QCOMPARE(rowName(track), QStringLiteral("前景动作"));
    QCOMPARE(editor.layers().at(1).toMap().value("name").toString(), QStringLiteral("后半段"));
}

void ProjectTests::groupingTrackKeepsAllItsClipsOnOneTrack() {
    QTemporaryDir directory;
    EditorController editor(nullptr, directory.path());
    editor.addShape("rectangle");
    const auto track = editor.selectedId();
    QVERIFY(editor.splitLayer(track, 30));
    const auto tail = editor.selectedId();
    editor.addShape("ellipse");
    QVERIFY(editor.createGroupForSelected());
    const auto group = editor.selectedId();
    QVERIFY(editor.renameTrack(track, "Foreground"));
    QVERIFY(editor.setTrackGroup(track, group));
    const auto clips = editor.layers();
    for (const auto &value : clips) {
        const auto clip = value.toMap();
        if (clip.value("id") != track && clip.value("id") != tail) continue;
        QCOMPARE(clip.value("groupId").toString(), group);
        QCOMPARE(clip.value("trackId").toString(), track);
        QCOMPARE(clip.value("trackName").toString(), QString("Foreground"));
    }
    editor.undo();
    for (const auto &value : editor.layers()) {
        const auto clip = value.toMap();
        if (clip.value("id") == track || clip.value("id") == tail)
            QVERIFY(clip.value("groupId").toString().isEmpty());
    }
}

void ProjectTests::trackDropResolvesCollisionsAndKeepsAnimation() {
    QTemporaryDir directory;
    EditorController editor(nullptr, directory.path());
    editor.addShape("rectangle");
    const auto obstacle = editor.selectedId();
    QVERIFY(editor.setLayerTiming(obstacle, 2000, 3000));
    QVERIFY(editor.createGroupForLayer(obstacle));
    const auto group = editor.selectedId();
    QVERIFY(openWithLegacyGroup(editor, directory, group, [](Layer &layer) {
        layer.placement = {{175, 80}, 1.5, 35};
    }));
    editor.addShape("ellipse");
    const auto moving = editor.selectedId();
    QVERIFY(editor.setLayerTiming(moving, 3500, 4500));
    QVERIFY(editor.togglePropertyKey(moving, "position", 105));
    editor.seekFrame(120);
    editor.moveLayer(moving, 1200, 650);
    QVERIFY(editor.setPropertyKeyEasing(moving, "position", 120, "ease-out"));
    const auto original = editor.projectedLayer(moving, 111);

    QCOMPARE(editor.timelineDropStart(moving, obstacle, 2600, -1), 3000);
    QCOMPARE(editor.timelineDropStart(moving, obstacle, 2500, -1), 3000);
    QCOMPARE(editor.timelineDropStart(moving, obstacle, 2400, -1), 1000);
    QCOMPARE(editor.timelineDropStart(moving, obstacle, 1500, 1), 1000);
    QCOMPARE(editor.timelineDropStart(moving, obstacle, 1600, 1), 3000);
    QVERIFY(!editor.moveClipToTrack(moving, obstacle, 2400));
    QVERIFY(editor.moveClipToTrack(moving, obstacle, 1000));
    QCOMPARE(editor.timelineModel()->rowCount(), 2);
    QCOMPARE(editor.propertyKeyEasing(moving, "position", 45), QStringLiteral("ease-out"));
    const auto destination = editor.projectedLayer(moving, 36);
    QVERIFY(qAbs(destination.value("x").toDouble() - original.value("x").toDouble()) < 0.000001);
    QVERIFY(qAbs(destination.value("y").toDouble() - original.value("y").toDouble()) < 0.000001);
    QCOMPARE(editor.clipTrimBounds(moving).value("maximumEndMs").toInt(), 2000);
    QCOMPARE(editor.clipTrimBounds(obstacle).value("minimumStartMs").toInt(), 2000);

    editor.undo();
    QCOMPARE(editor.timelineModel()->rowCount(), 3);
    QVERIFY(editor.hasPositionKeyframe(moving, 120));
    QVERIFY(editor.moveClipToTrack(moving, obstacle, 3500));
    QVERIFY(editor.hasPositionKeyframe(moving, 120));
    editor.undo();
    editor.addShape("polygon");
    const auto blocker = editor.selectedId();
    QVERIFY(editor.setLayerTiming(blocker, 0, 1200));
    QVERIFY(editor.moveClipToTrack(blocker, obstacle, 0));
    QCOMPARE(editor.timelineDropStart(moving, obstacle, 2400, -1), -1);
    QCOMPARE(editor.timelineDropStart(moving, obstacle, 2500, -1), 3000);
    editor.addCamera();
    const auto camera = editor.selectedId();
    QVERIFY(editor.setLayerTiming(camera, 0, 1000));
    QCOMPARE(editor.timelineDropStart(moving, camera, 3000, -1), -1);
    QCOMPARE(editor.timelineDropStart(camera, obstacle, 3000, 1), -1);
    editor.toggleTrackLock(obstacle);
    QCOMPARE(editor.timelineDropStart(moving, obstacle, 3000, -1), -1);
    editor.undo();
    QCOMPARE(editor.timelineDropStart(moving, obstacle, 3000, -1), 3000);
}

void ProjectTests::trackOperationsKeepMembersTogether() {
    QTemporaryDir directory;
    EditorController editor(nullptr, directory.path());
    editor.addShape("rectangle");
    const auto first = editor.selectedId();
    QVERIFY(editor.setLayerTiming(first, 0, 1000));
    editor.addShape("ellipse");
    const auto second = editor.selectedId();
    QVERIFY(editor.setLayerTiming(second, 1000, 2000));
    QVERIFY(editor.moveClipToTrack(second, first, 1000));
    editor.addShape("polygon");
    const auto other = editor.selectedId();
    auto *model = editor.timelineModel();
    QCOMPARE(model->rowCount(), 2);

    editor.seekFrame(40);
    editor.selectTrackRow(first, false, false);
    QCOMPARE(editor.selectedIds(), (QStringList{first, second}));
    QCOMPARE(editor.selectedId(), second);
    editor.toggleTrackVisibility(first);
    QVERIFY(!editor.projectedLayer(first, 15).value("visible").toBool());
    QVERIFY(!editor.projectedLayer(second, 45).value("visible").toBool());
    editor.undo();
    QVERIFY(editor.projectedLayer(second, 45).value("visible").toBool());
    editor.selectLayer(second);
    QVERIFY(editor.reorderSelectedLayers(other, true));
    QCOMPARE(editor.layers()[0].toMap().value("id").toString(), other);
    QCOMPARE(editor.layers()[1].toMap().value("id").toString(), first);
    QCOMPARE(editor.layers()[2].toMap().value("id").toString(), second);
    editor.selectTrackRow(first, false, false);
    QVERIFY(editor.duplicateSelectedLayers());
    QCOMPARE(model->rowCount(), 3);
    const auto copyRow = model->index(0, 0).data(Qt::UserRole).toMap();
    QVERIFY(copyRow.value("trackId").toString() != first);
    QCOMPARE(copyRow.value("clips").toList().size(), 2);
    QVERIFY(editor.createGroupForLayer(second));
    QCOMPARE(model->rowCount(), 5);
    const auto url = QUrl::fromLocalFile(directory.filePath("grouped-track.luma"));
    QVERIFY(editor.saveAs(url));
    QVERIFY(editor.openProject(url));
    QCOMPARE(model->rowCount(), 5);
}

void ProjectTests::legacyTimelineRowsAndInvalidTracks() {
    QTemporaryDir directory;
    Project project;
    Layer layer;
    layer.id = "first";
    project.layers.append(layer);
    layer.id = "second";
    project.layers.append(layer);
    const auto path = directory.filePath("tracks.luma");
    QVERIFY(ProjectStore::save(path, project));
    QFile file(path);
    QVERIFY(file.open(QIODevice::ReadOnly));
    auto json = QJsonDocument::fromJson(file.readAll()).object();
    file.close();
    json["version"] = 7;
    QVERIFY(file.open(QIODevice::WriteOnly | QIODevice::Truncate));
    QVERIFY(file.write(QJsonDocument(json).toJson()) > 0);
    file.close();
    EditorController editor(nullptr, directory.path());
    const auto url = QUrl::fromLocalFile(path);
    QVERIFY(editor.openProject(url));
    QCOMPARE(editor.timelineModel()->rowCount(), 2);
    QVERIFY(editor.projectedLayer("first", 10).value("visible").toBool());
    QVERIFY(editor.projectedLayer("second", 10).value("visible").toBool());

    project.layers[1].trackId = "first";
    QVERIFY(ProjectStore::save(path, project));
    QVERIFY(!editor.openProject(url)); // Same-track overlap is invalid in v8.
    project.layers[0].endMs = 1000;
    project.layers[1].startMs = 1000;
    project.layers[1].type = "camera";
    QVERIFY(ProjectStore::save(path, project));
    QVERIFY(!editor.openProject(url)); // Camera and artwork require distinct tracks.
    project.layers[1].type = "rectangle";
    QVERIFY(ProjectStore::save(path, project));
    QVERIFY(editor.openProject(url));
    QCOMPARE(editor.timelineModel()->rowCount(), 1);
}

void ProjectTests::versionThreeKeepsExplicitAssetLinks() {
    QTemporaryDir directory;
    const auto path = directory.filePath("old-v3.luma");
    const auto data = QByteArray(R"({
      "format":"luma-motion","version":3,"name":"Legacy v3","width":800,"height":600,"fps":25,"durationMs":2000,
      "layers":[{"id":"layer","assetId":"asset","name":"Circle","type":"ellipse","color":"#ffcc33",
        "x":400,"y":300,"width":120,"height":120,"visible":true,"startMs":200,"endMs":1750,
        "positionKeys":[{"timeMs":200,"x":400,"y":300},{"timeMs":1200,"x":500,"y":250,"easing":"ease-out"}]}],
      "assets":[{"id":"asset","name":"Circle","type":"ellipse","color":"#ffcc33",
        "x":400,"y":300,"width":120,"height":120,"visible":true}]
    })");
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly));
    QCOMPARE(file.write(data), data.size());
    file.close();
    EditorController editor(nullptr, directory.path());
    QVERIFY(editor.openProject(QUrl::fromLocalFile(path)));
    QCOMPARE(editor.positionAtFrame("layer", 30).value("x").toDouble(), 500);
    QCOMPARE(editor.propertyAtFrame("layer", "opacity", 30).value("x").toDouble(), 100);
    const auto upgraded = QUrl::fromLocalFile(directory.filePath("upgraded.luma"));
    QVERIFY(editor.saveAs(upgraded));
    QVERIFY(editor.openProject(upgraded));
    QCOMPARE(editor.positionKeyEasing("layer", 30), QStringLiteral("ease-out"));
    QVERIFY(editor.removeAsset("asset"));
    QVERIFY(editor.layers().isEmpty());
}

void ProjectTests::previewEditsStayConsistentAcrossManyFrames() {
    QTemporaryDir directory;
    Project project;
    Layer camera;
    camera.id = "camera"; camera.type = "camera"; camera.depth = -1663;
    project.layers.append(camera);
    for (int i = 0; i < 200; ++i) {
        Layer layer;
        layer.id = QString::number(i);
        layer.depth = i * 4;
        layer.positionKeys = {{0, {960, 540}}, {4500, {1200, 600}}};
        project.layers.append(layer);
    }
    const auto path = directory.filePath("preview.luma");
    QVERIFY(ProjectStore::save(path, project));
    EditorController editor(nullptr, directory.path());
    QVERIFY(editor.openProject(QUrl::fromLocalFile(path)));
    QElapsedTimer timer;
    timer.start();
    for (int frame = 0; frame < 150; ++frame) {
        editor.seekFrame(frame);
        for (int layer = 0; layer < 200; ++layer)
            QVERIFY(editor.previewLayer(QString::number(layer)).value("visible").toBool());
    }
    const auto evaluation = timer.restart();
    for (int i = 0; i < 200; ++i) editor.selectLayer(QString::number(i));
    QCOMPARE(editor.selectedId(), QStringLiteral("199"));
    const auto selection = timer.restart();
    editor.seekFrame(30);
    editor.beginContinuousEdit();
    for (int i = 0; i < 40; ++i) editor.moveLayer("199", 1120 + i, 510);
    editor.endContinuousEdit();
    QCOMPARE(editor.positionAtFrame("199", 30).value("x").toDouble(), 1159);
    const auto editing = timer.elapsed();
    editor.undo();
    QVERIFY(editor.positionAtFrame("199", 30).value("x").toDouble() < 1159);
    qInfo("200 layers, 150 frames: %lld ms; 200 selections: %lld ms; 40 drag updates: %lld ms",
          evaluation, selection, editing);
}

void ProjectTests::relinkingMediaPreservesSplitClipTiming_data() {
    QTest::addColumn<bool>("video");
    QTest::newRow("mp4") << true;
    QTest::newRow("wav") << false;
}

void ProjectTests::relinkingMediaPreservesSplitClipTiming() {
    QFETCH(bool, video);
    if (QStandardPaths::findExecutable("ffprobe").isEmpty()) QSKIP("ffprobe is required");
    QTemporaryDir folder;
    const auto sample = video ? QFINDTESTDATA("../test-media/01-motion-sync-30fps.mp4")
                              : QFINDTESTDATA("../test-media/04-sync-beeps.wav");
    const auto replacement = folder.filePath(video ? "replacement.mp4" : "replacement.wav");
    QVERIFY(QFile::copy(sample, replacement));
    EditorController editor(nullptr, folder.path());
    QVERIFY(editor.addMedia(QUrl::fromLocalFile(sample)));
    QTRY_COMPARE(editor.assets().size(), 1);
    const auto asset = editor.assets().first().toMap().value("id").toString();
    QVERIFY(editor.addAssetToTimeline(asset, 12));
    const auto first = editor.selectedId();
    QVERIFY(editor.togglePropertyKey(first, "volume", 15));
    if (video) QVERIFY(editor.togglePropertyKey(first, "position", 15));
    editor.seekFrame(25);
    QVERIFY(editor.splitSelectedLayer());
    const auto original = editor.layers();
    QVERIFY(editor.relinkMedia(editor.selectedId(), QUrl::fromLocalFile(replacement), false));
    QTRY_COMPARE(editor.assets().first().toMap().value("sourceUrl").toUrl().toLocalFile(), replacement);
    const auto relinked = editor.layers();
    QCOMPARE(relinked.size(), original.size());
    for (qsizetype i = 0; i < original.size(); ++i) {
        const auto old = original[i].toMap(), current = relinked[i].toMap();
        QCOMPARE(current.value("sourceUrl").toUrl().toLocalFile(), replacement);
        for (const auto &key : {"assetId", "mediaOriginMs", "startMs", "endMs", "propertyKeys", "mediaHasAudio"})
            QCOMPARE(current.value(key), old.value(key));
    }
    editor.undo();
    QCOMPARE(editor.layers(), original);
    editor.redo();
    const auto file = QUrl::fromLocalFile(folder.filePath("relinked.luma"));
    QVERIFY(editor.saveAs(file));
    QVERIFY(editor.openProject(file));
    QCOMPARE(editor.layers(), relinked);
}

void ProjectTests::audioFadesKeepSourceTimeThroughClipEdits() {
    QTemporaryDir folder;
    Project fixture;
    Layer audio;
    audio.id = "audio"; audio.type = "audio"; audio.name = "Cue";
    audio.sourcePath = QFINDTESTDATA("../test-media/04-sync-beeps.wav");
    audio.mediaHasAudio = true; audio.mediaDurationMs = 8000;
    audio.mediaOriginMs = -200; audio.startMs = 500; audio.endMs = 3000; audio.volume = 80;
    fixture.layers.append(audio);
    const auto file = QUrl::fromLocalFile(folder.filePath("fades.luma"));
    QVERIFY(ProjectStore::save(file.toLocalFile(), fixture));
    EditorController editor(nullptr, folder.path());
    QVERIFY(editor.openProject(file));
    editor.selectLayer(audio.id);
    QVERIFY(editor.setAudioFades(audio.id, 1000, 750));
    QCOMPARE(editor.audioGainAtTime(audio.id, 500), 0.);
    QCOMPARE(editor.audioGainAtTime(audio.id, 1000), .4);
    QCOMPARE(editor.audioGainAtTime(audio.id, 1750), .8);
    QCOMPARE(editor.audioGainAtTime(audio.id, 2625), .4);
    QCOMPARE(editor.audioGainAtTime(audio.id, 3000), 0.);
    editor.seekFrame(30);
    QVERIFY(editor.splitSelectedLayer());
    const auto tail = editor.selectedId();
    QCOMPARE(editor.audioGainAtTime(tail, 1000), .4);
    QVERIFY(editor.setLayerTiming(tail, 1150, 2850));
    QCOMPARE(editor.audioGainAtTime(tail, 1250), .6);
    QCOMPARE(editor.audioGainAtTime(tail, 2625), .4);
    QVERIFY(editor.moveLayerInTime(tail, 1350));
    QCOMPARE(editor.audioGainAtTime(tail, 1450), .6);
    QVERIFY(editor.save());
    QVERIFY(editor.openProject(file));
    QCOMPARE(editor.audioGainAtTime(tail, 1450), .6);
    QCOMPARE(editor.audioGainAtTime(tail, 2825), .4);
    QVERIFY(editor.setAudioFades(tail, 1700, 1700));
    QCOMPARE(editor.audioGainAtTime(tail, 2200), .8);
    QVERIFY(editor.setAudioFades(tail, 0, 0));
    QCOMPARE(editor.audioGainAtTime(tail, 1350), .8);
    editor.undo();
    QCOMPARE(editor.audioGainAtTime(tail, 1350), 0.);
}

void ProjectTests::detachedVideoAudioKeepsTimingAnimationAndAssetLink() {
    QTemporaryDir folder;
    QVERIFY(folder.isValid());
    const auto sample = QFINDTESTDATA("../test-media/01-motion-sync-30fps.mp4");
    QVERIFY(!sample.isEmpty());
    Project original;
    Layer video;
    video.type = "video"; video.id = "video"; video.name = "Source";
    video.sourcePath = sample; video.mediaHasAudio = true; video.mediaDurationMs = 8000;
    video.startMs = 500; video.endMs = 3000; video.mediaOriginMs = -250; video.volume = 60;
    video.positionKeys = {{500, {140, 300}}, {2000, {220, 400}}};
    video.animation["volume"] = {{100, {10, 0}}, {1000, {75, 0}, "ease-in"}, {3500, {25, 0}}};
    original.layers.append(video);
    const auto originalPath = QUrl::fromLocalFile(folder.filePath("source.luma"));
    QVERIFY(ProjectStore::save(originalPath.toLocalFile(), original));
    EditorController editor(nullptr, folder.path());
    QVERIFY(editor.openProject(originalPath));
    editor.selectLayer(video.id);
    const auto before = editor.layers();
    QVERIFY(editor.detachVideoAudio(video.id));
    QVERIFY(!editor.detachVideoAudio(video.id));
    QCOMPARE(editor.layers().size(), 2);
    QCOMPARE(editor.assets().size(), 1);
    const auto assetId = editor.assets().first().toMap().value("id").toString();
    const auto result = editor.layers();
    const auto silent = result.first().toMap(), audio = result.last().toMap();
    const auto audioId = audio.value("id").toString();
    QCOMPARE(editor.selectedId(), audioId);
    QCOMPARE(audio.value("type").toString(), QStringLiteral("audio"));
    QVERIFY(silent.value("audioMuted").toBool());
    QVERIFY(!silent.value("mediaHasAudio").toBool());
    QVERIFY(audio.value("mediaHasAudio").toBool());
    QCOMPARE(silent.value("positionKeys"), before.first().toMap().value("positionKeys"));
    QVERIFY(audio.value("positionKeys").toList().isEmpty());
    QCOMPARE(audio.value("mediaOriginMs").toInt(), -250);
    QCOMPARE(audio.value("startMs").toInt(), 500);
    QCOMPARE(audio.value("endMs").toInt(), 3000);
    QCOMPARE(audio.value("propertyKeys").toMap().value("volume").toList().size(), 3);
    QCOMPARE(editor.audioGainAtTime(audioId, 550), 0.2625);
    QVERIFY(editor.moveLayerInTime(audioId, 600));
    QCOMPARE(editor.layers().first().toMap().value("startMs").toInt(), 500);
    QCOMPARE(editor.audioGainAtTime(audioId, 650), 0.2625);
    editor.undo();
    QCOMPARE(editor.layers(), result);
    editor.undo();
    QCOMPARE(editor.layers(), before);
    QVERIFY(editor.assets().isEmpty());
    editor.redo();
    QCOMPARE(editor.layers(), result);
    const auto output = QUrl::fromLocalFile(folder.filePath("separated.luma"));
    QVERIFY(editor.saveAs(output));
    Project saved;
    QVERIFY(ProjectStore::load(output.toLocalFile(), &saved));
    QCOMPARE(saved.layers.first().assetId, assetId);
    QCOMPARE(saved.layers.last().assetId, assetId);
    QVERIFY(editor.openProject(output));
    QCOMPARE(editor.layers(), result);

    if (!QStandardPaths::findExecutable("ffprobe").isEmpty()) {
        const auto replacement = folder.filePath("moved.mp4");
        QVERIFY(QFile::copy(sample, replacement));
        QVERIFY(editor.relinkMedia(audioId, QUrl::fromLocalFile(replacement), false));
        QTRY_COMPARE(editor.layers().last().toMap().value("sourceUrl").toUrl().toLocalFile(), replacement);
        QCOMPARE(editor.layers().first().toMap().value("sourceUrl").toUrl().toLocalFile(), replacement);
        QCOMPARE(editor.audioGainAtTime(audioId, 550), 0.2625);
    }
    QVERIFY(editor.packageProject(QUrl::fromLocalFile(folder.path())));
    QTRY_VERIFY(!editor.packagedProjectPath().isEmpty());
    const auto package = editor.packagedProjectPath();
    QCOMPARE(QDir(QFileInfo(package).absoluteDir().filePath("media")).entryList(QDir::Files).size(), 1);
    Project packed;
    QVERIFY(ProjectStore::load(package, &packed));
    QCOMPARE(packed.layers.first().sourcePath, packed.layers.last().sourcePath);
    QCOMPARE(packed.layers.last().assetId, packed.assets.first().id);
    QVERIFY(editor.removeAsset(assetId));
    QVERIFY(editor.layers().isEmpty());
    editor.undo();
    QCOMPARE(editor.layers().size(), 2);
}

void ProjectTests::packagedProjectSurvivesMovingItsDirectory() {
    QTemporaryDir folder;
    const auto imagePath = folder.filePath("source.png");
    QImage pixel(4, 4, QImage::Format_ARGB32);
    pixel.fill(QColor(27, 89, 173, 128));
    QVERIFY(pixel.save(imagePath));
    EditorController editor(nullptr, folder.path());
    QVERIFY(editor.addImage(QUrl::fromLocalFile(imagePath)));
    const auto id = editor.selectedId();
    QVERIFY(editor.togglePropertyKey(id, "position", 0));
    QVERIFY(editor.duplicateSelectedLayers());
    const auto baselineFile = QUrl::fromLocalFile(folder.filePath("baseline.luma"));
    QVERIFY(editor.saveAs(baselineFile));
    Project baseline;
    QVERIFY(ProjectStore::load(baselineFile.toLocalFile(), &baseline));
    const auto sourceMovie = folder.filePath("source.mov");
    QVERIFY(QFile::copy(QFINDTESTDATA("../test-media/02-portrait-silent-24fps.mov"), sourceMovie));
    Layer video;
    video.type = "video"; video.id = "video"; video.name = "Independent video";
    video.sourcePath = sourceMovie; video.mediaDurationMs = 5000; video.startMs = 500; video.mediaOriginMs = -250;
    video.endMs = 4500;
    baseline.layers.append(video);
    QVERIFY(ProjectStore::save(baselineFile.toLocalFile(), baseline));
    QVERIFY(editor.openProject(baselineFile));
    QVERIFY(editor.packageProject(QUrl::fromLocalFile(folder.path())));
    QTRY_VERIFY(!editor.property("packagedProjectPath").toString().isEmpty());
    QCOMPARE(QDir::cleanPath(editor.currentPath()), QDir::cleanPath(baselineFile.toLocalFile()));
    const auto projectPath = editor.property("packagedProjectPath").toString();
    const auto packageDir = QFileInfo(projectPath).absolutePath();
    QCOMPARE(QDir(packageDir + "/media").entryList(QDir::Files).size(), 2);
    const auto moved = folder.filePath("moved");
    QVERIFY(QDir().rename(packageDir, moved));
    QVERIFY(QFile::remove(imagePath));
    QVERIFY(QFile::remove(sourceMovie));
    const auto file = QUrl::fromLocalFile(moved + "/" + QFileInfo(projectPath).fileName());
    QVERIFY(editor.openProject(file));
    QCOMPARE(editor.layers().size(), 3);
    QCOMPARE(editor.assets().size(), 1);
    for (const auto &entry : editor.layers()) {
        const auto clip = entry.toMap();
        QVERIFY(!clip.value("missing").toBool());
        QVERIFY(clip.value("sourceUrl").toUrl().toLocalFile().startsWith(moved + "/media/"));
        if (clip.value("id").toString() == "video") {
            QCOMPARE(clip.value("startMs").toInt(), 500);
            QCOMPARE(clip.value("endMs").toInt(), 4500);
            QCOMPARE(clip.value("mediaOriginMs").toInt(), -250);
        } else {
            QVERIFY(editor.hasPropertyKey(clip.value("id").toString(), "position", 0));
        }
    }
    QVERIFY(editor.save());
    const auto movedAgain = folder.filePath("moved-again");
    QVERIFY(QDir().rename(moved, movedAgain));
    QVERIFY(editor.openProject(QUrl::fromLocalFile(movedAgain + "/" + QFileInfo(projectPath).fileName())));
    QVERIFY(!editor.assets().first().toMap().value("missing").toBool());
    QVERIFY(!editor.layers().last().toMap().value("missing").toBool());
}

void ProjectTests::selectedLayerDataUsesPublishedModelRows() {
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const auto imagePath = directory.filePath("linked.png");
    QImage pixel(2, 2, QImage::Format_ARGB32);
    pixel.fill(Qt::red);
    QVERIFY(pixel.save(imagePath));
    Project project;
    QStringList ids;
    for (int index = 0; index < 100; ++index) {
        Layer layer;
        layer.id = QString::number(index);
        layer.name = "Image " + layer.id;
        layer.type = "image";
        layer.sourcePath = imagePath;
        ids.append(layer.id);
        project.layers.append(layer);
    }
    const auto path = directory.filePath("selection.luma");
    QVERIFY(ProjectStore::save(path, project));
    EditorController editor(nullptr, directory.path());
    QVERIFY(editor.openProject(QUrl::fromLocalFile(path)));
    QVERIFY(!editor.selectedLayerData().isValid());

    for (const auto &id : std::as_const(ids)) {
        editor.selectLayer(id);
        QCOMPARE(editor.property("selectedLayerData").toMap().value("id").toString(), id);
    }

    QCOMPARE(editor.property("layers").toList().size(), 100);
    QVERIFY(editor.renameLayer(ids.last(), "Renamed"));
    QCOMPARE(editor.selectedLayerData().toMap().value("name").toString(), QStringLiteral("Renamed"));
    editor.undo();
    QCOMPARE(editor.selectedLayerData().toMap().value("name").toString(), QStringLiteral("Image 99"));
    const QString movedPath = directory.filePath("moved.png");
    QVERIFY(QFile::rename(imagePath, movedPath));
    QVERIFY(editor.renameLayer(ids.last(), "Missing source"));
    QVERIFY(editor.layers().first().toMap().value("missing").toBool());
    QVERIFY(editor.selectedLayerData().toMap().value("missing").toBool());
    QVERIFY(QFile::rename(movedPath, imagePath));
    QVERIFY(editor.renameLayer(ids.last(), "Restored source"));
    QVERIFY(!editor.layers().first().toMap().value("missing").toBool());
    QVERIFY(!editor.selectedLayerData().toMap().value("missing").toBool());
    editor.removeSelected();
    QVERIFY(!editor.selectedLayerData().isValid());
    QCOMPARE(editor.property("layers").toList().size(), 99);
}

void ProjectTests::audioSourceTimeSurvivesEditingAndReopen() {
    if (QStandardPaths::findExecutable("ffprobe").isEmpty()) QSKIP("ffprobe is required for media fixtures");
    QTemporaryDir directory;
    const auto wavePath = directory.filePath("tone.wav");
    QFile file(wavePath);
    QVERIFY(file.open(QIODevice::WriteOnly));
    QDataStream stream(&file);
    stream.setByteOrder(QDataStream::LittleEndian);
    constexpr quint32 byteCount = 32000;
    stream.writeRawData("RIFF", 4); stream << quint32(36 + byteCount);
    stream.writeRawData("WAVEfmt ", 8);
    stream << quint32(16) << quint16(1) << quint16(1) << quint32(8000) << quint32(16000) << quint16(2) << quint16(16);
    stream.writeRawData("data", 4); stream << byteCount;
    const QByteArray samples(byteCount, 0);
    QCOMPARE(stream.writeRawData(samples.data(), samples.size()), samples.size());
    file.close();
    EditorController editor(nullptr, directory.path());
    QVERIFY(editor.addMedia(QUrl::fromLocalFile(wavePath)));
    QTRY_COMPARE(editor.assets().size(), 1);
    QVERIFY(editor.layers().isEmpty());
    const auto asset = editor.assets().first().toMap().value("id").toString();
    QVERIFY(editor.addAssetToTimeline(asset, 30));
    const auto id = editor.selectedId();
    const auto clip = [&] { return editor.layers().last().toMap(); };
    QCOMPARE(clip().value("startMs").toInt(), 1000);
    QCOMPARE(clip().value("endMs").toInt(), 3000);
    QVERIFY(editor.setLayerTiming(id, 1300, 2600));
    QCOMPARE(clip().value("mediaOriginMs").toInt(), 1000);
    QVERIFY(!editor.setLayerTiming(id, 950, 2600));
    QVERIFY(editor.moveLayerInTime(id, 1500));
    QCOMPARE(clip().value("mediaOriginMs").toInt(), 1200);
    const auto project = QUrl::fromLocalFile(directory.filePath("media.luma"));
    QVERIFY(editor.saveAs(project));
    QFile legacy(directory.filePath("legacy-media.luma"));
    {
        QFile current(project.toLocalFile());
        QVERIFY(current.open(QIODevice::ReadOnly));
        auto document = QJsonDocument::fromJson(current.readAll()).object();
        document.insert("version", 8);
        QVERIFY(legacy.open(QIODevice::WriteOnly));
        const auto bytes = QJsonDocument(document).toJson();
        QCOMPARE(legacy.write(bytes), bytes.size());
        legacy.close();
    }
    EditorController legacyEditor(nullptr, directory.path());
    QVERIFY(legacyEditor.openProject(QUrl::fromLocalFile(legacy.fileName())));
    QCOMPARE(legacyEditor.audioGainAtTime(id, 1500), 1.0);
    QVERIFY(!legacyEditor.layers().last().toMap().value("audioMuted").toBool());
    editor.seekFrame(45);
    QVERIFY(editor.editAnimatedProperty(id, "volume", 0));
    QVERIFY(editor.togglePropertyKey(id, "volume", 45));
    editor.seekFrame(75);
    QVERIFY(editor.editAnimatedProperty(id, "volume", 100));
    QVERIFY(editor.setPropertyKeyEasing(id, "volume", 75, "ease-in"));
    QCOMPARE(editor.propertyAtFrame(id, "volume", 60).value("x").toDouble(), 25.0);
    editor.seekFrame(60);
    QVERIFY(editor.splitSelectedLayer());
    const auto rightId = editor.selectedId();
    QVERIFY(editor.setAudioMuted(rightId, true));
    QVERIFY(clip().value("audioMuted").toBool());
    QVERIFY(clip().value("visible").toBool());
    editor.undo();
    QVERIFY(!clip().value("audioMuted").toBool());
    editor.redo();
    QCOMPARE(clip().value("mediaOriginMs").toInt(), 1200);
    QVERIFY(editor.saveAs(project));
    QVERIFY(editor.openProject(project));
    QCOMPARE(clip().value("mediaDurationMs").toInt(), 2000);
    QCOMPARE(clip().value("mediaOriginMs").toInt(), 1200);
    QVERIFY(!clip().value("missing").toBool());
    QVERIFY(clip().value("audioMuted").toBool());
    QCOMPARE(editor.propertyAtFrame(rightId, "volume", 60).value("x").toDouble(), 25.0);
    QCOMPARE(editor.propertyAtFrame(rightId, "volume", 75).value("x").toDouble(), 100.0);
}

void ProjectTests::textFontSizeKeysScaleAroundTheAnchor() {
    QTemporaryDir directory;
    EditorController editor(nullptr, directory.path());
    QVERIFY(editor.createTextAt(80, 100));
    const auto id = editor.selectedId();
    const auto initial = editor.projectedLayer(id, 0);
    QVERIFY(editor.togglePropertyKey(id, "fontSize", 0));
    editor.seekFrame(30);
    QVERIFY(editor.editAnimatedProperty(id, "fontSize", 144));
    QVERIFY(editor.setPropertyKeyEasing(id, "fontSize", 30, "ease-in"));
    const auto end = editor.projectedLayer(id, 30);
    QCOMPARE(end.value("x"), initial.value("x"));
    QCOMPARE(end.value("y"), initial.value("y"));
    QCOMPARE(end.value("width").toDouble(), 2 * initial.value("width").toDouble());
    QCOMPARE(editor.propertyAtFrame(id, "fontSize", 15).value("x").toDouble(), 90.);
    const auto path = QUrl::fromLocalFile(directory.filePath("font-size.luma"));
    QVERIFY(editor.saveAs(path));
    QVERIFY(editor.openProject(path));
    QCOMPARE(editor.projectedLayer(id, 30), end);
}

void ProjectTests::parentDepthMovesCameraWithoutJump() {
    QTemporaryDir directory;
    EditorController editor(nullptr, directory.path());
    editor.addShape("rectangle");
    const auto artwork = editor.selectedId();
    editor.addCamera();
    const auto camera = editor.selectedId();
    editor.addNullObject();
    const auto parent = editor.selectedId();
    editor.setLayerDepth(parent, 200);
    const auto scale = [&](int frame) {
        return editor.projectedLayer(artwork, frame).value("scale").toDouble();
    };
    const auto before = scale(0);
    QVERIFY(editor.setLayerParent(camera, parent));
    QCOMPARE(scale(0), before);
    QVERIFY(editor.togglePropertyKey(parent, "depth", 0));
    editor.seekFrame(30);
    editor.setLayerDepth(parent, 500);
    QVERIFY(editor.setPropertyKeyEasing(parent, "depth", 30, "cubic-in"));
    QVERIFY(scale(30) > scale(15));
    QVERIFY(scale(15) > before);
    const auto bound = scale(30);
    QVERIFY(editor.setLayerParent(camera, {}));
    QCOMPARE(scale(30), bound);
    const auto path = QUrl::fromLocalFile(directory.filePath("depth.luma"));
    QVERIFY(editor.saveAs(path));
    QVERIFY(editor.openProject(path));
    QCOMPARE(scale(30), bound);
}

void ProjectTests::oldParentLinksPreserveDepthUntilRebound() {
    QTemporaryDir dir;
    const auto path = dir.filePath("legacy-depth.luma");
    Project project;
    Layer parent;
    parent.id = "parent";
    parent.type = "null";
    parent.width = parent.height = 1;
    parent.x = parent.y = 0;
    parent.depth = 200;
    Layer camera;
    camera.id = "camera";
    camera.type = "camera";
    camera.depth = -500;
    camera.parentId = parent.id;
    Layer artwork;
    artwork.id = "shape";
    project.layers = {parent, camera, artwork};
    QVERIFY(ProjectStore::save(path, project));
    QFile file(path);
    QVERIFY(file.open(QIODevice::ReadOnly));
    auto json = QJsonDocument::fromJson(file.readAll()).object();
    file.close();
    json["version"] = 21;
    QVERIFY(file.open(QIODevice::WriteOnly));
    QVERIFY(file.write(QJsonDocument(json).toJson()) > 0);
    file.close();
    EditorController editor(nullptr, dir.path());
    const auto url = QUrl::fromLocalFile(path);
    QVERIFY(editor.openProject(url));
    const auto scale = [&] { return editor.projectedLayer(artwork.id, 0).value("scale").toDouble(); };
    const auto legacy = scale();
    QVERIFY(legacy > 0);
    editor.setLayerDepth(parent.id, 300);
    QCOMPARE(scale(), legacy);
    QVERIFY(editor.save());
    QVERIFY(editor.openProject(url));
    QCOMPARE(scale(), legacy);
    QVERIFY(editor.setLayerParent(camera.id, {}));
    QVERIFY(editor.setLayerParent(camera.id, parent.id));
    QCOMPARE(scale(), legacy);
    editor.setLayerDepth(parent.id, 350);
    QVERIFY(scale() > legacy);
}

void ProjectTests::cameraEffectsFollowDepthAndPersist() {
    QTemporaryDir directory;
    EditorController editor(nullptr, directory.path());
    editor.addShape("rectangle");
    const auto near = editor.selectedId();
    editor.addShape("rectangle");
    const auto middle = editor.selectedId();
    editor.setLayerDepth(middle, 600);
    editor.addShape("ellipse");
    const auto far = editor.selectedId();
    editor.setLayerDepth(far, 1200);
    editor.addCamera();
    const auto camera = editor.selectedId();
    editor.setLayerDepth(camera, -1000);
    QVERIFY(editor.setCameraEffect(camera, "focusDistance", 1000));
    QVERIFY(editor.setCameraEffect(camera, "focusRange", 300));
    QVERIFY(editor.setCameraEffect(camera, "blur", 100));
    QVERIFY(editor.setCameraEffect(camera, "fogStart", 1200));
    QVERIFY(editor.setCameraEffect(camera, "fogRange", 1000));
    QVERIFY(editor.setCameraEffect(camera, "fog", 60));
    QVERIFY(editor.setFogColor(camera, QColor("#90aacc")));
    QCOMPARE(editor.projectedLayer(near, 0).value("blur").toDouble(), 0);
    QCOMPARE(editor.projectedLayer(near, 0).value("fog").toDouble(), 0);
    QCOMPARE(editor.projectedLayer(far, 0).value("blur").toDouble(), 100);
    QCOMPARE(editor.projectedLayer(far, 0).value("fog").toDouble(), 0.6);
    QVERIFY(editor.togglePropertyKey(camera, "focusDistance", 0));
    QVERIFY(editor.togglePropertyKey(camera, "fog", 0));
    QVERIFY(editor.togglePropertyKey(camera, "fogColor", 0));
    editor.seekFrame(30);
    QVERIFY(editor.setCameraEffect(camera, "focusDistance", 2200));
    QVERIFY(editor.setCameraEffect(camera, "fog", 100));
    QVERIFY(editor.setFogColor(camera, QColor("#b0ccee")));
    QCOMPARE(editor.propertyAtFrame(camera, "focusDistance", 15).value("x").toDouble(), 1600.);
    QCOMPARE(editor.projectedLayer(middle, 15).value("blur").toDouble(), 0.);
    QVERIFY(editor.projectedLayer(near, 15).value("blur").toDouble() > 0);
    QVERIFY(editor.projectedLayer(far, 15).value("blur").toDouble() > 0);
    QCOMPARE(editor.projectedLayer(far, 15).value("fogColor").value<QColor>(), QColor("#a0bbdd"));
    QCOMPARE(editor.projectedLayer(near, 30).value("blur").toDouble(), 100.);
    QCOMPARE(editor.projectedLayer(far, 30).value("blur").toDouble(), 0.);
    const auto path = QUrl::fromLocalFile(directory.filePath("effects.luma"));
    QVERIFY(editor.saveAs(path));
    QVERIFY(editor.openProject(path));
    QCOMPARE(editor.projectedLayer(near, 30).value("blur").toDouble(), 100.);
    QCOMPARE(editor.projectedLayer(far, 0).value("fogColor").value<QColor>(), QColor("#90aacc"));
    QCOMPARE(editor.projectedLayer(far, 15).value("fog").toDouble(), 0.8);
    editor.toggleVisibility(camera);
    QVERIFY(!editor.projectedLayer(far, 0).contains("fog"));
}

void ProjectTests::defaultCameraFillsGapsAndPreservesOldProjects() {
    QTemporaryDir directory;
    EditorController editor(nullptr, directory.path());
    editor.addShape("rectangle");
    const auto artwork = editor.selectedId();
    editor.addCamera();
    const auto wide = editor.selectedId();
    QVERIFY(editor.togglePropertyKey(wide, "position", 0));
    editor.seekFrame(60);
    QVERIFY(editor.editAnimatedProperty(wide, "position", 1160, 540));
    QVERIFY(editor.setLayerTiming(wide, 500, 1000));
    editor.addCamera();
    const auto close = editor.selectedId();
    QVERIFY(editor.setLayerTiming(close, 900, 1500));
    QVERIFY(editor.activeCameraAtFrame(0).isEmpty());
    QVERIFY(editor.activeCameraAtFrame(45).isEmpty());
    const auto old = QUrl::fromLocalFile(directory.filePath("old.luma"));
    QVERIFY(editor.saveAs(old));
    QFile fixture(old.toLocalFile());
    QVERIFY(fixture.open(QIODevice::ReadOnly));
    auto json = QJsonDocument::fromJson(fixture.readAll()).object();
    fixture.close();
    json.insert("version", 9);
    QVERIFY(fixture.open(QIODevice::WriteOnly | QIODevice::Truncate));
    const auto bytes = QJsonDocument(json).toJson();
    QCOMPARE(fixture.write(bytes), bytes.size());
    fixture.close();
    QVERIFY(editor.openProject(old));
    QVERIFY(editor.activeCameraAtFrame(45).isEmpty());
    QVERIFY(!editor.setDefaultCamera(artwork));
    QVERIFY(editor.setDefaultCamera(wide));
    QCOMPARE(editor.activeCameraAtFrame(0).value("id").toString(), wide);
    QCOMPARE(editor.activeCameraAtFrame(26).value("id").toString(), wide);
    QCOMPARE(editor.activeCameraAtFrame(27).value("id").toString(), close);
    QVERIFY(!editor.activeCameraAtFrame(44).value("fallback").toBool());
    QVERIFY(editor.activeCameraAtFrame(45).value("fallback").toBool());
    QCOMPARE(editor.projectedLayer(artwork, 0).value("x").toDouble(), 910.);
    QCOMPARE(editor.projectedLayer(artwork, 60).value("x").toDouble(), 860.);
    editor.toggleVisibility(wide);
    QVERIFY(editor.activeCameraAtFrame(45).isEmpty());
    editor.undo();
    QCOMPARE(editor.activeCameraAtFrame(45).value("id").toString(), wide);
    const auto current = QUrl::fromLocalFile(directory.filePath("current.luma"));
    QVERIFY(editor.saveAs(current));
    QVERIFY(editor.openProject(current));
    QCOMPARE(editor.defaultCameraId(), wide);
    editor.selectLayer(wide);
    editor.removeSelected();
    QVERIFY(editor.defaultCameraId().isEmpty());
    editor.undo();
    QCOMPARE(editor.defaultCameraId(), wide);
    QVERIFY(editor.setDefaultCamera({}));
    QVERIFY(editor.activeCameraAtFrame(45).isEmpty());
}

void ProjectTests::cameraCutAndAnimatedLensUseTheSameFrame() {
    QTemporaryDir directory;
    EditorController editor(nullptr, directory.path());
    editor.addShape("rectangle");
    const auto shape = editor.selectedId();
    editor.moveLayer(shape, 1060, 540);
    editor.addCamera();
    const auto first = editor.selectedId();
    editor.addCamera();
    const auto second = editor.selectedId();
    editor.seekFrame(30);
    QVERIFY(editor.startCameraHere(second));
    QCOMPARE(editor.activeCameraAtFrame(29).value("id").toString(), first);
    QCOMPARE(editor.activeCameraAtFrame(30).value("id").toString(), second);
    QVERIFY(editor.togglePropertyKey(second, "rotation", 30));
    QVERIFY(editor.togglePropertyKey(second, "depth", 30));
    QVERIFY(editor.togglePropertyKey(second, "fov", 30));
    editor.seekFrame(60);
    QVERIFY(editor.editAnimatedProperty(second, "rotation", 90));
    QVERIFY(editor.editAnimatedProperty(second, "depth", -960));
    QVERIFY(editor.editAnimatedProperty(second, "fov", 90));
    QCOMPARE(editor.propertyAtFrame(second, "fov", 45).value("x").toDouble(), 75);
    const auto shot = editor.projectedLayer(shape, 60);
    QVERIFY(std::abs(shot.value("x").toDouble() - 960) < 0.001);
    QVERIFY(std::abs(shot.value("y").toDouble() - 440) < 0.001);
    QCOMPARE(shot.value("rotation").toDouble(), -90);
    const auto inverse = editor.worldFromCanvas(shot.value("x").toDouble(), shot.value("y").toDouble());
    QVERIFY(std::abs(inverse.value("x").toDouble() - 1060) < 0.001);
    editor.toggleVisibility(second);
    QCOMPARE(editor.activeCameraAtFrame(60).value("id").toString(), first);
}

void ProjectTests::customEasingChangesOnlyIncomingInterval() {
    QTemporaryDir directory;
    EditorController editor(nullptr, directory.path());
    editor.addShape("rectangle");
    const auto id = editor.selectedId();
    QVERIFY(editor.togglePropertyKey(id, "opacity", 0));
    editor.seekFrame(30);
    QVERIFY(editor.editAnimatedProperty(id, "opacity", 0));
    editor.seekFrame(60);
    QVERIFY(editor.editAnimatedProperty(id, "opacity", 100));
    const QString custom = "bezier:0.333333333,0,0.666666667,0";
    QVERIFY(editor.setPropertyKeyEasing(id, "opacity", 30, custom));
    QVERIFY(!editor.setPropertyKeyEasing(id, "opacity", 30, "bezier:0,0,nan,1"));
    auto opacity = [&] (int frame) { return editor.propertyAtFrame(id, "opacity", frame).value("x").toDouble(); };
    QCOMPARE(opacity(0), 100);
    QVERIFY(std::abs(opacity(15) - 87.5) < 0.001);
    QCOMPARE(opacity(30), 0);
    QCOMPARE(opacity(45), 50);
    const auto path = QUrl::fromLocalFile(directory.filePath("eased.luma"));
    QVERIFY(editor.saveAs(path));
    QVERIFY(editor.openProject(path));
    QCOMPARE(editor.propertyKeyEasing(id, "opacity", 30), custom);
    QVERIFY(std::abs(opacity(15) - 87.5) < 0.001);
}

void ProjectTests::easingPresetsAnimateAndReopen() {
    QTemporaryDir directory;
    EditorController editor(nullptr, directory.path());
    editor.addShape("rectangle");
    const auto id = editor.selectedId();
    QVERIFY(editor.togglePropertyKey(id, "depth", 0));
    editor.seekFrame(60);
    QVERIFY(editor.editAnimatedProperty(id, "depth", 100));
    for (const QString &family : {QString("sine"), QString("quad"), QString("cubic"), QString("quart"),
                                  QString("quint"), QString("expo"), QString("circ"), QString("elastic"),
                                  QString("back"), QString("bounce")}) {
        for (const QString &direction : {QString("in"), QString("out"), QString("in-out")}) {
            const QString preset = family == "quad" ? "ease-" + direction : family + "-" + direction;
            QVERIFY2(editor.setPropertyKeyEasing(id, "depth", 60, preset), qPrintable(preset));
            QCOMPARE(editor.easingProgress(preset, 0), 0.0);
            QCOMPARE(editor.easingProgress(preset, 1), 1.0);
            QVERIFY(qAbs(editor.easingProgress(preset, 0.25) - 0.25) > 0.001);
        }
    }
    QVERIFY(editor.setPropertyKeyEasing(id, "depth", 60, "cubic-in"));
    QCOMPARE(editor.propertyAtFrame(id, "depth", 30).value("x").toDouble(), 12.5);
    QVERIFY(editor.setPropertyKeyEasing(id, "depth", 60, "elastic-out"));
    QVERIFY(editor.propertyAtFrame(id, "depth", 6).value("x").toDouble() > 100);
    const auto path = QUrl::fromLocalFile(directory.filePath("presets.luma"));
    QVERIFY(editor.saveAs(path));
    QVERIFY(editor.openProject(path));
    QCOMPARE(editor.propertyKeyEasing(id, "depth", 60), QString("elastic-out"));
    QVERIFY(editor.propertyAtFrame(id, "depth", 6).value("x").toDouble() > 100);
}

void ProjectTests::appearanceKeysKeepFillAndStrokeIndependent() {
    QTemporaryDir directory;
    EditorController editor(nullptr, directory.path());
    editor.addShape("rectangle");
    const auto id = editor.selectedId();
    const QColor startFill(255, 0, 0, 255), finishFill(0, 0, 255, 0), startStroke(16, 32, 48, 204);
    editor.setLayerColor(id, startFill);
    QVERIFY(editor.setLayerStroke(id, startStroke, 4));
    QVERIFY(editor.togglePropertyKey(id, "fillColor", 0));
    QVERIFY(editor.togglePropertyKey(id, "strokeColor", 0));
    QVERIFY(editor.togglePropertyKey(id, "strokeWidth", 0));
    editor.seekFrame(60);
    editor.setLayerColor(id, finishFill);
    QVERIFY(editor.hasPropertyKey(id, "fillColor", 60));
    QVERIFY(!editor.hasPropertyKey(id, "strokeColor", 60));
    QVERIFY(!editor.hasPropertyKey(id, "strokeWidth", 60));
    const QColor finishStroke(160, 80, 0, 204);
    QVERIFY(editor.setLayerStroke(id, finishStroke, 12));
    const auto pose = [&] { return editor.projectedLayer(id, 30); };
    QCOMPARE(pose().value("fillColor").value<QColor>(), QColor(128, 0, 128, 128));
    QCOMPARE(pose().value("strokeColor").value<QColor>(), QColor(88, 56, 24, 204));
    QCOMPARE(pose().value("strokeWidth").toDouble(), 8.0);
    QCOMPARE(pose().value("opacity").toDouble(), 1.0);
    editor.undo();
    QCOMPARE(pose().value("strokeColor").value<QColor>(), startStroke);
    QCOMPARE(pose().value("strokeWidth").toDouble(), 4.0);
    QCOMPARE(pose().value("fillColor").value<QColor>(), QColor(128, 0, 128, 128));
    editor.redo();
    QVERIFY(editor.setPropertyKeyEasing(id, "fillColor", 60, "ease-in"));
    QCOMPARE(pose().value("fillColor").value<QColor>(), QColor(191, 0, 64, 191));
    QVERIFY(!editor.editAnimatedProperty(id, "fillColor", 0, 256));
    const auto path = QUrl::fromLocalFile(directory.filePath("appearance.luma"));
    QVERIFY(editor.saveAs(path));
    QVERIFY(editor.openProject(path));
    QCOMPARE(pose().value("fillColor").value<QColor>(), QColor(191, 0, 64, 191));
    QCOMPARE(pose().value("strokeColor").value<QColor>(), QColor(88, 56, 24, 204));
    QCOMPARE(pose().value("strokeWidth").toDouble(), 8.0);
}

void ProjectTests::rasterizedImageEditsAreScopedAndPersistent() {
    QTemporaryDir directory;
    QImage source(20, 20, QImage::Format_ARGB32);
    source.fill(Qt::red);
    const auto path = directory.filePath("source.png");
    QVERIFY(source.save(path));
    EditorController editor(nullptr, directory.path());
    QVERIFY(editor.addImage(QUrl::fromLocalFile(path)));
    const auto id = editor.selectedId();
    QVERIFY(editor.setLayerGeometry(id, 100, 100, 20, 20));
    const auto region = [](int x, int y) {
        return QVariantList{QVariantMap{{"x", x}, {"y", y}}, QVariantMap{{"x", x + 10}, {"y", y}},
            QVariantMap{{"x", x + 10}, {"y", y + 10}}, QVariantMap{{"x", x}, {"y", y + 10}}};
    };
    const auto selected = region(90, 90);
    QVERIFY(editor.bitmapSelectionTarget(selected).isEmpty());
    QVERIFY(!editor.deleteBitmapSelection(id, selected));
    QVERIFY(editor.rasterizeImage(id));
    QCOMPARE(editor.assets().size(), 2);
    QCOMPARE(editor.assets().first().toMap().value("type").toString(), QString("image"));
    QCOMPARE(editor.bitmapSelectionTarget(selected), id);
    const auto rasterAsset = editor.assets().last().toMap().value("id").toString();
    QVERIFY(editor.addAssetToCanvas(rasterAsset));
    const auto copy = editor.selectedId();
    const auto pixels = [&](int index) { return editor.bitmapImage(index == 0 ? id : copy); };
    QVERIFY(editor.moveBitmapSelection(id, selected, -8, 0));
    QCOMPARE(pixels(0).size(), QSize(28, 20));
    QCOMPARE(pixels(0).pixelColor(1, 3), QColor(Qt::red));
    QCOMPARE(pixels(0).pixelColor(12, 3).alpha(), 0);
    QCOMPARE(pixels(0).pixelColor(24, 3), QColor(Qt::red));
    QCOMPARE(pixels(1).pixelColor(4, 3), QColor(Qt::red));
    QVERIFY(editor.deleteBitmapSelection(id, region(82, 90)));
    QCOMPARE(pixels(0).pixelColor(1, 3).alpha(), 0);
    editor.undo();
    QCOMPARE(pixels(0).pixelColor(1, 3), QColor(Qt::red));
    editor.redo();
    QCOMPARE(pixels(0).pixelColor(1, 3).alpha(), 0);
    const auto projectPath = QUrl::fromLocalFile(directory.filePath("bitmap.luma"));
    QVERIFY(editor.saveAs(projectPath));
    QVERIFY(editor.openProject(projectPath));
    QCOMPARE(pixels(0).size(), QSize(28, 20));
    QCOMPARE(pixels(0).pixelColor(1, 3).alpha(), 0);
    QCOMPARE(pixels(1).pixelColor(4, 3), QColor(Qt::red));
    QCOMPARE(QImage(path).pixelColor(4, 3), QColor(Qt::red));
}

void ProjectTests::segmentedEasingEvaluatesAndReopens() {
    QTemporaryDir directory;
    EditorController editor(nullptr, directory.path());
    const QString original = "bezier:0.85,0.05,0.35,0.95";
    const auto subdivided = editor.editableBezierEasing(original, 0.63);
    QVERIFY(subdivided.startsWith("bezier-chain:"));
    for (int i = 0; i <= 100; ++i) {
        const double progress = i / 100.0;
        QVERIFY(qAbs(editor.easingProgress(subdivided, progress) - editor.easingProgress(original, progress)) < 0.000001);
    }
    const auto converted = editor.editableBezierEasing("sine-in-out", 0.42);
    QVERIFY(converted.startsWith("bezier-chain:"));
    QVERIFY(qAbs(editor.easingProgress(converted, 0.75) - editor.easingProgress("sine-in-out", 0.75)) < 0.01);
    editor.addShape("rectangle");
    const auto id = editor.selectedId();
    QVERIFY(editor.togglePropertyKey(id, "depth", 0));
    editor.seekFrame(60);
    QVERIFY(editor.editAnimatedProperty(id, "depth", 100));
    const QString curve = "bezier-chain:0.1,0.25,0.3,0.75,0.4,0.9;0.6,0.9,0.8,1,1,1";
    QVERIFY(editor.setPropertyKeyEasing(id, "depth", 60, curve));
    const auto depth = [&](int frame) { return editor.propertyAtFrame(id, "depth", frame).value("x").toDouble(); };
    QVERIFY(qAbs(depth(12) - 48.75) < 0.00001);
    QCOMPARE(depth(24), 90.0);
    QCOMPARE(depth(60), 100.0);
    QVERIFY(!editor.setPropertyKeyEasing(id, "depth", 60, "bezier-chain:0.1,0,0.3,1,0.4,0.5;0.6,0.8,0.8,1,0.3,0.9;0.8,1,0.9,1,1,1"));
    QVERIFY(!editor.setPropertyKeyEasing(id, "depth", 60, "bezier-chain:0.1,0,0.3,nan,0.4,0.5;0.6,0.8,0.8,1,1,1"));
    QVERIFY(!editor.setPropertyKeyEasing(id, "depth", 60, "bezier-chain:0.1,0,0.3,1,0.4,0.5;0.2,0.8,0.8,1,1,1"));
    QVERIFY(!editor.setPropertyKeyEasing(id, "depth", 60, "bezier-chain:0.2,0,0.8,1,0.9999999999999,1"));
    editor.undo();
    QCOMPARE(depth(24), 40.0);
    editor.redo();
    const auto path = QUrl::fromLocalFile(directory.filePath("easing-nodes.luma"));
    QVERIFY(editor.saveAs(path));
    QVERIFY(editor.openProject(path));
    QCOMPARE(editor.propertyKeyEasing(id, "depth", 60), curve);
    QVERIFY(qAbs(depth(12) - 48.75) < 0.00001);
}

void ProjectTests::propertyTracksSurviveTrimSplitAndReopen() {
    QTemporaryDir directory;
    EditorController editor(nullptr, directory.path());
    editor.addShape("rectangle");
    const auto id = editor.selectedId();
    for (const auto &name : {"rotation", "scale", "opacity", "depth"})
        QVERIFY(editor.togglePropertyKey(id, QString::fromLatin1(name), 0));
    editor.seekFrame(60);
    QVERIFY(editor.editAnimatedProperty(id, "rotation", 90));
    QVERIFY(editor.editAnimatedProperty(id, "scale", 300, 200));
    QVERIFY(editor.editAnimatedProperty(id, "opacity", 20));
    QVERIFY(editor.editAnimatedProperty(id, "depth", 300));
    QCOMPARE(editor.propertyAtFrame(id, "rotation", 30).value("x").toDouble(), 45);
    QCOMPARE(editor.propertyAtFrame(id, "opacity", 30).value("x").toDouble(), 60);
    QCOMPARE(editor.propertyAtFrame(id, "depth", 30).value("x").toDouble(), 150);
    QVERIFY(editor.copyPropertyKey(id, "rotation", 60));
    QVERIFY(editor.pastePropertyKey(id, "rotation", 90));
    QVERIFY(editor.movePropertyKey(id, "rotation", 3000, 100));
    QVERIFY(!editor.hasPropertyKey(id, "rotation", 90));
    QVERIFY(editor.hasPropertyKey(id, "rotation", 100));
    QVERIFY(!editor.movePropertyKey(id, "rotation", 100 * 1000.0 / 30, 60));
    QVERIFY(editor.setLayerTiming(id, 500, 2800));
    QVERIFY(!editor.hasPropertyKey(id, "rotation", 0));
    QVERIFY(editor.setLayerTiming(id, 0, 5000));
    QCOMPARE(editor.propertyAtFrame(id, "rotation", 30).value("x").toDouble(), 45);
    editor.seekFrame(30);
    QVERIFY(editor.splitSelectedLayer());
    const auto right = editor.selectedId();
    QCOMPARE(editor.propertyAtFrame(right, "opacity", 30).value("x").toDouble(), 60);
    const auto path = QUrl::fromLocalFile(directory.filePath("properties.luma"));
    QVERIFY(editor.saveAs(path));
    QVERIFY(editor.openProject(path));
    QVERIFY(editor.hasPropertyKey(right, "rotation", 100));
    QCOMPARE(editor.propertyAtFrame(right, "scale", 60).value("y").toDouble(), 200);
    QCOMPARE(editor.propertyAtFrame(right, "opacity", 30).value("x").toDouble(), 60);
}

void ProjectTests::linkedArtworkUsesLocalValidatedBytes() {
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    QVERIFY(MediaSafety::localPath(QStringLiteral("//invalid.example/share/image.png")).isEmpty());
    QVERIFY(MediaSafety::localPath(QStringLiteral("relative.png")).isEmpty());
    const auto path = directory.filePath("art.svg");
    const auto writeSvg = [&path](const QByteArray &bytes) {
        QFile file(path);
        return file.open(QIODevice::WriteOnly | QIODevice::Truncate) && file.write(bytes) == bytes.size();
    };
    const QByteArray rectangle = R"(<svg xmlns="http://www.w3.org/2000/svg" width="24" height="18"><rect width="24" height="18" fill="red"/></svg>)";
    QVERIFY(writeSvg(rectangle));
    QCOMPARE(MediaSafety::imageSize(path, true), QSize(24, 18));
    QVERIFY(MediaSafety::imageSize(path, false).isEmpty());
    QVERIFY(!MediaSafety::image(path, true, {}).isNull());
    EditorController editor(nullptr, directory.path());
    QVERIFY(editor.addSvg(QUrl::fromLocalFile(path)));
    const QByteArray external = R"(<svg xmlns="http://www.w3.org/2000/svg" width="24" height="18"><image href="local-placeholder.png" width="2" height="2"/></svg>)";
    QVERIFY(writeSvg(external));
    QVERIFY(MediaSafety::svgData(path).isEmpty());
    QVERIFY(MediaSafety::image(path, true, {}).isNull());
    QVERIFY(!editor.addSvg(QUrl::fromLocalFile(path)));
    QVERIFY(!editor.convertSvgToPath(editor.selectedId()));
    Project linked;
    Layer blocked;
    blocked.id = "blocked"; blocked.type = "image"; blocked.assetId = "remote";
    blocked.sourcePath = "//invalid.example/share/image.png";
    linked.layers.append(blocked);
    blocked.id = "remote"; blocked.assetId.clear();
    linked.assets.append(blocked);
    const auto project = directory.filePath("linked.luma");
    QVERIFY(ProjectStore::save(project, linked));
    QVERIFY(editor.openProject(QUrl::fromLocalFile(project)));
    const auto unavailable = [](const QVariant &item) {
        const auto row = item.toMap();
        return row.value("missing").toBool() && row.value("sourceUrl").toUrl().isEmpty()
            && row.value("previewUrl").toString().isEmpty();
    };
    QVERIFY(unavailable(editor.layers().first()));
    QVERIFY(unavailable(editor.assets().first()));
}

void ProjectTests::projectSaveLimitPreservesExistingFile() {
    QTemporaryDir directory;
    const QString path = directory.filePath("bounded.luma");
    Project project;
    QString error;
    QVERIFY(ProjectStore::save(path, project, &error));
    const QString originalName = project.name;
    project.name = QString(12 * 1024 * 1024, QChar(1));
    QVERIFY(!ProjectStore::save(path, project, &error));
    QVERIFY(error.contains(QStringLiteral("过大")));
    QVERIFY(ProjectStore::load(path, &project, &error));
    QCOMPARE(project.name, originalName);
    Layer layer;
    layer.positionKeys.resize(200001);
    project.layers.append(layer);
    QVERIFY(!ProjectStore::save(path, project, &error));
    QVERIFY(error.contains(QStringLiteral("关键帧")));
}

void ProjectTests::bulkKeyframeLoadIsSortedAndRejectsDuplicates() {
    QTemporaryDir directory;
    const QString path = directory.filePath("keys.luma");
    Project project;
    Layer layer;
    layer.id = "shape";
    layer.positionKeys = {{2000, {30, 40}, "ease-in"}, {500, {10, 20}}, {1000, {20, 30}}};
    project.layers.append(layer);
    QVERIFY(ProjectStore::save(path, project));
    Project opened;
    QVERIFY(ProjectStore::load(path, &opened));
    QCOMPARE(opened.layers.first().positionKeys.first().timeMs, 500);
    QCOMPARE(opened.layers.first().positionKeys.last().easing, QStringLiteral("ease-in"));
    project.layers[0].positionKeys[1].timeMs = 2000;
    QVERIFY(ProjectStore::save(path, project));
    QVERIFY(!ProjectStore::load(path, &opened));
    QCOMPARE(opened.layers.first().positionKeys.first().timeMs, 500);
}

void ProjectTests::versionTwoDoesNotInferShapeOwnershipFromNames() {
    QTemporaryDir directory;
    const QString path = directory.filePath("old.luma");
    Project project;
    Layer layer;
    layer.id = "layer";
    layer.name = "same";
    project.layers.append(layer);
    layer.id = "other-layer";
    project.layers.append(layer);
    layer.id = "asset";
    project.assets.append(layer);
    QVERIFY(ProjectStore::save(path, project));
    QFile file(path);
    QVERIFY(file.open(QIODevice::ReadOnly));
    auto legacy = QJsonDocument::fromJson(file.readAll()).object();
    file.close();
    QVERIFY(!legacy.isEmpty());
    legacy.insert("version", 2);
    const QByteArray bytes = QJsonDocument(legacy).toJson();
    QVERIFY(file.open(QIODevice::WriteOnly | QIODevice::Truncate));
    QCOMPARE(file.write(bytes), bytes.size());
    file.close();
    EditorController editor(nullptr, directory.path());
    QVERIFY(editor.openProject(QUrl::fromLocalFile(path)));
    QVERIFY(editor.removeAsset("asset"));
    QCOMPARE(editor.layers().size(), 2);
}

void ProjectTests::storageAndEditorShareProjectLimits() {
    QTemporaryDir directory;
    const QString path = directory.filePath("limits.luma");
    Project project;
    QVERIFY(ProjectStore::save(path, project));
    project.fps = 121;
    QVERIFY(!ProjectStore::save(path, project));
    EditorController editor(nullptr, directory.path());
    QVERIFY(!editor.configureProject(1920, 1080, 121, 5000));
    QFile file(path);
    QVERIFY(file.open(QIODevice::ReadOnly));
    QByteArray bytes = file.readAll();
    file.close();
    bytes.replace("\"fps\":30", "\"fps\":121");
    QVERIFY(file.open(QIODevice::WriteOnly | QIODevice::Truncate));
    QCOMPARE(file.write(bytes), bytes.size());
    file.close();
    QVERIFY(!ProjectStore::load(path, &project));
    QVERIFY(!editor.openProject(QUrl::fromLocalFile(path)));

    QVERIFY(editor.configureProject(1920, 1080, 30, 7200000));
    QVERIFY(editor.saveAs(QUrl::fromLocalFile(path)));
    editor.closeProject();
    QVERIFY(editor.openProject(QUrl::fromLocalFile(path)));
    QCOMPARE(editor.durationMs(), 7200000);
    QVERIFY(!editor.configureProject(1920, 1080, 30, 7200001));
    QVERIFY(ProjectStore::load(path, &project));
    project.durationMs = 7200001;
    QVERIFY(!ProjectStore::save(path, project));
}

void ProjectTests::insertingAndRemovingLayersPreservesExistingModelIndices() {
    QTemporaryDir directory;
    EditorController editor(nullptr, directory.path());
    editor.addShape("rectangle");
    const QString first = editor.selectedId();
    editor.addShape("ellipse");
    const QString second = editor.selectedId();
    editor.addShape("polygon");
    const QString third = editor.selectedId();
    auto *canvas = editor.layerModel();
    auto *timeline = editor.timelineModel();
    const QPersistentModelIndex canvasIndex(canvas->index(2, 0));
    const QPersistentModelIndex timelineIndex(timeline->index(0, 0));
    QCOMPARE(timelineIndex.data(Qt::UserRole).toMap().value("id").toString(), third);
    QSignalSpy canvasResets(canvas, &QAbstractItemModel::modelReset);
    QSignalSpy timelineResets(timeline, &QAbstractItemModel::modelReset);
    editor.selectLayer(second);
    editor.removeSelected();
    QCOMPARE(canvasResets.size(), 0);
    QCOMPARE(timelineResets.size(), 0);
    QCOMPARE(canvasIndex.row(), 1);
    QCOMPARE(timelineIndex.row(), 0);
    QCOMPARE(canvasIndex.data(Qt::UserRole).toMap().value("id").toString(), third);
    QCOMPARE(timelineIndex.data(Qt::UserRole).toMap().value("id").toString(), third);
    QVERIFY(editor.splitLayer(first, 30));
    QCOMPARE(canvasResets.size(), 0);
    QCOMPARE(timelineResets.size(), 0);
    QCOMPARE(canvasIndex.row(), 2);
    QCOMPARE(timelineIndex.row(), 0);
    QCOMPARE(canvasIndex.data(Qt::UserRole).toMap().value("id").toString(), third);
    editor.undo();
    QCOMPARE(canvasIndex.row(), 1);
    QCOMPARE(canvasIndex.data(Qt::UserRole).toMap().value("id").toString(), third);
}

void ProjectTests::projectRoundTripPreservesLayerAndCanvas() {
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    Project source;
    source.name = QStringLiteral("动画测试");
    source.width = 1280;
    source.height = 720;
    Layer shape;
    shape.id = QStringLiteral("shape-1");
    shape.name = QStringLiteral("矩形 1");
    shape.x = 341.5;
    shape.y = 281.25;
    shape.visible = false;
    PositionTrack::setKey(shape, 0.0, QPointF(100, 200));
    PositionTrack::setKey(shape, 1.0, QPointF(500, 600));
    QVERIFY(PositionTrack::setEasing(shape, 1.0, QStringLiteral("ease-in")));
    source.layers.append(shape);
    const QString path = directory.filePath(QStringLiteral("scene.luma"));
    QString error;
    QVERIFY2(ProjectStore::save(path, source, &error), qPrintable(error));
    Project loaded;
    QVERIFY2(ProjectStore::load(path, &loaded, &error), qPrintable(error));
    QCOMPARE(loaded.name, source.name);
    QCOMPARE(loaded.width, 1280);
    QCOMPARE(loaded.height, 720);
    QCOMPARE(loaded.layers.size(), 1);
    QCOMPARE(loaded.layers[0].id, QStringLiteral("shape-1"));
    QCOMPARE(loaded.layers[0].x, 341.5);
    QCOMPARE(loaded.layers[0].y, 281.25);
    QCOMPARE(loaded.layers[0].visible, false);
    QCOMPARE(loaded.layers[0].positionKeys.size(), 2);
    QCOMPARE(loaded.layers[0].positionKeys.last().easing, QStringLiteral("ease-in"));
    QCOMPARE(PositionTrack::evaluate(loaded.layers[0], 0.5), QPointF(200, 300));
}

void ProjectTests::invalidFileDoesNotReplaceOpenProject() {
    QTemporaryDir directory;
    const QString path = directory.filePath(QStringLiteral("bad.luma"));
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write("{not valid json");
    file.close();
    Project current;
    current.name = QStringLiteral("保留当前工程");
    QString error;
    QVERIFY(!ProjectStore::load(path, &current, &error));
    QVERIFY(!error.isEmpty());
    QCOMPARE(current.name, QStringLiteral("保留当前工程"));
}

void ProjectTests::addingAndMovingShapesCanBeUndone() {
    EditorController editor;
    editor.addShape(QStringLiteral("rectangle"));
    QCOMPARE(editor.layers().size(), 1);
    const QString id = editor.layers().first().toMap().value("id").toString();
    QVERIFY(!id.isEmpty());
    editor.moveLayer(id, 300, 400);
    QCOMPARE(editor.layers().first().toMap().value("x").toDouble(), 300.0);
    editor.undo();
    QCOMPARE(editor.layers().first().toMap().value("x").toDouble(), 960.0);
    editor.undo();
    QCOMPARE(editor.layers().size(), 0);
    editor.redo();
    QCOMPARE(editor.layers().size(), 1);
}

void ProjectTests::editingCanBeSavedAndOpened() {
    QTemporaryDir directory;
    const QString path = directory.filePath(QStringLiteral("edit.luma"));
    EditorController editor;
    editor.addShape(QStringLiteral("ellipse"));
    QVERIFY(editor.dirty());
    QVERIFY(editor.saveAs(QUrl::fromLocalFile(path)));
    QVERIFY(!editor.dirty());
    EditorController reopened;
    QVERIFY(reopened.openProject(QUrl::fromLocalFile(path)));
    QCOMPARE(reopened.layers().size(), 1);
    QCOMPARE(reopened.layers().first().toMap().value("type").toString(), QStringLiteral("ellipse"));
}

void ProjectTests::recoveryKeepsIndependentOlderVersions() {
    QTemporaryDir directory;
    Project first;
    first.name = QStringLiteral("第一个版本");
    QString error;
    QVERIFY2(RecoveryStore::writeSnapshot(directory.path(), first, &error), qPrintable(error));
    Project second = first;
    second.name = QStringLiteral("第二个版本");
    QVERIFY2(RecoveryStore::writeSnapshot(directory.path(), second, &error), qPrintable(error));
    const QStringList paths = RecoveryStore::snapshots(directory.path());
    QCOMPARE(paths.size(), 2);
    QSet<QString> names;
    for (const QString &path : paths) {
        Project loaded;
        QVERIFY2(ProjectStore::load(path, &loaded, &error), qPrintable(error));
        names.insert(loaded.name);
    }
    QVERIFY(names.contains(QStringLiteral("第一个版本")));
    QVERIFY(names.contains(QStringLiteral("第二个版本")));
}

void ProjectTests::recoveryRestoresEditsWithoutOverwritingOriginal() {
    QTemporaryDir directory;
    const QString projectPath = directory.filePath(QStringLiteral("original.luma"));
    EditorController editor(nullptr, directory.filePath(QStringLiteral("recovery")));
    QVERIFY(editor.saveAs(QUrl::fromLocalFile(projectPath)));
    editor.addShape(QStringLiteral("ellipse"));
    QVERIFY(editor.takeRecoverySnapshot());
    const QVariantList entries = editor.recoveryEntries();
    QCOMPARE(entries.size(), 1);
    Project original;
    QVERIFY(ProjectStore::load(projectPath, &original));
    QVERIFY(original.layers.isEmpty());
    EditorController restored(nullptr, directory.filePath(QStringLiteral("recovery")));
    QVERIFY(restored.restoreRecovery(entries.first().toMap().value("path").toString()));
    QCOMPARE(restored.layers().size(), 1);
    QVERIFY(restored.currentPath().isEmpty());
    QVERIFY(restored.dirty());
}

void ProjectTests::autoSaveCanBeDisabledAndEnabled() {
    QTemporaryDir directory;
    EditorController editor(nullptr, directory.path());
    editor.addShape(QStringLiteral("rectangle"));
    editor.configureAutoSave(false, 5);
    QVERIFY(!editor.autoSaveEnabled());
    QCOMPARE(editor.autoSaveMinutes(), 5);
    QVERIFY(!editor.takeRecoverySnapshot());
    QVERIFY(editor.recoveryEntries().isEmpty());
    editor.configureAutoSave(true, 5);
    QVERIFY(editor.takeRecoverySnapshot());
    QCOMPARE(editor.recoveryEntries().size(), 1);
}

void ProjectTests::timerWritesRecoveryInBackground() {
    QTemporaryDir directory;
    EditorController editor(nullptr, directory.path());
    editor.addShape(QStringLiteral("rectangle"));
    auto *timer = editor.findChild<QTimer *>(QStringLiteral("autoSaveTimer"));
    QVERIFY(timer);
    timer->setInterval(20);
    QTRY_VERIFY_WITH_TIMEOUT(!editor.recoveryEntries().isEmpty(), 3000);
    const QString path = editor.recoveryEntries().first().toMap().value("path").toString();
    Project recovered;
    QVERIFY(ProjectStore::load(path, &recovered));
    QCOMPARE(recovered.layers.size(), 1);
    timer->stop();
}

void ProjectTests::timerPreservesDistinctRecoveryVersions() {
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    EditorController editor(nullptr, directory.path());
    editor.addShape("rectangle");
    auto *timer = editor.findChild<QTimer *>("autoSaveTimer");
    QVERIFY(timer);
    timer->setInterval(25);
    QTRY_COMPARE_WITH_TIMEOUT(editor.recoveryEntries().size(), 1, 2000);
    editor.selectLayer({});
    editor.seekFrame(10);
    QTest::qWait(200);
    QCOMPARE(editor.recoveryEntries().size(), 1);
    editor.addShape("ellipse");
    QTRY_COMPARE_WITH_TIMEOUT(editor.recoveryEntries().size(), 2, 2000);
    QTest::qWait(120);
    QCOMPARE(editor.recoveryEntries().size(), 2);
    editor.undo();
    QTRY_COMPARE_WITH_TIMEOUT(editor.recoveryEntries().size(), 3, 2000);
    timer->stop();
}

void ProjectTests::geometryAndColorCanBeEditedAndUndone() {
    EditorController editor;
    editor.addShape(QStringLiteral("rectangle"));
    const QString id = editor.layers().first().toMap().value("id").toString();
    editor.setLayerGeometry(id, 120, 240, 300, 150);
    QCOMPARE(editor.layers().first().toMap().value("width").toDouble(), 300.0);
    QCOMPARE(editor.layers().first().toMap().value("y").toDouble(), 240.0);
    editor.setLayerGeometry(id, 0, 0, -1, 100);
    QCOMPARE(editor.layers().first().toMap().value("width").toDouble(), 300.0);
    editor.setLayerColor(id, QColor(QStringLiteral("#c04466")));
    QCOMPARE(editor.layers().first().toMap().value("color").value<QColor>(), QColor(QStringLiteral("#c04466")));
    editor.undo();
    QCOMPARE(editor.layers().first().toMap().value("color").value<QColor>(), QColor(QStringLiteral("#55dcc1")));
    editor.undo();
    QCOMPARE(editor.layers().first().toMap().value("width").toDouble(), 400.0);
}

void ProjectTests::playheadSeeksAndPlaysWithoutChangingProject() {
    EditorController editor;
    QCOMPARE(editor.maxFrame(), 149);
    editor.seekFrame(5000);
    QCOMPARE(editor.currentFrame(), 149);
    editor.seekFrame(-1);
    QCOMPARE(editor.currentFrame(), 0);
    QVERIFY(!editor.dirty());
    editor.togglePlayback();
    QVERIFY(editor.playing());
    QTRY_VERIFY_WITH_TIMEOUT(editor.currentFrame() >= 1, 2000);
    editor.togglePlayback();
    QVERIFY(!editor.playing());
    QVERIFY(!editor.dirty());
}

void ProjectTests::positionKeyframesInterpolateAndHold() {
    Layer layer;
    PositionTrack::setKey(layer, 0.2, QPointF(100, 200));
    PositionTrack::setKey(layer, 0.8, QPointF(700, 500));
    QCOMPARE(PositionTrack::evaluate(layer, 0.0), QPointF(100, 200));
    QCOMPARE(PositionTrack::evaluate(layer, 0.5), QPointF(400, 350));
    QCOMPARE(PositionTrack::evaluate(layer, 1.0), QPointF(700, 500));
    PositionTrack::setKey(layer, 0.2, QPointF(200, 300));
    QCOMPARE(layer.positionKeys.size(), 2);
    QCOMPARE(PositionTrack::evaluate(layer, 0.2), QPointF(200, 300));
}

void ProjectTests::editingPositionAcrossTimeCreatesPlayableKeyframes() {
    QTemporaryDir directory;
    EditorController editor(nullptr, directory.path());
    editor.addShape(QStringLiteral("rectangle"));
    const QString id = editor.selectedId();
    editor.addPositionKeyframe();
    editor.seekFrame(90);
    editor.moveLayer(id, 1560, 540);
    QCOMPARE(editor.positionAtFrame(id, 45).value("x").toDouble(), 1260.0);
    const QString path = directory.filePath(QStringLiteral("animation.luma"));
    QVERIFY(editor.saveAs(QUrl::fromLocalFile(path)));
    EditorController reopened(nullptr, directory.path());
    QVERIFY(reopened.openProject(QUrl::fromLocalFile(path)));
    QCOMPARE(reopened.positionAtFrame(id, 45).value("x").toDouble(), 1260.0);
    editor.undo();
    QCOMPARE(editor.positionAtFrame(id, 45).value("x").toDouble(), 960.0);
}

void ProjectTests::perspectiveMovesDistantLayersLessThanNearLayers() {
    CameraPose camera;
    camera.x = 1360;
    const auto near = Projection::project(1920, 1080, camera, QPointF(960, 540), 0);
    const auto far = Projection::project(1920, 1080, camera, QPointF(960, 540), 1662.7688);
    QVERIFY(near.visible);
    QVERIFY(far.visible);
    QVERIFY(qAbs(near.center.x() - 560) < 0.1);
    QVERIFY(qAbs(far.center.x() - 760) < 0.1);
    QVERIFY(qAbs(far.scale - 0.5) < 0.001);
    camera.perspective = false;
    const auto orthographic = Projection::project(1920, 1080, camera, QPointF(960, 540), 1662.7688);
    QVERIFY(qAbs(orthographic.center.x() - 560) < 0.1);
    QVERIFY(qAbs(orthographic.scale - 1) < 0.001);
    camera.perspective = true;
    QVERIFY(!Projection::project(1920, 1080, camera, QPointF(960, 540), -1700).visible);
}

void ProjectTests::cameraAndDepthAffectPreviewAndSurviveSaving() {
    QTemporaryDir directory;
    EditorController editor(nullptr, directory.path());
    editor.addShape(QStringLiteral("rectangle"));
    const QString shapeId = editor.selectedId();
    editor.setLayerDepth(shapeId, 1662.7688);
    editor.addCamera();
    const QString cameraId = editor.selectedId();
    QVERIFY(cameraId != shapeId);
    editor.moveLayer(cameraId, 1360, 540);
    const auto projected = editor.projectedLayer(shapeId, 0);
    QVERIFY(projected.value("visible").toBool());
    QVERIFY(qAbs(projected.value("x").toDouble() - 760) < 0.1);
    const QString path = directory.filePath(QStringLiteral("camera.luma"));
    QVERIFY(editor.saveAs(QUrl::fromLocalFile(path)));
    EditorController reopened(nullptr, directory.path());
    QVERIFY(reopened.openProject(QUrl::fromLocalFile(path)));
    QVERIFY(qAbs(reopened.projectedLayer(shapeId, 0).value("x").toDouble() - 760) < 0.1);
    reopened.setCameraPerspective(cameraId, false);
    QVERIFY(qAbs(reopened.projectedLayer(shapeId, 0).value("x").toDouble() - 560) < 0.1);
}

void ProjectTests::removingLastPositionKeyframeKeepsCurrentPosition() {
    EditorController editor;
    editor.addShape(QStringLiteral("rectangle"));
    const QString id = editor.selectedId();
    editor.addPositionKeyframe();
    QVERIFY(editor.hasPositionKeyframe(id, 0));
    editor.seekFrame(90);
    editor.moveLayer(id, 1400, 600);
    QVERIFY(editor.hasPositionKeyframe(id, 90));
    editor.seekFrame(0);
    editor.removePositionKeyframe();
    QVERIFY(!editor.hasPositionKeyframe(id, 0));
    editor.seekFrame(90);
    editor.removePositionKeyframe();
    QVERIFY(!editor.hasPositionKeyframe(id, 90));
    QCOMPARE(editor.positionAtFrame(id, 0).value("x").toDouble(), 1400.0);
    editor.undo();
    QVERIFY(editor.hasPositionKeyframe(id, 90));
}

void ProjectTests::movingLayerNotifiesViewsOnce() {
    EditorController editor;
    editor.addShape(QStringLiteral("rectangle"));
    const QString id = editor.selectedId();
    QSignalSpy changes(&editor, &EditorController::projectChanged);
    editor.moveLayer(id, 200, 300);
    QCOMPARE(changes.size(), 1);
}

void ProjectTests::missingImageCanBeRelinkedWithoutLosingEdits() {
    QTemporaryDir directory;
    const QString imagePath = directory.filePath(QStringLiteral("source.png"));
    QImage image(40, 20, QImage::Format_ARGB32);
    image.fill(Qt::red);
    QVERIFY(image.save(imagePath));
    EditorController editor(nullptr, directory.path());
    QVERIFY(editor.addImage(QUrl::fromLocalFile(imagePath)));
    const QString id = editor.selectedId();
    editor.moveLayer(id, 300, 400);
    const QString projectPath = directory.filePath(QStringLiteral("image.luma"));
    QVERIFY(editor.saveAs(QUrl::fromLocalFile(projectPath)));
    const QString movedPath = directory.filePath(QStringLiteral("moved.png"));
    QVERIFY(QFile::rename(imagePath, movedPath));
    EditorController reopened(nullptr, directory.path());
    QVERIFY(reopened.openProject(QUrl::fromLocalFile(projectPath)));
    QVERIFY(reopened.layers().first().toMap().value("missing").toBool());
    QVERIFY(reopened.relinkImage(id, QUrl::fromLocalFile(movedPath)));
    QVERIFY(!reopened.layers().first().toMap().value("missing").toBool());
    QCOMPARE(reopened.assets().size(), 1);
    QVERIFY(!reopened.assets().first().toMap().value("missing").toBool());
    QVERIFY(reopened.packageProject(QUrl::fromLocalFile(directory.path())));
    QTRY_VERIFY(!reopened.packaging());
    QVERIFY2(QFile::exists(reopened.packagedProjectPath()), qPrintable(reopened.packageStatus()));
    QCOMPARE(reopened.positionAtFrame(id, 0).value("x").toDouble(), 300.0);
    reopened.undo();
    QVERIFY(reopened.layers().first().toMap().value("missing").toBool());
}

void ProjectTests::relinkingRestoredOriginalPathRefreshesViews() {
    QTemporaryDir directory;
    const QString path = directory.filePath(QStringLiteral("source.png"));
    QImage image(20, 20, QImage::Format_ARGB32);
    image.fill(Qt::red);
    QVERIFY(image.save(path));
    EditorController editor(nullptr, directory.path());
    QVERIFY(editor.addImage(QUrl::fromLocalFile(path)));
    const QString id = editor.selectedId();
    const QString temporary = directory.filePath(QStringLiteral("away.png"));
    QVERIFY(QFile::rename(path, temporary));
    QVERIFY(editor.layers().first().toMap().value("missing").toBool());
    QVERIFY(QFile::rename(temporary, path));
    QSignalSpy changes(&editor, &EditorController::projectChanged);
    QVERIFY(editor.relinkImage(id, QUrl::fromLocalFile(path)));
    QCOMPARE(changes.size(), 1);
    QVERIFY(!editor.layers().first().toMap().value("missing").toBool());
}

void ProjectTests::layerTimingLimitsVisibilityAndSurvivesReopening() {
    QTemporaryDir directory;
    EditorController editor(nullptr, directory.path());
    editor.addShape(QStringLiteral("rectangle"));
    const QString id = editor.selectedId();
    QVERIFY(editor.setLayerTiming(id, 1000, 4000));
    QVERIFY(!editor.projectedLayer(id, 0).value("visible").toBool());
    QVERIFY(editor.projectedLayer(id, 30).value("visible").toBool());
    QVERIFY(editor.projectedLayer(id, 119).value("visible").toBool());
    QVERIFY(!editor.projectedLayer(id, 120).value("visible").toBool());
    QVERIFY(!editor.setLayerTiming(id, 4000, 1000));
    const QString path = directory.filePath(QStringLiteral("timing.luma"));
    QVERIFY(editor.saveAs(QUrl::fromLocalFile(path)));
    EditorController reopened(nullptr, directory.path());
    QVERIFY(reopened.openProject(QUrl::fromLocalFile(path)));
    QVERIFY(!reopened.projectedLayer(id, 0).value("visible").toBool());
    QVERIFY(reopened.projectedLayer(id, 30).value("visible").toBool());
    editor.undo();
    QVERIFY(editor.projectedLayer(id, 0).value("visible").toBool());
}

void ProjectTests::aSingleFrameLayerIsAllowed() {
    EditorController editor;
    editor.addShape(QStringLiteral("rectangle"));
    const QString id = editor.selectedId();
    QVERIFY(editor.setLayerTiming(id, 0, 33));
    QVERIFY(editor.projectedLayer(id, 0).value("visible").toBool());
    QVERIFY(!editor.projectedLayer(id, 1).value("visible").toBool());
}

void ProjectTests::easingChangesTheIntervalLeadingToAKeyframe() {
    Layer layer;
    PositionTrack::setKey(layer, 0, QPointF(0, 0));
    PositionTrack::setKey(layer, 1, QPointF(1000, 0));
    QVERIFY(PositionTrack::setEasing(layer, 1, QStringLiteral("ease-in")));
    QCOMPARE(PositionTrack::evaluate(layer, 0.5).x(), 250.0);
    QVERIFY(PositionTrack::setEasing(layer, 1, QStringLiteral("ease-out")));
    QCOMPARE(PositionTrack::evaluate(layer, 0.5).x(), 750.0);
    QVERIFY(!PositionTrack::setEasing(layer, 1, QStringLiteral("unknown")));
}

void ProjectTests::easingEditsCanBeUndone() {
    EditorController editor;
    editor.addShape(QStringLiteral("rectangle"));
    const QString id = editor.selectedId();
    editor.addPositionKeyframe();
    editor.seekFrame(90);
    editor.moveLayer(id, 1560, 540);
    QVERIFY(editor.setPositionKeyEasing(id, 90, QStringLiteral("ease-in")));
    QCOMPARE(editor.positionKeyEasing(id, 90), QStringLiteral("ease-in"));
    QCOMPARE(editor.positionAtFrame(id, 45).value("x").toDouble(), 1110.0);
    editor.undo();
    QCOMPARE(editor.positionKeyEasing(id, 90), QStringLiteral("linear"));
    QCOMPARE(editor.positionAtFrame(id, 45).value("x").toDouble(), 1260.0);
}

void ProjectTests::trimmingKeepsHiddenKeysAndEasing() {
    QTemporaryDir directory;
    EditorController editor(nullptr, directory.path());
    editor.addShape(QStringLiteral("rectangle"));
    const QString id = editor.selectedId();
    editor.addPositionKeyframe();
    editor.seekFrame(90);
    editor.moveLayer(id, 1560, 540);
    QVERIFY(editor.setPositionKeyEasing(id, 90, QStringLiteral("ease-in")));
    const auto before = editor.positionAtFrame(id, 45);
    QVERIFY(editor.setLayerTiming(id, 1000, 2500));
    QCOMPARE(editor.positionAtFrame(id, 45), before);
    QVERIFY(!editor.projectedLayer(id, 29).value("visible").toBool());
    QVERIFY(!editor.projectedLayer(id, 75).value("visible").toBool());
    QVERIFY(!editor.hasPositionKeyframe(id, 90));
    QVERIFY(editor.saveAs(QUrl::fromLocalFile(directory.filePath(QStringLiteral("trim.luma")))));

    EditorController reopened(nullptr, directory.path());
    QVERIFY(reopened.openProject(QUrl::fromLocalFile(editor.currentPath())));
    QCOMPARE(reopened.positionAtFrame(id, 45), before);
    QVERIFY(reopened.setLayerTiming(id, 0, 5000));
    QVERIFY(reopened.hasPositionKeyframe(id, 0));
    QVERIFY(reopened.hasPositionKeyframe(id, 90));
    QCOMPARE(reopened.positionKeyEasing(id, 90), QStringLiteral("ease-in"));
    QCOMPARE(reopened.positionAtFrame(id, 45), before);
    reopened.undo();
    QVERIFY(!reopened.hasPositionKeyframe(id, 90));
    QVERIFY(reopened.moveLayerInTime(id, 1500));
    QCOMPARE(reopened.positionAtFrame(id, 60), before);
    QVERIFY(reopened.setLayerTiming(id, 0, 5000));
    QVERIFY(reopened.hasPositionKeyframe(id, 15));
    QVERIFY(reopened.hasPositionKeyframe(id, 105));
    QCOMPARE(reopened.positionKeyEasing(id, 105), QStringLiteral("ease-in"));
}

void ProjectTests::legacyLayerTimingKeepsItsAnimation() {
    QTemporaryDir directory;
    QFile legacy(directory.filePath(QStringLiteral("legacy.luma")));
    QVERIFY(legacy.open(QIODevice::WriteOnly));
    const QByteArray data = R"({
        "format":"luma-motion", "version":1, "name":"Legacy",
        "width":1920, "height":1080, "fps":30, "durationMs":5000,
        "layers":[{
            "id":"old", "name":"Rectangle", "type":"rectangle",
            "x":0, "y":0, "width":100, "height":100, "visible":true, "color":"#ffffff",
            "startMs":1000, "endMs":4000, "positionKeys":[
                {"time":0,"x":100,"y":200},
                {"time":0.8,"x":500,"y":600,"easing":"ease-in"}
            ]
        }]
    })";
    QCOMPARE(legacy.write(data), data.size());
    legacy.close();
    EditorController editor(nullptr, directory.path());
    QVERIFY(editor.openProject(QUrl::fromLocalFile(legacy.fileName())));
    const QString id = QStringLiteral("old");
    QCOMPARE(editor.positionAtFrame(id, 66).value("x").toDouble(), 200.0);
    QVERIFY(editor.hasPositionKeyframe(id, 102));
    QVERIFY(editor.setLayerTiming(id, 1500, 3000));
    QCOMPARE(editor.positionAtFrame(id, 66).value("x").toDouble(), 200.0);
}

void ProjectTests::deletingAssetPreservesUnrelatedSameNamedShape() {
    QTemporaryDir directory;
    EditorController editor(nullptr, directory.path());
    editor.addShape(QStringLiteral("rectangle"));
    editor.removeSelected();
    editor.addShape(QStringLiteral("rectangle"));
    const QString keepId = editor.selectedId();
    const auto assets = editor.assets();
    QCOMPARE(assets.size(), 2);
    QCOMPARE(assets.first().toMap().value("name"), assets.last().toMap().value("name"));
    const QString removeId = assets.first().toMap().value("id").toString();
    QVERIFY(editor.addAssetToCanvas(removeId));
    const QUrl path = QUrl::fromLocalFile(directory.filePath(QStringLiteral("same-name.luma")));
    QVERIFY(editor.saveAs(path));
    QVERIFY(editor.openProject(path));
    QVERIFY(editor.removeAsset(removeId));
    QCOMPARE(editor.assets().size(), 1);
    QCOMPARE(editor.layers().size(), 1);
    QCOMPARE(editor.layers().first().toMap().value("id").toString(), keepId);
}

void ProjectTests::projectSettingsPreserveContentAndUndo() {
    QTemporaryDir directory;
    EditorController editor;
    editor.addShape(QStringLiteral("rectangle"));
    const QString id = editor.selectedId();
    editor.seekFrame(90);
    QVERIFY(!editor.configureProject(1280, 720, 60, 3000));
    QCOMPARE(editor.projectWidth(), 1920);
    QVERIFY(editor.configureProject(1280, 720, 60, 8000));
    QCOMPARE(editor.projectWidth(), 1280);
    QCOMPARE(editor.fps(), 60);
    QCOMPARE(editor.currentFrame(), 180);
    QCOMPARE(editor.layers().first().toMap().value("endMs").toInt(), 5000);
    QVERIFY(editor.saveAs(QUrl::fromLocalFile(directory.filePath(QStringLiteral("settings.luma")))));
    EditorController loaded;
    QVERIFY(loaded.openProject(QUrl::fromLocalFile(directory.filePath(QStringLiteral("settings.luma")))));
    QCOMPARE(loaded.projectWidth(), 1280);
    QCOMPARE(loaded.fps(), 60);
    QCOMPARE(loaded.durationMs(), 8000);
    editor.undo();
    QCOMPARE(editor.projectWidth(), 1920);
    QCOMPARE(editor.fps(), 30);
    QCOMPARE(editor.currentFrame(), 90);
    QCOMPARE(editor.selectedId(), id);
}

template <typename... Args>
bool editBeatMarker(EditorController &editor, const char *method, Args... args) {
    bool changed = false;
    return QMetaObject::invokeMethod(&editor, method, Qt::DirectConnection, Q_RETURN_ARG(bool, changed), args...)
        && changed;
}

void ProjectTests::beatMarkerEditsFollowPlayheadAndUndo() {
    QTemporaryDir directory;
    EditorController editor(nullptr, directory.path());
    QSignalSpy changes(&editor, &EditorController::projectChanged);
    const auto markers = [&] { return editor.property("beatMarkers").toList(); };

    editor.seekFrame(2);
    editor.togglePlayback();
    QVERIFY(editBeatMarker(editor, "addBeatMarker"));
    QVERIFY(editor.playing());
    QCOMPARE(markers(), (QVariantList{66}));
    QCOMPARE(changes.size(), 1);
    editor.togglePlayback();

    const auto path = QUrl::fromLocalFile(directory.filePath("beats.luma"));
    QVERIFY(editor.saveAs(path));
    changes.clear();
    QVERIFY(!editBeatMarker(editor, "addBeatMarker"));
    QVERIFY(!editBeatMarker(editor, "moveBeatMarker", 66, 2));
    QVERIFY(!editBeatMarker(editor, "moveBeatMarker", 66, editor.maxFrame() + 1));
    QVERIFY(!editBeatMarker(editor, "removeBeatMarker", 42));
    QVERIFY(!editor.dirty());
    QCOMPARE(changes.size(), 0);

    editor.seekFrame(1);
    QVERIFY(editBeatMarker(editor, "addBeatMarker"));
    QCOMPARE(markers(), (QVariantList{33, 66}));
    QVERIFY(!editBeatMarker(editor, "moveBeatMarker", 66, 1));
    QVERIFY(editBeatMarker(editor, "moveBeatMarker", 33, 7));
    QCOMPARE(markers(), (QVariantList{66, 233}));
    QVERIFY(editBeatMarker(editor, "removeBeatMarker", 66));
    QCOMPARE(markers(), (QVariantList{233}));

    editor.undo();
    QCOMPARE(markers(), (QVariantList{66, 233}));
    editor.undo();
    QCOMPARE(markers(), (QVariantList{33, 66}));
    editor.redo();
    QCOMPARE(markers(), (QVariantList{66, 233}));
    editor.redo();
    QCOMPARE(markers(), (QVariantList{233}));
}

void ProjectTests::beatMarkersKeepTheirTimeAcrossFpsChanges() {
    QTemporaryDir directory;
    EditorController editor(nullptr, directory.path());
    const auto markers = [&] { return editor.property("beatMarkers").toList(); };

    QVERIFY(editBeatMarker(editor, "addBeatMarker"));
    editor.seekFrame(2);
    QVERIFY(editBeatMarker(editor, "addBeatMarker"));
    editor.seekFrame(90);
    QVERIFY(editBeatMarker(editor, "addBeatMarker"));
    editor.seekFrame(editor.maxFrame());
    QVERIFY(editBeatMarker(editor, "addBeatMarker"));
    QCOMPARE(markers(), (QVariantList{0, 66, 3000, 4966}));

    QVERIFY(editor.configureProject(1920, 1080, 24, 5000));
    QCOMPARE(markers(), (QVariantList{0, 66, 3000, 4966}));
    QVERIFY(editor.configureProject(1920, 1080, 24, 3000));
    QCOMPARE(markers(), (QVariantList{0, 66}));
    editor.undo();
    QCOMPARE(editor.durationMs(), 5000);
    QCOMPARE(markers(), (QVariantList{0, 66, 3000, 4966}));
    editor.redo();
    QCOMPARE(editor.durationMs(), 3000);
    QCOMPARE(markers(), (QVariantList{0, 66}));
}

void ProjectTests::beatMarkersSurviveSaveAndRecovery() {
    QTemporaryDir directory;
    EditorController editor(nullptr, directory.path());
    editor.seekFrame(16);
    QVERIFY(editBeatMarker(editor, "addBeatMarker"));
    const auto path = QUrl::fromLocalFile(directory.filePath("beats.luma"));
    QVERIFY(editor.saveAs(path));
    editor.seekFrame(21);
    QVERIFY(editBeatMarker(editor, "addBeatMarker"));
    QVERIFY(editor.takeRecoverySnapshot());
    const auto recovery = editor.recoveryEntries();
    QCOMPARE(recovery.size(), 1);

    EditorController reopened(nullptr, directory.path());
    QVERIFY2(reopened.openProject(path), qPrintable(reopened.lastError()));
    QCOMPARE(reopened.property("beatMarkers").toList(), (QVariantList{533}));
    QVERIFY(reopened.restoreRecovery(recovery.first().toMap().value("path").toString()));
    QCOMPARE(reopened.property("beatMarkers").toList(), (QVariantList{533, 700}));
    reopened.newProject();
    QVERIFY(reopened.property("beatMarkers").toList().isEmpty());
}

void ProjectTests::projectFilesRejectInvalidBeatMarkers() {
    QTemporaryDir directory;
    const QUrl path = QUrl::fromLocalFile(directory.filePath("beat-marker-fixture.luma"));
    const auto writeFixture = [&](int version, const QByteArray &beatMarkers) {
        QFile file(path.toLocalFile());
        const QByteArray contents = R"({"format":"luma-motion","version":)" + QByteArray::number(version)
            + R"(,"name":"Timing","width":1920,"height":1080,"fps":30,"durationMs":5000,"layers":[])"
            + (beatMarkers.isEmpty() ? QByteArray() : QByteArray(",\"beatMarkers\":") + beatMarkers) + '}';
        return file.open(QIODevice::WriteOnly | QIODevice::Truncate) && file.write(contents) == contents.size();
    };
    EditorController editor(nullptr, directory.path());
    QVERIFY(writeFixture(6, {}));
    QVERIFY2(editor.openProject(path), qPrintable(editor.lastError()));
    QVERIFY(editor.property("beatMarkers").toList().isEmpty());
    QVERIFY(writeFixture(7, {}));
    QVERIFY2(editor.openProject(path), qPrintable(editor.lastError()));
    QVERIFY(editor.property("beatMarkers").toList().isEmpty());
    QVERIFY(writeFixture(7, "[4999,0]"));
    QVERIFY2(editor.openProject(path), qPrintable(editor.lastError()));
    QCOMPARE(editor.property("beatMarkers").toList(), (QVariantList{0, 4999}));

    for (const auto &invalid : {"{}", "null", "[-1]", "[5000]", "[14.5]", "[\"20\"]", "[50,50]"}) {
        QVERIFY(writeFixture(7, invalid));
        QVERIFY2(!editor.openProject(path), invalid);
        QCOMPARE(editor.property("beatMarkers").toList(), (QVariantList{0, 4999}));
    }
}

void ProjectTests::groupHeadersFollowProjectDuration() {
    QTemporaryDir directory;
    EditorController editor(nullptr, directory.path());
    editor.addShape(QStringLiteral("rectangle"));
    const QString member = editor.selectedId();
    QVERIFY(editor.setLayerTiming(member, 0, 2000));
    editor.addPositionKeyframe();
    editor.seekFrame(30);
    editor.moveLayer(member, 1200, 540);
    QVERIFY(editor.setPositionKeyEasing(member, 30, QStringLiteral("ease-in")));
    QVERIFY(editor.createGroupForSelected());
    const QString group = editor.selectedId();
    const auto groupEnd = [&] { return editor.layers().first().toMap().value("endMs").toInt(); };

    QVERIFY(editor.configureProject(1920, 1080, 30, 3000));
    QCOMPARE(groupEnd(), 3000);
    QVERIFY(!editor.configureProject(1920, 1080, 30, 1500));
    QCOMPARE(groupEnd(), 3000);
    QCOMPARE(editor.durationMs(), 3000);

    editor.undo();
    QCOMPARE(groupEnd(), 5000);
    editor.redo();
    QCOMPARE(groupEnd(), 3000);
    QVERIFY(editor.configureProject(1920, 1080, 30, 8000));
    QCOMPARE(groupEnd(), 8000);

    const auto path = QUrl::fromLocalFile(directory.filePath("group-duration.luma"));
    QVERIFY(editor.saveAs(path));
    EditorController reopened(nullptr, directory.path());
    QVERIFY2(reopened.openProject(path), qPrintable(reopened.lastError()));
    QCOMPARE(reopened.layers().size(), 2);
    QCOMPARE(reopened.layers().first().toMap().value("id").toString(), group);
    QCOMPARE(reopened.layers().first().toMap().value("endMs").toInt(), 8000);
    QCOMPARE(reopened.layers().last().toMap().value("groupId").toString(), group);
    QCOMPARE(reopened.layers().last().toMap().value("endMs").toInt(), 2000);
    QCOMPARE(reopened.positionAtFrame(member, 30).value("x").toDouble(), 1200.0);
    QCOMPARE(reopened.positionKeyEasing(member, 30), QStringLiteral("ease-in"));
}

void ProjectTests::legacyGroupTimingDoesNotLimitProjectDuration() {
    QTemporaryDir directory;
    QFile file(directory.filePath("legacy-group.luma"));
    QVERIFY(file.open(QIODevice::WriteOnly));
    const QByteArray data = R"({
        "format":"luma-motion", "version":4, "name":"Legacy group",
        "width":1920, "height":1080, "fps":30, "durationMs":4000,
        "layers":[
            {"id":"a", "name":"Group A", "type":"group", "startMs":500, "endMs":2500,
             "x":0, "y":0, "width":100, "height":100, "color":"#ffffff", "visible":true},
            {"id":"b", "name":"Group B", "type":"group", "startMs":0, "endMs":5000,
             "x":0, "y":0, "width":100, "height":100, "color":"#ffffff", "visible":true}
        ]
    })";
    QCOMPARE(file.write(data), data.size());
    file.close();

    EditorController editor(nullptr, directory.path());
    QVERIFY2(editor.openProject(QUrl::fromLocalFile(file.fileName())), qPrintable(editor.lastError()));
    QCOMPARE(editor.layers().size(), 2);
    for (const auto &layer : editor.layers()) {
        QCOMPARE(layer.toMap().value("startMs").toInt(), 0);
        QCOMPARE(layer.toMap().value("endMs").toInt(), 4000);
    }
}

void ProjectTests::vectorAssetsAndAnchorSurviveSaveAndUndo() {
    QTemporaryDir dir;
    EditorController editor;
    editor.addShape(QStringLiteral("polygon"));
    const QString polygon = editor.selectedId();
    QVERIFY(editor.setPolygonSides(polygon, 7));
    QCOMPARE(editor.layers().last().toMap().value("polygonSides").toInt(), 7);
    editor.addShape(QStringLiteral("path"));
    const QString path = editor.selectedId();
    QVERIFY(editor.setVectorPoint(path, 0, 0.25, 0.1));
    QVERIFY(!editor.setVectorPoint(path, 10, 0.2, 0.2));
    const double initialX = editor.positionAtFrame(path, 0).value("x").toDouble();
    QVERIFY(editor.setLayerAnchor(path, 100, 120));
    QCOMPARE(editor.positionAtFrame(path, 0).value("x").toDouble(), initialX - 100);
    editor.undo();
    QCOMPARE(editor.positionAtFrame(path, 0).value("x").toDouble(), initialX);
    editor.redo();
    const QUrl url = QUrl::fromLocalFile(dir.filePath(QStringLiteral("vectors.luma")));
    QVERIFY(editor.saveAs(url));
    EditorController reopened;
    QVERIFY(reopened.openProject(url));
    QCOMPARE(reopened.layers().at(0).toMap().value("polygonSides").toInt(), 7);
    const QVariantMap vector = reopened.layers().at(1).toMap();
    QCOMPARE(vector.value("anchorX").toDouble(), 100.0);
    const QVariantMap point = vector.value("pathPoints").toList().first().toMap();
    QCOMPARE(point.value("x").toDouble(), 0.25);
    QCOMPARE(point.value("y").toDouble(), 0.1);
}

void ProjectTests::batchKeysMoveAndRepeatAnEntireBlink() {
    QTemporaryDir directory;
    EditorController editor(nullptr, directory.path());
    const auto fixture = QFINDTESTDATA("../test-media/character-face.luma");
    QVERIFY(!fixture.isEmpty() && editor.openProject(QUrl::fromLocalFile(fixture)));
    QVERIFY(editor.togglePropertyKey("eye-L", "rotation", 15));
    QVERIFY(editor.togglePropertyKey("eye-L", "rotation", 18));
    editor.seekFrame(18);
    QVERIFY(editor.editAnimatedProperty("eye-L", "rotation", 12));
    QVERIFY(editor.setPropertyKeyEasing("eye-L", "rotation", 18, "ease-out"));
    QVariantList blink;
    for (const char *eye : {"eye-L", "eye-R"})
        for (const double time : {500.0, 600.0, 800.0})
            blink.append(QVariantMap{{"layerId", eye}, {"property", "scale"}, {"timeMs", time}});
    for (const double time : {500.0, 600.0})
        blink.append(QVariantMap{{"layerId", "eye-L"}, {"property", "rotation"}, {"timeMs", time}});
    const auto pose = editor.propertyAtFrame("eye-L", "scale", 18);
    QVERIFY(editor.copyKeyframes(blink));
    QCOMPARE(editor.copiedKeyframeCount(), 8);
    const auto pasted = editor.pasteKeyframes(30);
    QCOMPARE(pasted.value("keys").toList().size(), 8);
    QCOMPARE(editor.propertyAtFrame("eye-L", "scale", 33), pose);
    QCOMPARE(editor.propertyAtFrame("eye-R", "scale", 33), pose);
    QCOMPARE(editor.propertyAtFrame("eye-L", "rotation", 33).value("x").toDouble(), 12.0);
    QCOMPARE(editor.propertyKeyEasing("eye-L", "rotation", 33), QStringLiteral("ease-out"));
    QCOMPARE(editor.propertyKeyEasing("eye-R", "scale", 39), QStringLiteral("ease-out"));
    editor.undo();
    QVERIFY(!editor.hasPropertyKey("eye-L", "scale", 33));
    QVERIFY(!editor.hasPropertyKey("eye-R", "scale", 39));
    QCOMPARE(editor.propertyAtFrame("eye-L", "scale", 18), pose);
    editor.redo();
    QCOMPARE(editor.propertyAtFrame("eye-L", "scale", 33), pose);
    editor.undo();
    const auto moved = editor.moveKeyframes(blink, 2);
    QCOMPARE(moved.value("keys").toList().size(), 8);
    QCOMPARE(editor.propertyAtFrame("eye-R", "scale", 20), pose);
    QCOMPARE(editor.propertyKeyEasing("eye-L", "rotation", 20), QStringLiteral("ease-out"));
    const auto path = QUrl::fromLocalFile(directory.filePath("blink.luma"));
    QVERIFY(editor.saveAs(path));
    QVERIFY(editor.openProject(path));
    QCOMPARE(editor.copiedKeyframeCount(), 0);
    QCOMPARE(editor.propertyAtFrame("eye-R", "scale", 20), pose);
    QCOMPARE(editor.propertyKeyEasing("eye-L", "rotation", 20), QStringLiteral("ease-out"));
}

void ProjectTests::batchKeysRejectConflictsAndMissingLayersAtomically() {
    QTemporaryDir directory;
    EditorController editor(nullptr, directory.path());
    editor.addShape("rectangle");
    const auto first = editor.selectedId();
    editor.addShape("ellipse");
    const auto second = editor.selectedId();
    for (const auto &id : {first, second})
        for (const int frame : {15, 18})
            QVERIFY(editor.togglePropertyKey(id, "position", frame));
    QVERIFY(editor.togglePropertyKey(second, "position", 30));
    const QVariantList keys{QVariantMap{{"layerId", first}, {"property", "position"}, {"timeMs", 500.0}},
                            QVariantMap{{"layerId", second}, {"property", "position"}, {"timeMs", 500.0}}};
    QVERIFY(editor.copyKeyframes(keys));
    const auto blocked = [&](const QVariantMap &result, const QVariantList &before) {
        QVERIFY(result.value("keys").toList().isEmpty());
        QVERIFY(!result.value("message").toString().isEmpty());
        QCOMPARE(editor.layers(), before);
    };
    auto before = editor.layers();
    blocked(editor.pasteKeyframes(30), before);
    blocked(editor.moveKeyframes(keys, 3), before);
    blocked(editor.moveKeyframes(keys, -16), before);
    editor.toggleLock(second);
    before = editor.layers();
    blocked(editor.pasteKeyframes(35), before);
    editor.toggleLock(second);
    QVERIFY(editor.setLayerTiming(second, 0, 1100));
    before = editor.layers();
    blocked(editor.pasteKeyframes(35), before);
    editor.selectLayer(second);
    editor.removeSelected();
    before = editor.layers();
    blocked(editor.pasteKeyframes(40), before);
}

void ProjectTests::batchKeysKeepSubframeSpacingAfterFpsChange() {
    QTemporaryDir directory;
    EditorController editor(nullptr, directory.path());
    editor.addShape("rectangle");
    const auto id = editor.selectedId();
    QVERIFY(editor.togglePropertyKey(id, "position", 12));
    QVERIFY(editor.togglePropertyKey(id, "position", 13));
    QVERIFY(editor.setPropertyKeyEasing(id, "position", 13, "ease-in"));
    QVERIFY(editor.configureProject(1920, 1080, 5, 5000));
    const auto times = [&] { return editor.layers().first().toMap().value("positionKeys").toList(); };
    const auto old = times();
    QVariantList selection;
    for (const auto &time : old)
        selection.append(QVariantMap{{"layerId", id}, {"property", "position"}, {"timeMs", time}});
    QVERIFY(editor.copyKeyframes(selection));
    QCOMPARE(editor.pasteKeyframes(4).value("keys").toList().size(), 2);
    const auto repeated = times();
    QCOMPARE(repeated.size(), 4);
    QCOMPARE(repeated.at(2).toDouble(), 800.0);
    QVERIFY(std::abs((repeated.at(3).toDouble() - repeated.at(2).toDouble()) -
                     (old.at(1).toDouble() - old.at(0).toDouble())) < 1e-9);
    QCOMPARE(editor.propertyKeyEasing(id, "position", 4, repeated.at(3).toDouble()), QStringLiteral("ease-in"));
    editor.undo();
    QCOMPARE(times(), old);
    QCOMPARE(editor.moveKeyframes(selection, 1).value("keys").toList().size(), 2);
    const auto shifted = times();
    QCOMPARE(shifted.at(0).toDouble(), 600.0);
    QVERIFY(std::abs((shifted.at(1).toDouble() - shifted.at(0).toDouble()) -
                     (old.at(1).toDouble() - old.at(0).toDouble())) < 1e-9);
}

void ProjectTests::batchKeysRespectExclusiveClipEndAtFractionalFrames() {
    QTemporaryDir directory;
    EditorController editor(nullptr, directory.path());
    editor.addShape("rectangle");
    const auto id = editor.selectedId();
    QVERIFY(editor.togglePropertyKey(id, "position", 1));
    QVERIFY(editor.togglePropertyKey(id, "position", 17));
    QVERIFY(editor.setLayerTiming(id, 0, 700));
    QVariantList keys;
    for (const auto &time : editor.layers().first().toMap().value("positionKeys").toList())
        keys.append(QVariantMap{{"layerId", id}, {"property", "position"}, {"timeMs", time}});
    QVERIFY(editor.copyKeyframes(keys));
    const auto before = editor.layers();
    const auto rejected = editor.pasteKeyframes(5);
    QVERIFY(rejected.value("keys").toList().isEmpty());
    QCOMPARE(editor.layers(), before);
    QVERIFY(!rejected.value("message").toString().isEmpty());
    QCOMPARE(editor.pasteKeyframes(4).value("keys").toList().size(), 2);
    QVERIFY(editor.hasPropertyKey(id, "position", 20));
}

void ProjectTests::saveAndHistoryRestartContinuousBrushUndo() {
    QTemporaryDir directory;
    EditorController editor(nullptr, directory.path());
    QVERIFY(editor.createBrushStroke({QVariantMap{{"x", 50}, {"y", 100}}, QVariantMap{{"x", 350}, {"y", 100}}}));
    const auto id = editor.selectedId();
    const auto file = QUrl::fromLocalFile(directory.filePath("brush.luma"));
    const auto erase = [&](int x) { return editor.eraseBrushSegment(id, {double(x), 90}, {double(x), 110}, 5, {}); };
    const auto snapshot = [&] { return editor.layers().first().toMap().value("brushErasures"); };
    editor.beginContinuousEdit();
    QVERIFY(erase(100));
    const auto saved = snapshot();
    QVERIFY(editor.saveAs(file));
    QVERIFY(!editor.dirty());
    QVERIFY(erase(200));
    QVERIFY(editor.dirty());
    QVERIFY(snapshot() != saved);
    editor.undo();
    QCOMPARE(snapshot(), saved);
    QVERIFY(editor.canRedo());
    QVERIFY(erase(300));
    QVERIFY(!editor.canRedo());
    editor.endContinuousEdit();
    editor.undo();
    QCOMPARE(snapshot(), saved);
}

void ProjectTests::continuousPropertyEditsUndoAsOneAction() {
    EditorController editor;
    editor.addShape(QStringLiteral("rectangle"));
    const QString id = editor.selectedId();
    editor.beginContinuousEdit();
    QVERIFY(editor.setLayerGeometry(id, 960, 540, 410, 240));
    QVERIFY(editor.setLayerGeometry(id, 960, 540, 450, 240));
    QVERIFY(editor.setLayerGeometry(id, 960, 540, 500, 240));
    editor.endContinuousEdit();
    editor.undo();
    QCOMPARE(editor.layers().first().toMap().value("width").toDouble(), 400.0);
    editor.redo();
    QCOMPARE(editor.layers().first().toMap().value("width").toDouble(), 500.0);
}

void ProjectTests::splittingBezierPathPreservesCurve() {
    EditorController editor;
    editor.addShape(QStringLiteral("path"));
    const QString id = editor.selectedId();
    QVERIFY(editor.setVectorHandle(id, 0, false, 0.8, 0.0));
    QVERIFY(editor.setVectorHandle(id, 1, true, 1.0, 0.4));
    auto points = [&editor] { return editor.layers().first().toMap().value("pathPoints").toList(); };
    auto cubic = [](const QVariantMap &a, const QVariantMap &b, double t) {
        const QPointF p0(a.value("x").toDouble(), a.value("y").toDouble());
        const QPointF p1 = p0 + QPointF(a.value("outX").toDouble(), a.value("outY").toDouble());
        const QPointF p3(b.value("x").toDouble(), b.value("y").toDouble());
        const QPointF p2 = p3 + QPointF(b.value("inX").toDouble(), b.value("inY").toDouble());
        const double s = 1 - t;
        return s*s*s*p0 + 3*s*s*t*p1 + 3*s*t*t*p2 + t*t*t*p3;
    };
    const QVariantList before = points();
    const QPointF quarter = cubic(before[0].toMap(), before[1].toMap(), 0.25);
    const QPointF threeQuarter = cubic(before[0].toMap(), before[1].toMap(), 0.75);
    QVERIFY(editor.insertVectorPoint(id, 0));
    const QVariantList after = points();
    QCOMPARE(after.size(), 4);
    QVERIFY(QLineF(cubic(after[0].toMap(), after[1].toMap(), 0.5), quarter).length() < 1e-9);
    QVERIFY(QLineF(cubic(after[1].toMap(), after[2].toMap(), 0.5), threeQuarter).length() < 1e-9);
    QTemporaryDir dir;
    const QUrl file = QUrl::fromLocalFile(dir.filePath(QStringLiteral("curve.luma")));
    QVERIFY(editor.saveAs(file));
    EditorController reopened;
    QVERIFY(reopened.openProject(file));
    QCOMPARE(reopened.layers().first().toMap().value("pathPoints").toList(), after);
    editor.undo();
    QCOMPARE(points().size(), 3);
}

void ProjectTests::vectorPathAnimationPersistsAndPreservesAuthoredPosition() {
    EditorController editor;
    QVERIFY(editor.createProject(640, 360, 30, 2000));
    QVERIFY(editor.createPath({QVariantMap{{"x", 60}, {"y", 90}},
                               QVariantMap{{"x", 260}, {"y", 90}},
                               QVariantMap{{"x", 260}, {"y", 190}}}, false));
    const auto guide = editor.selectedId();
    editor.addShape("rectangle");
    const auto follower = editor.selectedId();
    editor.moveLayer(follower, 500, 300);
    const auto pose = [&](const EditorController &controller, const QString &id, double time) {
        const auto projected = controller.projectedLayerAtTime(id, time);
        return QPointF(projected.value("x").toDouble(), projected.value("y").toDouble());
    };
    QVERIFY(editor.togglePropertyKey(follower, "position", 0));
    QVERIFY(editor.setLayerPathGuide(follower, guide, true));
    QVERIFY(!editor.setLayerPathGuide(guide, guide, true));
    editor.toggleVisibility(guide);
    QVERIFY(!editor.projectedLayerAtTime(guide, 0).value("visible").toBool());
    QCOMPARE(pose(editor, follower, 0), QPointF(60, 90));
    QVERIFY(editor.togglePropertyKey(follower, "pathProgress", 0));
    QVERIFY(editor.togglePropertyKey(guide, "drawProgress", 0));
    QVERIFY(editor.editAnimatedProperty(guide, "drawProgress", 0, 0));
    editor.seekFrame(30);
    QVERIFY(editor.editAnimatedProperty(follower, "pathProgress", 100, 0));
    QVERIFY(editor.editAnimatedProperty(guide, "drawProgress", 100, 0));
    QVERIFY(editor.editAnimatedProperty(follower, "position", 520, 310));
    QVERIFY(QLineF(pose(editor, follower, 500), QPointF(220, 95)).length() < 0.25);
    QCOMPARE(pose(editor, follower, 1000), QPointF(280, 200));
    QVERIFY(std::abs(editor.projectedLayerAtTime(follower, 1000).value("rotation").toDouble() - 90) < 0.1);
    QCOMPARE(editor.propertyAtFrame(guide, "drawProgress", 15).value("x").toDouble(), 50.);
    QCOMPARE(editor.propertyAtFrame(follower, "position", 15).value("x").toDouble(), 510.);
    QTemporaryDir dir;
    const auto file = QUrl::fromLocalFile(dir.filePath("path-animation.luma"));
    QVERIFY(editor.saveAs(file));
    EditorController reopened;
    QVERIFY(reopened.openProject(file));
    QCOMPARE(pose(reopened, follower, 1000), QPointF(280, 200));
    QVERIFY(editor.setLayerPathGuide(follower, {}, false));
    QCOMPARE(pose(editor, follower, 1000), QPointF(520, 310));
    editor.undo();
    QCOMPARE(pose(editor, follower, 1000), QPointF(280, 200));
    editor.selectLayer(follower);
    editor.selectLayerRow(guide, true, false);
    QVERIFY(editor.duplicateSelectedLayers());
    QString copiedGuide, copiedFollower;
    for (const auto &entry : editor.layers()) {
        const auto layer = entry.toMap();
        const auto id = layer.value("id").toString();
        if (!editor.selectedIds().contains(id)) continue;
        if (layer.value("type").toString() == "path") copiedGuide = id;
        else copiedFollower = id;
    }
    QVERIFY(!copiedFollower.isEmpty() && !copiedGuide.isEmpty());
    QCOMPARE(pose(editor, copiedFollower, 1000), QPointF(280, 200));
    editor.selectLayer(guide);
    editor.removeSelected();
    QCOMPARE(pose(editor, follower, 1000), QPointF(520, 310));
    QCOMPARE(pose(editor, copiedFollower, 1000), QPointF(280, 200));
    editor.undo();
    QCOMPARE(pose(editor, follower, 1000), QPointF(280, 200));

    QFile fixture(file.toLocalFile());
    QVERIFY(fixture.open(QIODevice::ReadOnly));
    auto json = QJsonDocument::fromJson(fixture.readAll()).object();
    fixture.close();
    QJsonArray stripped;
    for (const auto &entry : json.value("layers").toArray()) {
        auto layer = entry.toObject();
        layer.remove("pathGuide");
        auto tracks = layer.value("animation").toObject();
        tracks.remove("drawProgress");
        tracks.remove("pathProgress");
        layer.insert("animation", tracks);
        stripped.append(layer);
    }
    json.insert("layers", stripped);
    json.insert("version", 15);
    QVERIFY(fixture.open(QIODevice::WriteOnly | QIODevice::Truncate));
    QVERIFY(fixture.write(QJsonDocument(json).toJson()) > 0);
    fixture.close();
    QVERIFY(reopened.openProject(file));
    QCOMPARE(pose(reopened, follower, 1000), QPointF(520, 310));
    QCOMPARE(reopened.propertyAtFrame(guide, "drawProgress", 15).value("x").toDouble(), 100.);
}

void ProjectTests::openPathsAndStrokesSurviveSaveAndUndo() {
    EditorController editor;
    const QVariantList points{QVariantMap{{"x", 100.0}, {"y", 120.0}}, QVariantMap{{"x", 300.0}, {"y", 120.0}}};
    QVERIFY(editor.createPath(points, false));
    const QString id = editor.selectedId();
    QCOMPARE(editor.layers().first().toMap().value("pathClosed").toBool(), false);
    QVERIFY(editor.setLayerStroke(id, QColor(QStringLiteral("#ff0000")), 8.0));
    QTemporaryDir directory;
    const QUrl path = QUrl::fromLocalFile(directory.filePath(QStringLiteral("open-path.luma")));
    QVERIFY(editor.saveAs(path));
    EditorController reopened;
    QVERIFY(reopened.openProject(path));
    const QVariantMap layer = reopened.layers().first().toMap();
    QCOMPARE(layer.value("pathClosed").toBool(), false);
    QCOMPARE(layer.value("strokeWidth").toDouble(), 8.0);
    QCOMPARE(layer.value("strokeColor").value<QColor>(), QColor(QStringLiteral("#ff0000")));
    QVERIFY(!reopened.removeVectorPoint(id, 0));
    QVERIFY(!reopened.insertVectorPoint(id, 1));
    editor.undo();
    QCOMPARE(editor.layers().first().toMap().value("strokeWidth").toDouble(), 4.0);
}

void ProjectTests::svgImportRetainsSourceAndProject() {
    QTemporaryDir directory;
    const QString svgPath = directory.filePath(QStringLiteral("shape.svg"));
    QFile file(svgPath);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write("<svg xmlns='http://www.w3.org/2000/svg' width='200' height='100'><path d='M0 0 L200 0 L100 100 Z' fill='red'/></svg>");
    file.close();
    EditorController editor;
    QVERIFY(editor.addSvg(QUrl::fromLocalFile(svgPath)));
    const QVariantMap layer = editor.layers().first().toMap();
    QCOMPARE(layer.value("type").toString(), QStringLiteral("svg"));
    QCOMPARE(layer.value("width").toDouble(), 200.0);
    QCOMPARE(layer.value("height").toDouble(), 100.0);
    const QUrl projectPath = QUrl::fromLocalFile(directory.filePath(QStringLiteral("svg.luma")));
    QVERIFY(editor.saveAs(projectPath));
    EditorController reopened;
    QVERIFY(reopened.openProject(projectPath));
    QCOMPARE(reopened.layers().first().toMap().value("sourceUrl").toUrl(), QUrl::fromLocalFile(svgPath));
}

void ProjectTests::canvasToolsCreateShapesAtDrawnBounds() {
    EditorController editor;
    QVERIFY(editor.createShapeAt(QStringLiteral("triangle"), 300, 200, 100, 100));
    QVariantMap shape = editor.layers().last().toMap();
    QCOMPARE(shape.value("type").toString(), QStringLiteral("polygon"));
    QCOMPARE(shape.value("polygonSides").toInt(), 3);
    QCOMPARE(shape.value("width").toDouble(), 200.0);
    QCOMPARE(shape.value("height").toDouble(), 100.0);
    QVERIFY(editor.createShapeAt(QStringLiteral("line"), 10, 20, 110, 20));
    shape = editor.layers().last().toMap();
    QCOMPARE(shape.value("pathClosed").toBool(), false);
    QCOMPARE(shape.value("pathPoints").toList().size(), 2);
    QVERIFY(shape.value("strokeWidth").toDouble() > 0);
    editor.undo();
    QCOMPARE(editor.layers().size(), 1);
}

void ProjectTests::rolledCameraDrawingPersistsWorldGeometry() {
    QTemporaryDir directory;
    EditorController editor(nullptr, directory.path());
    QVERIFY(editor.configureProject(800, 600, 30, 5000));
    editor.addCamera();
    const auto camera = editor.selectedId();
    editor.setCameraFov(camera, 90);
    editor.setLayerDepth(camera, -200);
    editor.moveLayer(camera, 500, 280);
    QVERIFY(editor.togglePropertyKey(camera, "rotation", 0));
    editor.seekFrame(30);
    QVERIFY(editor.setLayerRotation(camera, 90));
    // At frame 30 the camera magnifies by two and rolls 90 degrees.
    // The drag center (340,240) lies (-60,-60) from the composition center.
    QVERIFY(editor.createShapeAtCanvasPosition("ellipse", 460, 320, 220, 160));
    const auto id = editor.selectedId();
    const auto verifyGeometry = [&id](EditorController &current) {
        QCOMPARE(current.layers().size(), 2);
        QCOMPARE(current.assets().size(), 1);
        const auto shape = current.layers().last().toMap();
        QCOMPARE(shape["id"].toString(), id);
        QCOMPARE(shape["x"].toDouble(), 530.0);
        QCOMPARE(shape["y"].toDouble(), 250.0);
        QCOMPARE(shape["width"].toDouble(), 120.0);
        QCOMPARE(shape["height"].toDouble(), 80.0);
        QCOMPARE(shape["rotation"].toDouble(), 90.0);
        const auto projected = current.projectedLayer(id, 30);
        QCOMPARE(projected["x"].toDouble(), 340.0);
        QCOMPARE(projected["y"].toDouble(), 240.0);
        QCOMPARE(projected["rotation"].toDouble(), 0.0);
    };
    verifyGeometry(editor);
    editor.undo();
    QCOMPARE(editor.layers().size(), 1);
    QVERIFY(editor.assets().isEmpty());
    editor.redo();
    verifyGeometry(editor);
    const auto path = QUrl::fromLocalFile(directory.filePath("rolled-drawing.luma"));
    QVERIFY(editor.saveAs(path));
    Project saved;
    QVERIFY(ProjectStore::load(path.toLocalFile(), &saved));
    QCOMPARE(saved.layers.last().assetId, saved.assets.first().id);
    QCOMPARE(saved.assets.first().rotation, 90.0);
    EditorController reopened(nullptr, directory.path());
    QVERIFY(reopened.openProject(path));
    verifyGeometry(reopened);
    editor.setLayerDepth(camera, 1);
    QVERIFY(!editor.createShapeAtCanvasPosition("rectangle", 0, 0, 20, 20));
    QCOMPARE(editor.layers().size(), 2);
    QVERIFY(editor.createShapeAt("rectangle", 0, 0, 20, 10));
    const auto worldShape = editor.layers().last().toMap();
    QCOMPARE(worldShape["x"].toDouble(), 10.0);
    QCOMPARE(worldShape["rotation"].toDouble(), 0.0);
    editor.setLayerDepth(camera, -2); // 200 composition pixels per world unit.
    QVERIFY(editor.createShapeAtCanvasPosition("rectangle", 340, 260, 460, 340));
    const auto detail = editor.layers().last().toMap();
    QCOMPARE(detail["width"].toDouble(), 0.6);
    QCOMPARE(detail["height"].toDouble(), 0.4);
    QVERIFY(!editor.createShapeAt("rectangle", 0, 0, 0.6, 0.4));
    QVERIFY(editor.saveAs(path));
    QVERIFY(reopened.openProject(path));
    QCOMPARE(reopened.layers().last().toMap()["width"].toDouble(), 0.6);
    QCOMPARE(reopened.layers().last().toMap()["height"].toDouble(), 0.4);
}

void ProjectTests::textRotationAndLockSurviveReopening() {
    QTemporaryDir directory;
    EditorController editor;
    QVERIFY(editor.createTextAt(100, 200));
    const QString id = editor.selectedId();
    QVERIFY(editor.setLayerText(id, QStringLiteral("你好 LUMI"), 96));
    QVERIFY(editor.setLayerRotation(id, 45));
    editor.toggleLock(id);
    QVERIFY(!editor.setLayerText(id, QStringLiteral("不应生效"), 96));
    QVERIFY(!editor.setLayerGeometry(id, 0, 0, 10, 10));
    QVERIFY(!editor.setLayerRotation(id, 15));
    const QUrl path = QUrl::fromLocalFile(directory.filePath(QStringLiteral("text.luma")));
    QVERIFY(editor.saveAs(path));
    EditorController reopened;
    QVERIFY(reopened.openProject(path));
    const QVariantMap layer = reopened.layers().first().toMap();
    QCOMPARE(layer.value("text").toString(), QStringLiteral("你好 LUMI"));
    QCOMPARE(layer.value("fontSize").toDouble(), 96.0);
    QCOMPARE(layer.value("rotation").toDouble(), 45.0);
    QCOMPARE(layer.value("locked").toBool(), true);
    reopened.toggleLock(id);
    QVERIFY(reopened.setLayerRotation(id, 15));
}

void ProjectTests::eyedropperSamplesPixels() {
    EditorController editor;
    QImage image(4, 4, QImage::Format_ARGB32);
    image.fill(QColor(QStringLiteral("#d03020")));
    image.setPixelColor(2, 1, QColor(QStringLiteral("#2266cc")));
    QVERIFY(editor.sampleDrawingColor(image, 0.5, 0.25));
    QCOMPARE(editor.drawingColor(), QColor(QStringLiteral("#2266cc")));
    QVERIFY(!editor.sampleDrawingColor(image, 1.0, 0.5));
}

void ProjectTests::strokeEraserRemovesOnlyUnlockedBrushStrokes() {
    EditorController editor;
    const QVariantList points{QVariantMap{{"x", 100.0}, {"y", 100.0}}, QVariantMap{{"x", 300.0}, {"y", 100.0}}};
    QVERIFY(editor.createBrushStroke(points));
    const QString id = editor.selectedId();
    editor.toggleLock(id);
    QVERIFY(!editor.eraseBrushAt(200, 100, 5));
    editor.toggleLock(id);
    QVERIFY(editor.eraseBrushAt(200, 100, 5));
    QCOMPARE(editor.layers().size(), 0);
    editor.undo();
    QCOMPARE(editor.layers().size(), 1);
    QVERIFY(editor.eraseBrushAt(200, 100, 5));
    QVERIFY(editor.createPath(points, false));
    QVERIFY(!editor.eraseBrushAt(200, 100, 5));
}

void ProjectTests::simpleSvgCanBecomeEditablePathSafely() {
    QTemporaryDir directory;
    const QString path = directory.filePath(QStringLiteral("curve.svg"));
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write("<svg xmlns='http://www.w3.org/2000/svg' width='200' height='100' viewBox='0 0 200 100'><path fill='#d03020' d='M 0,0 C 50,0 150,0 200,0 L 100,100 Z'/></svg>");
    file.close();
    EditorController editor;
    QVERIFY(editor.addSvg(QUrl::fromLocalFile(path)));
    const QString id = editor.selectedId();
    QVERIFY2(editor.convertSvgToPath(id), qPrintable(editor.lastError()));
    const QVariantMap layer = editor.layers().first().toMap();
    QCOMPARE(layer.value("type").toString(), QStringLiteral("path"));
    QCOMPARE(layer.value("color").value<QColor>(), QColor(QStringLiteral("#d03020")));
    const QVariantList nodes = layer.value("pathPoints").toList();
    QCOMPARE(nodes.size(), 3);
    QCOMPARE(nodes[0].toMap().value("outX").toDouble(), 0.25);
    QCOMPARE(nodes[1].toMap().value("inX").toDouble(), -0.25);
    QVERIFY(editor.setVectorPoint(id, 0, 0.1, 0.1));
    editor.undo(); editor.undo();
    QCOMPARE(editor.layers().first().toMap().value("type").toString(), QStringLiteral("svg"));

    const QString complexPath = directory.filePath(QStringLiteral("complex.svg"));
    QFile complex(complexPath);
    QVERIFY(complex.open(QIODevice::WriteOnly));
    complex.write("<svg xmlns='http://www.w3.org/2000/svg' width='100' height='100'><rect width='100' height='100' fill='red'/></svg>");
    complex.close();
    QVERIFY(editor.addSvg(QUrl::fromLocalFile(complexPath)));
    const QString complexId = editor.selectedId();
    QVERIFY(!editor.convertSvgToPath(complexId));
    QCOMPARE(editor.layers().last().toMap().value("type").toString(), QStringLiteral("svg"));
    QVERIFY(!editor.lastError().isEmpty());
}

void ProjectTests::selectionMaskPersistsInLayerCoordinates() {
    EditorController editor;
    editor.addShape(QStringLiteral("rectangle"));
    const QString id = editor.selectedId();
    const QVariantList points{QVariantMap{{"x", 760.0}, {"y", 420.0}}, QVariantMap{{"x", 960.0}, {"y", 420.0}},
                              QVariantMap{{"x", 960.0}, {"y", 660.0}}, QVariantMap{{"x", 760.0}, {"y", 660.0}}};
    QVERIFY(editor.setLayerMask(id, points));
    const QVariantList mask = editor.layers().first().toMap().value("maskPoints").toList();
    QCOMPARE(mask.size(), 4);
    QCOMPARE(mask[0].toMap().value("x").toDouble(), 0.0);
    QCOMPARE(mask[1].toMap().value("x").toDouble(), 0.5);
    QTemporaryDir directory;
    const QUrl path = QUrl::fromLocalFile(directory.filePath(QStringLiteral("mask.luma")));
    QVERIFY(editor.saveAs(path));
    EditorController reopened;
    QVERIFY(reopened.openProject(path));
    QCOMPARE(reopened.layers().first().toMap().value("maskPoints").toList(), mask);
    QVERIFY(reopened.clearLayerMask(id));
    QVERIFY(reopened.layers().first().toMap().value("maskPoints").toList().isEmpty());
    reopened.undo();
    QCOMPARE(reopened.layers().first().toMap().value("maskPoints").toList(), mask);
}

void ProjectTests::groupRowsKeepTheirPlaceWhenExpanded() {
    QTemporaryDir directory;
    EditorController editor(nullptr, directory.path());
    editor.addShape("rectangle");
    const auto first = editor.selectedId();
    QVERIFY(editor.setLayerTiming(first, 200, 1500));
    QVERIFY(editor.createGroupForSelected());
    const auto mouth = editor.selectedId();
    QVERIFY(editor.renameLayer(mouth, QStringLiteral("口")));
    editor.addShape("ellipse");
    const auto other = editor.selectedId();
    QVERIFY(editor.createGroupForSelected());
    const auto yawn = editor.selectedId();
    QVERIFY(editor.renameLayer(yawn, QStringLiteral("欠")));
    editor.addShape("rectangle");
    const auto crossing = editor.selectedId();
    QVERIFY(editor.setLayerTiming(crossing, 1000, 2200));
    QVERIFY(editor.setLayerGroup(crossing, mouth));
    editor.addShape("rectangle");
    const auto separated = editor.selectedId();
    QVERIFY(editor.setLayerTiming(separated, 3000, 4100));
    QVERIFY(editor.setLayerGroup(separated, mouth));
    QVERIFY(editor.setGroupCollapsed(mouth, true));
    QVERIFY(editor.setGroupCollapsed(yawn, true));
    const auto rowIds = [&] {
        QStringList ids;
        for (const auto &row : editor.timelineRows()) ids << row.toMap().value("id").toString();
        return ids;
    };
    const auto original = editor.projectedLayer(crossing, 40);
    QCOMPARE(rowIds(), (QStringList{yawn, mouth}));
    const auto summary = editor.groupSummary(mouth);
    QCOMPARE(summary.value("tracks").toInt(), 3);
    QCOMPARE(summary.value("clips").toInt(), 3);
    QCOMPARE(summary.value("coveredMs").toInt(), 3100);
    QCOMPARE(summary.value("spans").toList().at(1).toList(), (QVariantList{1000, 1500, 2}));
    QVERIFY(editor.setGroupCollapsed(mouth, false));
    QCOMPARE(rowIds(), (QStringList{yawn, mouth, separated, crossing, first}));
    QVERIFY(editor.setGroupCollapsed(yawn, false));
    QCOMPARE(rowIds(), (QStringList{yawn, other, mouth, separated, crossing, first}));
    QCOMPARE(editor.projectedLayer(crossing, 40), original);
    QVERIFY(editor.setLayerTiming(crossing, 1600, 2200));
    QCOMPARE(editor.groupSummary(mouth).value("coveredMs").toInt(), 3000);
    QVERIFY(!editor.togglePropertyKey(mouth, "position", 0));
    QVERIFY(!editor.editAnimatedProperty(mouth, "rotation", 30));
}

void ProjectTests::groupControlsMembersAndPersists() {
    EditorController editor;
    editor.addShape(QStringLiteral("rectangle"));
    const QString first = editor.selectedId();
    QVERIFY(editor.createGroupForSelected());
    const QString group = editor.selectedId();
    editor.addShape(QStringLiteral("ellipse"));
    const QString second = editor.selectedId();
    QVERIFY(editor.setLayerGroup(second, group));
    editor.toggleVisibility(group);
    QVERIFY(!editor.projectedLayer(first, 0).value("visible").toBool());
    QVERIFY(!editor.projectedLayer(second, 0).value("visible").toBool());
    editor.toggleVisibility(group);
    QVERIFY(editor.projectedLayer(first, 0).value("visible").toBool());
    editor.toggleLock(group);
    QVERIFY(!editor.setLayerGeometry(first, 100, 100, 200, 200));
    QTemporaryDir directory;
    const QUrl path = QUrl::fromLocalFile(directory.filePath(QStringLiteral("group.luma")));
    QVERIFY(editor.saveAs(path));
    EditorController reopened;
    QVERIFY(reopened.openProject(path));
    QCOMPARE(reopened.layers().at(1).toMap().value("groupId").toString(), group);
    QVERIFY(!reopened.setLayerGeometry(first, 100, 100, 200, 200));
    reopened.toggleLock(group);
    QVERIFY(reopened.ungroup(group));
    QCOMPARE(reopened.layers().size(), 2);
    QCOMPARE(reopened.layers().first().toMap().value("groupId").toString(), QString());
    reopened.undo();
    QCOMPARE(reopened.layers().size(), 3);
}

void ProjectTests::characterGroupAnimatesAlongsideMembers() {
    QTemporaryDir folder;
    const auto source = QUrl::fromLocalFile(QFINDTESTDATA("../test-media/character-face.luma"));
    EditorController editor(nullptr, folder.path()), reference(nullptr, folder.path());
    QVERIFY(editor.openProject(source));
    QVERIFY(reference.openProject(source));
    editor.selectLayerRow("head", false, false);
    editor.selectLayerRow("mouth", false, true);
    QVERIFY(editor.createGroupForSelected());
    const auto group = editor.selectedId();
    const QPointF pivot(480, 270);
    QVERIFY(openWithLegacyGroup(editor, folder, group, [&](Layer &layer) {
        layer.x = pivot.x(); layer.y = pivot.y();
        layer.positionKeys = {{0, pivot}, {1000, pivot + QPointF(120, 30)}};
        layer.animation["rotation"] = {{0, {}}, {1000, {40, 0}}};
        layer.animation["uniformScale"] = {{0, {1, 0}}, {1000, {1.5, 0}}};
    }));
    QVERIFY(!editor.togglePropertyKey(group, "position", 60));
    const auto compare = [&](int frame, QPointF offset, double scale, double angle) {
        for (const auto &part : {"head", "eye-L", "eye-R", "mouth"}) {
            const auto base = reference.projectedLayer(part, frame);
            const auto current = editor.projectedLayer(part, frame);
            const QPointF point(base["x"].toDouble(), base["y"].toDouble());
            const QPointF result(current["x"].toDouble(), current["y"].toDouble());
            QVERIFY(QLineF(pivot + offset + Projection::rotate((point - pivot) * scale, angle), result).length() < 1e-7);
            QCOMPARE(current["width"], base["width"]);
            QCOMPARE(current["height"], base["height"]);
            QCOMPARE(current["rotation"].toDouble(), base["rotation"].toDouble() + angle);
            QCOMPARE(current["scale"].toDouble(), scale);
        }
    };
    compare(0, {}, 1, 0);
    compare(15, {60, 15}, 1.25, 20);
    compare(30, {120, 30}, 1.5, 40);
    const auto file = QUrl::fromLocalFile(folder.filePath("animated-face.luma"));
    QVERIFY(editor.saveAs(file));
    QVERIFY(editor.openProject(file));
    compare(15, {60, 15}, 1.25, 20);
    editor.seekFrame(15);
    QSignalSpy rejected(&editor, &EditorController::editRejected);
    QVERIFY(!editor.ungroup(group));
    QCOMPARE(rejected.size(), 1);
    compare(15, {60, 15}, 1.25, 20);
    compare(30, {120, 30}, 1.5, 40);
}

void ProjectTests::proceduralEffectsKeepPhaseThroughClipEdits() {
    QTemporaryDir folder;
    EditorController editor(nullptr, folder.path());
    QVERIFY(editor.configureProject(320, 180, 20, 4000));
    editor.addShape("rectangle");
    auto id = editor.selectedId();
    QVERIFY(editor.setLayerTiming(id, 500, 3000));
    const auto shake = editor.addLayerEffect(id, "autoShake");
    const auto wave = editor.addLayerEffect(id, "waveWarp");
    QVERIFY(!shake.isEmpty() && !wave.isEmpty());
    const auto effects = [&](const QString &layer, double at) {
        return editor.projectedLayerAtTime(layer, at).value("layerEffects").toList();
    };
    const auto original = effects(id, 1630);
    QVERIFY(!original.first().toMap()["offset"].toPointF().isNull());
    QVERIFY(original != effects(id, 1380));
    QCOMPARE(original, effects(id, 1630));
    QVERIFY(editor.setLayerTiming(id, 1000, 3000));
    QCOMPARE(original, effects(id, 1630));
    editor.seekFrame(30);
    editor.selectLayer(id);
    QVERIFY(editor.splitSelectedLayer());
    id = editor.selectedId();
    QCOMPARE(original, effects(id, 1630));
    QVERIFY(editor.moveLayerInTime(id, 2000));
    QCOMPARE(original, effects(id, 2130));
    const auto output = QUrl::fromLocalFile(folder.filePath("procedural-effects.luma"));
    QVERIFY(editor.saveAs(output));
    QVERIFY(editor.openProject(output));
    QCOMPARE(original, effects(id, 2130));

    // The speed curve controls how much phase elapses, including after a trim or split.
    const auto speed = "fx/" + wave + "/speed";
    editor.seekFrame(40);
    QVERIFY(editor.togglePropertyKey(id, speed, 40));
    editor.seekFrame(60);
    QVERIFY(editor.editAnimatedProperty(id, speed, 3));
    QCOMPARE(effects(id, 2500)[1].toMap()["cycles"].toDouble(), 0.75);
    const auto blur = editor.addLayerEffect(id, "motionBlur");
    QVERIFY(!blur.isEmpty());
    QVERIFY(effects(id, 2130).last().toMap().value("extent").toDouble() > 0);
    QVERIFY(editor.moveLayerEffect(id, blur, -1));
    QVERIFY(editor.moveLayerEffect(id, blur, -1));
    QVERIFY(!effects(id, 2130).first().toMap().contains("extent"));
    editor.undo();
    editor.undo();
    QVERIFY(editor.copyLayerEffects(id, {}));
    editor.addShape("ellipse");
    const auto target = editor.selectedId();
    QVERIFY(editor.pasteLayerEffects(target));
    const auto copied = effects(target, 500);
    QCOMPARE(copied[1].toMap()["cycles"].toDouble(), 0.75);
    QCOMPARE(copied[0].toMap()["offset"], effects(id, 2500)[0].toMap()["offset"]);
}

void ProjectTests::motionBlurSamplesOnlyInsideTheCurrentShot() {
    QTemporaryDir folder;
    EditorController editor(nullptr, folder.path());
    QVERIFY(editor.configureProject(320, 180, 10, 2000));
    editor.addShape("rectangle");
    const auto object = editor.selectedId();
    QVERIFY(editor.setLayerGeometry(object, 60, 90, 40, 20));
    QVERIFY(editor.togglePropertyKey(object, "position", 0));
    editor.seekFrame(10);
    QVERIFY(editor.editAnimatedProperty(object, "position", 260, 90));
    const auto blur = editor.addLayerEffect(object, "motionBlur");
    QVERIFY(!blur.isEmpty());
    const auto motion = [&](double time) {
        return editor.projectedLayerAtTime(object, time).value("layerEffects").toList().first().toMap();
    };
    auto shot = motion(500);
    QCOMPARE(shot["before"].toPointF(), QPointF(-5, 0));
    QCOMPARE(shot["after"].toPointF(), QPointF(5, 0));
    QCOMPARE(shot["centerMix"].toDouble(), 0.5);
    QVERIFY(editor.editAnimatedProperty(object, "fx/" + blur + "/shutter", 360));
    QCOMPARE(motion(500)["before"].toPointF(), QPointF(-10, 0));
    QCOMPARE(motion(500)["after"].toPointF(), QPointF(10, 0));
    editor.addCamera();
    const auto wide = editor.selectedId();
    editor.setCameraPerspective(wide, false);
    editor.addCamera();
    const auto cut = editor.selectedId();
    editor.setCameraPerspective(cut, false);
    QVERIFY(editor.editAnimatedProperty(cut, "position", 240, 90));
    QVERIFY(editor.setLayerTiming(cut, 500, 525));
    shot = motion(475);
    QVERIFY(std::abs(shot["after"].toPointF().x() - 5) < 1e-7);
    shot = motion(500);
    QCOMPARE(shot["before"].toPointF(), QPointF());
    QVERIFY(std::abs(shot["after"].toPointF().x() - 5) < 1e-7);
    shot = motion(525);
    QCOMPARE(shot["before"].toPointF(), QPointF());
    QVERIFY(std::abs(shot["after"].toPointF().x() - 10) < 1e-7);

    // The same sampling accounts for camera motion, rotation, and animated apparent size.
    QVERIFY(editor.setLayerTiming(object, 600, 2000));
    editor.seekFrame(6);
    QVERIFY(editor.togglePropertyKey(wide, "position", 6));
    QVERIFY(editor.togglePropertyKey(object, "rotation", 6));
    QVERIFY(editor.togglePropertyKey(object, "scale", 6));
    editor.seekFrame(10);
    QVERIFY(editor.editAnimatedProperty(wide, "position", 240, 90));
    QVERIFY(editor.editAnimatedProperty(object, "rotation", 90));
    QVERIFY(editor.editAnimatedProperty(object, "scale", 60, 30));
    shot = motion(800);
    // Camera and object both move 200 project pixels per second in this shot.
    QVERIFY(QLineF(shot["before"].toPointF(), {}).length() < 1e-7);
    QVERIFY(QLineF(shot["after"].toPointF(), {}).length() < 1e-7);
    QVERIFY(shot["angleBefore"].toDouble() < -0.18);
    QVERIFY(shot["angleAfter"].toDouble() > 0.18);
    QVERIFY(std::abs(shot["scaleAfter"].toPointF().x() - 1.05) < 1e-7);
    const QString shutter = "fx/" + blur + "/shutter";
    QVERIFY(editor.togglePropertyKey(object, shutter, 6));
    QVERIFY(editor.editAnimatedProperty(object, shutter, 0));
    QCOMPARE(editor.propertyAtFrame(object, shutter, 8).value("x").toDouble(), 180.);
    QVERIFY(!motion(1000).contains("extent"));
    shot = motion(800);
    const auto saved = QUrl::fromLocalFile(folder.filePath("motion-blur.luma"));
    QVERIFY(editor.saveAs(saved));
    QVERIFY(editor.openProject(saved));
    QCOMPARE(motion(800)["scaleAfter"], shot["scaleAfter"]);
    QCOMPARE(editor.propertyAtFrame(object, shutter, 8).value("x").toDouble(), 180.);
}

void ProjectTests::orderedLayerEffectsAnimateCopyAndReopen() {
    QTemporaryDir folder;
    EditorController editor(nullptr, folder.path());
    editor.addShape("rectangle");
    const auto source = editor.selectedId();
    const auto blur = editor.addLayerEffect(source, "gaussianBlur");
    QVERIFY(!blur.isEmpty());
    QVERIFY(editor.requiresShaderRendering());
    QVERIFY(editor.setLayerEffectEnabled(source, blur, false));
    QVERIFY(!editor.requiresShaderRendering());
    editor.undo();
    const auto radius = "fx/" + blur + "/radius";
    QVERIFY(editor.togglePropertyKey(source, radius, 0));
    editor.seekFrame(30);
    QVERIFY(editor.editAnimatedProperty(source, radius, 36));
    QVERIFY(editor.setPropertyKeyEasing(source, radius, 30, "ease-in"));
    QCOMPARE(editor.propertyAtFrame(source, radius, 15).value("x").toDouble(), 15.);
    QVERIFY(!editor.editAnimatedProperty(source, radius, 65));
    const auto tone = editor.addLayerEffect(source, "brightnessContrast");
    const auto glow = editor.addLayerEffect(source, "glow");
    const auto glowColor = "fx/" + glow + "/color";
    QVERIFY(!tone.isEmpty() && !glow.isEmpty());
    editor.seekFrame(0);
    QVERIFY(editor.setLayerEffectColor(source, glowColor, QColor("#0060ff")));
    QVERIFY(editor.togglePropertyKey(source, glowColor, 0));
    editor.seekFrame(30);
    QVERIFY(editor.setLayerEffectColor(source, glowColor, QColor("#c0a001")));
    QCOMPARE(editor.propertyAtFrame(source, glowColor, 15).value("x").toInt(), 0x608080);
    QVERIFY(editor.moveLayerEffect(source, glow, -1));
    const auto ordered = [&] { return editor.layers().first().toMap().value("layerEffects").toList(); };
    QCOMPARE(ordered()[1].toMap()["id"].toString(), glow);
    QVERIFY(editor.setLayerEffectEnabled(source, blur, false));
    QCOMPARE(editor.projectedLayer(source, 15).value("layerEffects").toList().size(), 2);
    editor.undo();
    QCOMPARE(editor.projectedLayer(source, 15).value("layerEffects").toList().size(), 3);
    QVERIFY(editor.duplicateLayerEffect(source, blur));
    QCOMPARE(ordered().size(), 4);
    const auto duplicate = ordered()[1].toMap()["id"].toString();
    QVERIFY(duplicate != blur);
    QCOMPARE(editor.propertyAtFrame(source, "fx/" + duplicate + "/radius", 15).value("x").toDouble(), 15.);
    QVERIFY(editor.removeLayerEffect(source, duplicate));
    QCOMPARE(ordered().size(), 3);
    QVERIFY(!editor.hasPropertyKey(source, "fx/" + duplicate + "/radius", 0));
    QVERIFY(editor.copyLayerEffects(source, {}));
    editor.addShape("ellipse");
    const auto target = editor.selectedId();
    QVERIFY(editor.setLayerTiming(target, 1000, 5000));
    QVERIFY(editor.pasteLayerEffects(target));
    const auto pasted = editor.layers().last().toMap().value("layerEffects").toList();
    QCOMPARE(pasted.size(), 3);
    const auto copiedRadius = "fx/" + pasted.first().toMap()["id"].toString() + "/radius";
    QVERIFY(editor.hasPropertyKey(target, copiedRadius, 30));
    QVERIFY(editor.hasPropertyKey(target, copiedRadius, 60));
    QCOMPARE(editor.propertyAtFrame(target, copiedRadius, 45).value("x").toDouble(), 15.);
    const auto output = QUrl::fromLocalFile(folder.filePath("effects.luma"));
    QVERIFY(editor.saveAs(output));
    QVERIFY(editor.openProject(output));
    QCOMPARE(ordered()[1].toMap()["id"].toString(), glow);
    QCOMPARE(editor.propertyAtFrame(target, copiedRadius, 45).value("x").toDouble(), 15.);
    QCOMPARE(editor.propertyAtFrame(source, glowColor, 15).value("x").toInt(), 0x608080);
}

void ProjectTests::layerMatteAndBlendPersistAndUndo() {
    QTemporaryDir directory;
    EditorController editor(nullptr, directory.path());
    editor.addShape("rectangle");
    const auto eye = editor.selectedId();
    editor.addShape("ellipse");
    const auto lid = editor.selectedId();
    bool changed = false;
    QVERIFY(QMetaObject::invokeMethod(&editor, "setLayerMatte", Q_RETURN_ARG(bool, changed),
        Q_ARG(QString, eye), Q_ARG(QString, lid), Q_ARG(bool, true), Q_ARG(double, 14)));
    QVERIFY(changed);
    QVERIFY(QMetaObject::invokeMethod(&editor, "setLayerBlendMode", Q_RETURN_ARG(bool, changed), Q_ARG(QString, eye), Q_ARG(int, 2)));
    QVERIFY(changed);
    const auto target = [&] { return editor.layers().first().toMap(); };
    QCOMPARE(target()["matteId"].toString(), lid);
    QCOMPARE(target()["matteInverted"].toBool(), true);
    QCOMPARE(target()["matteFeather"].toDouble(), 14.);
    QCOMPARE(target()["blendMode"].toInt(), 2);
    editor.toggleVisibility(eye);
    QVERIFY(editor.requiresShaderRendering());
    editor.undo();
    const auto project = QUrl::fromLocalFile(directory.filePath("eye.luma"));
    QVERIFY(editor.saveAs(project));
    QVERIFY(editor.openProject(project));
    QCOMPARE(target()["matteId"].toString(), lid);
    QCOMPARE(target()["blendMode"].toInt(), 2);
    editor.selectLayer(lid);
    editor.removeSelected();
    QVERIFY(target()["matteId"].toString().isEmpty());
    editor.undo();
    QCOMPARE(target()["matteId"].toString(), lid);
}

void ProjectTests::nullControlsArmHierarchyWithoutPoseJumps() {
    QTemporaryDir directory;
    EditorController editor(nullptr, directory.path());
    editor.addNullObject();
    const auto shoulder = editor.selectedId();
    const auto makePart = [&](const QString &name, QPointF position, int length) {
        editor.addShape("rectangle");
        const auto id = editor.selectedId();
        editor.renameLayer(id, name);
        editor.setLayerGeometry(id, position.x(), position.y(), length, 40);
        return id;
    };
    const auto upper = makePart("上臂", {1030, 540}, 140);
    const auto lower = makePart("小臂", {1150, 540}, 100);
    const auto hand = makePart("手", {1225, 540}, 50);
    QVERIFY(editor.togglePropertyKey(upper, "rotation", 0));
    QVERIFY(editor.togglePropertyKey(lower, "position", 0));
    QVERIFY(editor.togglePropertyKey(hand, "rotation", 0));
    editor.seekFrame(30);
    QVERIFY(editor.editAnimatedProperty(upper, "rotation", 45));
    QVERIFY(editor.editAnimatedProperty(lower, "position", 1180, 580));
    QVERIFY(editor.editAnimatedProperty(hand, "rotation", -25));
    const auto localHand = editor.propertyAtFrame(hand, "rotation", 20);
    const auto localForearm = editor.positionAtFrame(lower, 20);
    editor.seekFrame(10);
    const auto beforeUpper = editor.projectedLayer(upper, 10);
    const auto beforeLower = editor.projectedLayer(lower, 10);
    const auto beforeHand = editor.projectedLayer(hand, 10);
    const auto poseMatches = [](const QVariantMap &actual, const QVariantMap &expected) {
        for (const auto *key : {"x", "y", "width", "height", "scale", "rotation"})
            QVERIFY2(std::abs(actual.value(key).toDouble() - expected.value(key).toDouble()) < 1e-7, key);
    };
    QVERIFY(editor.setLayerParent(upper, shoulder));
    QVERIFY(editor.setLayerParent(lower, upper));
    QVERIFY(editor.setLayerParent(hand, lower));
    poseMatches(editor.projectedLayer(upper, 10), beforeUpper);
    poseMatches(editor.projectedLayer(lower, 10), beforeLower);
    poseMatches(editor.projectedLayer(hand, 10), beforeHand);
    QVERIFY(!editor.setLayerParent(shoulder, hand));
    QVERIFY(!editor.projectedLayer(shoulder, 10).value("visible").toBool());
    QVERIFY(editor.projectedLayer(shoulder, 10).value("controlVisible").toBool());
    const auto getPoint = [](const QVariantMap &pose) { return QPointF(pose["x"].toDouble(), pose["y"].toDouble()); };
    editor.seekFrame(20);
    const auto beforeTurn = editor.projectedLayer(hand, 20);
    QVERIFY(editor.editAnimatedProperty(shoulder, "rotation", 30));
    QVERIFY(editor.editAnimatedProperty(shoulder, "uniformScale", 1.5));
    const auto linked = editor.projectedLayer(hand, 20);
    QVERIFY(QLineF(getPoint(linked), QPointF(960, 540) +
        Projection::rotate((getPoint(beforeTurn) - QPointF(960, 540)) * 1.5, 30)).length() < 1e-7);
    QVERIFY(std::abs(linked["scale"].toDouble() - 1.5) < 1e-7);
    QVERIFY(std::abs(linked["rotation"].toDouble() - beforeTurn["rotation"].toDouble() - 30) < 1e-7);
    QVERIFY(editor.setLayerParent(hand, {}));
    poseMatches(editor.projectedLayer(hand, 20), linked);
    QCOMPARE(editor.propertyAtFrame(hand, "rotation", 20), localHand);
    QCOMPARE(editor.positionAtFrame(lower, 20), localForearm);
    editor.undo();
    poseMatches(editor.projectedLayer(hand, 20), linked);
    const auto afterSave = editor.projectedLayer(hand, 28);
    const auto saved = QUrl::fromLocalFile(directory.filePath("arm.luma"));
    QVERIFY(editor.saveAs(saved));
    QVERIFY(editor.openProject(saved));
    poseMatches(editor.projectedLayer(hand, 28), afterSave);
    QCOMPARE(editor.propertyAtFrame(hand, "rotation", 20), localHand);
    QVERIFY(editor.hasPropertyKey(hand, "rotation", 0));
    QVERIFY(editor.hasPropertyKey(hand, "rotation", 30));
    editor.seekFrame(20);
    editor.selectLayer(lower);
    editor.removeSelected();
    poseMatches(editor.projectedLayer(hand, 20), linked);
    editor.undo();
    poseMatches(editor.projectedLayer(hand, 28), afterSave);
    // Organizing the rig preserves its parent-child animation.
    editor.selectAllLayers();
    QVERIFY(editor.createGroupForSelected());
    poseMatches(editor.projectedLayer(hand, 28), afterSave);
}

void ProjectTests::characterGroupPreservesAnimationAndStacking() {
    QTemporaryDir dir;
    const auto source = QUrl::fromLocalFile(QFINDTESTDATA("../test-media/character-face.luma"));
    EditorController editor(nullptr, dir.path()), original(nullptr, dir.path());
    QVERIFY2(editor.openProject(source), qPrintable(editor.lastError()));
    QVERIFY(original.openProject(source));
    const QStringList parts{"head", "eye-L", "eye-R", "mouth"};
    editor.selectLayerRow("head", false, false);
    editor.selectLayerRow("mouth", false, true);
    QCOMPARE(editor.selectedIds(), parts);
    QVERIFY(editor.createGroupForSelected());
    const auto group = editor.selectedId();
    const QPointF origin(480, 270);
    const QPointF target(535, 254);
    constexpr double scale = 1.25, angle = -14;
    const auto configure = [&](Layer &layer) {
        layer.x = origin.x(); layer.y = origin.y();
        layer.placement = {target - Projection::rotate(origin * scale, angle), scale, angle};
    };
    const auto checkFrames = [&](const EditorController &current, bool transformed) {
        for (const auto &id : parts) {
            for (int f = 0; f <= editor.maxFrame(); ++f) {
                const auto p = current.projectedLayer(id, f);
                const auto base = original.projectedLayer(id, f);
                const QPointF local(base["x"].toDouble(), base["y"].toDouble());
                const QPointF expected = transformed ? target + Projection::rotate((local - origin) * scale, angle) : local;
                QVERIFY(QLineF(expected, {p["x"].toDouble(), p["y"].toDouble()}).length() < 1e-7);
                QCOMPARE(p["width"], base["width"]);
                QCOMPARE(p["height"], base["height"]);
                QCOMPARE(p["scale"].toDouble(), transformed ? scale : 1.);
                QCOMPARE(p["rotation"].toDouble(), transformed ? angle : 0.);
                QCOMPARE(p["visible"], base["visible"]);
            }
        }
    };
    checkFrames(editor, false);
    editor.undo();
    checkFrames(editor, false);
    editor.redo();
    QVERIFY(openWithLegacyGroup(editor, dir, group, configure));
    checkFrames(editor, true);
    editor.selectLayer("eye-L");
    QVERIFY(editor.reorderSelectedLayers("eye-R", true));
    QCOMPARE(editor.layers().at(3).toMap()["id"].toString(), QString("eye-L"));
    editor.undo();
    QCOMPARE(editor.layers().at(2).toMap()["id"].toString(), QString("eye-L"));
    editor.selectLayer(group);
    QVERIFY(editor.setGroupCollapsed(group, true));
    QCOMPARE(editor.timelineModel()->rowCount(), 1);
    QCOMPARE(editor.layerModel()->rowCount(), 5);
    QVERIFY(editor.duplicateSelectedLayers());
    const auto clone = editor.selectedId();
    QVERIFY(clone != group);
    int members = 0;
    for (const auto &row : editor.layers()) {
        auto data = row.toMap();
        if (data["groupId"] == clone) {
            ++members;
            QVERIFY(!parts.contains(data["id"].toString()));
            if (data["name"] == QStringLiteral("嘴"))
                QCOMPARE(editor.projectedLayer(data["id"].toString(), 17), editor.projectedLayer("mouth", 17));
        }
    }
    QCOMPARE(members, 4);
    editor.undo();
    QCOMPARE(editor.selectedId(), group);
    QVERIFY(editor.renameLayer(group, QStringLiteral("角色")));
    const auto saved = QUrl::fromLocalFile(dir.filePath("character-grouped.luma"));
    QVERIFY(editor.saveAs(saved));
    EditorController reopened(nullptr, dir.path());
    QVERIFY2(reopened.openProject(saved), qPrintable(reopened.lastError()));
    QCOMPARE(reopened.timelineModel()->rowCount(), 1);
    QCOMPARE(reopened.layers().first().toMap()["name"].toString(), QStringLiteral("角色"));
    checkFrames(reopened, true);
    // Compare the stored keys themselves, including their times and easing strings.
    Project before, after;
    QVERIFY(ProjectStore::load(source.toLocalFile(), &before));
    QVERIFY(ProjectStore::load(saved.toLocalFile(), &after));
    for (int i = 0; i < parts.size(); ++i) {
        const auto &a = before.layers.at(i), &b = after.layers.at(i + 1);
        QCOMPARE(a.id, b.id);
        auto compareKeys = [](const auto &left, const auto &right) {
            QCOMPARE(left.size(), right.size());
            for (int k = 0; k < left.size(); ++k) {
                QCOMPARE(left[k].timeMs, right[k].timeMs);
                QCOMPARE(left[k].position, right[k].position);
                QCOMPARE(left[k].easing, right[k].easing);
            }
        };
        compareKeys(a.positionKeys, b.positionKeys);
        QCOMPARE(a.animation.keys(), b.animation.keys());
        for (const auto &property : a.animation.keys()) compareKeys(a.animation[property], b.animation[property]);
    }
    QVERIFY(reopened.ungroup(group));
    checkFrames(reopened, true);
    reopened.undo();
    checkFrames(reopened, true);
}

void ProjectTests::reparentingAndLoadingKeepHeadersAboveArtwork() {
    QTemporaryDir dir;
    EditorController editor(nullptr, dir.path());
    editor.addShape("rectangle");
    const auto front = editor.selectedId();
    editor.addShape("ellipse");
    const auto back = editor.selectedId();
    QVERIFY(editor.createGroupForSelected());
    const auto group = editor.selectedId();
    QVERIFY(editor.setLayerGroup(front, group));
    const QStringList expected{group, front, back};
    auto rowIds = [](const auto &controller) {
        QStringList ids;
        for (const auto &row : controller.layers()) ids << row.toMap()["id"].toString();
        return ids;
    };
    QCOMPARE(rowIds(editor), expected);
    const auto file = QUrl::fromLocalFile(dir.filePath("legacy.luma"));
    QVERIFY(editor.saveAs(file));
    QFile legacy(file.toLocalFile());
    QVERIFY(legacy.open(QIODevice::ReadOnly));
    auto json = QJsonDocument::fromJson(legacy.readAll()).object();
    legacy.close();
    auto rows = json["layers"].toArray();
    rows.insert(1, rows.takeAt(0));
    json["version"] = 4;
    json["layers"] = rows;
    QVERIFY(legacy.open(QIODevice::WriteOnly | QIODevice::Truncate));
    QVERIFY(legacy.write(QJsonDocument(json).toJson()) > 0);
    legacy.close();
    QVERIFY(editor.openProject(file));
    QCOMPARE(rowIds(editor), expected);
}

void ProjectTests::undoCanvasMoveRestoresRangeSelection() {
    QTemporaryDir dir;
    EditorController editor(nullptr, dir.path());
    QVERIFY(editor.openProject(QUrl::fromLocalFile(QFINDTESTDATA("../test-media/character-face.luma"))));
    editor.selectLayer("eye-L");
    editor.selectLayerRow("eye-R", false, true);
    const QStringList both{"eye-L", "eye-R"};
    const auto pos = editor.positionAtFrame("eye-R", 0);
    editor.moveLayer("eye-R", pos["x"].toDouble(), pos["y"].toDouble());
    QCOMPARE(editor.selectedIds(), both);
    editor.moveLayer("eye-R", 500, 220);
    QCOMPARE(editor.selectedIds(), QStringList{"eye-R"});
    editor.undo();
    QCOMPARE(editor.selectedIds(), both);
    QCOMPARE(editor.positionAtFrame("eye-R", 0), pos);
    editor.selectLayerRow("mouth", false, true);
    QCOMPARE(editor.selectedIds(), (QStringList{"eye-L", "eye-R", "mouth"}));
}

void ProjectTests::groupedMediaRefreshesFileStatusAfterGesture() {
    QTemporaryDir dir;
    const auto file = dir.filePath("eye.png");
    QImage eye(16, 16, QImage::Format_RGB32);
    eye.fill(Qt::blue);
    QVERIFY(eye.save(file));
    EditorController editor(nullptr, dir.path());
    QVERIFY(editor.addImage(QUrl::fromLocalFile(file)));
    const auto member = editor.selectedId();
    QVERIFY(editor.createGroupForSelected());
    const auto initial = editor.positionAtFrame(member, 0);
    editor.beginContinuousEdit();
    editor.moveLayer(member, 300, 400);
    QVERIFY(!editor.layers().at(1).toMap().value("missing").toBool());
    QVERIFY(QFile::rename(file, dir.filePath("moved.png")));
    for (int i = 1; i <= 20; ++i) editor.moveLayer(member, 300 + i, 400);
    editor.endContinuousEdit();
    QVERIFY(editor.layerModel()->index(1, 0).data(Qt::UserRole).toMap().value("missing").toBool());
    editor.undo();
    QCOMPARE(editor.positionAtFrame(member, 0), initial);
}

void ProjectTests::splitAndDuplicateRespectSaveBudget() {
    QTemporaryDir directory;
    const auto path = directory.filePath("key-budget.luma");
    Project project;
    Layer clip;
    clip.id = "clip";
    clip.name = "clip";
    for (int i = 0; i < 100000; ++i) clip.positionKeys.append({i * 0.04, {double(i), 0}});
    project.layers.append(clip);
    QVERIFY(ProjectStore::save(path, project));
    EditorController editor(nullptr, directory.path());
    QVERIFY(editor.openProject(QUrl::fromLocalFile(path)));
    QVERIFY(editor.splitLayer(clip.id, 30));
    const auto tail = editor.selectedId();
    QSignalSpy rejected(&editor, &EditorController::editRejected);
    QVERIFY(!editor.splitLayer(tail, 60));
    QVERIFY(!editor.duplicateSelectedLayers());
    QVERIFY(!editor.togglePropertyKey(tail, "rotation", 60));
    QCOMPARE(rejected.size(), 3);
    QCOMPARE(editor.layers().size(), 2);
    QVERIFY(editor.save());
    QVERIFY(editor.takeRecoverySnapshot());
    QVERIFY(editor.openProject(QUrl::fromLocalFile(path)));
    QCOMPARE(editor.layers().size(), 2);
}

void ProjectTests::fractionalFrameMovesKeepVisibleDuration() {
    QTemporaryDir directory;
    EditorController editor(nullptr, directory.path());
    QVERIFY(editor.configureProject(480, 320, 60, 5000));
    editor.addShape("rectangle");
    const auto clip = editor.selectedId();
    QVERIFY(editor.setLayerTiming(clip, 16, 33));
    QVERIFY(editor.projectedLayer(clip, 1).value("visible").toBool());
    QVERIFY(!editor.configureProject(480, 320, 24, 5000));
    QCOMPARE(editor.fps(), 60);
    QVERIFY(editor.moveLayerInTime(clip, 0));
    QVERIFY(editor.projectedLayer(clip, 0).value("visible").toBool());
    QVERIFY(!editor.projectedLayer(clip, 1).value("visible").toBool());
    QVERIFY(editor.moveLayerInTime(clip, 16));
    QVERIFY(!editor.projectedLayer(clip, 0).value("visible").toBool());
    QVERIFY(editor.projectedLayer(clip, 1).value("visible").toBool());
    QVERIFY(!editor.projectedLayer(clip, 2).value("visible").toBool());
}

void ProjectTests::matteSourceSplitRequiresRemovingReferences() {
    QTemporaryDir directory;
    EditorController editor(nullptr, directory.path());
    editor.addShape("rectangle");
    const auto target = editor.selectedId();
    editor.addShape("ellipse");
    const auto source = editor.selectedId();
    QVERIFY(editor.setLayerMatte(target, source, true, 10));
    QSignalSpy rejected(&editor, &EditorController::editRejected);
    QVERIFY(!editor.splitLayer(source, 60));
    QCOMPARE(rejected.size(), 1);
    QCOMPARE(editor.layers().size(), 2);
    QCOMPARE(editor.layers().first().toMap().value("matteId").toString(), source);
    QVERIFY(editor.setLayerMatte(target, {}, false, 0));
    QVERIFY(editor.splitLayer(source, 60));
}

void ProjectTests::nonAdjacentGroupingMatchesCanvasOrder() {
    QTemporaryDir directory;
    EditorController editor(nullptr, directory.path());
    editor.addShape("rectangle");
    const auto first = editor.selectedId();
    editor.addShape("rectangle");
    const auto middle = editor.selectedId();
    editor.addShape("rectangle");
    const auto front = editor.selectedId();
    editor.selectLayer(first);
    editor.selectLayerRow(front, true, false);
    QVERIFY(editor.createGroupForSelected());
    const auto group = editor.selectedId();
    QCOMPARE(editor.layers().first().toMap().value("id").toString(), middle);
    QCOMPARE(editor.timelineRows().first().toMap().value("id").toString(), group);
    editor.selectLayer(front);
    editor.selectLayerRow(first, false, true);
    QVERIFY(!editor.selectedIds().contains(middle));
    QVERIFY(editor.setGroupCollapsed(group, true));
    QCOMPARE(editor.timelineRows().first().toMap().value("id").toString(), group);
}

void ProjectTests::removingLastFillKeyUpdatesLibrary() {
    QTemporaryDir directory;
    EditorController editor(nullptr, directory.path());
    editor.setDrawingColor(Qt::red);
    editor.addShape("rectangle");
    const auto clip = editor.selectedId();
    QVERIFY(editor.togglePropertyKey(clip, "fillColor", 0));
    editor.setLayerColor(clip, Qt::green);
    QVERIFY(editor.togglePropertyKey(clip, "fillColor", 0));
    QCOMPARE(editor.assets().first().toMap().value("color").value<QColor>(), QColor(Qt::green));
    editor.undo();
    QCOMPARE(editor.assets().first().toMap().value("color").value<QColor>(), QColor(Qt::red));
    QVERIFY(editor.removePropertyKey(clip, "fillColor", 0));
    QCOMPARE(editor.assets().first().toMap().value("color").value<QColor>(), QColor(Qt::green));
}

QTEST_GUILESS_MAIN(ProjectTests)
#include "project_tests.moc"
