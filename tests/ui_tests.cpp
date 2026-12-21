#include <QtTest>
#include <algorithm>
#include <cmath>
#include <QtEndian>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include "ui/editorengine.h"
#include <QQmlContext>
#include <QJSValue>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QQuickItem>
#include <QQuickItemGrabResult>
#include <QFontDatabase>
#include <QScopeGuard>
#include <QTemporaryDir>
#include <QUuid>
#include <QProcess>
#include <QStandardPaths>
#include <QVideoFrame>
#include <QVideoSink>
#include "ui/videoexporter.h"
#include "core/editorcontroller.h"
#include "core/mediatools.h"
#include "core/projectstore.h"
#include "ui/focuscommitfilter.h"

static QQuickItem *findVisualItem(QQuickItem *root, const QString &name) {
    if (!root) return nullptr;
    if (root->objectName() == name) return root;
    for (QQuickItem *child : root->childItems())
        if (auto *found = findVisualItem(child, name)) return found;
    return nullptr;
}

static void zoomAndPanCanvas(QQuickWindow *window, QQuickItem *canvas) {
    QVERIFY(window && canvas);
    QVERIFY(QTest::qWaitForWindowExposed(window));
    const QPointF center(canvas->width() / 2, canvas->height() / 2);
    const auto span = [canvas] {
        return QLineF(canvas->mapToScene({0, 0}), canvas->mapToScene({canvas->width(), 0})).length();
    };
    const auto start = canvas->mapToScene(center).toPoint();
    const auto initialSpan = span();
    QTest::mouseMove(window, start);
    QWheelEvent wheel(start, window->mapToGlobal(start), {}, {0, 120}, Qt::NoButton,
                      Qt::NoModifier, Qt::NoScrollPhase, false);
    QCoreApplication::sendEvent(window, &wheel);
    QTRY_VERIFY(span() > initialSpan * 1.05);
    const auto beforePan = canvas->mapToScene({0, 0});
    const QPoint delta(24, 12);
    QTest::keyPress(window, Qt::Key_Space);
    QTest::mousePress(window, Qt::LeftButton, Qt::NoModifier, start);
    QTest::mouseMove(window, start + delta / 2);
    QTest::mouseMove(window, start + delta);
    QTest::mouseRelease(window, Qt::LeftButton, Qt::NoModifier, start + delta);
    QTest::keyRelease(window, Qt::Key_Space);
    QTRY_VERIFY(QLineF(canvas->mapToScene({0, 0}) - beforePan, delta).length() < 1.5);
}

static bool clickToolMenuItem(QQuickWindow *window, const QString &groupName, const QString &itemName) {
    auto *group = findVisualItem(window->contentItem(), groupName);
    if (!group) return false;
    const auto center = [](QQuickItem *item) {
        return item->mapToScene(QPointF(item->width() / 2, item->height() / 2)).toPoint();
    };
    QTest::mouseClick(window, Qt::RightButton, Qt::NoModifier, center(group));
    auto *item = group->findChild<QQuickItem *>(itemName);
    if (!item || !item->isVisible()) return false;
    QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier, center(item));
    return true;
}

class UiTests : public QObject {
    Q_OBJECT
private slots:
    void initTestCase();
    void addRectangleButtonAddsARealLayer();
    void toolRailResizesAndShowsLabels();
    void settingsApplyAutoSaveChoices();
    void settingsTextIsReadableAgainstDarkBackground();
    void inspectorEditsSelectedShapeWidth();
    void saveShortcutCommitsPendingWidth();
    void pendingTextSurvivesSaveAsAndClose();
    void oversizedTextPastePreservesPendingEdit();
    void playbackButtonControlsThePlayhead();
    void positionKeyframesMoveTheCanvasShapeWhenScrubbing();
    void cameraButtonAppliesDepthToCanvas();
    void cameraKeyframeChangesKeepEditorControls();
    void topTimelineLayerDrawsInFront();
    void textEffectsKeepGlyphsOutsideTextFrame();
    void fontPickerShowsLocalizedSamplesAndAppliesChoice();
    void textToolEditsInPlaceAndCornerDragKeysFontSize();
    void reportedProjectExport();
    void reportMediaPlaybackCadence();
    void imageLayerAppearsInPreviewWithRelinkControl();
    void transparentPngBlendsWithCanvas();
    void timelineDisplaysLayerStartAndDuration();
    void timelineWaveformsFollowSourceTime();
    void timelineWaveformsPreserveDelayedStereoPeaks();
    void timelineTrimsAndSplitsWithoutChangingAnimation();
    void pausedVideoFollowsClipMoveAndHistory();
    void timelineViewportHandlesButtonsAndWheel();
    void timelineTrimsWhenPointerLeavesItsRow();
    void timelineClipDragPreviewsTrackAndCollision();
    void timelineClipDragScrollsAtBothEdgesAndCanCancel();
    void timelineBeatMarksPlaybackAndPersists();
    void timelineSnapsClipAndKeysToBeats();
    void canvasNavigationAnchorsZoomAndRestoresFit();
    void canvasMiddleDragAndScrollBarsShareView();
    void canvasNavigationRetainsFineLayerMovement();
    void canvasNavigationKeepsSpaceInTextAndCancelsOnFocusLoss();
    void spaceTogglesPlaybackWithoutDisruptingCanvasOrDialogs();
    void easingControlEditsSelectedPositionKey();
    void inspectorOpensEasingOnLaterKey();
    void easingDialogAddsAndMovesNodes();
    void clipCentersAndCombinesPropertyKeys();
    void zoomedRulerTicksLandOnFrames();
    void sixtyFpsScrollbarReusesRulerTicks();
    void effectTrackDrawsItsEasingCurve();
    void missingMediaToolsPromptsBeforeImport();
    void projectSettingsDialogAppliesValues();
    void welcomeCreatesAndReopensRecentProjects();
    void opensExistingProjectFromWelcome_data();
    void opensExistingProjectFromWelcome();
    void exportsManyShortAudioClips();
    void nonSquareEllipseHasCurvedSides();
    void vectorAssetsCanBeAddedAndEdited();
    void unsavedDialogHasRoundedTopCorners();
    void propertyNumbersSupportDragAndClickInput();
    void changingSelectionCancelsPendingNumberInput();
    void draggingLayerAnchorKeepsArtworkInPlace();
    void clickingOutsideCommitsPropertyInput();
    void compactColorPickerAppliesFillAndStroke();
    void appearanceKeyframeControlsAndTransparentExport();
    void polygonAndPenToolsDrawPaths();
    void rolledCameraCanvasDrawingMatchesDrag();
    void penDraftKeepsProjectCoordinatesAcrossResize();
    void brushAndTextToolsCreateEditableLayers();
    void canceledBrushStrokeClearsPreview();
    void duplicatingDuringErasureKeepsSeparateUndo();
    void transformHandlesResizeAndRotate();
    void eyedropperSamplesCanvas();
    void toolGroupOpensContextMenu();
    void selectionToolsDrawAndClearRegions();
    void rasterizedSelectionDragsAndDeletesFromCanvas();
    void trackMenuOnlyOffersRasterizingOnImageClips();
    void shiftDrawsEqualSidesAndUpdatesLibrary();
    void adobeShortcutsRespectSelectionAndFocus();
    void svgImportRendersVectorAsset();
    void assetLibraryKeepsImportedAndCreatedAssets();
    void removingLibraryAssetRemovesItsLayersButKeepsFile();
    void assetLibraryDragsToCanvasAndTimeline();
    void selectedRegionCanBecomeLayerMask();
    void selectionMaskFollowsOnlyItsClipOnASharedTrack();
    void completeSelectionMaskPreservesOutsideStroke();
    void brushSelectionAndLocalEraserSurviveReopen();
    void timelineCanCreateGroup();
    void groupCoverageStatsAndKeyframeNavigation();
    void nullBindingPickerAndCanvasControlMoveChild();
    void toolbarUngroupsOnlyTheActiveGroupAndRespectsLockedSelection();
    void timelineSelectsRenamesAndGroupsLayers();
    void timelineDragsSelectedRowsTogether();
    void timelineHeaderSelectsWithFivePixelInsets();
    void editingControlsAreLargeEnoughToSeeAndClick();
    void projectArtworkTextUsesPlainText();
    void opensAndEditsPropertyTrackFromLayerRow();
    void keyframeMenuKeepsClickedFrameDuringPlayback();
    void keyframeMenuDeletesExactOverlappingKey();
    void timelineMarqueeMovesAndCopiesBlink();
    void timelineCtrlSelectsAcrossScrollAndScopesClipboard();
    void inspectorKeyframesShareTracksWithTimeline();
    void inspectorKeyframeClickCommitsPendingNumber();
    void canvasDragCommitsItsOffsetOnce();
    void characterGroupPreservesMemberPlaybackAndReopens();
    void fogChangesRenderedPixelsOnAcceleratedBackend();
    void animatedLayerMatteAndBlendExport();
    void orderedEffectsChangePreviewAndExport();
    void motionBlurRendersTranslationRotationAndCuts();
    void proceduralEffectsRenderDeterministically();
    void pathAnimationReachesPreviewAndMp4();
    void exportsFineVideoDetailAcrossWindows();
    void exportsMp4WithAudioAndVideo_data();
    void exportsMp4WithAudioAndVideo();
    void exportsSplitAndOverlappingAudioAtStableGain_data();
    void exportsSplitAndOverlappingAudioAtStableGain();
    void exportsTrimmedVideoWithDelayedSourceAudio();
    void exportsVideoByPresentationTime_data();
    void exportsVideoByPresentationTime();
    void exportsThroughHardwareEncoderWhenAvailable();
    void exportProtectsHiddenTimelineSourceWithoutLibraryEntry();
    void transparentPngAndSequenceAreFrameAccurate();
    void videoThumbnailsRecoverAfterLibraryRelink();
    void detachedAudioMenuPreservesExportedSound();
    void contextMenusAndTrackColorsMatchObjects();
    void audioFadeMenuAffectsMp4Mix();
};

void UiTests::characterGroupPreservesMemberPlaybackAndReopens() {
    QTemporaryDir dir;
    EditorController editor(nullptr, dir.path());
    QVERIFY(editor.openProject(QUrl::fromLocalFile(QFINDTESTDATA("../test-media/character-face.luma"))));
    EditorEngine engine;
    engine.rootContext()->setContextProperty("editor", &editor);
    engine.load(QUrl("qrc:/qml/Main.qml"));
    QVERIFY(!engine.rootObjects().isEmpty());
    auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
    QVERIFY(QTest::qWaitForWindowExposed(window));
    editor.selectLayer("head");
    editor.selectLayerRow("mouth", false, true);
    QTest::keyClick(window, Qt::Key_G, Qt::ControlModifier);
    QTRY_COMPARE(editor.layers().size(), 5);
    const auto group = editor.selectedId();
    const auto before = editor.projectedLayer("head", 0);
    auto *composition = findVisualItem(window->contentItem(), "compositeCanvas");
    QVERIFY(composition);
    zoomAndPanCanvas(window, composition);
    QCOMPARE(editor.projectedLayer("head", 0), before);
    QVERIFY(!findVisualItem(window->contentItem(), "groupMove"));
    QVERIFY(editor.setGroupCollapsed(group, true));
    editor.selectLayer("");
    auto *canvas = findVisualItem(window->contentItem(), "compositeCanvas");
    QVERIFY(canvas);
    // Sample a point 15 design pixels below the eye center. It is inside the open eye
    // and on the face when the eyelid is closed at frame 18.
    auto verifyBlink = [&] {
        for (int frame : {0, 18}) {
            editor.seekFrame(frame);
            const auto eye = editor.projectedLayer("eye-L", frame);
            const QPointF center(eye["x"].toDouble(), eye["y"].toDouble());
            const QPointF point = center + Projection::rotate({0, 15 * eye["scale"].toDouble()}, eye["rotation"].toDouble());
            auto capture = canvas->grabToImage(QSize(960, 540));
            QVERIFY(capture);
            QTRY_VERIFY(!capture->image().isNull());
            const QImage image = capture->image();
            const QColor color = image.pixelColor(qRound(point.x() * image.width() / 960), qRound(point.y() * image.height() / 540));
            QVERIFY2(frame == 0 ? color.red() < 90 : color.red() > 200, qPrintable(color.name()));
        }
    };
    verifyBlink();
    const auto expected = editor.projectedLayer("mouth", 37);
    const auto file = QUrl::fromLocalFile(dir.filePath("animated-face.luma"));
    QVERIFY(editor.saveAs(file));
    editor.newProject();
    QVERIFY(editor.openProject(file));
    QCOMPARE(editor.projectedLayer("mouth", 37), expected);
    QCOMPARE(editor.timelineModel()->rowCount(), 1);
    verifyBlink();
    editor.togglePlayback();
    QTRY_VERIFY(editor.currentFrame() >= 23);
    editor.togglePlayback();
}

void UiTests::canvasDragCommitsItsOffsetOnce() {
    EditorController editor;
    editor.addShape("rectangle");
    EditorEngine engine;
    engine.rootContext()->setContextProperty("editor", &editor);
    engine.load(QUrl("qrc:/qml/Main.qml"));
    QVERIFY(!engine.rootObjects().isEmpty());
    auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
    QVERIFY(window);
    QQuickItem *shape = nullptr;
    QTRY_VERIFY((shape = findVisualItem(window->contentItem(), "canvasShape")));
    const QPoint start = shape->mapToScene(QPointF(shape->width() * 0.26, shape->height() * 0.44)).toPoint();
    const qreal initial = shape->x();
    const QPoint destination = start + QPoint(44, 17);
    QTest::mousePress(window, Qt::LeftButton, Qt::NoModifier, start);
    QTest::mouseMove(window, destination, 40);
    QTest::mouseRelease(window, Qt::LeftButton, Qt::NoModifier, destination);
    QTRY_VERIFY(std::abs(shape->x() - initial - 44) < 2);
    editor.undo();
    QTRY_VERIFY(std::abs(shape->x() - initial) < 2);
}

void UiTests::exportsThroughHardwareEncoderWhenAvailable() {
    const auto ffmpeg = QStandardPaths::findExecutable("ffmpeg");
    if (ffmpeg.isEmpty()) QSKIP("FFmpeg is required for hardware encoding");
    bool available = false;
    for (const QString &encoder : {QString("h264_nvenc"), QString("h264_qsv"), QString("h264_amf"), QString("h264_mf")}) {
        QProcess probe;
        QStringList args{"-v", "error", "-f", "lavfi", "-i", "color=c=black:s=1280x720:r=6",
                         "-frames:v", "1", "-c:v", encoder, "-pix_fmt", "yuv420p", "-b:v", "718k"};
        if (encoder == "h264_mf") args << "-hw_encoding" << "1";
        probe.start(ffmpeg, args + QStringList{"-f", "null", "-"});
        available = probe.waitForFinished(2500) && probe.exitStatus() == QProcess::NormalExit && probe.exitCode() == 0;
        if (available) break;
        if (probe.state() != QProcess::NotRunning) { probe.kill(); probe.waitForFinished(1000); }
    }
    if (!available) QSKIP("No compatible hardware H.264 encoder for this test size");
    QTemporaryDir directory;
    EditorController editor(nullptr, directory.path());
    QVERIFY(editor.configureProject(640, 360, 30, 1000));
    editor.addShape("ellipse");
    VideoExporter exporter(editor);
    EditorEngine engine;
    engine.rootContext()->setContextProperty("editor", &editor);
    engine.rootContext()->setContextProperty("videoExport", &exporter);
    engine.load(QUrl("qrc:/qml/Main.qml"));
    QVERIFY(!engine.rootObjects().isEmpty());
    auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
    QVERIFY(window);
    QQuickItem *canvas = nullptr;
    QTRY_VERIFY((canvas = findVisualItem(window->contentItem(), "compositeCanvas")));
    const auto output = directory.filePath("hardware.mp4");
    QSignalSpy finished(&exporter, &VideoExporter::completed);
    QVERIFY(exporter.start(canvas, QUrl::fromLocalFile(output), 1280, 720, 6, 1, "gpu"));
    QTRY_COMPARE_WITH_TIMEOUT(finished.size(), 1, 22000);
    QVERIFY2(finished.first().first().toBool(), qPrintable(exporter.status()));
    QVERIFY(QFileInfo(output).size() > 1024);
}

void UiTests::fogChangesRenderedPixelsOnAcceleratedBackend() {
    QTemporaryDir directory;
    EditorController editor(nullptr, directory.path());
    QVERIFY(editor.configureProject(1920, 1080, 30, 1000));
    editor.addShape("rectangle");
    const auto id = editor.selectedId();
    editor.setLayerColor(id, QColor("#e03a26"));
    editor.setLayerDepth(id, 1600);
    QVERIFY(editor.editAnimatedProperty(id, "opacity", 65));
    editor.addCamera();
    const auto camera = editor.selectedId();
    QVERIFY(editor.setLayerTiming(camera, 0, 750));
    VideoExporter exporter(editor);
    EditorEngine engine;
    engine.rootContext()->setContextProperty("editor", &editor);
    engine.rootContext()->setContextProperty("videoExport", &exporter);
    engine.load(QUrl("qrc:/qml/Main.qml"));
    QVERIFY(!engine.rootObjects().isEmpty());
    auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
    QVERIFY(window);
    QVERIFY(QTest::qWaitForWindowExposed(window));
    auto *canvas = findVisualItem(window->contentItem(), "compositeCanvas");
    QVERIFY(canvas);
    if (window->rendererInterface()->graphicsApi() == QSGRendererInterface::Software)
        QSKIP("Camera effects require a scene graph graphics backend");
    // The rectangle and camera are centered; sample the composition in its own coordinates.
    const auto before = canvas->grabToImage();
    QVERIFY(before);
    QTRY_VERIFY(!before->image().isNull());
    const auto centerPixel = [](const QImage &image) {
        return image.pixelColor(image.width() / 2, image.height() / 2);
    };
    const auto base = centerPixel(before->image());
    QVERIFY2(base.red() > 190 && base.blue() > 65 && base.blue() < 175, qPrintable(base.name()));
    QVERIFY(editor.setCameraEffect(camera, "fogStart", 2000));
    QVERIFY(editor.setCameraEffect(camera, "fogRange", 1000));
    auto *defaultButton = findVisualItem(window->contentItem(), "defaultCameraButton");
    QVERIFY(defaultButton && QMetaObject::invokeMethod(defaultButton, "clicked"));
    QCOMPARE(editor.defaultCameraId(), camera);
    auto *key = findVisualItem(window->contentItem(), "inspectorKey-camera-fog");
    QVERIFY(key && key->isEnabled() && QMetaObject::invokeMethod(key, "clicked"));
    QVERIFY(editor.hasPropertyKey(camera, "fog", 0));
    editor.seekFrame(15);
    QVERIFY(editor.setCameraEffect(camera, "fog", 100));
    QVERIFY(editor.setFogColor(camera, QColor("#4074ee")));
    editor.seekFrame(23);
    QVERIFY(editor.activeCameraAtFrame(23).value("fallback").toBool());
    const auto after = canvas->grabToImage();
    QVERIFY(after);
    QTRY_VERIFY(!after->image().isNull());
    const auto fogged = centerPixel(after->image());
    QVERIFY2(fogged.blue() > base.blue() + 30, qPrintable(fogged.name()));
    QCOMPARE(after->image().pixelColor(5, 5), before->image().pixelColor(5, 5));

    const auto ffmpeg = QStandardPaths::findExecutable("ffmpeg");
    if (ffmpeg.isEmpty()) return;
    const QString output = directory.filePath("fog.mp4");
    QSignalSpy finished(&exporter, &VideoExporter::completed);
    QVERIFY(exporter.start(canvas, QUrl::fromLocalFile(output), 320, 180, 4, 2, "cpu"));
    QTRY_COMPARE_WITH_TIMEOUT(finished.size(), 1, 10000);
    QVERIFY2(finished.first().first().toBool(), qPrintable(exporter.status()));
    QProcess decoder;
    decoder.start(ffmpeg, {"-v", "error", "-i", output, "-f", "rawvideo", "-pix_fmt", "rgb24", "pipe:1"});
    QVERIFY(decoder.waitForFinished(10000));
    QCOMPARE(decoder.exitCode(), 0);
    const auto frames = decoder.readAllStandardOutput();
    QCOMPARE(frames.size(), 320 * 180 * 3 * 4);
    const auto sample = [&frames](int frame, int channel) {
        return uchar(frames.at(((frame * 180 + 90) * 320 + 160) * 3 + channel));
    };
    QVERIFY(std::abs(sample(0, 2) - base.blue()) < 16);
    QVERIFY(sample(1, 2) > sample(0, 2) && sample(1, 2) < sample(2, 2));
    QVERIFY(std::abs(sample(3, 2) - fogged.blue()) < 16);
}

void UiTests::animatedLayerMatteAndBlendExport() {
    QTemporaryDir folder;
    EditorController editor(nullptr, folder.path());
    QVERIFY(editor.configureProject(320, 180, 4, 1000));
    editor.addShape("rectangle");
    const auto background = editor.selectedId();
    QVERIFY(editor.setLayerGeometry(background, 160, 90, 320, 180));
    editor.setLayerColor(background, QColor("#4080c0"));
    editor.addShape("rectangle");
    const auto eye = editor.selectedId();
    QVERIFY(editor.setLayerGeometry(eye, 160, 90, 248, 144));
    editor.setLayerColor(eye, QColor("#c08040"));
    QVERIFY(editor.editAnimatedProperty(eye, "opacity", 50));
    editor.addShape("rectangle");
    const auto lid = editor.selectedId();
    QVERIFY(editor.setLayerGeometry(lid, 110, 90, 100, 150));
    editor.setLayerColor(lid, Qt::green);
    QVERIFY(editor.togglePropertyKey(lid, "position", 0));
    editor.seekFrame(2);
    QVERIFY(editor.editAnimatedProperty(lid, "position", 210, 90));
    editor.seekFrame(0);
    editor.selectLayer(eye);

    VideoExporter exporter(editor);
    EditorEngine engine;
    engine.rootContext()->setContextProperty("editor", &editor);
    engine.rootContext()->setContextProperty("videoExport", &exporter);
    engine.load(QUrl("qrc:/qml/Main.qml"));
    auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().value(0));
    QVERIFY(window && QTest::qWaitForWindowExposed(window));
    if (window->rendererInterface()->graphicsApi() == QSGRendererInterface::Software)
        QSKIP("Layer mattes and blending need a graphics backend");
    auto *canvas = findVisualItem(window->contentItem(), "compositeCanvas");
    QVERIFY(canvas);
    const auto render = [&] {
        QTest::qWait(110);
        const auto capture = canvas->grabToImage(QSize(320, 180));
        if (!capture || !QTest::qWaitFor([&] { return !capture->image().isNull(); }, 2000)) return QImage{};
        return capture->image();
    };
    const auto sample = [](const QImage &image, int x) {
        // The preview draws editing handles at y=90 for the selected artwork.
        return image.isNull() ? QColor{} : image.pixelColor(x * image.width() / 320, 106 * image.height() / 180);
    };
    const auto nearColor = [](const QColor &a, const QColor &b, int tolerance = 5) {
        return a.isValid() && std::abs(a.red() - b.red()) <= tolerance && std::abs(a.green() - b.green()) <= tolerance
            && std::abs(a.blue() - b.blue()) <= tolerance;
    };
    const QColor backdrop("#4080c0"), normal("#808080"), multiply("#386078"), screen("#88a0c8"), overlay("#5080b0");
    auto *picker = findVisualItem(window->contentItem(), "layerMattePicker");
    auto *mode = findVisualItem(window->contentItem(), "layerBlendMode");
    QVERIFY(picker && mode && QMetaObject::invokeMethod(picker, "activated", Q_ARG(int, 2)));
    auto image = render();
    QVERIFY2(nearColor(sample(image, 100), normal), qPrintable(sample(image, 100).name()));
    QVERIFY2(nearColor(sample(image, 220), backdrop), qPrintable(sample(image, 220).name()));
    QVERIFY(editor.editAnimatedProperty(lid, "opacity", 50));
    image = render();
    QVERIFY(nearColor(sample(image, 100), QColor("#6080a0")));
    QVERIFY(editor.editAnimatedProperty(lid, "opacity", 100));
    editor.seekFrame(2);
    image = render();
    QVERIFY(nearColor(sample(image, 100), backdrop));
    QVERIFY(nearColor(sample(image, 220), normal));
    editor.seekFrame(0);
    QVERIFY(editor.setLayerMatte(eye, lid, true, 0));
    image = render();
    QVERIFY(nearColor(sample(image, 100), backdrop));
    QVERIFY(nearColor(sample(image, 220), normal));
    QVERIFY(editor.setLayerMatte(eye, lid, false, 32));
    image = render();
    QVERIFY(sample(image, 156).red() > backdrop.red() + 10);
    QVERIFY(sample(image, 156).red() < normal.red() - 10);
    for (const auto &[index, expected] : {std::pair{1, multiply}, {2, screen}, {3, overlay}}) {
        QVERIFY(QMetaObject::invokeMethod(mode, "activated", Q_ARG(int, index)));
        image = render();
        QVERIFY2(nearColor(sample(image, 100), expected), qPrintable(sample(image, 100).name()));
        QVERIFY(nearColor(sample(image, 220), backdrop));
    }
    editor.addShape("rectangle");
    const auto shine = editor.selectedId();
    QVERIFY(editor.setLayerGeometry(shine, 100, 90, 72, 72));
    editor.setLayerColor(shine, QColor("#202020"));
    QVERIFY(editor.setLayerBlendMode(shine, 2));
    image = render();
    QVERIFY2(nearColor(sample(image, 100), QColor("#6690ba")), qPrintable(sample(image, 100).name()));
    QVERIFY(nearColor(sample(image, 220), backdrop));
    editor.removeSelected();
    editor.selectLayer(eye);
    editor.toggleVisibility(lid);
    image = render();
    QVERIFY(nearColor(sample(image, 100), backdrop));
    editor.undo();
    QVERIFY(editor.projectedLayer(lid, 0).value("visible").toBool());
    QVERIFY(editor.setLayerBlendMode(eye, 1));
    QVERIFY(editor.setLayerMatte(eye, lid, false, 0));
    image = render();
    QVERIFY2(nearColor(sample(image, 100), multiply), qPrintable(sample(image, 100).name()));

    const auto ffmpeg = QStandardPaths::findExecutable("ffmpeg");
    if (ffmpeg.isEmpty()) return;
    const auto file = folder.filePath("eye.mp4");
    QSignalSpy done(&exporter, &VideoExporter::completed);
    QVERIFY(exporter.start(canvas, QUrl::fromLocalFile(file), 320, 180, 4, 2, "cpu"));
    QTRY_COMPARE_WITH_TIMEOUT(done.size(), 1, 15000);
    QVERIFY2(done.first().first().toBool(), qPrintable(exporter.status()));
    QProcess decoder;
    decoder.start(ffmpeg, {"-v", "error", "-i", file, "-f", "rawvideo", "-pix_fmt", "rgb24", "pipe:1"});
    QVERIFY(decoder.waitForFinished(10000));
    QCOMPARE(decoder.exitCode(), 0);
    const auto frames = decoder.readAllStandardOutput();
    QCOMPARE(frames.size(), 320 * 180 * 3 * 4);
    const auto encoded = [&](int frame, int x) {
        const auto i = ((frame * 180 + 90) * 320 + x) * 3;
        return QColor(uchar(frames[i]), uchar(frames[i + 1]), uchar(frames[i + 2]));
    };
    QVERIFY2(nearColor(encoded(0, 100), multiply, 12), qPrintable(encoded(0, 100).name()));
    QVERIFY(nearColor(encoded(0, 220), backdrop, 12));
    QVERIFY(nearColor(encoded(2, 100), backdrop, 12));
    QVERIFY(nearColor(encoded(2, 220), multiply, 12));
}

void UiTests::orderedEffectsChangePreviewAndExport() {
    QTemporaryDir folder;
    EditorController editor(nullptr, folder.path());
    QVERIFY(editor.configureProject(320, 180, 4, 1000));
    editor.addShape("rectangle");
    const auto id = editor.selectedId();
    QVERIFY(editor.setLayerGeometry(id, 120, 90, 48, 64));
    editor.setLayerColor(id, QColor("#af3430"));
    VideoExporter exporter(editor);
    EditorEngine engine;
    engine.rootContext()->setContextProperty("editor", &editor);
    engine.rootContext()->setContextProperty("videoExport", &exporter);
    engine.load(QUrl("qrc:/qml/Main.qml"));
    auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().value(0));
    QVERIFY(window && QTest::qWaitForWindowExposed(window));
    if (window->rendererInterface()->graphicsApi() == QSGRendererInterface::Software)
        QSKIP("Layer effects need a graphics backend");
    QVERIFY(window->setProperty("activeTool", "eyedropper"));
    auto *canvas = findVisualItem(window->contentItem(), "compositeCanvas");
    QVERIFY(canvas);

    const auto render = [&] {
        QTest::qWait(100);
        const auto capture = canvas->grabToImage(QSize(320, 180));
        if (!capture || !QTest::qWaitFor([&] { return !capture->image().isNull(); }, 2000)) return QImage{};
        return capture->image();
    };
    const auto pixel = [](const QImage &image, int x) {
        return image.isNull() ? QColor{} : image.pixelColor(x * image.width() / 320, image.height() / 2);
    };
    const auto base = render();
    QVERIFY(!base.isNull());
    QCOMPARE(pixel(base, 120), QColor("#af3430"));
    const auto blank = pixel(base, 90);
    auto *add = findVisualItem(window->contentItem(), "addLayerEffect");
    QVERIFY(add && QMetaObject::invokeMethod(add, "clicked"));
    const auto effects = [&] { return editor.layers().first().toMap()["layerEffects"].toList(); };
    QCOMPARE(effects().size(), 1);
    const auto blur = effects().first().toMap()["id"].toString();
    const auto radius = "fx/" + blur + "/radius";
    QVERIFY(editor.editAnimatedProperty(id, radius, 0));
    auto *key = findVisualItem(window->contentItem(), "effectKey-" + radius);
    QVERIFY(key && key->isEnabled() && QMetaObject::invokeMethod(key, "clicked"));
    QVERIFY(editor.hasPropertyKey(id, radius, 0));
    auto *expand = findVisualItem(window->contentItem(), "toggleAnimationTracks");
    QVERIFY(expand && QMetaObject::invokeMethod(expand, "clicked"));
    QTRY_VERIFY(findVisualItem(window->contentItem(), "trackKeyButton-" + radius));
    editor.seekFrame(2);
    QVERIFY(editor.editAnimatedProperty(id, radius, 24));
    auto blurred = render();
    QVERIFY2(pixel(blurred, 90).green() < blank.green() - 18, qPrintable(pixel(blurred, 90).name()));
    editor.seekFrame(0);
    QCOMPARE(pixel(render(), 90), blank);
    editor.seekFrame(2);

    const auto tone = editor.addLayerEffect(id, "brightnessContrast");
    const auto glow = editor.addLayerEffect(id, "glow");
    QVERIFY(!tone.isEmpty() && !glow.isEmpty());
    QVERIFY(editor.editAnimatedProperty(id, "fx/" + tone + "/brightness", 100));
    QVERIFY(editor.editAnimatedProperty(id, "fx/" + tone + "/contrast", 25));
    QVERIFY(editor.editAnimatedProperty(id, "fx/" + glow + "/radius", 40));
    QVERIFY(editor.editAnimatedProperty(id, "fx/" + glow + "/strength", 200));
    QVERIFY(editor.setLayerEffectColor(id, "fx/" + glow + "/color", QColor("#0040ff")));
    const auto beforeOrder = pixel(render(), 90);
    QVERIFY2(beforeOrder.blue() > beforeOrder.red() + 25, qPrintable(beforeOrder.name()));
    QVERIFY(editor.moveLayerEffect(id, tone, 1));
    const auto afterOrder = pixel(render(), 90);
    QVERIFY2(afterOrder.red() > beforeOrder.red() + 25, qPrintable(afterOrder.name()));
    QCOMPARE(afterOrder.red(), afterOrder.green());
    QVERIFY(editor.setLayerEffectEnabled(id, tone, false));
    QVERIFY(pixel(render(), 120).green() < 160);
    editor.undo();
    QVERIFY(pixel(render(), 120).green() > 240);
    QVERIFY(editor.moveLayerEffect(id, tone, -1));
    const auto preview = pixel(render(), 90);
    QVERIFY(preview.blue() > preview.red() + 25);

    const auto ffmpeg = QStandardPaths::findExecutable("ffmpeg");
    if (ffmpeg.isEmpty()) return;
    const auto file = folder.filePath("effects.mp4");
    QSignalSpy done(&exporter, &VideoExporter::completed);
    QVERIFY(exporter.start(canvas, QUrl::fromLocalFile(file), 320, 180, 4, 2, "cpu"));
    QTRY_COMPARE_WITH_TIMEOUT(done.size(), 1, 15000);
    QVERIFY2(done.first().first().toBool(), qPrintable(exporter.status()));
    QProcess decoder;
    decoder.start(ffmpeg, {"-v", "error", "-i", file, "-f", "rawvideo", "-pix_fmt", "rgb24", "pipe:1"});
    QVERIFY(decoder.waitForFinished(10000));
    QCOMPARE(decoder.exitCode(), 0);
    const auto frames = decoder.readAllStandardOutput();
    QCOMPARE(frames.size(), 320 * 180 * 3 * 4);
    const int pos = ((2 * 180 + 90) * 320 + 90) * 3;
    const QColor encoded{uchar(frames[pos]), uchar(frames[pos + 1]), uchar(frames[pos + 2])};
    QVERIFY2(std::abs(encoded.red() - preview.red()) < 18
        && std::abs(encoded.green() - preview.green()) < 18
        && std::abs(encoded.blue() - preview.blue()) < 18, qPrintable(encoded.name() + " / " + preview.name()));

    editor.addShape("rectangle");
    const auto matte = editor.selectedId();
    QVERIFY(editor.setLayerGeometry(matte, 130, 90, 30, 72));
    editor.setLayerColor(matte, Qt::white);
    QVERIFY(editor.setLayerMatte(id, matte, false, 0));
    auto masked = render();
    QCOMPARE(pixel(masked, 90), blank);
    QCOMPARE(pixel(masked, 111), blank);
    QVERIFY(pixel(masked, 125).red() > 248);
    const auto feather = editor.addLayerEffect(matte, "gaussianBlur");
    QVERIFY(!feather.isEmpty());
    QVERIFY(editor.editAnimatedProperty(matte, "fx/" + feather + "/radius", 24));
    masked = render();
    QVERIFY2(pixel(masked, 111).blue() > blank.blue() + 4, qPrintable(pixel(masked, 111).name()));
}

void UiTests::motionBlurRendersTranslationRotationAndCuts() {
    QTemporaryDir folder;
    EditorController editor(nullptr, folder.path());
    QVERIFY(editor.configureProject(320, 180, 4, 1250));
    editor.addShape("rectangle");
    const auto moving = editor.selectedId();
    QVERIFY(editor.setLayerGeometry(moving, 56, 115, 16, 40));
    editor.setLayerColor(moving, QColor("#782323"));
    QVERIFY(editor.togglePropertyKey(moving, "position", 0));
    editor.addShape("rectangle");
    const auto turning = editor.selectedId();
    QVERIFY(editor.setLayerGeometry(turning, 228, 46, 68, 10));
    editor.setLayerColor(turning, QColor("#242aac"));
    QVERIFY(editor.togglePropertyKey(turning, "rotation", 0));
    editor.seekFrame(4);
    QVERIFY(editor.editAnimatedProperty(moving, "position", 264, 115));
    QVERIFY(editor.editAnimatedProperty(turning, "rotation", 180));
    editor.seekFrame(2);
    editor.selectLayer(moving);

    VideoExporter exporter(editor);
    EditorEngine engine;
    engine.rootContext()->setContextProperty("editor", &editor);
    engine.rootContext()->setContextProperty("videoExport", &exporter);
    engine.load(QUrl("qrc:/qml/Main.qml"));
    auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().value(0));
    QVERIFY(window && QTest::qWaitForWindowExposed(window));
    if (window->rendererInterface()->graphicsApi() == QSGRendererInterface::Software)
        QSKIP("Motion blur needs a graphics backend");
    QVERIFY(window->setProperty("activeTool", "eyedropper"));
    auto *canvas = findVisualItem(window->contentItem(), "compositeCanvas");
    QVERIFY(canvas);
    const auto render = [&] {
        QTest::qWait(100);
        const auto capture = canvas->grabToImage(QSize(320, 180));
        if (!capture || !QTest::qWaitFor([&] { return !capture->image().isNull(); }, 2000)) return QImage{};
        return capture->image();
    };
    const auto pixel = [](const QImage &image, int x, int y) {
        return image.isNull() ? QColor{} : image.pixelColor(x * image.width() / 320, y * image.height() / 180);
    };
    const auto sharp = render();
    QVERIFY(!sharp.isNull());
    const QColor blank = pixel(sharp, 10, 115);
    QCOMPARE(pixel(sharp, 140, 115), blank);
    QCOMPARE(pixel(sharp, 237, 21), blank);

    auto *picker = findVisualItem(window->contentItem(), "layerEffectType");
    auto *add = findVisualItem(window->contentItem(), "addLayerEffect");
    QVERIFY(picker && add && picker->setProperty("currentIndex", 3));
    QVERIFY(QMetaObject::invokeMethod(add, "clicked"));
    const auto created = editor.layers().first().toMap()["layerEffects"].toList();
    QCOMPARE(created.size(), 1);
    const auto translation = created.first().toMap()["id"].toString();
    const auto rotation = editor.addLayerEffect(turning, "motionBlur");
    QVERIFY(!translation.isEmpty() && !rotation.isEmpty());
    QVERIFY(editor.editAnimatedProperty(moving, "fx/" + translation + "/shutter", 360));
    QVERIFY(editor.editAnimatedProperty(turning, "fx/" + rotation + "/shutter", 360));
    auto *key = findVisualItem(window->contentItem(), "effectKey-fx/" + translation + "/shutter");
    QVERIFY(key && key->isEnabled() && QMetaObject::invokeMethod(key, "clicked"));
    QVERIFY(editor.hasPropertyKey(moving, "fx/" + translation + "/shutter", 2));
    auto blurred = render();
    QVERIFY2(pixel(blurred, 140, 115).green() < blank.green() - 22, qPrintable(pixel(blurred, 140, 115).name()));
    QVERIFY2(pixel(blurred, 237, 21).red() < blank.red() - 20, qPrintable(pixel(blurred, 237, 21).name()));
    QCOMPARE(pixel(blurred, 140, 84), blank);

    // Switching to a camera offset by 64 px cannot pull any old shot into the new blur.
    editor.addCamera();
    const auto wide = editor.selectedId();
    editor.setCameraPerspective(wide, false);
    editor.addCamera();
    const auto cut = editor.selectedId();
    editor.setCameraPerspective(cut, false);
    QVERIFY(editor.editAnimatedProperty(cut, "position", 224, 90));
    QVERIFY(editor.setLayerTiming(cut, 500, 1250));
    QCOMPARE(editor.activeCameraAtFrame(2).value("id").toString(), cut);
    blurred = render();
    QCOMPARE(pixel(blurred, 75, 115), blank);
    QCOMPARE(pixel(blurred, 156, 115), blank);
    const QColor nearCut = pixel(blurred, 114, 115);
    QVERIFY2(nearCut.green() < blank.green() - 35, qPrintable(nearCut.name()));
    QVERIFY(editor.setLayerEffectEnabled(moving, translation, false));
    QCOMPARE(pixel(render(), 114, 115), blank);
    editor.undo();
    QCOMPARE(pixel(render(), 114, 115), nearCut);

    const auto ffmpeg = QStandardPaths::findExecutable("ffmpeg");
    if (ffmpeg.isEmpty()) return;
    const auto file = folder.filePath("motion.mp4");
    QSignalSpy done(&exporter, &VideoExporter::completed);
    // Export at twice the project frame rate. The shutter duration must stay in project time.
    QVERIFY(exporter.start(canvas, QUrl::fromLocalFile(file), 320, 180, 8, 2, "cpu"));
    QTRY_COMPARE_WITH_TIMEOUT(done.size(), 1, 15000);
    QVERIFY2(done.first().first().toBool(), qPrintable(exporter.status()));
    QProcess decoder;
    decoder.start(ffmpeg, {"-v", "error", "-i", file, "-f", "rawvideo", "-pix_fmt", "rgb24", "pipe:1"});
    QVERIFY(decoder.waitForFinished(10000));
    QCOMPARE(decoder.exitCode(), 0);
    const auto frames = decoder.readAllStandardOutput();
    QCOMPARE(frames.size(), 320 * 180 * 3 * 10);
    const auto encoded = [&](int x) {
        const int pos = ((4 * 180 + 115) * 320 + x) * 3;
        return QColor{uchar(frames[pos]), uchar(frames[pos + 1]), uchar(frames[pos + 2])};
    };
    QVERIFY2(std::abs(encoded(114).green() - nearCut.green()) < 15, qPrintable(encoded(114).name() + " / " + nearCut.name()));
    QVERIFY(std::abs(encoded(156).green() - blank.green()) < 12);
    QVERIFY(std::abs(encoded(75).green() - blank.green()) < 12);
}

void UiTests::proceduralEffectsRenderDeterministically() {
    QTemporaryDir folder;
    EditorController editor(nullptr, folder.path());
    QVERIFY(editor.configureProject(320, 180, 4, 1000));
    editor.addShape("rectangle");
    const auto ribbon = editor.selectedId();
    QVERIFY(editor.setLayerGeometry(ribbon, 145, 90, 20, 120));
    const QColor purple("#561c66"), teal("#1a9078");
    editor.setLayerColor(ribbon, purple);
    const auto wave = editor.addLayerEffect(ribbon, "waveWarp");
    QVERIFY(!wave.isEmpty());
    QVERIFY(editor.editAnimatedProperty(ribbon, "fx/" + wave + "/amplitude", 24));
    const auto speed = "fx/" + wave + "/speed";
    QVERIFY(editor.editAnimatedProperty(ribbon, speed, 0));

    editor.addShape("rectangle");
    const auto tile = editor.selectedId();
    QVERIFY(editor.setLayerGeometry(tile, 80, 35, 16, 16));
    editor.setLayerColor(tile, teal);
    const auto shake = editor.addLayerEffect(tile, "autoShake");
    QVERIFY(!shake.isEmpty());
    QVERIFY(editor.editAnimatedProperty(tile, "fx/" + shake + "/horizontal", 36));
    QVERIFY(editor.editAnimatedProperty(tile, "fx/" + shake + "/vertical", 0));

    VideoExporter exporter(editor);
    EditorEngine engine;
    engine.rootContext()->setContextProperty("editor", &editor);
    engine.rootContext()->setContextProperty("videoExport", &exporter);
    engine.load(QUrl("qrc:/qml/Main.qml"));
    auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().value(0));
    QVERIFY(window && QTest::qWaitForWindowExposed(window));
    if (window->rendererInterface()->graphicsApi() == QSGRendererInterface::Software)
        QSKIP("Procedural effects need a graphics backend");
    QVERIFY(window->setProperty("activeTool", "eyedropper"));
    auto *canvas = findVisualItem(window->contentItem(), "compositeCanvas");
    QVERIFY(canvas);
    const auto render = [&] {
        QTest::qWait(100);
        const auto capture = canvas->grabToImage(QSize(320, 180));
        if (!capture || !QTest::qWaitFor([&] { return !capture->image().isNull(); }, 2000)) return QImage{};
        return capture->image();
    };
    const auto pixel = [](const QImage &image, int x, int y) {
        return image.isNull() ? QColor{} : image.pixelColor(x * image.width() / 320, y * image.height() / 180);
    };
    const auto image = render();
    QVERIFY(!image.isNull());
    const auto blank = pixel(image, 12, 130);
    QCOMPARE(pixel(image, 169, 110), purple);
    QCOMPARE(pixel(image, 121, 70), purple);
    QCOMPARE(pixel(image, 145, 110), blank);
    QVERIFY(editor.editAnimatedProperty(ribbon, speed, 1));
    editor.seekFrame(1);
    const auto travel = editor.projectedLayer(tile, 1)["layerEffects"].toList().first().toMap()["offset"].toPointF();
    const auto phased = render();
    QCOMPARE(pixel(phased, 121, 90), purple);
    QCOMPARE(pixel(phased, 145, 110), purple);
    QCOMPARE(pixel(phased, qRound(80 + travel.x()), 35), teal);
    editor.seekFrame(3);
    const auto another = render();
    QVERIFY(another != phased);
    editor.seekFrame(1);
    QCOMPARE(render(), phased);

    const auto blur = editor.addLayerEffect(tile, "motionBlur");
    QVERIFY(!blur.isEmpty());
    QVERIFY(editor.projectedLayer(tile, 1)["layerEffects"].toList().last().toMap()["extent"].toDouble() > 0);
    const auto withTrail = render();
    QVERIFY(withTrail != phased);
    QVERIFY(editor.moveLayerEffect(tile, blur, -1));
    QCOMPARE(render(), phased);
    QVERIFY(editor.removeLayerEffect(tile, blur));

    const auto ffmpeg = QStandardPaths::findExecutable("ffmpeg");
    if (ffmpeg.isEmpty()) return;
    const auto file = folder.filePath("procedural.mp4");
    QSignalSpy done(&exporter, &VideoExporter::completed);
    QVERIFY(exporter.start(canvas, QUrl::fromLocalFile(file), 320, 180, 8, 2, "cpu"));
    QTRY_COMPARE_WITH_TIMEOUT(done.size(), 1, 15000);
    QVERIFY2(done.first().first().toBool(), qPrintable(exporter.status()));
    QProcess decoder;
    decoder.start(ffmpeg, {"-v", "error", "-i", file, "-f", "rawvideo", "-pix_fmt", "rgb24", "pipe:1"});
    QVERIFY(decoder.waitForFinished(10000));
    QCOMPARE(decoder.exitCode(), 0);
    const auto frames = decoder.readAllStandardOutput();
    QCOMPARE(frames.size(), 320 * 180 * 3 * 8);
    const auto check = [&](int x, int y, const QColor &expected) {
        const int pos = ((2 * 180 + y) * 320 + x) * 3;
        const QColor encoded{uchar(frames[pos]), uchar(frames[pos + 1]), uchar(frames[pos + 2])};
        QVERIFY2(std::abs(encoded.red() - expected.red()) < 12 && std::abs(encoded.green() - expected.green()) < 12
            && std::abs(encoded.blue() - expected.blue()) < 12, qPrintable(encoded.name() + " / " + expected.name()));
    };
    check(121, 90, purple);
    check(169, 90, blank);
    check(qRound(80 + travel.x()), 35, teal);
}

void UiTests::pathAnimationReachesPreviewAndMp4() {
    QTemporaryDir folder;
    EditorController editor(nullptr, folder.path());
    QVERIFY(editor.configureProject(320, 180, 4, 1000));
    QVERIFY(editor.createPath({QVariantMap{{"x", 45}, {"y", 45}, {"outY", 70}},
                               QVariantMap{{"x", 235}, {"y", 45}, {"inY", 70}}}, false));
    const auto guide = editor.selectedId();
    editor.toggleVisibility(guide);
    QVERIFY(editor.createPath({QVariantMap{{"x", 48}, {"y", 120}, {"outY", 38}},
                               QVariantMap{{"x", 272}, {"y", 120}, {"inY", 38}}}, false));
    const auto drawing = editor.selectedId();
    const QColor red("#a12c35"), teal("#137b68");
    QVERIFY(editor.setLayerStroke(drawing, red, 12));
    editor.addShape("rectangle");
    const auto marker = editor.selectedId();
    QVERIFY(editor.setLayerGeometry(marker, 270, 45, 20, 14));
    editor.setLayerColor(marker, teal);

    VideoExporter exporter(editor);
    EditorEngine engine;
    engine.rootContext()->setContextProperty("editor", &editor);
    engine.rootContext()->setContextProperty("videoExport", &exporter);
    engine.load(QUrl("qrc:/qml/Main.qml"));
    auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().value(0));
    QVERIFY(window && QTest::qWaitForWindowExposed(window));
    QVERIFY(window->setProperty("activeTool", "eyedropper"));
    auto *canvas = findVisualItem(window->contentItem(), "compositeCanvas");
    QVERIFY(canvas);
    auto *picker = findVisualItem(window->contentItem(), "layerPathGuidePicker");
    QVERIFY(picker);
    const auto options = editor.layerPathGuideOptions(marker);
    int guideRow = -1;
    for (int row = 0; row < options.size(); ++row)
        if (options.at(row).toMap().value("id").toString() == guide) guideRow = row;
    QVERIFY(guideRow > 0);
    QVERIFY(QMetaObject::invokeMethod(picker, "activated", Q_ARG(int, guideRow)));
    QTRY_COMPARE(picker->property("currentIndex").toInt(), guideRow);
    auto *pathKey = findVisualItem(window->contentItem(), "inspectorKey-pathProgress");
    QVERIFY(pathKey && pathKey->isVisible() && pathKey->isEnabled());
    QVERIFY(QMetaObject::invokeMethod(pathKey, "clicked"));
    editor.selectLayer(drawing);
    auto *drawKey = findVisualItem(window->contentItem(), "inspectorKey-drawProgress");
    QVERIFY(drawKey && drawKey->isVisible() && drawKey->isEnabled());
    QVERIFY(QMetaObject::invokeMethod(drawKey, "clicked"));
    QVERIFY(editor.editAnimatedProperty(drawing, "drawProgress", 0));
    editor.seekFrame(2);
    QVERIFY(editor.editAnimatedProperty(marker, "pathProgress", 100));
    QVERIFY(editor.editAnimatedProperty(drawing, "drawProgress", 100));

    const auto pose = editor.projectedLayer(marker, 1);
    QVERIFY(QLineF(QPointF(pose["x"].toDouble(), pose["y"].toDouble()), QPointF(140, 97.5)).length() < 0.25);
    const auto captureFrame = [&](int frame) {
        editor.seekFrame(frame);
        QTest::qWait(120);
        const auto capture = canvas->grabToImage(QSize(320, 180));
        if (!capture || !QTest::qWaitFor([&] { return !capture->image().isNull(); }, 2000)) return QImage{};
        return capture->image().scaled(320, 180);
    };
    const auto start = captureFrame(0), middle = captureFrame(1), end = captureFrame(2);
    QVERIFY(!start.isNull() && !middle.isNull() && !end.isNull());
    const auto blank = start.pixelColor(12, 160);
    QCOMPARE(start.pixelColor(45, 45), teal);
    QCOMPARE(start.pixelColor(83, 141), blank);
    QCOMPARE(middle.pixelColor(140, 98), teal);
    QCOMPARE(middle.pixelColor(83, 141), red);
    QCOMPARE(middle.pixelColor(237, 141), blank);
    QCOMPARE(end.pixelColor(235, 45), teal);
    QCOMPARE(end.pixelColor(237, 141), red);

    const auto ffmpeg = QStandardPaths::findExecutable("ffmpeg");
    if (ffmpeg.isEmpty()) return;
    const auto file = folder.filePath("path-animation.mp4");
    QSignalSpy done(&exporter, &VideoExporter::completed);
    QVERIFY(exporter.start(canvas, QUrl::fromLocalFile(file), 320, 180, 8, 1, "cpu"));
    QTRY_COMPARE_WITH_TIMEOUT(done.size(), 1, 15000);
    QVERIFY2(done.first().first().toBool(), qPrintable(exporter.status()));
    QProcess decoder;
    decoder.start(ffmpeg, {"-v", "error", "-i", file, "-f", "rawvideo", "-pix_fmt", "rgb24", "pipe:1"});
    QVERIFY(decoder.waitForFinished(10000));
    QCOMPARE(decoder.exitCode(), 0);
    const auto frames = decoder.readAllStandardOutput();
    QCOMPARE(frames.size(), 320 * 180 * 3 * 8);
    const auto check = [&](int frame, int x, int y, const QColor &expected) {
        const int pos = ((frame * 180 + y) * 320 + x) * 3;
        const QColor encoded{uchar(frames[pos]), uchar(frames[pos + 1]), uchar(frames[pos + 2])};
        QVERIFY2(std::abs(encoded.red() - expected.red()) < 15 && std::abs(encoded.green() - expected.green()) < 15
            && std::abs(encoded.blue() - expected.blue()) < 15, qPrintable(encoded.name() + " / " + expected.name()));
    };
    check(0, 83, 141, blank);
    check(2, 140, 98, teal);
    check(2, 83, 141, red);
    check(2, 237, 141, blank);
    check(4, 237, 141, red);
}

void UiTests::opensAndEditsPropertyTrackFromLayerRow() {
    EditorController editor;
    editor.addShape("rectangle");
    const auto id = editor.selectedId();
    EditorEngine engine;
    engine.rootContext()->setContextProperty("editor", &editor);
    engine.load(QUrl("qrc:/qml/Main.qml"));
    QVERIFY(!engine.rootObjects().isEmpty());
    auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
    QVERIFY(window);
    QQuickItem *toggle = nullptr;
    QTRY_VERIFY((toggle = findVisualItem(window->contentItem(), "toggleAnimationTracks")));
    QVERIFY(QMetaObject::invokeMethod(toggle, "clicked"));
    QQuickItem *opacity = nullptr;
    QTRY_VERIFY((opacity = findVisualItem(window->contentItem(), "trackKeyButton-opacity")));
    QVERIFY(QMetaObject::invokeMethod(opacity, "clicked"));
    QVERIFY(editor.hasPropertyKey(id, "opacity", 0));
    QTRY_VERIFY(findVisualItem(window->contentItem(), "propertyKeyframe-opacity"));
    editor.seekFrame(30);
    QVERIFY(editor.editAnimatedProperty(id, "opacity", 20));
    QCOMPARE(editor.propertyAtFrame(id, "opacity", 30).value("x").toDouble(), 20);
}

void UiTests::keyframeMenuDeletesExactOverlappingKey() {
    QTemporaryDir temporary;
    EditorController editor(nullptr, temporary.path());
    editor.addShape("rectangle");
    const QString id = editor.selectedId();
    QVERIFY(editor.togglePropertyKey(id, "position", 12));
    QVERIFY(editor.togglePropertyKey(id, "position", 13));
    QVERIFY(editor.configureProject(1920, 1080, 5, 5000));
    EditorEngine engine;
    engine.rootContext()->setContextProperty("editor", &editor);
    engine.load(QUrl("qrc:/qml/Main.qml"));
    auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().value(0));
    QVERIFY(window && QTest::qWaitForWindowExposed(window));
    auto *expand = findVisualItem(window->contentItem(), "toggleAnimationTracks");
    QVERIFY(expand && QMetaObject::invokeMethod(expand, "clicked"));
    QQuickItem *key = nullptr;
    QTRY_VERIFY((key = findVisualItem(window->contentItem(), "propertyKeyframe-position")));
    QTest::qWait(100);
    const auto keys = key->parentItem()->childItems();
    QQuickItem *top = nullptr;
    for (auto *candidate : keys)
        if (candidate->objectName() == "propertyKeyframe-position") top = candidate;
    QVERIFY(top && top != key);
    const auto point = top->mapToScene({top->width() / 2, top->height() / 2}).toPoint();
    QTest::mouseClick(window, Qt::RightButton, Qt::NoModifier, point);
    auto *menu = key->parentItem()->parentItem()->findChild<QObject *>("propertyKeyMenu");
    QVERIFY(menu);
    QTRY_VERIFY(menu->property("visible").toBool());
    auto *edit = menu->findChild<QQuickItem *>("editPropertyKeyValue");
    QVERIFY(edit && edit->isEnabled());
    QVERIFY(QMetaObject::invokeMethod(edit, "triggered"));
    auto *dialog = window->findChild<QObject *>("keyframeValueDialog");
    QTRY_VERIFY(dialog && dialog->property("visible").toBool());
    auto *field = dialog->findChild<QQuickItem *>("keyframeValueFirst");
    QVERIFY(field && field->setProperty("text", "1350"));
    QVERIFY(QMetaObject::invokeMethod(dialog, "apply"));
    QTRY_VERIFY(!dialog->property("visible").toBool());
    QCOMPARE(editor.propertyKeyValue(id, "position", 2, 13000. / 30).value("x").toDouble(), 1350.);
    QCOMPARE(editor.propertyKeyValue(id, "position", 2, 400.).value("x").toDouble(), 960.);
    QTest::mouseClick(window, Qt::RightButton, Qt::NoModifier, point);
    QTRY_VERIFY(menu->property("visible").toBool());
    auto *remove = menu->findChild<QQuickItem *>("deletePropertyKey");
    QVERIFY(remove && remove->isEnabled());
    QVERIFY(QMetaObject::invokeMethod(remove, "triggered"));
    const auto remaining = editor.layers().first().toMap().value("positionKeys").toList();
    QCOMPARE(remaining.size(), 1);
    QCOMPARE(remaining.first().toDouble(), 400.0);
}

void UiTests::keyframeMenuKeepsClickedFrameDuringPlayback() {
    QTemporaryDir temp;
    EditorController editor(nullptr, temp.path());
    editor.configureProject(640, 480, 2, 10000);
    editor.addShape("rectangle");
    const auto id = editor.selectedId();
    QVERIFY(editor.togglePropertyKey(id, "position", 1));
    QVERIFY(editor.togglePropertyKey(id, "position", 3));
    QVERIFY(editor.setPropertyKeyEasing(id, "position", 1, "ease-in"));
    EditorEngine engine;
    engine.rootContext()->setContextProperty("editor", &editor);
    engine.load(QUrl("qrc:/qml/Main.qml"));
    auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().value(0));
    QVERIFY(window && QTest::qWaitForWindowExposed(window));
    auto item = [&](const QString &name) { return findVisualItem(window->contentItem(), name); };
    auto *expand = item("toggleAnimationTracks");
    QVERIFY(expand && QMetaObject::invokeMethod(expand, "clicked"));
    QQuickItem *marker = nullptr;
    QTRY_VERIFY((marker = item("propertyKeyframe-position")));
    QCOMPARE(marker->property("originalFrame").toInt(), 1);
    auto *timeArea = marker->parentItem();
    auto menu = [&]() -> QObject * {
        auto *button = item("trackKeyButton-position");
        return button ? button->parentItem()->findChild<QObject *>("propertyKeyMenu") : nullptr;
    };
    QVERIFY(menu());
    QTRY_VERIFY(timeArea->width() > 100);
    QTest::qWait(50);
    auto actionItem = [&](const QString &name) { return menu() ? menu()->findChild<QQuickItem *>(name) : nullptr; };
    const QPointF localCenter(marker->x() + marker->width()/2, marker->y() + marker->height()/2);
    const QPoint firstKey = timeArea->mapToScene(localCenter).toPoint();
    const QPoint emptyFrame = timeArea->mapToScene({2 * localCenter.x(), localCenter.y()}).toPoint();
    editor.togglePlayback();
    QTest::mouseClick(window, Qt::RightButton, Qt::NoModifier, firstKey);
    QVERIFY(menu() && menu()->property("visible").toBool());
    QCOMPARE(menu()->property("targetFrame").toInt(), 1);
    QTRY_COMPARE(editor.currentFrame(), 1);
    QTRY_VERIFY(editor.currentFrame() >= 3);
    editor.togglePlayback();
    editor.seekFrame(3);
    auto pressAction = [&](const QString &name) {
        QQuickItem *action = nullptr;
        QTRY_VERIFY2(menu() && menu()->property("visible").toBool(), qPrintable(name));
        QTRY_VERIFY2((action = actionItem(name)) && action->isEnabled() && action->isVisible(), qPrintable(name));
        QTest::mouseClick(action->window(), Qt::LeftButton, Qt::NoModifier,
                          action->mapToScene({action->width()/2, action->height()/2}).toPoint());
    };
    QVERIFY(actionItem("pastePropertyKey") && !actionItem("pastePropertyKey")->isEnabled());
    pressAction("copyPropertyKey");
    QTest::mouseClick(window, Qt::RightButton, Qt::NoModifier, emptyFrame);
    QCOMPARE(editor.currentFrame(), 2);
    editor.seekFrame(3);
    QVERIFY(actionItem("deletePropertyKey") && !actionItem("deletePropertyKey")->isEnabled());
    pressAction("pastePropertyKey");
    QCOMPARE(editor.propertyKeyEasing(id, "position", 2), QString("ease-in"));
    QTest::mouseClick(window, Qt::RightButton, Qt::NoModifier, firstKey);
    editor.seekFrame(3);
    pressAction("editPropertyKeyEasing");
    auto *dialog = window->findChild<QObject *>("propertyEasingDialog");
    QVERIFY(dialog && dialog->property("visible").toBool());
    QCOMPARE(dialog->property("frame").toInt(), 1);
    QCOMPARE(dialog->property("layerId").toString(), id);
    QCOMPARE(dialog->property("propertyName").toString(), QString("position"));
    QVERIFY(QMetaObject::invokeMethod(dialog, "close"));
    QTest::mouseClick(window, Qt::RightButton, Qt::NoModifier, firstKey);
    editor.seekFrame(3);
    pressAction("deletePropertyKey");
    QVERIFY(!editor.hasPropertyKey(id, "position", 1));
    QVERIFY(!editor.removePropertyKey(id, "position", 1));
    QVERIFY(editor.hasPropertyKey(id, "position", 3));
    editor.undo();
    QVERIFY(editor.hasPropertyKey(id, "position", 1));
}

void UiTests::timelineMarqueeMovesAndCopiesBlink() {
    QTemporaryDir temp;
    EditorController editor(nullptr, temp.path());
    QVERIFY(editor.configureProject(640, 480, 10, 5000));
    editor.addShape("ellipse");
    const QString eye = editor.selectedId();
    for (int frame : {7, 9, 12}) {
        QVERIFY(editor.togglePropertyKey(eye, "position", frame));
        QVERIFY(editor.togglePropertyKey(eye, "scale", frame));
    }
    QVERIFY(editor.togglePropertyKey(eye, "rotation", 20));
    QVERIFY(editor.setPropertyKeyEasing(eye, "scale", 9, "ease-in"));
    editor.seekFrame(9);
    QVERIFY(editor.editAnimatedProperty(eye, "scale", 40, 4));
    QVERIFY(editor.saveAs(QUrl::fromLocalFile(temp.filePath("blink.luma"))));

    EditorEngine engine;
    engine.rootContext()->setContextProperty("editor", &editor);
    engine.load(QUrl("qrc:/qml/Main.qml"));
    auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().value(0));
    QVERIFY(window && QTest::qWaitForWindowExposed(window));
    auto item = [window](const QString &name) { return findVisualItem(window->contentItem(), name); };
    auto *expand = item("toggleAnimationTracks");
    QVERIFY(expand && QMetaObject::invokeMethod(expand, "clicked"));
    QQuickItem *position = nullptr;
    QQuickItem *scale = nullptr;
    QTRY_VERIFY((position = item("propertyKeyframe-position")) && (scale = item("propertyKeyframe-scale")));
    auto center = [](QQuickItem *marker) {
        return marker->mapToScene({marker->width() / 2, marker->height() / 2}).toPoint();
    };
    QTRY_VERIFY(center(scale).y() >= center(position).y() + 60);
    const QPoint first = center(position);
    const QPoint firstScale = center(scale);
    const double pixelsPerFrame = position->parentItem()->width() / 50;
    QVERIFY(pixelsPerFrame > 10);
    const QPoint marqueeStart = first - QPoint(qRound(pixelsPerFrame * 2), 10);
    const QPoint marqueeEnd = firstScale + QPoint(qRound(pixelsPerFrame * 6), 10);
    QTest::mousePress(window, Qt::LeftButton, Qt::NoModifier, marqueeStart);
    QTest::mouseMove(window, marqueeEnd, 30);
    QTest::mouseRelease(window, Qt::LeftButton, Qt::NoModifier, marqueeEnd);
    QVERIFY(!editor.dirty());
    QTest::keyClick(window, Qt::Key_Delete);
    QCOMPARE(editor.layers().size(), 1);
    QVERIFY(editor.hasPropertyKey(eye, "position", 7));

    const QPoint move(qRound(pixelsPerFrame * 9), 0);
    QTest::mousePress(window, Qt::LeftButton, Qt::NoModifier, first);
    QTest::mouseMove(window, first + move, 30);
    QTRY_VERIFY(std::abs(center(scale).x() - firstScale.x() - move.x()) <= 1);
    QVERIFY(!editor.dirty());
    QTest::mouseRelease(window, Qt::LeftButton, Qt::NoModifier, first + move);
    for (int frame : {16, 18, 21}) {
        QVERIFY(editor.hasPropertyKey(eye, "position", frame));
        QVERIFY(editor.hasPropertyKey(eye, "scale", frame));
    }
    QVERIFY(editor.hasPropertyKey(eye, "rotation", 20));
    QVERIFY(!editor.hasPropertyKey(eye, "scale", 9));
    QTest::keyClick(window, Qt::Key_C, Qt::ControlModifier);
    editor.seekFrame(32);
    QTest::keyClick(window, Qt::Key_V, Qt::ControlModifier);
    for (int frame : {32, 34, 37}) {
        QVERIFY(editor.hasPropertyKey(eye, "position", frame));
        QVERIFY(editor.hasPropertyKey(eye, "scale", frame));
    }
    QCOMPARE(editor.propertyAtFrame(eye, "scale", 34).value("y").toDouble(), 4.0);
    QCOMPARE(editor.propertyKeyEasing(eye, "scale", 34), QString("ease-in"));
    auto *status = item("keyframeBatchStatus");
    QVERIFY(status);
    QVERIFY(status->property("text").toString().isEmpty());
    QTest::keyClick(window, Qt::Key_V, Qt::ControlModifier);
    QVERIFY(!status->property("text").toString().isEmpty());
    editor.undo();
    QVERIFY(!editor.hasPropertyKey(eye, "position", 32));
    QVERIFY(!editor.hasPropertyKey(eye, "scale", 37));
    QVERIFY(editor.hasPropertyKey(eye, "position", 16));
    editor.undo();
    QVERIFY(editor.hasPropertyKey(eye, "position", 7));
    QVERIFY(editor.hasPropertyKey(eye, "scale", 9));
}

void UiTests::timelineCtrlSelectsAcrossScrollAndScopesClipboard() {
    QTemporaryDir temp;
    EditorController editor(nullptr, temp.path());
    QVERIFY(editor.configureProject(640, 480, 10, 5000));
    QVERIFY(editor.createTextAt(20, 20));
    const auto caption = editor.selectedId();
    QVERIFY(editor.togglePropertyKey(caption, "opacity", 8));
    editor.addShape("ellipse");
    const auto eye = editor.selectedId();
    QVERIFY(editor.togglePropertyKey(eye, "scale", 6));
    editor.selectLayer(caption);

    EditorEngine engine;
    engine.rootContext()->setContextProperty("editor", &editor);
    engine.load(QUrl("qrc:/qml/Main.qml"));
    auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().value(0));
    QVERIFY(window && QTest::qWaitForWindowExposed(window));
    auto item = [window](const QString &name) { return findVisualItem(window->contentItem(), name); };
    auto row = [&](const QString &id) { return item("timelineRow_" + id); };
    auto center = [](QQuickItem *item) {
        return item->mapToScene({item->width() / 2, item->height() / 2}).toPoint();
    };
    auto *list = item("timelineLayerList");
    QVERIFY(list);
    auto *eyeTracks = findVisualItem(row(eye), "toggleAnimationTracks");
    QVERIFY(eyeTracks && QMetaObject::invokeMethod(eyeTracks, "clicked"));
    QQuickItem *scale = nullptr;
    QTRY_VERIFY((scale = findVisualItem(row(eye), "propertyKeyframe-scale")));
    QTRY_VERIFY(list->mapFromScene(center(scale)).y() > 120);
    QTest::mouseClick(window, Qt::LeftButton, Qt::ControlModifier, center(scale));
    QTest::keyClick(window, Qt::Key_C, Qt::ControlModifier);
    QCOMPARE(editor.copiedKeyframeCount(), 1);

    auto scrollDown = [&] {
        const QPoint at = center(list);
        QWheelEvent scroll(at, window->mapToGlobal(at), {}, {0, -1200}, Qt::NoButton,
                           Qt::NoModifier, Qt::NoScrollPhase, false);
        QCoreApplication::sendEvent(window, &scroll);
    };
    scrollDown();
    auto *captionTracks = findVisualItem(row(caption), "toggleAnimationTracks");
    QVERIFY(captionTracks && QMetaObject::invokeMethod(captionTracks, "clicked"));
    QTRY_VERIFY(list->property("contentHeight").toDouble() >= 420);
    scrollDown();
    QQuickItem *opacity = nullptr;
    QTRY_VERIFY((opacity = findVisualItem(row(caption), "propertyKeyframe-opacity")));
    QTRY_VERIFY(list->contains(list->mapFromScene(center(opacity))));
    QTest::mouseClick(window, Qt::LeftButton, Qt::ControlModifier, center(opacity));
    QTest::keyClick(window, Qt::Key_C, Qt::ControlModifier);
    QCOMPARE(editor.copiedKeyframeCount(), 2);
    QTest::mouseClick(window, Qt::LeftButton, Qt::ControlModifier, center(opacity));
    QTest::keyClick(window, Qt::Key_C, Qt::ControlModifier);
    QCOMPARE(editor.copiedKeyframeCount(), 1);
    QTest::mouseClick(window, Qt::LeftButton, Qt::ControlModifier, center(opacity));
    QTest::keyClick(window, Qt::Key_C, Qt::ControlModifier);
    QCOMPARE(editor.copiedKeyframeCount(), 2);

    editor.seekFrame(24);
    auto *settings = window->findChild<QObject *>("openProjectSettings");
    QVERIFY(settings && QMetaObject::invokeMethod(settings, "triggered"));
    QTRY_VERIFY(item("applyProjectSettings") && item("applyProjectSettings")->isVisible());
    QTest::keyClick(window, Qt::Key_V, Qt::ControlModifier);
    QVERIFY(!editor.hasPropertyKey(eye, "scale", 24));
    QTest::keyClick(window, Qt::Key_Escape);
    QTRY_VERIFY(!item("applyProjectSettings") || !item("applyProjectSettings")->isVisible());

    auto *text = item("layerText");
    QVERIFY(text && text->isVisible());
    text->forceActiveFocus();
    QVERIFY(text->hasActiveFocus());
    QTest::keyClick(window, Qt::Key_V, Qt::ControlModifier);
    QVERIFY(!editor.hasPropertyKey(eye, "scale", 24));
    auto *ruler = item("timelineRuler");
    QVERIFY(ruler);
    QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier, center(ruler));
    editor.seekFrame(24);
    QTest::keyClick(window, Qt::Key_V, Qt::ControlModifier);
    QVERIFY(editor.hasPropertyKey(eye, "scale", 24));
    QVERIFY(editor.hasPropertyKey(caption, "opacity", 26));

    QVERIFY(editor.setLayerTiming(eye, 0, 2000));
    QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier, center(ruler));
    QTest::keyClick(window, Qt::Key_C, Qt::ControlModifier);
    QCOMPARE(editor.copiedKeyframeCount(), 1);
    editor.newProject();
    QCOMPARE(editor.copiedKeyframeCount(), 0);
}

void UiTests::inspectorKeyframesShareTracksWithTimeline() {
    QTemporaryDir temp;
    EditorController editor(nullptr, temp.path());
    editor.addShape("rectangle");
    const auto id = editor.selectedId();
    EditorEngine engine;
    engine.rootContext()->setContextProperty("editor", &editor);
    engine.load(QUrl("qrc:/qml/Main.qml"));
    auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().value(0));
    QVERIFY(window && QTest::qWaitForWindowExposed(window));
    auto item = [&](const QString &name) { return findVisualItem(window->contentItem(), name); };
    auto click = [&](QQuickItem *button) {
        QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier,
                          button->mapToScene({button->width()/2, button->height()/2}).toPoint());
    };
    auto *x = item("inspectorKey-geometryX"), *y = item("inspectorKey-geometryY");
    QVERIFY(x && y && x->isVisible() && y->isVisible());
    QVERIFY(x->width() >= 40 && x->height() >= 40);
    QVERIFY(!item("trackKeyButton-position"));
    click(x);
    QVERIFY(editor.hasPropertyKey(id, "position", 0));
    QVERIFY(x->property("keyHere").toBool() && y->property("keyHere").toBool());
    auto *expand = item("toggleAnimationTracks");
    QVERIFY(expand);
    click(expand);
    QQuickItem *track = nullptr;
    QTRY_VERIFY((track = item("trackKeyButton-position")) && track->property("keyHere").toBool());
    QVERIFY(QMetaObject::invokeMethod(track, "clicked"));
    QVERIFY(!x->property("keyHere").toBool() && !y->property("keyHere").toBool());
    editor.undo();
    QVERIFY(y->property("keyHere").toBool());
    click(y);
    QVERIFY(!editor.hasPropertyKey(id, "position", 0));
    for (const auto &[field, property] : std::initializer_list<std::pair<QString,QString>>{
            {"geometryWidth","scale"}, {"geometryDepth","depth"}, {"rotation","rotation"}, {"opacity","opacity"}}) {
        auto *button = item("inspectorKey-" + field);
        QVERIFY(button && button->isVisible() && button->isEnabled());
        QVERIFY(QMetaObject::invokeMethod(button, "clicked"));
        QVERIFY(editor.hasPropertyKey(id, property, 0));
    }
    QVERIFY(item("inspectorKey-geometryHeight")->property("keyHere").toBool());
    editor.seekFrame(1);
    QVERIFY(!item("inspectorKey-geometryWidth")->property("keyHere").toBool());
    editor.toggleLock(id);
    QVERIFY(!x->isEnabled());
    editor.toggleLock(id);
    QVERIFY(editor.setLayerTiming(id, 1000, 2000));
    QVERIFY(!x->isEnabled());
    editor.seekFrame(30);
    QVERIFY(x->isEnabled());
    editor.seekFrame(60);
    QVERIFY(!x->isEnabled());
    editor.addCamera();
    auto *lens = item("inspectorKey-cameraFov");
    QVERIFY(lens && lens->isVisible() && lens->isEnabled());
    QVERIFY(!item("inspectorKey-opacity")->isVisible());
    QVERIFY(QMetaObject::invokeMethod(lens, "clicked"));
    QVERIFY(editor.hasPropertyKey(editor.selectedId(), "fov", 60));
    QVERIFY(editor.createGroupForSelected());
    QVERIFY(!x->isVisible() && !lens->isVisible());
}

void UiTests::inspectorKeyframeClickCommitsPendingNumber() {
    QTemporaryDir temp;
    EditorController editor(nullptr, temp.path());
    editor.addShape("rectangle");
    const auto id = editor.selectedId();
    QVERIFY(editor.togglePropertyKey(id, "rotation", 0));
    editor.seekFrame(15);
    EditorEngine engine;
    engine.rootContext()->setContextProperty("editor", &editor);
    engine.load(QUrl("qrc:/qml/Main.qml"));
    auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().value(0));
    QVERIFY(window && QTest::qWaitForWindowExposed(window));
    auto *button = findVisualItem(window->contentItem(), "inspectorKey-rotation");
    auto *scrub = findVisualItem(window->contentItem(), "rotationScrub");
    QVERIFY(button && scrub);
    auto click = [&](QQuickItem *control) {
        QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier,
                          control->mapToScene({control->width()/2, control->height()/2}).toPoint());
    };
    click(scrub);
    QVERIFY(findVisualItem(window->contentItem(), "rotation")->hasActiveFocus());
    QTest::keyClick(window, Qt::Key_4);
    QTest::keyClick(window, Qt::Key_5);
    click(button);
    QVERIFY(editor.hasPropertyKey(id, "rotation", 15));
    QCOMPARE(editor.propertyAtFrame(id, "rotation", 15).value("x").toDouble(), 45.);
    click(button);
    QVERIFY(!editor.hasPropertyKey(id, "rotation", 15));
    QVERIFY(editor.hasPropertyKey(id, "rotation", 0));
}

void UiTests::exportsFineVideoDetailAcrossWindows() {
    const auto ffmpeg = QStandardPaths::findExecutable("ffmpeg");
    if (ffmpeg.isEmpty()) QSKIP("FFmpeg required");
    QTemporaryDir directory;
    const auto clip = directory.filePath("bars.mp4");
    QProcess process;
    process.start(ffmpeg, {"-v", "error", "-f", "lavfi", "-i",
        "nullsrc=s=1280x960:r=2:d=1,geq=lum='16+219*between(Y,400,600)*mod(X,2)':cb=128:cr=128",
        "-c:v", "libx264", "-crf", "0", clip});
    QVERIFY(process.waitForFinished(10000));
    QCOMPARE(process.exitCode(), 0);
    EditorController editor(nullptr, directory.path());
    QVERIFY(editor.configureProject(640, 480, 2, 1000));
    QVERIFY(editor.addMedia(QUrl::fromLocalFile(clip)));
    QTRY_COMPARE(editor.assets().size(), 1);
    QVERIFY(editor.addAssetToTimeline(editor.assets().first().toMap().value("id").toString(), 0));
    // The parent doubles its child's animated size. At frame 1, the output crops
    // a 640x480 center region from the 1280x960 image at one source pixel per pixel.
    const QString video = editor.selectedId();
    QVERIFY(editor.setLayerGeometry(video, 320, 240, 320, 240));
    QVERIFY(editor.togglePropertyKey(video, "scale", 0));
    editor.seekFrame(1);
    QVERIFY(editor.editAnimatedProperty(video, "scale", 640, 480));
    editor.seekFrame(0);
    editor.addNullObject();
    const auto control = editor.selectedId();
    QVERIFY(editor.setLayerParent(video, control));
    QVERIFY(editor.editAnimatedProperty(control, "uniformScale", 2));
    QVERIFY(editor.createTextAt(40, 30));
    QVERIFY(editor.setLayerText(editor.selectedId(), "Fine lines 123", 20));
    editor.setLayerColor(editor.selectedId(), Qt::white);
    for (const QRectF &edge : {QRectF(0, 0, 2, 480), QRectF(638, 0, 2, 480),
                               QRectF(0, 0, 640, 2), QRectF(0, 478, 640, 2)}) {
        QVERIFY(editor.createShapeAt("rectangle", edge.left(), edge.top(), edge.right(), edge.bottom()));
        editor.setLayerColor(editor.selectedId(), Qt::white);
    }
    VideoExporter exporter(editor);
    EditorEngine engine;
    engine.rootContext()->setContextProperty("editor", &editor);
    engine.rootContext()->setContextProperty("videoExport", &exporter);
    engine.load(QUrl("qrc:/qml/Main.qml"));
    QVERIFY(!engine.rootObjects().isEmpty());
    auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
    QVERIFY(window);
    auto *canvas = findVisualItem(window->contentItem(), "compositeCanvas");
    QVERIFY(canvas);
    double previous = 0;
    QByteArray previousText;
    struct ExportCase { int windowWidth, outputHeight; };
    for (const auto [width, height] : {ExportCase{1000, 480}, ExportCase{1800, 480}, ExportCase{1800, 382}}) {
        window->resize(width, width * 3 / 4);
        QTest::qWait(100);
        const auto output = directory.filePath(QStringLiteral("%1-%2.mp4").arg(width).arg(height));
        if (width == 1800 && height == 480) zoomAndPanCanvas(window, canvas);
        const QPointF viewOrigin = canvas->mapToScene({0, 0});
        QSignalSpy finished(&exporter, &VideoExporter::completed);
        QVERIFY(exporter.start(canvas, QUrl::fromLocalFile(output), 640, height, 2, 1, "cpu"));
        QTRY_COMPARE_WITH_TIMEOUT(finished.size(), 1, 15000);
        QVERIFY2(finished.first().first().toBool(), qPrintable(exporter.status()));
        QTRY_VERIFY(QLineF(canvas->mapToScene({0, 0}), viewOrigin).length() < 0.5);
        process.start(ffmpeg, {"-v", "error", "-i", output, "-frames:v", "2", "-f", "rawvideo", "-pix_fmt", "gray", "pipe:1"});
        QVERIFY(process.waitForFinished(10000));
        const auto frames = process.readAllStandardOutput();
        QCOMPARE(frames.size(), 2 * 640 * height);
        const auto frame = frames.sliced(640 * height);
        auto pixel = [&](int x, int y) { return uchar(frame[y * 640 + x]); };
        for (int x : {0, 1, 638, 639}) QVERIFY(pixel(x, 20) > 200);
        for (int x : {2, 637}) QVERIFY(pixel(x, 20) < 40);
        for (int y : {0, height - 1}) QVERIFY(pixel(20, y) > 200);
        for (int y : {3, height - 4}) QVERIFY(pixel(20, y) < 40);
        if (height == 480) {
            QByteArray textPixels;
            for (int y = 20; y < 150; ++y) textPixels.append(frame.constData() + y * 640 + 30, 300);
            QVERIFY(std::count_if(textPixels.cbegin(), textPixels.cend(), [](char p) { return uchar(p) > 180; }) > 30);
            if (!previousText.isEmpty()) {
                // H.264 can round a few glyph-edge pixels differently on repeat encodes.
                int totalDifference = 0, maximumDifference = 0;
                for (qsizetype i = 0; i < textPixels.size(); ++i) {
                    const int difference = std::abs(uchar(textPixels[i]) - uchar(previousText[i]));
                    totalDifference += difference;
                    maximumDifference = std::max(maximumDifference, difference);
                }
                QVERIFY2(maximumDifference <= 10, qPrintable(QString::number(maximumDifference)));
                const double meanDifference = double(totalDifference) / textPixels.size();
                QVERIFY2(meanDifference <= 0.05, qPrintable(QString::number(meanDifference)));
            }
            previousText = textPixels;
        }
        auto centerContrast = [height](QByteArrayView image) {
            double sum = 0;
            for (int x = 200; x < 440; ++x)
                sum += std::abs(uchar(image[height / 2 * 640 + x]) - uchar(image[height / 2 * 640 + x + 1]));
            return sum / 240;
        };
        QVERIFY(centerContrast(frames) < 25);
        const double contrast = centerContrast(frame);
        qInfo() << "Window width" << window->width() << "output height" << height << "DPR" << window->effectiveDevicePixelRatio()
                << "center stripe contrast" << contrast;
        QVERIFY2(contrast > 220, qPrintable(QString::number(contrast)));
        if (previous) QVERIFY(std::abs(previous - contrast) < 5);
        previous = contrast;
    }
}

void UiTests::exportsSplitAndOverlappingAudioAtStableGain_data() {
    QTest::addColumn<QString>("extension");
    QTest::newRow("wav") << QStringLiteral(".wav");
    QTest::newRow("mp3") << QStringLiteral(".mp3");
}

void UiTests::exportsSplitAndOverlappingAudioAtStableGain() {
    QFETCH(QString, extension);
    const auto ffmpeg = QStandardPaths::findExecutable("ffmpeg");
    if (ffmpeg.isEmpty()) QSKIP("FFmpeg required");
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const auto clip = directory.filePath("tone" + extension);
    QProcess process;
    process.start(ffmpeg, {"-v", "error", "-f", "lavfi", "-i",
        "sine=frequency=440:sample_rate=44100:duration=2", clip});
    QVERIFY(process.waitForFinished(10000));
    QVERIFY2(process.exitCode() == 0, process.readAllStandardError());

    EditorController editor(nullptr, directory.path());
    QVERIFY(editor.configureProject(64, 48, 30, 3000));
    QVERIFY(editor.addMedia(QUrl::fromLocalFile(clip)));
    QTRY_COMPARE(editor.assets().size(), 1);
    const QString asset = editor.assets().first().toMap().value("id").toString();
    QVERIFY(editor.addAssetToTimeline(asset, 0));
    VideoExporter exporter(editor);
    EditorEngine engine;
    engine.rootContext()->setContextProperty("editor", &editor);
    engine.rootContext()->setContextProperty("videoExport", &exporter);
    engine.load(QUrl("qrc:/qml/Main.qml"));
    QVERIFY(!engine.rootObjects().isEmpty());
    auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
    QVERIFY(window);
    auto *canvas = findVisualItem(window->contentItem(), "compositeCanvas");
    QVERIFY(canvas);

    QByteArray pcm;
    const auto exportAudio = [&](const QString &name) {
        pcm.clear();
        const auto output = directory.filePath(name + ".mp4");
        QSignalSpy finished(&exporter, &VideoExporter::completed);
        QVERIFY(exporter.start(canvas, QUrl::fromLocalFile(output), 64, 48, 2, 1, "cpu"));
        QTRY_COMPARE_WITH_TIMEOUT(finished.size(), 1, 10000);
        QVERIFY2(finished.first().first().toBool(), qPrintable(exporter.status()));
        process.start(ffmpeg, {"-v", "error", "-i", output, "-map", "0:a:0", "-ac", "1", "-ar", "48000",
            "-c:a", "pcm_s16le", "-f", "s16le", "pipe:1"});
        QVERIFY(process.waitForFinished(10000));
        QVERIFY2(process.exitCode() == 0, process.readAllStandardError());
        pcm = process.readAllStandardOutput();
        QVERIFY(pcm.size() >= 48 * 2 * 2950);
    };
    const auto level = [&](int startMs, int endMs) {
        double squareSum = 0;
        for (int i = startMs * 48; i < endMs * 48; ++i) {
            const double sample = qFromLittleEndian<qint16>(pcm.constData() + 2 * i) / 32768.;
            squareSum += sample * sample;
        }
        return std::sqrt(squareSum / ((endMs - startMs) * 48));
    };
    const auto verifyGain = [&](int begin, int end, double expected, double tolerance) {
        const double actual = level(begin, end);
        QVERIFY2(std::abs(actual - expected) < tolerance,
                 qPrintable(QStringLiteral("RMS in %1–%2 ms: %3, expected %4").arg(begin).arg(end).arg(actual).arg(expected)));
    };

    exportAudio("original");
    QVERIFY(pcm.size() >= 48 * 2 * 2950);
    const double baseline = level(200, 400);
    QVERIFY(baseline > 0.04 && baseline < 0.15);
    // Split at 1500 ms, checking both pieces and the samples around the cut.
    editor.seekFrame(45);
    QVERIFY(editor.splitSelectedLayer());
    exportAudio("split-pieces");
    QVERIFY(pcm.size() >= 48 * 2 * 2950);
    verifyGain(200, 400, baseline, baseline * 0.07);
    verifyGain(1460, 1540, baseline, baseline * 0.07);
    verifyGain(1650, 1850, baseline, baseline * 0.07);
    if (QTest::currentTestFailed()) return;

    // Hide the second audio layer, then restore it as a genuine delayed overlap.
    QVERIFY(editor.addAssetToTimeline(asset, 15));
    const QString delayed = editor.selectedId();
    editor.toggleVisibility(delayed);
    exportAudio("muted");
    QVERIFY(pcm.size() >= 48 * 2 * 2950);
    verifyGain(650, 850, baseline, baseline * 0.07);
    verifyGain(2120, 2380, 0, 0.001);
    if (QTest::currentTestFailed()) return;

    editor.toggleVisibility(delayed);
    exportAudio("overlap");
    QVERIFY(pcm.size() >= 48 * 2 * 2950);
    verifyGain(200, 400, baseline, baseline * 0.07);
    verifyGain(650, 850, baseline * 2, baseline * 0.10);
    verifyGain(2120, 2380, baseline, baseline * 0.07);
    verifyGain(2650, 2850, 0, 0.001);
    if (extension != ".wav" || QTest::currentTestFailed()) return;

    for (const auto &item : editor.layers()) {
        const auto id = item.toMap().value("id").toString();
        if (id != delayed) QVERIFY(editor.setAudioMuted(id, true));
    }
    editor.seekFrame(15);
    QVERIFY(editor.editAnimatedProperty(delayed, "volume", 0));
    QVERIFY(editor.togglePropertyKey(delayed, "volume", 15));
    editor.seekFrame(69);
    QVERIFY(editor.editAnimatedProperty(delayed, "volume", 100));
    QVERIFY(editor.setPropertyKeyEasing(delayed, "volume", 69, "ease-in"));
    QVERIFY(editor.setLayerTiming(delayed, 800, 2500));
    editor.seekFrame(45);
    QVERIFY(editor.splitSelectedLayer());
    exportAudio("trimmed-split-volume");
    QVERIFY(pcm.size() >= 48 * 2 * 2950);
    verifyGain(200, 350, 0, 0.001);
    verifyGain(960, 1040, baseline * std::pow(500. / 1800., 2), baseline * 0.025);
    verifyGain(1470, 1530, baseline * std::pow(1000. / 1800., 2), baseline * 0.03);
    verifyGain(1960, 2040, baseline * std::pow(1500. / 1800., 2), baseline * 0.045);
    verifyGain(2320, 2420, baseline, baseline * 0.07);
}

void UiTests::exportsTrimmedVideoWithDelayedSourceAudio() {
    const auto ffmpeg = QStandardPaths::findExecutable("ffmpeg");
    if (ffmpeg.isEmpty()) QSKIP("FFmpeg required");
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const auto clip = directory.filePath("late-audio.mov");
    QProcess process;
    process.start(ffmpeg, {"-v", "error", "-f", "lavfi", "-i", "color=s=64x48:r=4:d=2",
        "-itsoffset", "0.5", "-f", "lavfi", "-i", "sine=frequency=440:sample_rate=48000:duration=1",
        "-c:v", "libx264", "-c:a", "aac", clip});
    QVERIFY(process.waitForFinished(10000));
    QVERIFY2(process.exitCode() == 0, process.readAllStandardError());

    EditorController editor(nullptr, directory.path());
    QVERIFY(editor.configureProject(64, 48, 4, 2000));
    QVERIFY(editor.addMedia(QUrl::fromLocalFile(clip)));
    QTRY_COMPARE(editor.assets().size(), 1);
    const auto asset = editor.assets().first().toMap().value("id").toString();
    QVERIFY(editor.addAssetToTimeline(asset, 0));
    QVERIFY(editor.setLayerTiming(editor.selectedId(), 1750, 2000)); // Video-only tail.
    QVERIFY(editor.addAssetToTimeline(asset, 2));
    QVERIFY(editor.setLayerTiming(editor.selectedId(), 750, 1250)); // Source 250–750 ms.
    VideoExporter exporter(editor);
    EditorEngine engine;
    engine.rootContext()->setContextProperty("editor", &editor);
    engine.rootContext()->setContextProperty("videoExport", &exporter);
    engine.load(QUrl("qrc:/qml/Main.qml"));
    QVERIFY(!engine.rootObjects().isEmpty());
    auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
    QVERIFY(window);
    auto *canvas = findVisualItem(window->contentItem(), "compositeCanvas");
    QVERIFY(canvas);

    const auto output = directory.filePath("export.mp4");
    QSignalSpy finished(&exporter, &VideoExporter::completed);
    QVERIFY(exporter.start(canvas, QUrl::fromLocalFile(output), 64, 48, 4, 1, "cpu"));
    QTRY_COMPARE_WITH_TIMEOUT(finished.size(), 1, 10000);
    QVERIFY2(finished.first().first().toBool(), qPrintable(exporter.status()));
    process.start(ffmpeg, {"-v", "error", "-i", output, "-map", "0:a:0", "-ac", "1", "-ar", "48000",
        "-c:a", "pcm_s16le", "-f", "s16le", "pipe:1"});
    QVERIFY(process.waitForFinished(10000));
    QVERIFY2(process.exitCode() == 0, process.readAllStandardError());
    const auto pcm = process.readAllStandardOutput();
    QVERIFY(pcm.size() >= 48 * 2 * 1950);
    const auto level = [&pcm](int startMs, int endMs) {
        double squares = 0;
        for (int i = startMs * 48; i < endMs * 48; ++i) {
            const double sample = qFromLittleEndian<qint16>(pcm.constData() + 2 * i) / 32768.;
            squares += sample * sample;
        }
        return std::sqrt(squares / ((endMs - startMs) * 48));
    };
    QVERIFY2(level(820, 940) < 0.001, "Audio started before the source's 500 ms onset");
    QVERIFY(level(1050, 1170) > 0.04);
    QVERIFY(level(1790, 1950) < 0.001);
}

void UiTests::exportsVideoByPresentationTime_data() {
    QTest::addColumn<QString>("sourceFilter");
    QTest::addColumn<int>("outputFps");
    QTest::addColumn<int>("originMs");
    QTest::addColumn<int>("trimStart");
    QTest::addColumn<int>("trimEnd");
    QTest::addColumn<int>("sourceGop");
    QTest::addColumn<QList<int>>("expectedLuma");
    // The coded frame number is its gray level. These are the source frames
    // already on screen at the sampled times, including exact PTS boundaries.
    QTest::newRow("24-to-30")
        << QStringLiteral("nullsrc=s=64x48:r=24:d=0.25,geq=lum='24+28*N':cb=128:cr=128")
        << 30 << 0 << 0 << 0 << 3 << QList<int>{24, 24, 52, 80, 108, 136, 136, 164, -1};
    QTest::newRow("30-to-24")
        << QStringLiteral("nullsrc=s=64x48:r=30:d=0.2,geq=lum='24+28*N':cb=128:cr=128")
        << 24 << 0 << 0 << 0 << 3 << QList<int>{24, 52, 80, 108, 164, -1};
    // Source PTS are 0, 40, 100, 140, 200 and 240 ms. The shifted layer
    // is sampled between source frames at both non-frame-aligned trim edges.
    QTest::newRow("variable-rate-trimmed-and-shifted")
        << QStringLiteral("nullsrc=s=64x48:r=50:d=0.26,geq=lum='24+14*N':cb=128:cr=128,"
                          "select='eq(n,0)+eq(n,2)+eq(n,5)+eq(n,7)+eq(n,10)+eq(n,12)'")
        << 30 << 17 << 55 << 222 << 3 << QList<int>{-1, -1, 52, 52, 94, 122, 122, -1};
    // Seeking by decode time here can land on keyframe 69, even when the
    // requested presentation time is frame 68 in the preceding GOP.
    QTest::newRow("open-gop")
        << QStringLiteral("nullsrc=s=64x48:r=24:d=4,geq=lum='24+14*mod(N,12)':cb=128:cr=128")
        << 24 << 0 << 2800 << 2940 << 23 << QList<int>{-1, -1, 136, 150, 164, -1};
}

void UiTests::exportsVideoByPresentationTime() {
    QFETCH(QString, sourceFilter);
    QFETCH(int, outputFps);
    QFETCH(int, originMs);
    QFETCH(int, trimStart);
    QFETCH(int, trimEnd);
    QFETCH(int, sourceGop);
    QFETCH(QList<int>, expectedLuma);
    const auto ffmpeg = QStandardPaths::findExecutable("ffmpeg");
    if (ffmpeg.isEmpty()) QSKIP("FFmpeg required");
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const auto clip = directory.filePath("numbered.mp4");
    QProcess process;
    QStringList fixtureArgs{"-v", "error", "-f", "lavfi", "-i", sourceFilter, "-fps_mode", "passthrough",
        "-c:v", "libx264", "-g", QString::number(sourceGop)};
    if (sourceGop > 3)
        fixtureArgs << "-bf" << "3" << "-x264-params" << "open-gop=1:b-adapt=0:scenecut=0";
    else
        fixtureArgs << "-bf" << "2";
    process.start(ffmpeg, fixtureArgs << clip);
    QVERIFY(process.waitForFinished(10000));
    QVERIFY2(process.exitCode() == 0, process.readAllStandardError());

    EditorController editor(nullptr, directory.path());
    const int duration = qMax(1000, trimEnd + 100);
    QVERIFY(editor.configureProject(64, 48, 30, duration));
    QVERIFY(editor.addMedia(QUrl::fromLocalFile(clip)));
    QTRY_COMPARE(editor.assets().size(), 1);
    QVERIFY(editor.addAssetToTimeline(editor.assets().first().toMap().value("id").toString(), 0));
    if (originMs) QVERIFY(editor.moveLayerInTime(editor.selectedId(), originMs));
    if (trimStart) QVERIFY(editor.setLayerTiming(editor.selectedId(), trimStart, trimEnd));
    VideoExporter exporter(editor);
    EditorEngine engine;
    engine.rootContext()->setContextProperty("editor", &editor);
    engine.rootContext()->setContextProperty("videoExport", &exporter);
    engine.load(QUrl("qrc:/qml/Main.qml"));
    QVERIFY(!engine.rootObjects().isEmpty());
    auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
    QVERIFY(window);
    auto *canvas = findVisualItem(window->contentItem(), "compositeCanvas");
    QVERIFY(canvas);
    const auto output = directory.filePath("export.mp4");
    QSignalSpy finished(&exporter, &VideoExporter::completed);
    QVERIFY(exporter.start(canvas, QUrl::fromLocalFile(output), 64, 48, outputFps, 2, "cpu"));
    QTRY_COMPARE_WITH_TIMEOUT(finished.size(), 1, 15000);
    QVERIFY2(finished.first().first().toBool(), qPrintable(exporter.status()));

    process.start(ffmpeg, {"-v", "error", "-i", output, "-c:v", "rawvideo", "-pix_fmt", "gray",
        "-f", "rawvideo", "pipe:1"});
    QVERIFY(process.waitForFinished(10000));
    QVERIFY2(process.exitCode() == 0, process.readAllStandardError());
    const auto frames = process.readAllStandardOutput();
    const int totalFrames = (duration * outputFps + 999) / 1000;
    QCOMPARE(frames.size(), totalFrames * 64 * 48);
    const int firstFrame = qMax(0, trimStart * outputFps / 1000 - 1);
    for (int i = 0; i < expectedLuma.size(); ++i) {
        const int expectedGray = expectedLuma[i] < 0 ? 241 : qRound((expectedLuma[i] - 16) * 255. / 219);
        const int frame = firstFrame + i;
        const int actualGray = uchar(frames[frame * 64 * 48 + 24 * 64 + 32]);
        QVERIFY2(std::abs(actualGray - expectedGray) <= 5,
                 qPrintable(QStringLiteral("Output frame %1 has gray %2, expected %3").arg(frame).arg(actualGray).arg(expectedGray)));
    }
}

void UiTests::exportProtectsHiddenTimelineSourceWithoutLibraryEntry() {
    if (QStandardPaths::findExecutable("ffmpeg").isEmpty()) QSKIP("FFmpeg is required for this export test");
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const auto source = QFINDTESTDATA("../test-media/01-motion-sync-30fps.mp4");
    QVERIFY(!source.isEmpty());
    const auto movie = directory.filePath("source.mp4");
    QVERIFY(QFile::copy(source, movie));
    QFile input(movie);
    QVERIFY(input.open(QIODevice::ReadOnly));
    const auto original = input.readAll();
    input.close();
    Project project;
    Layer clip;
    clip.id = "video"; clip.type = "video"; clip.visible = false;
    clip.sourcePath = movie; clip.mediaDurationMs = clip.endMs;
    project.layers.append(clip);
    const auto path = directory.filePath("no-library-entry.luma");
    QVERIFY(ProjectStore::save(path, project));
    EditorController editor(nullptr, directory.path());
    QVERIFY(editor.openProject(QUrl::fromLocalFile(path)));
    QVERIFY(editor.assets().isEmpty());
    QQuickItem canvas;
    VideoExporter exporter(editor);
    const auto started = exporter.start(&canvas, QUrl::fromLocalFile(movie), 64, 48, 4, 1, "cpu");
    if (started) exporter.cancel();
    QVERIFY(!started);
    QVERIFY(exporter.status().contains(QStringLiteral("素材")));
    QVERIFY(input.open(QIODevice::ReadOnly));
    QCOMPARE(input.readAll(), original);
}

void UiTests::transparentPngAndSequenceAreFrameAccurate() {
    QTemporaryDir folder;
    EditorController editor(nullptr, folder.path());
    QVERIFY(editor.configureProject(96, 64, 4, 1000));
    editor.addShape("rectangle");
    const auto clip = editor.selectedId();
    QVERIFY(editor.setLayerGeometry(clip, 20, 32, 14, 14));
    editor.setLayerColor(clip, QColor(40, 120, 210, 128));
    QVERIFY(editor.togglePropertyKey(clip, "position", 0));
    editor.seekFrame(3);
    QVERIFY(editor.editAnimatedProperty(clip, "position", 74, 32));
    editor.addShape("rectangle");
    QVERIFY(editor.setLayerGeometry(editor.selectedId(), 45, 18, 10, 10));
    VideoExporter exporter(editor);
    EditorEngine engine;
    engine.rootContext()->setContextProperty("editor", &editor);
    engine.rootContext()->setContextProperty("videoExport", &exporter);
    engine.load(QUrl("qrc:/qml/Main.qml"));
    auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().value(0));
    QVERIFY(window && QTest::qWaitForWindowExposed(window));
    auto *canvas = findVisualItem(window->contentItem(), "compositeCanvas");
    QVERIFY(canvas);
    auto *fileButton = findVisualItem(window->contentItem(), "fileMenuButton");
    QVERIFY(fileButton);
    const auto click = [window](QQuickItem *item) {
        QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier,
                          item->mapToScene({item->width() / 2, item->height() / 2}).toPoint());
    };
    click(fileButton);
    QQuickItem *exportMenuItem = nullptr;
    QTRY_VERIFY((exportMenuItem = findVisualItem(window->contentItem(), "exportProjectMenuItem"))
                && exportMenuItem->isVisible() && exportMenuItem->isEnabled());
    click(exportMenuItem);
    QQuickItem *format = nullptr;
    QTRY_VERIFY((format = findVisualItem(window->contentItem(), "exportFormat")) && format->isVisible());
    QCOMPARE(format->property("count").toInt(), 3);
    QTest::keyClick(window, Qt::Key_Escape);
    QSignalSpy completed(&exporter, &VideoExporter::completed);
    const QUrl single = QUrl::fromLocalFile(folder.filePath("still.png"));
    QVERIFY(exporter.startPng(canvas, single, 96, 64));
    QTRY_COMPARE_WITH_TIMEOUT(completed.size(), 1, 10000);
    QVERIFY2(completed.last().first().toBool(), qPrintable(exporter.status()));
    QCOMPARE(editor.currentFrame(), 3);
    const QImage still(single.toLocalFile());
    QCOMPARE(still.size(), QSize(96, 64));
    QCOMPARE(still.pixelColor(20, 32).alpha(), 0);
    QCOMPARE(still.pixelColor(74, 32).alpha(), 128);
    QCOMPARE(still.pixelColor(45, 18).alpha(), 255);
    QVERIFY(std::abs(still.pixelColor(74, 32).blue() - 210) <= 2);

    const auto parent = QUrl::fromLocalFile(folder.path());
    QVERIFY(exporter.startPngSequence(canvas, parent, 96, 64, 4));
    QTRY_COMPARE_WITH_TIMEOUT(completed.size(), 2, 10000);
    QVERIFY2(completed.last().first().toBool(), qPrintable(exporter.status()));
    const auto sequenceDir = folder.filePath(QStringLiteral("PNG 序列"));
    QCOMPARE(QDir(sequenceDir).entryList({"*.png"}, QDir::Files).size(), 4);
    const QImage first(QDir(sequenceDir).filePath("frame-000001.png"));
    const QImage last(QDir(sequenceDir).filePath("frame-000004.png"));
    QCOMPARE(first.size(), QSize(96, 64));
    QCOMPARE(first.pixelColor(20, 32).alpha(), 128);
    QCOMPARE(last, still);
    QCOMPARE(editor.currentFrame(), 3);

    bool cancelledWithFrames = false;
    const auto cancelConnection = connect(&exporter, &VideoExporter::stateChanged, this, [&] {
        if (exporter.busy() && exporter.progress() > 0 && !cancelledWithFrames) {
            cancelledWithFrames = true;
            exporter.cancel();
        }
    });
    QVERIFY(exporter.startPngSequence(canvas, parent, 96, 64, 30));
    QTRY_COMPARE(completed.size(), 3);
    disconnect(cancelConnection);
    QVERIFY(cancelledWithFrames);
    QVERIFY(!completed.last().first().toBool());
    QVERIFY(!QDir(folder.filePath(QStringLiteral("PNG 序列 (2)"))).exists());
    QCOMPARE(QDir(sequenceDir).entryList({"*.png"}, QDir::Files).size(), 4);
}

void UiTests::videoThumbnailsRecoverAfterLibraryRelink() {
    if (QStandardPaths::findExecutable("ffmpeg").isEmpty() || QStandardPaths::findExecutable("ffprobe").isEmpty())
        QSKIP("FFmpeg and ffprobe are required");
    QTemporaryDir folder;
    const auto original = folder.filePath("moved.mov"), replacement = folder.filePath("replacement.mov");
    QVERIFY(QFile::copy(QFINDTESTDATA("../test-media/02-portrait-silent-24fps.mov"), original));
    EditorController editor(nullptr, folder.path());
    QVERIFY(editor.addMedia(QUrl::fromLocalFile(original)));
    QTRY_COMPARE(editor.assets().size(), 1);
    const auto asset = editor.assets().first().toMap().value("id").toString();
    QVERIFY(editor.addAssetToTimeline(asset, 0));
    const auto file = QUrl::fromLocalFile(folder.filePath("thumbnail.luma"));
    QVERIFY(editor.saveAs(file));
    QVERIFY(QFile::rename(original, replacement));
    QVERIFY(editor.openProject(file));
    VideoExporter exporter(editor);
    EditorEngine engine;
    engine.rootContext()->setContextProperty("editor", &editor);
    engine.rootContext()->setContextProperty("videoExport", &exporter);
    engine.load(QUrl("qrc:/qml/Main.qml"));
    auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().value(0));
    QVERIFY(window && QTest::qWaitForWindowExposed(window));
    QQuickItem *missing = nullptr;
    QTRY_VERIFY((missing = findVisualItem(window->contentItem(), "timelineMissingMedia")) && missing->isVisible());
    QVERIFY(editor.assets().first().toMap().value("missing").toBool());
    auto *canvas = findVisualItem(window->contentItem(), "compositeCanvas");
    QVERIFY(canvas);
    const auto blocked = folder.filePath("missing-source.png");
    QVERIFY(!exporter.startPng(canvas, QUrl::fromLocalFile(blocked), 96, 64));
    QVERIFY(exporter.status().contains(QStringLiteral("缺失素材")));
    QVERIFY(!QFile::exists(blocked));
    QVERIFY(editor.relinkMedia(asset, QUrl::fromLocalFile(replacement), true));
    QTRY_VERIFY(!editor.assets().first().toMap().value("missing").toBool());
    QQuickItem *library = nullptr;
    QTRY_VERIFY((library = findVisualItem(window->contentItem(), "libraryAssetPreview_0")));
    QTRY_COMPARE_WITH_TIMEOUT(library->property("status").toInt(), 1, 9000);
    QQuickItem *timeline = nullptr;
    QTRY_VERIFY((timeline = findVisualItem(window->contentItem(), "timelineVideoThumbnail")));
    QTRY_COMPARE_WITH_TIMEOUT(timeline->property("status").toInt(), 1, 9000);
    QTRY_VERIFY(!missing->isVisible());

    editor.seekFrame(17);
    const auto stillPath = folder.filePath("video-frame.png");
    QSignalSpy completed(&exporter, &VideoExporter::completed);
    QVERIFY(exporter.startPng(canvas, QUrl::fromLocalFile(stillPath), 192, 108));
    QTRY_COMPARE_WITH_TIMEOUT(completed.size(), 1, 15000);
    QVERIFY2(completed.first().first().toBool(), qPrintable(exporter.status()));
    const QImage still(stillPath);
    QCOMPARE(still.size(), QSize(192, 108));
    QCOMPARE(still.pixelColor(10, 10).alpha(), 0);
    QCOMPARE(still.pixelColor(96, 54).alpha(), 255);
    QCOMPARE(editor.currentFrame(), 17);
}

void UiTests::contextMenusAndTrackColorsMatchObjects() {
    QTemporaryDir folder;
    Project fixture;
    fixture.width = 640; fixture.height = 360;
    Layer shape;
    shape.id = "shape"; shape.name = "Rectangle"; shape.x = 320; shape.y = 180;
    shape.width = 180; shape.height = 100;
    fixture.layers.append(shape);
    Layer camera;
    camera.id = "camera"; camera.type = "camera"; camera.name = "Camera"; camera.visible = false;
    fixture.layers.append(camera);
    Layer audio;
    audio.id = "audio"; audio.type = "audio"; audio.name = "Audio"; audio.mediaHasAudio = true;
    audio.sourcePath = QFINDTESTDATA("../test-media/04-sync-beeps.wav"); audio.mediaDurationMs = 8000;
    fixture.layers.append(audio);
    const auto file = QUrl::fromLocalFile(folder.filePath("context.luma"));
    QVERIFY(ProjectStore::save(file.toLocalFile(), fixture));
    EditorController editor(nullptr, folder.path());
    QVERIFY(editor.openProject(file));
    EditorEngine engine;
    engine.rootContext()->setContextProperty("editor", &editor);
    engine.load(QUrl("qrc:/qml/Main.qml"));
    auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().value(0));
    QVERIFY(window && QTest::qWaitForWindowExposed(window));
    const auto visual = [&](const QString &name) { return findVisualItem(window->contentItem(), name); };
    QColor tracks[3], clips[3];
    const QString ids[]{"shape", "camera", "audio"};
    for (int i = 0; i < 3; ++i) {
        QQuickItem *row = nullptr, *clipItem = nullptr;
        QTRY_VERIFY((row = visual("timelineRow_" + ids[i])));
        QTRY_VERIFY((clipItem = visual("timelineClipItem_" + ids[i])));
        auto *clip = findVisualItem(clipItem, "timelineClip");
        QVERIFY(clip);
        tracks[i] = row->property("color").value<QColor>();
        clips[i] = clip->property("color").value<QColor>();
        QVERIFY(tracks[i].isValid() && tracks[i].alpha() >= 190);
        QVERIFY(clips[i].isValid() && clips[i].alpha() == 255);
    }
    QVERIFY(tracks[0] != tracks[1] && tracks[1] != tracks[2] && tracks[0] != tracks[2]);
    QVERIFY(clips[0] != clips[1] && clips[1] != clips[2] && clips[0] != clips[2]);

    auto *canvas = visual("compositeCanvas");
    QVERIFY(canvas);
    QTest::mouseClick(window, Qt::RightButton, Qt::NoModifier,
        canvas->mapToScene(QPointF(canvas->width() / 2, canvas->height() / 2)).toPoint());
    QQuickItem *locked = nullptr;
    QTRY_VERIFY((locked = visual("layerContextLock")) && locked->isVisible());
    auto *menu = window->findChild<QObject *>("canvasLayerMenu");
    QVERIFY(menu);
    QVERIFY(menu->property("height").toReal() <= 570);
    auto *hiddenAudioAction = menu->findChild<QQuickItem *>("detachVideoAudioMenuItem");
    QVERIFY(hiddenAudioAction && !hiddenAudioAction->isVisible());
    QCOMPARE(hiddenAudioAction->height(), 0.0);
    QCOMPARE(editor.selectedId(), QStringLiteral("shape"));
    QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier,
        locked->mapToScene(QPointF(locked->width() / 2, locked->height() / 2)).toPoint());
    QTRY_VERIFY(editor.selectedLayerData().toMap().value("locked").toBool());
    editor.undo();
    QVERIFY(!editor.selectedLayerData().toMap().value("locked").toBool());
}

void UiTests::audioFadeMenuAffectsMp4Mix() {
    const auto ffmpeg = QStandardPaths::findExecutable("ffmpeg");
    if (ffmpeg.isEmpty() || QStandardPaths::findExecutable("ffprobe").isEmpty()) QSKIP("FFmpeg and ffprobe are required");
    QTemporaryDir folder;
    const auto wave = folder.filePath("sine.wav");
    QProcess ff;
    ff.start(ffmpeg, {"-v", "error", "-f", "lavfi", "-i", "sine=frequency=440:sample_rate=48000:duration=2", wave});
    QVERIFY(ff.waitForFinished(10000));
    QCOMPARE(ff.exitCode(), 0);
    EditorController editor(nullptr, folder.path());
    QVERIFY(editor.configureProject(64, 48, 30, 2000));
    QVERIFY(editor.addMedia(QUrl::fromLocalFile(wave)));
    QTRY_COMPARE(editor.assets().size(), 1);
    QVERIFY(editor.addAssetToTimeline(editor.assets().first().toMap().value("id").toString(), 0));
    const auto id = editor.selectedId();

    VideoExporter exporter(editor);
    EditorEngine engine;
    engine.rootContext()->setContextProperty("editor", &editor);
    engine.rootContext()->setContextProperty("videoExport", &exporter);
    engine.load(QUrl("qrc:/qml/Main.qml"));
    auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().value(0));
    QVERIFY(window && QTest::qWaitForWindowExposed(window));
    const auto visual = [&](const QString &name) { return findVisualItem(window->contentItem(), name); };
    auto *clip = visual("timelineClip");
    QVERIFY(clip);
    QTest::mouseClick(window, Qt::RightButton, Qt::NoModifier,
        clip->mapToScene(QPointF(clip->width() / 2, clip->height() / 2)).toPoint());
    QQuickItem *action = nullptr;
    QTRY_VERIFY((action = visual("audioFadesMenuItem")) && action->isVisible());
    QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier,
        action->mapToScene(QPointF(action->width() / 2, action->height() / 2)).toPoint());
    QQuickItem *fadeIn = nullptr, *fadeOut = nullptr;
    QTRY_VERIFY((fadeIn = visual("audioFadeInSeconds")) && fadeIn->isVisible());
    QTRY_VERIFY((fadeOut = visual("audioFadeOutSeconds")) && fadeOut->isVisible());
    QVERIFY(fadeIn->setProperty("text", "1"));
    QVERIFY(fadeOut->setProperty("text", "0.5"));
    QTest::keyClick(window, Qt::Key_Return);
    QTRY_COMPARE(editor.selectedLayerData().toMap().value("fadeInMs").toInt(), 1000);
    QCOMPARE(editor.selectedLayerData().toMap().value("fadeOutMs").toInt(), 500);
    QCOMPARE(editor.audioGainAtTime(id, 250), .25);
    QCOMPARE(editor.audioGainAtTime(id, 1875), .25);

    auto *canvas = visual("compositeCanvas");
    const auto output = folder.filePath("fades.mp4");
    QSignalSpy result(&exporter, &VideoExporter::completed);
    QVERIFY(canvas && exporter.start(canvas, QUrl::fromLocalFile(output), 64, 48, 3, 1, "cpu"));
    QTRY_COMPARE_WITH_TIMEOUT(result.size(), 1, 15000);
    QVERIFY2(result.first().first().toBool(), qPrintable(exporter.status()));
    ff.start(ffmpeg, {"-v", "error", "-i", output, "-map", "0:a:0", "-ac", "1", "-ar", "48000",
                      "-c:a", "pcm_s16le", "-f", "s16le", "pipe:1"});
    QVERIFY(ff.waitForFinished(10000));
    QCOMPARE(ff.exitCode(), 0);
    const auto pcm = ff.readAllStandardOutput();
    QVERIFY(pcm.size() >= 1920 * 48 * 2);
    const auto rms = [&](int begin, int end) {
        double sum = 0;
        for (int i = begin * 48; i < end * 48; ++i) {
            const double sample = qFromLittleEndian<qint16>(pcm.constData() + 2 * i);
            sum += sample * sample;
        }
        return std::sqrt(sum / ((end - begin) * 48));
    };
    const auto level = rms(1200, 1400);
    QVERIFY(level > 1000);
    for (double ratio : {rms(200, 300) / level, rms(1830, 1920) / level})
        QVERIFY2(ratio > .20 && ratio < .32, qPrintable(QString::number(ratio)));
}

void UiTests::detachedAudioMenuPreservesExportedSound() {
    const auto ffmpeg = QStandardPaths::findExecutable("ffmpeg");
    if (ffmpeg.isEmpty() || QStandardPaths::findExecutable("ffprobe").isEmpty()) QSKIP("FFmpeg and ffprobe are required");
    QTemporaryDir folder;
    EditorController editor(nullptr, folder.path());
    QVERIFY(editor.configureProject(64, 48, 20, 1000));
    const auto sample = QFINDTESTDATA("../test-media/01-motion-sync-30fps.mp4");
    QVERIFY(!sample.isEmpty());
    QVERIFY(editor.addMedia(QUrl::fromLocalFile(sample)));
    QTRY_COMPARE(editor.assets().size(), 1);
    QVERIFY(editor.addAssetToTimeline(editor.assets().first().toMap().value("id").toString(), 2));
    const auto video = editor.selectedId();
    QVERIFY(editor.setLayerTiming(video, 150, 750));
    editor.seekFrame(3);
    QVERIFY(editor.editAnimatedProperty(video, "volume", 50));
    QVERIFY(editor.togglePropertyKey(video, "volume", 3));
    editor.seekFrame(5);
    QVERIFY(editor.editAnimatedProperty(video, "volume", 80));

    VideoExporter exporter(editor);
    EditorEngine engine;
    engine.rootContext()->setContextProperty("editor", &editor);
    engine.rootContext()->setContextProperty("videoExport", &exporter);
    engine.load(QUrl("qrc:/qml/Main.qml"));
    auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().value(0));
    QVERIFY(window && QTest::qWaitForWindowExposed(window));
    auto *canvas = findVisualItem(window->contentItem(), "compositeCanvas");
    QVERIFY(canvas);
    const auto renderAudio = [&](const QString &name, QByteArray &pcm) {
        const auto output = folder.filePath(name + ".mp4");
        QSignalSpy done(&exporter, &VideoExporter::completed);
        QVERIFY(exporter.start(canvas, QUrl::fromLocalFile(output), 64, 48, 4, 1, "cpu"));
        QTRY_COMPARE_WITH_TIMEOUT(done.size(), 1, 15000);
        QVERIFY2(done.first().first().toBool(), qPrintable(exporter.status()));
        QProcess decode;
        decode.start(ffmpeg, {"-v", "error", "-i", output, "-map", "0:a:0", "-ac", "1", "-ar", "48000",
                              "-c:a", "pcm_s16le", "-f", "s16le", "pipe:1"});
        QVERIFY(decode.waitForFinished(10000));
        QCOMPARE(decode.exitCode(), 0);
        pcm = decode.readAllStandardOutput();
        QVERIFY(pcm.size() >= 90000);
    };
    QByteArray before, after;
    renderAudio("before", before);
    QVERIFY(!before.isEmpty());
    const auto hasAudibleCue = [](const QByteArray &pcm) {
        for (int index = 170 * 48; index < 220 * 48; ++index)
            if (qAbs(qFromLittleEndian<qint16>(pcm.constData() + 2 * index)) > 500) return true;
        return false;
    };
    QVERIFY(hasAudibleCue(before));
    auto *clip = findVisualItem(window->contentItem(), "timelineClip");
    QVERIFY(clip && clip->isVisible());
    const auto point = clip->mapToScene(QPointF(clip->width() / 2, clip->height() / 2)).toPoint();
    QTest::mouseClick(window, Qt::RightButton, Qt::NoModifier, point);
    auto *menu = window->findChild<QObject *>("timelineClipMenu");
    QVERIFY(menu);
    QTRY_VERIFY(menu->property("opened").toBool());
    // The menu can be moved up to fit the screen on its next layout pass.
    QTest::qWait(50);
    QQuickItem *detach = nullptr;
    QTRY_VERIFY((detach = findVisualItem(window->contentItem(), "detachVideoAudioMenuItem")) && detach->isVisible());
    const auto menuPoint = detach->mapToScene(QPointF(detach->width() / 2, detach->height() / 2)).toPoint();
    QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier, menuPoint);
    QTRY_COMPARE(editor.layers().size(), 2);
    QCOMPARE(editor.selectedLayerData().toMap().value("type").toString(), QStringLiteral("audio"));
    renderAudio("after", after);
    QCOMPARE(after, before);
}

void UiTests::exportsMp4WithAudioAndVideo_data() {
    QTest::addColumn<QString>("mode");
    QTest::newRow("cpu") << QStringLiteral("cpu");
    QTest::newRow("auto") << QStringLiteral("auto");
}

void UiTests::exportsMp4WithAudioAndVideo() {
    QFETCH(QString, mode);
    const QString ffmpeg = QStandardPaths::findExecutable("ffmpeg");
    const QString ffprobe = QStandardPaths::findExecutable("ffprobe");
    if (ffmpeg.isEmpty() || ffprobe.isEmpty()) QSKIP("FFmpeg and ffprobe are required for export fixtures");
    QTemporaryDir directory;
    const auto clipPath = directory.filePath("clip.mp4");
    QProcess create;
    create.start(ffmpeg, {"-v", "error", "-f", "lavfi", "-i", "color=c=red:s=64x48:r=12:d=1",
        "-f", "lavfi", "-i", "sine=frequency=440:duration=1", "-c:v", "libx264", "-c:a", "aac",
        "-shortest", clipPath});
    QVERIFY(create.waitForFinished(10000));
    QCOMPARE(create.exitCode(), 0);
    EditorController editor(nullptr, directory.path());
    QVERIFY(editor.configureProject(64, 48, 30, 1000));
    QVERIFY(editor.addMedia(QUrl::fromLocalFile(clipPath)));
    QTRY_COMPARE(editor.assets().size(), 1);
    QVERIFY(editor.addAssetToTimeline(editor.assets().first().toMap().value("id").toString(), 0));
    editor.seekFrame(5);
    VideoExporter exporter(editor);
    QString encodingStatus;
    connect(&exporter, &VideoExporter::stateChanged, this, [&] {
        if (exporter.status().startsWith(QStringLiteral("正在导出（"))) encodingStatus = exporter.status();
    });
    EditorEngine engine;
    engine.rootContext()->setContextProperty("editor", &editor);
    engine.rootContext()->setContextProperty("videoExport", &exporter);
    engine.load(QUrl("qrc:/qml/Main.qml"));
    QVERIFY(!engine.rootObjects().isEmpty());
    auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
    QVERIFY(window);
    QQuickItem *canvas = nullptr;
    QTRY_VERIFY((canvas = findVisualItem(window->contentItem(), "compositeCanvas")));
    QQuickItem *playback = nullptr;
    QTRY_VERIFY((playback = findVisualItem(window->contentItem(), "mediaPlayback")));
    QTRY_VERIFY_WITH_TIMEOUT(std::abs(playback->property("sourcePosition").toInt() - 166) <= 42, 5000);
    if (mode == "cpu") {
        auto *output = playback->findChild<QObject *>("clipAudioOutput");
        QVERIFY(output);
        QVERIFY(editor.editAnimatedProperty(editor.selectedId(), "volume", 25));
        QTRY_COMPARE(output->property("volume").toDouble(), 0.25);
        auto *key = findVisualItem(window->contentItem(), "inspectorKey-audioVolume");
        QVERIFY(key && key->isVisible() && key->isEnabled());
        QVERIFY(QMetaObject::invokeMethod(key, "clicked"));
        QVERIFY(editor.hasPropertyKey(editor.selectedId(), "volume", editor.currentFrame()));
        auto *expand = findVisualItem(window->contentItem(), "toggleAnimationTracks");
        QVERIFY(expand && QMetaObject::invokeMethod(expand, "clicked"));
        QQuickItem *track = nullptr;
        QTRY_VERIFY((track = findVisualItem(window->contentItem(), "trackKeyButton-volume")) && track->property("keyHere").toBool());
        QVERIFY(QMetaObject::invokeMethod(track, "clicked"));
        QVERIFY(!editor.hasPropertyKey(editor.selectedId(), "volume", editor.currentFrame()));
        auto *mute = findVisualItem(window->contentItem(), "clipMuteButton");
        QVERIFY(mute && mute->isVisible());
        QVERIFY(QMetaObject::invokeMethod(mute, "clicked"));
        QTRY_VERIFY(output->property("muted").toBool());
        QVERIFY(playback->property("enabledClip").toBool());
    }
    const auto outputPath = directory.filePath("exported.mp4");
    QSignalSpy finished(&exporter, &VideoExporter::completed);
    QVERIFY(exporter.start(canvas, QUrl::fromLocalFile(outputPath), 64, 48, 6, 1, mode));
    QTRY_COMPARE_WITH_TIMEOUT(finished.size(), 1, 22000);
    QVERIFY2(finished.first().first().toBool(), qPrintable(exporter.status()));
    qInfo().noquote() << encodingStatus;
    QCOMPARE(editor.currentFrame(), 5);
    QProcess probe;
    probe.start(ffprobe, {"-v", "error", "-show_entries", "stream=codec_name,codec_type,width,height,nb_frames",
        "-of", "compact", outputPath});
    QVERIFY(probe.waitForFinished(5000));
    QCOMPARE(probe.exitCode(), 0);
    const auto streams = probe.readAllStandardOutput();
    QVERIFY(streams.contains("codec_name=h264"));
    QVERIFY(streams.contains("width=64|height=48|nb_frames=6"));
    QVERIFY(streams.contains("codec_name=aac"));
    QProcess pixel;
    pixel.start(ffmpeg, {"-v", "error", "-i", outputPath, "-frames:v", "1",
                         "-c:v", "png", "-f", "image2pipe", "pipe:1"});
    QVERIFY(pixel.waitForFinished(5000));
    QCOMPARE(pixel.exitCode(), 0);
    const auto image = QImage::fromData(pixel.readAllStandardOutput());
    QVERIFY(!image.isNull());
    const QColor center = image.pixelColor(32, 24);
    QVERIFY(center.red() > 190 && center.green() < 60);
    if (mode == "cpu") {
        QProcess audio;
        audio.start(ffmpeg, {"-v", "error", "-i", outputPath, "-map", "0:a:0", "-ac", "1",
                             "-c:a", "pcm_s16le", "-f", "s16le", "pipe:1"});
        QVERIFY(audio.waitForFinished(5000));
        QCOMPARE(audio.exitCode(), 0);
        const auto pcm = audio.readAllStandardOutput();
        QVERIFY(pcm.size() > 50000);
        for (qsizetype i = 0; i + 1 < pcm.size(); i += 2)
            QVERIFY(qAbs(qFromLittleEndian<qint16>(pcm.constData() + i)) <= 2);
    }
    const auto priorContents = [&] { QFile file(outputPath); return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray(); };
    const auto before = priorContents();
    QVERIFY(exporter.start(canvas, QUrl::fromLocalFile(outputPath), 64, 48, 6, 1, mode));
    exporter.cancel();
    QTRY_COMPARE(finished.size(), 2);
    QVERIFY(!finished.last().first().toBool());
    QCOMPARE(priorContents(), before);
}

void UiTests::projectArtworkTextUsesPlainText() {
    EditorController editor;
    QVERIFY(editor.createTextAt(960, 540));
    const QString markup = QStringLiteral("<b>动画文字</b>");
    QVERIFY(editor.setLayerText(editor.selectedId(), markup, 64));
    EditorEngine engine;
    engine.rootContext()->setContextProperty("editor", &editor);
    engine.load(QUrl("qrc:/qml/Main.qml"));
    QVERIFY(!engine.rootObjects().isEmpty());
    auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
    QVERIFY(window);
    QQuickItem *artwork = nullptr;
    QTRY_VERIFY((artwork = findVisualItem(window->contentItem(), "canvasArtworkText")));
    QCOMPARE(artwork->property("text").toString(), markup);
    QCOMPARE(artwork->property("textFormat").toInt(), int(Qt::PlainText));
}

void UiTests::initTestCase() {
    QQuickStyle::setStyle(QStringLiteral("Basic"));
    QCoreApplication::instance()->installEventFilter(new FocusCommitFilter(QCoreApplication::instance()));
}

void UiTests::nonSquareEllipseHasCurvedSides() {
    EditorController editor;
    editor.addShape(QStringLiteral("ellipse"));
    const QString id = editor.selectedId();
    editor.setLayerGeometry(id, 960, 540, 400, 240);
    editor.selectLayer(QString());
    EditorEngine engine;
    engine.rootContext()->setContextProperty(QStringLiteral("editor"), &editor);
    engine.load(QUrl(QStringLiteral("qrc:/qml/Main.qml")));
    QVERIFY(!engine.rootObjects().isEmpty());
    auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
    QVERIFY(window);
    QQuickItem *shape = nullptr;
    QTRY_VERIFY_WITH_TIMEOUT((shape = findVisualItem(window->contentItem(), QStringLiteral("canvasShape"))), 1000);
    QTest::qWait(200);
    const QImage screenshot = window->grabWindow();
    QVERIFY(!screenshot.isNull());
    const QPointF outside = shape->mapToScene(QPointF(shape->width() * 0.25, shape->height() * 0.05));
    const QPointF inside = shape->mapToScene(QPointF(shape->width() * 0.5, shape->height() * 0.5));
    const QColor background = screenshot.pixelColor(outside.toPoint());
    const QColor fill = screenshot.pixelColor(inside.toPoint());
    QVERIFY2(background.red() > 200 && background.green() > 200, "非正方形椭圆角落被错误填充");
    QVERIFY2(fill.green() > fill.red() + 40, "椭圆中心没有填充");
}

void UiTests::vectorAssetsCanBeAddedAndEdited() {
    EditorController editor;
    EditorEngine engine;
    engine.rootContext()->setContextProperty(QStringLiteral("editor"), &editor);
    engine.load(QUrl(QStringLiteral("qrc:/qml/Main.qml")));
    QVERIFY(!engine.rootObjects().isEmpty());
    QObject *root = engine.rootObjects().first();
    auto *window = qobject_cast<QQuickWindow *>(root);
    QVERIFY(window);
    QObject *edit = root->findChild<QObject *>(QStringLiteral("togglePathEditing"));
    QObject *insert = root->findChild<QObject *>(QStringLiteral("insertPathPoint"));
    QVERIFY(edit && insert);
    QVERIFY(clickToolMenuItem(window, QStringLiteral("toolGroup_rectangle"), QStringLiteral("addPolygon")));
    QCOMPARE(editor.layers().last().toMap().value("type").toString(), QStringLiteral("polygon"));
    QVERIFY(clickToolMenuItem(window, QStringLiteral("toolGroup_pen"), QStringLiteral("addVectorPath")));
    QCOMPARE(editor.layers().last().toMap().value("type").toString(), QStringLiteral("path"));
    QVERIFY(QMetaObject::invokeMethod(edit, "clicked"));
    QVERIFY(QMetaObject::invokeMethod(insert, "clicked"));
    QCOMPARE(editor.layers().last().toMap().value("pathPoints").toList().size(), 4);
    QQuickItem *point = nullptr;
    QTRY_VERIFY_WITH_TIMEOUT((point = findVisualItem(window->contentItem(), QStringLiteral("vectorPoint"))), 1000);
    const auto handleWidth = [point] {
        return QLineF(point->mapToScene({0, 0}), point->mapToScene({point->width(), 0})).length();
    };
    const double initialWidth = handleWidth();
    zoomAndPanCanvas(window, findVisualItem(window->contentItem(), "compositeCanvas"));
    QVERIFY(std::abs(handleWidth() - initialWidth) < 0.1);
    const QPoint start = point->mapToScene(QPointF(point->width() / 2, point->height() / 2)).toPoint();
    QTest::mousePress(window, Qt::LeftButton, Qt::NoModifier, start);
    QTest::mouseMove(window, start + QPoint(30, 20), 30);
    QTest::mouseRelease(window, Qt::LeftButton, Qt::NoModifier, start + QPoint(30, 20));
    const QVariantMap first = editor.layers().last().toMap().value("pathPoints").toList().first().toMap();
    QVERIFY2(first.value("x").toDouble() > 0.5, "拖动锚点未更新矢量路径");
    QObject *smooth = root->findChild<QObject *>(QStringLiteral("smoothPathPoint"));
    QVERIFY(smooth);
    QVERIFY(QMetaObject::invokeMethod(smooth, "clicked"));
    QQuickItem *handle = nullptr;
    QTRY_VERIFY_WITH_TIMEOUT((handle = findVisualItem(window->contentItem(), QStringLiteral("vectorHandle"))) && handle->isVisible(), 1000);
    const QPoint handleStart = handle->mapToScene(QPointF(handle->width() / 2, handle->height() / 2)).toPoint();
    const QVariantMap before = editor.layers().last().toMap().value("pathPoints").toList().first().toMap();
    QTest::mousePress(window, Qt::LeftButton, Qt::NoModifier, handleStart);
    QTest::mouseMove(window, handleStart + QPoint(20, -10), 30);
    QTest::mouseRelease(window, Qt::LeftButton, Qt::NoModifier, handleStart + QPoint(20, -10));
    const QVariantMap after = editor.layers().last().toMap().value("pathPoints").toList().first().toMap();
    QVERIFY2(before.value("inX") != after.value("inX") || before.value("outX") != after.value("outX"), "拖动曲线手柄没有改变路径");
}

void UiTests::unsavedDialogHasRoundedTopCorners() {
    EditorController editor;
    editor.addShape(QStringLiteral("rectangle"));
    EditorEngine engine;
    engine.rootContext()->setContextProperty(QStringLiteral("editor"), &editor);
    engine.load(QUrl(QStringLiteral("qrc:/qml/Main.qml")));
    QVERIFY(!engine.rootObjects().isEmpty());
    QObject *root = engine.rootObjects().first();
    QVERIFY(QMetaObject::invokeMethod(root, "requestAction", Q_ARG(QVariant, QVariant(QStringLiteral("close")))));
    QObject *dialog = root->findChild<QObject *>(QStringLiteral("unsavedDialog"));
    QVERIFY(dialog);
    auto *header = qvariant_cast<QQuickItem *>(dialog->property("header"));
    QVERIFY(header);
    auto *window = qobject_cast<QQuickWindow *>(root);
    QTest::qWait(100);
    const QImage screenshot = window->grabWindow();
    QVERIFY(!screenshot.isNull());
    const QColor corner = screenshot.pixelColor(header->mapToScene(QPointF(1, 1)).toPoint());
    const QColor inside = screenshot.pixelColor(header->mapToScene(QPointF(15, 10)).toPoint());
    QVERIFY2(qAbs(qGray(corner.rgb()) - qGray(inside.rgb())) > 20, "确认窗口顶部仍是方角");
}

void UiTests::propertyNumbersSupportDragAndClickInput() {
    EditorController editor;
    editor.addShape(QStringLiteral("rectangle"));
    EditorEngine engine;
    engine.rootContext()->setContextProperty(QStringLiteral("editor"), &editor);
    engine.load(QUrl(QStringLiteral("qrc:/qml/Main.qml")));
    QVERIFY(!engine.rootObjects().isEmpty());
    auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
    QVERIFY(window);
    QQuickItem *scrub = nullptr;
    QTRY_VERIFY_WITH_TIMEOUT((scrub = findVisualItem(window->contentItem(), QStringLiteral("geometryWidthScrub"))), 1000);
    const QPoint start = scrub->mapToScene(QPointF(scrub->width() / 2, scrub->height() / 2)).toPoint();
    QTest::mousePress(window, Qt::LeftButton, Qt::NoModifier, start);
    QTest::mouseMove(window, start + QPoint(20, 0), 20);
    QTest::mouseMove(window, start + QPoint(40, 0), 20);
    QTest::mouseRelease(window, Qt::LeftButton, Qt::NoModifier, start + QPoint(40, 0));
    QVERIFY2(editor.layers().first().toMap().value("width").toDouble() > 400, "水平拖动没有调整属性");
    editor.undo();
    QCOMPARE(editor.layers().first().toMap().value("width").toDouble(), 400.0);
    QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier, start);
    QObject *input = engine.rootObjects().first()->findChild<QObject *>(QStringLiteral("geometryWidth"));
    QVERIFY(input && input->property("visible").toBool());
    QCOMPARE(input->property("text").toString(), QStringLiteral("400.0"));
    QTest::keyClick(window, Qt::Key_7);
    QTest::keyClick(window, Qt::Key_2);
    QTest::keyClick(window, Qt::Key_5);
    QTest::keyClick(window, Qt::Key_Return);
    QCOMPARE(editor.layers().first().toMap().value("width").toDouble(), 725.0);
}

void UiTests::changingSelectionCancelsPendingNumberInput() {
    EditorController editor;
    editor.addShape(QStringLiteral("rectangle"));
    EditorEngine engine;
    engine.rootContext()->setContextProperty(QStringLiteral("editor"), &editor);
    engine.load(QUrl(QStringLiteral("qrc:/qml/Main.qml")));
    QVERIFY(!engine.rootObjects().isEmpty());
    auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
    QQuickItem *scrub = nullptr;
    QTRY_VERIFY_WITH_TIMEOUT((scrub = findVisualItem(window->contentItem(), QStringLiteral("geometryWidthScrub"))), 1000);
    QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier, scrub->mapToScene(QPointF(scrub->width() / 2, scrub->height() / 2)).toPoint());
    QObject *input = engine.rootObjects().first()->findChild<QObject *>(QStringLiteral("geometryWidth"));
    QVERIFY(input && input->property("visible").toBool());
    QVERIFY(input->setProperty("text", QStringLiteral("765")));
    editor.addShape(QStringLiteral("ellipse"));
    QVERIFY(!input->property("visible").toBool());
    QCOMPARE(editor.layers().last().toMap().value("width").toDouble(), 400.0);
    QCOMPARE(editor.layers().first().toMap().value("width").toDouble(), 400.0);
}

void UiTests::draggingLayerAnchorKeepsArtworkInPlace() {
    EditorController editor;
    editor.addShape(QStringLiteral("rectangle"));
    EditorEngine engine;
    engine.rootContext()->setContextProperty(QStringLiteral("editor"), &editor);
    engine.load(QUrl(QStringLiteral("qrc:/qml/Main.qml")));
    QVERIFY(!engine.rootObjects().isEmpty());
    auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
    QQuickItem *shape = nullptr;
    QQuickItem *anchor = nullptr;
    QTRY_VERIFY_WITH_TIMEOUT((shape = findVisualItem(window->contentItem(), QStringLiteral("canvasShape"))), 1000);
    QTRY_VERIFY_WITH_TIMEOUT((anchor = findVisualItem(window->contentItem(), QStringLiteral("layerAnchor"))), 1000);
    const qreal before = shape->x();
    const QPoint start = anchor->mapToScene(QPointF(anchor->width() / 2, anchor->height() / 2)).toPoint();
    QTest::mousePress(window, Qt::LeftButton, Qt::NoModifier, start);
    QTest::mouseMove(window, start + QPoint(20, 10), 30);
    QTest::mouseRelease(window, Qt::LeftButton, Qt::NoModifier, start + QPoint(20, 10));
    QVERIFY(editor.layers().first().toMap().value("anchorX").toDouble() > 200);
    QTRY_VERIFY_WITH_TIMEOUT((shape = findVisualItem(window->contentItem(), QStringLiteral("canvasShape"))), 1000);
    QVERIFY(qAbs(shape->x() - before) < 0.5);
}

void UiTests::clickingOutsideCommitsPropertyInput() {
    EditorController editor;
    editor.addShape(QStringLiteral("rectangle"));
    EditorEngine engine;
    engine.rootContext()->setContextProperty(QStringLiteral("editor"), &editor);
    engine.load(QUrl(QStringLiteral("qrc:/qml/Main.qml")));
    QVERIFY(!engine.rootObjects().isEmpty());
    auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
    QQuickItem *scrub = nullptr;
    QTRY_VERIFY_WITH_TIMEOUT((scrub = findVisualItem(window->contentItem(), QStringLiteral("geometryWidthScrub"))), 1000);
    QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier, scrub->mapToScene(QPointF(scrub->width() / 2, scrub->height() / 2)).toPoint());
    QObject *input = engine.rootObjects().first()->findChild<QObject *>(QStringLiteral("geometryWidth"));
    QVERIFY(input && input->property("visible").toBool());
    QTest::keyClick(window, Qt::Key_7); QTest::keyClick(window, Qt::Key_2); QTest::keyClick(window, Qt::Key_5);
    QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier, QPoint(420, 220));
    QVERIFY(!input->property("visible").toBool());
    QCOMPARE(editor.layers().first().toMap().value("width").toDouble(), 725.0);
}

void UiTests::compactColorPickerAppliesFillAndStroke() {
    EditorController editor;
    editor.addShape(QStringLiteral("rectangle"));
    EditorEngine engine;
    engine.rootContext()->setContextProperty(QStringLiteral("editor"), &editor);
    engine.load(QUrl(QStringLiteral("qrc:/qml/Main.qml")));
    QVERIFY(!engine.rootObjects().isEmpty());
    QObject *root = engine.rootObjects().first();
    QObject *fill = root->findChild<QObject *>(QStringLiteral("openFillColor"));
    QObject *stroke = root->findChild<QObject *>(QStringLiteral("openStrokeColor"));
    QObject *picker = root->findChild<QObject *>(QStringLiteral("colorPicker"));
    QObject *accept = picker ? picker->findChild<QObject *>(QStringLiteral("acceptColor")) : nullptr;
    QVERIFY(fill && stroke && picker && accept);
    QVERIFY(QMetaObject::invokeMethod(fill, "clicked"));
    QVERIFY(picker->property("visible").toBool());
    QVERIFY(picker->setProperty("chosenColor", QColor(QStringLiteral("#d03020"))));
    QVERIFY(QMetaObject::invokeMethod(accept, "clicked"));
    QCOMPARE(editor.layers().first().toMap().value("color").value<QColor>(), QColor(QStringLiteral("#d03020")));
    QVERIFY(QMetaObject::invokeMethod(stroke, "clicked"));
    QVERIFY(picker->setProperty("chosenColor", QColor(QStringLiteral("#2255dd"))));
    QVERIFY(QMetaObject::invokeMethod(accept, "clicked"));
    QCOMPARE(editor.layers().first().toMap().value("strokeColor").value<QColor>(), QColor(QStringLiteral("#2255dd")));
    QVERIFY(QMetaObject::invokeMethod(fill, "clicked"));
    auto *hex = picker->findChild<QQuickItem *>(QStringLiteral("colorHex"));
    auto *palette = picker->findChild<QQuickItem *>(QStringLiteral("colorPalette"));
    QVERIFY(hex && palette);
    hex->forceActiveFocus();
    QVERIFY(hex->setProperty("text", QStringLiteral("#ff0000")));
    auto *window = qobject_cast<QQuickWindow *>(root);
    QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier, palette->mapToScene(QPointF(2, 2)).toPoint());
    QVERIFY(QMetaObject::invokeMethod(accept, "clicked"));
    const QColor chosen = editor.layers().first().toMap().value("color").value<QColor>();
    QVERIFY2(chosen.red() > 240 && chosen.green() > 240 && chosen.blue() > 240, "色盘选择被旧的十六进制输入覆盖");
    QVERIFY(QMetaObject::invokeMethod(fill, "clicked"));
    hex->forceActiveFocus();
    QVERIFY(hex->setProperty("text", "#20406080"));
    QVERIFY(QMetaObject::invokeMethod(accept, "clicked"));
    QCOMPARE(editor.layers().first().toMap().value("color").value<QColor>(), QColor(32, 64, 96, 128));
}

void UiTests::appearanceKeyframeControlsAndTransparentExport() {
    QTemporaryDir directory;
    EditorController editor(nullptr, directory.path());
    QVERIFY(editor.configureProject(320, 180, 30, 2000));
    editor.addShape("rectangle");
    const auto id = editor.selectedId();
    QVERIFY(editor.setLayerGeometry(id, 160, 90, 120, 100));
    const QColor fillColor(255, 0, 0), strokeColor(0, 0, 255, 192);
    editor.setLayerColor(id, fillColor);
    QVERIFY(editor.setLayerStroke(id, strokeColor, 10));
    VideoExporter exporter(editor);
    EditorEngine engine;
    engine.rootContext()->setContextProperty("editor", &editor);
    engine.rootContext()->setContextProperty("videoExport", &exporter);
    engine.load(QUrl("qrc:/qml/Main.qml"));
    auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().value(0));
    QVERIFY(window && QTest::qWaitForWindowExposed(window));
    const auto item = [window](const QString &name) { return findVisualItem(window->contentItem(), name); };
    for (const QString &track : {QString("fillColor"), QString("strokeColor"), QString("strokeWidth")}) {
        auto *key = item("inspectorKey-" + track);
        QVERIFY(key && QMetaObject::invokeMethod(key, "clicked"));
        QVERIFY(editor.hasPropertyKey(id, track, 0));
    }
    auto *toggle = item("toggleAnimationTracks");
    QVERIFY(toggle && QMetaObject::invokeMethod(toggle, "clicked"));
    QTRY_VERIFY(item("propertyKeyframe-fillColor") && item("propertyKeyframe-strokeColor") && item("propertyKeyframe-strokeWidth"));

    editor.seekFrame(30);
    auto *fill = window->findChild<QObject *>("openFillColor");
    auto *stroke = window->findChild<QObject *>("openStrokeColor");
    auto *picker = window->findChild<QObject *>("colorPicker");
    QVERIFY(fill && stroke && picker && QMetaObject::invokeMethod(fill, "clicked"));
    QCOMPARE(picker->property("chosenColor").value<QColor>(), fillColor);
    auto *opacity = picker->findChild<QQuickItem *>("colorOpacity");
    auto *accept = picker->findChild<QObject *>("acceptColor");
    QVERIFY(opacity && opacity->isVisible() && accept);
    QVERIFY(opacity->setProperty("value", 0.0));
    QVERIFY(QMetaObject::invokeMethod(opacity, "moved"));
    QVERIFY(QMetaObject::invokeMethod(accept, "clicked"));
    QCOMPARE(editor.appearanceColorAtFrame(id, "fillColor", 30), QColor(255, 0, 0, 0));
    QVERIFY(!editor.hasPropertyKey(id, "strokeColor", 30));
    QVERIFY(!editor.hasPropertyKey(id, "strokeWidth", 30));
    QVERIFY(QMetaObject::invokeMethod(stroke, "clicked"));
    QCOMPARE(picker->property("chosenColor").value<QColor>(), strokeColor);
    QVERIFY(QMetaObject::invokeMethod(accept, "clicked"));

    editor.selectLayer("");
    auto *canvas = item("compositeCanvas");
    QVERIFY(canvas);
    for (int frame : {0, 15, 30}) {
        editor.seekFrame(frame);
        const QString file = directory.filePath(QString::number(frame) + ".png");
        QSignalSpy finished(&exporter, &VideoExporter::completed);
        QVERIFY(exporter.startPng(canvas, QUrl::fromLocalFile(file), 320, 180));
        QTRY_COMPARE_WITH_TIMEOUT(finished.size(), 1, 10000);
        QVERIFY2(finished.first().first().toBool(), qPrintable(exporter.status()));
        const QImage exported(file);
        QVERIFY(!exported.isNull());
        QCOMPARE(exported.pixelColor(105, 90), strokeColor);
        QCOMPARE(exported.pixelColor(160, 90).alpha(), frame == 0 ? 255 : frame == 15 ? 128 : 0);
    }
}

void UiTests::polygonAndPenToolsDrawPaths() {
    EditorController editor;
    EditorEngine engine;
    engine.rootContext()->setContextProperty(QStringLiteral("editor"), &editor);
    engine.load(QUrl(QStringLiteral("qrc:/qml/Main.qml")));
    QVERIFY(!engine.rootObjects().isEmpty());
    QObject *root = engine.rootObjects().first();
    auto *window = qobject_cast<QQuickWindow *>(root);
    QVERIFY(root->setProperty("activeTool", QStringLiteral("freePolygon")));
    QQuickItem *overlay = nullptr;
    QTRY_VERIFY_WITH_TIMEOUT((overlay = findVisualItem(window->contentItem(), QStringLiteral("drawingOverlay"))) && overlay->isVisible(), 1000);
    const auto point = [overlay](int x, int y) { return overlay->mapToScene(QPointF(x, y)).toPoint(); };
    QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier, point(60, 60));
    QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier, point(160, 60));
    const auto firstNodes = overlay->property("nodes").value<QJSValue>().toVariant().toList();
    QCOMPARE(firstNodes.size(), 2);
    zoomAndPanCanvas(window, overlay);
    QCOMPARE(overlay->property("nodes").value<QJSValue>().toVariant().toList(), firstNodes);
    QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier, point(100, 150));
    QTest::keyClick(window, Qt::Key_Return);
    QCOMPARE(editor.layers().size(), 1);
    QCOMPARE(editor.layers().last().toMap().value("pathClosed").toBool(), true);
    QCOMPARE(editor.layers().last().toMap().value("pathPoints").toList().size(), 3);
    QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier, point(65, 65));
    QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier, point(165, 65));
    QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier, point(105, 155));
    QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier, point(68, 67));
    QCOMPARE(editor.layers().size(), 2);
    QVERIFY(root->setProperty("activeTool", QStringLiteral("pen")));
    QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier, point(60, 60));
    QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier, point(160, 160));
    QTest::keyClick(window, Qt::Key_Return);
    QCOMPARE(editor.layers().size(), 3);
    QCOMPARE(editor.layers().last().toMap().value("pathClosed").toBool(), false);
}

void UiTests::rolledCameraCanvasDrawingMatchesDrag() {
    QTemporaryDir directory;
    EditorController editor(nullptr, directory.path());
    editor.addCamera();
    const auto camera = editor.selectedId();
    QVERIFY(editor.setLayerRotation(camera, 45));
    editor.setLayerDepth(camera, -1000);
    EditorEngine engine;
    engine.rootContext()->setContextProperty("editor", &editor);
    engine.load(QUrl("qrc:/qml/Main.qml"));
    QVERIFY(!engine.rootObjects().isEmpty());
    auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
    QVERIFY(QTest::qWaitForWindowExposed(window));
    auto *canvas = findVisualItem(window->contentItem(), "compositeCanvas");
    auto *overlay = findVisualItem(window->contentItem(), "drawingOverlay");
    QVERIFY(canvas && overlay);
    for (bool navigated : {false, true}) {
        if (navigated) zoomAndPanCanvas(window, canvas);
        for (const QString &tool : {"rectangle", "ellipse", "triangle", "polygon", "line"}) {
            QVERIFY(window->setProperty("activeTool", tool));
            QTRY_VERIFY(overlay->isVisible());
            const QPoint center = canvas->mapToScene({canvas->width() / 2, canvas->height() / 2}).toPoint();
            const QPoint start = center + QPoint(22, 22);
            const QPoint end = center - (tool == "rectangle" ? QPoint(22, 22) : QPoint(49, 10));
            QTest::mousePress(window, Qt::LeftButton, Qt::NoModifier, start);
            QTest::mouseMove(window, end, 20);
            if (tool == "triangle" || tool == "polygon") {
                // Halfway down the upper-right edge of the inscribed triangle or pentagon.
                const QPointF fraction = tool == "triangle" ? QPointF(.7165, .375) : QPointF(.7378, .1727);
                const QPointF edge(end.x() + (start.x() - end.x()) * fraction.x(),
                                   end.y() + (start.y() - end.y()) * fraction.y());
                auto capture = overlay->grabToImage();
                QVERIFY(capture);
                QTRY_VERIFY(!capture->image().isNull());
                const QImage preview = capture->image();
                const QPointF local = overlay->mapFromScene(edge);
                const QPoint pixel(qRound(local.x() * preview.width() / overlay->width()),
                                   qRound(local.y() * preview.height() / overlay->height()));
                bool outlined = false;
                for (int y = pixel.y() - 2; y <= pixel.y() + 2; ++y)
                    for (int x = pixel.x() - 2; x <= pixel.x() + 2; ++x)
                        outlined |= preview.pixelColor(x, y).alpha() > 40;
                QVERIFY2(outlined, qPrintable(tool));
            }
            QTest::mouseRelease(window, Qt::LeftButton, Qt::NoModifier, end);
            QCOMPARE(editor.layers().size(), 2);
            const auto model = editor.layers().last().toMap();
            const auto visibleShape = [canvas]() -> QQuickItem * {
                for (auto *child : canvas->childItems())
                    if (child->objectName() == "canvasShape" && child->isVisible()) return child;
                return nullptr;
            };
            QQuickItem *shape = nullptr;
            QTRY_VERIFY((shape = visibleShape()) && shape->width() > 0 && shape->height() > 0);
            if (tool == "line") {
                const auto points = model.value("pathPoints").toList();
                QCOMPARE(points.size(), 2);
                for (int i = 0; i < 2; ++i) {
                    const auto p = points[i].toMap();
                    const auto actual = shape->mapToScene({shape->width() * p["x"].toDouble(), shape->height() * p["y"].toDouble()});
                    QVERIFY(QLineF(actual, i == 0 ? start : end).length() < 1.5);
                }
            } else {
                QVERIFY(QLineF(shape->mapToScene({0, 0}), end).length() < 1.5);
                QVERIFY(QLineF(shape->mapToScene({shape->width(), shape->height()}), start).length() < 1.5);
            }
            editor.undo();
            QCOMPARE(editor.layers().size(), 1);
        }
    }
}

void UiTests::penDraftKeepsProjectCoordinatesAcrossResize() {
    QTemporaryDir directory;
    EditorController editor(nullptr, directory.path());
    EditorEngine engine;
    engine.rootContext()->setContextProperty("editor", &editor);
    engine.load(QUrl("qrc:/qml/Main.qml"));
    QVERIFY(!engine.rootObjects().isEmpty());
    auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
    window->resize(1100, 820);
    QVERIFY(QTest::qWaitForWindowExposed(window));
    QVERIFY(window->setProperty("activeTool", QStringLiteral("pen")));
    auto *overlay = findVisualItem(window->contentItem(), "drawingOverlay");
    QVERIFY(overlay);
    QTRY_VERIFY(overlay->isVisible());
    const auto sceneAt = [overlay](QPointF relative) {
        return overlay->mapToScene({relative.x() * overlay->width(), relative.y() * overlay->height()}).toPoint();
    };
    const double startScale = overlay->property("canvasScale").toDouble();
    const QPoint first = sceneAt({.25, .4}), handle = first + QPoint(16, 8);
    const auto expectedStart = overlay->mapFromScene(first) / startScale;
    const auto expectedHandle = (overlay->mapFromScene(handle) - overlay->mapFromScene(first)) / startScale;
    QTest::mousePress(window, Qt::LeftButton, Qt::NoModifier, first);
    QTest::mouseMove(window, handle, 20);
    QTest::mouseRelease(window, Qt::LeftButton, Qt::NoModifier, handle);
    window->resize(1500, 950);
    QTRY_VERIFY(overlay->property("canvasScale").toDouble() > startScale * 1.1);
    const double largeScale = overlay->property("canvasScale").toDouble();
    window->resize(1333, 911);
    QTRY_VERIFY(overlay->property("canvasScale").toDouble() < largeScale);
    QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier, sceneAt({.7, .6}));
    QTest::keyClick(window, Qt::Key_Return);
    QCOMPARE(editor.layers().size(), 1);
    const auto path = editor.layers().first().toMap();
    const auto firstNode = path["pathPoints"].toList().first().toMap();
    const double w = path["width"].toDouble(), h = path["height"].toDouble();
    const QPointF actualStart(path["x"].toDouble() + (firstNode["x"].toDouble() - .5) * w,
                              path["y"].toDouble() + (firstNode["y"].toDouble() - .5) * h);
    QVERIFY(QLineF(actualStart, expectedStart).length() < 0.1);
    const QPointF actualHandle(firstNode["outX"].toDouble() * w, firstNode["outY"].toDouble() * h);
    QVERIFY(QLineF(actualHandle, expectedHandle).length() < 0.1);

    QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier, sceneAt({.3, .4}));
    const auto otherProject = QUrl::fromLocalFile(directory.filePath("square.luma"));
    EditorController other(nullptr, directory.path());
    QVERIFY(other.configureProject(640, 640, 30, 5000));
    QVERIFY(other.saveAs(otherProject));
    QVERIFY(editor.openProject(otherProject));
    QTRY_VERIFY(qAbs(overlay->width() - overlay->height()) < 1);
    QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier, sceneAt({.7, .6}));
    QTest::keyClick(window, Qt::Key_Return);
    QVERIFY(editor.layers().isEmpty());
}

void UiTests::brushAndTextToolsCreateEditableLayers() {
    EditorController editor;
    EditorEngine engine;
    engine.rootContext()->setContextProperty(QStringLiteral("editor"), &editor);
    engine.load(QUrl(QStringLiteral("qrc:/qml/Main.qml")));
    QVERIFY(!engine.rootObjects().isEmpty());
    QObject *root = engine.rootObjects().first();
    auto *window = qobject_cast<QQuickWindow *>(root);
    QVERIFY(root->setProperty("activeTool", QStringLiteral("brush")));
    QQuickItem *overlay = nullptr;
    QTRY_VERIFY_WITH_TIMEOUT((overlay = findVisualItem(window->contentItem(), QStringLiteral("drawingOverlay"))) && overlay->isVisible(), 1000);
    const auto point = [overlay](int x, int y) { return overlay->mapToScene(QPointF(x, y)).toPoint(); };
    QTest::mousePress(window, Qt::LeftButton, Qt::NoModifier, point(60, 60));
    QTest::mouseMove(window, point(100, 90), 20);
    QTest::mouseMove(window, point(140, 120), 20);
    QTest::mouseRelease(window, Qt::LeftButton, Qt::NoModifier, point(140, 120));
    QCOMPARE(editor.layers().size(), 1);
    QCOMPARE(editor.layers().first().toMap().value("pathClosed").toBool(), false);
    QCOMPARE(editor.layers().first().toMap().value("strokeWidth").toDouble(), 8.0);
    QTest::qWait(100);
    const QColor painted = window->grabWindow().pixelColor(point(100, 90));
    QVERIFY2(painted.green() > painted.red() + 30, "画笔路径没有实际显示在画布上");
    editor.undo();
    QCOMPARE(editor.layers().size(), 0);
    QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier, point(80, 120));
    QCOMPARE(editor.layers().size(), 1);
    QTest::qWait(100);
    const QColor dab = window->grabWindow().pixelColor(point(80, 120));
    QVERIFY2(dab.green() > dab.red() + 30, "画笔单击没有显示圆点");
    editor.undo();
    QCOMPARE(editor.layers().size(), 0);
    QVERIFY(root->setProperty("activeTool", QStringLiteral("text")));
    QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier, point(80, 80));
    QCOMPARE(editor.layers().size(), 1);
    QCOMPARE(editor.layers().first().toMap().value("type").toString(), QStringLiteral("text"));
}

void UiTests::canceledBrushStrokeClearsPreview() {
    QTemporaryDir directory;
    EditorController editor(nullptr, directory.path());
    editor.setBrushWidth(32);
    EditorEngine engine;
    engine.rootContext()->setContextProperty("editor", &editor);
    engine.load(QUrl("qrc:/qml/Main.qml"));
    auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().value(0));
    QVERIFY(window && QTest::qWaitForWindowExposed(window));
    QVERIFY(window->setProperty("activeTool", "brush"));
    auto *overlay = findVisualItem(window->contentItem(), "drawingOverlay");
    QVERIFY(overlay && overlay->isVisible());
    const auto center = overlay->mapToScene({overlay->width() / 2, overlay->height() / 2}).toPoint();
    const auto alpha = [overlay] {
        const auto capture = overlay->grabToImage();
        if (!capture) return -1;
        QSignalSpy ready(capture.data(), &QQuickItemGrabResult::ready);
        if (!ready.wait(2000)) return -1;
        const auto image = capture->image();
        return image.isNull() ? -1 : image.pixelColor(image.width() / 2, image.height() / 2).alpha();
    };
    const auto from = center - QPoint(30, 0), to = center + QPoint(30, 0);
    QTest::mousePress(window, Qt::LeftButton, Qt::NoModifier, from);
    QTest::mouseMove(window, to, 20);
    QTRY_VERIFY(alpha() > 0);
    auto *grabber = window->mouseGrabberItem();
    QVERIFY(grabber);
    grabber->ungrabMouse();
    QTest::mouseRelease(window, Qt::LeftButton, Qt::NoModifier, to);
    QVERIFY(editor.layers().isEmpty());
    QTRY_COMPARE(alpha(), 0);
}

void UiTests::duplicatingDuringErasureKeepsSeparateUndo() {
    QTemporaryDir directory;
    EditorController editor(nullptr, directory.path());
    QVERIFY(editor.configureProject(480, 320, 30, 2000));
    editor.setBrushWidth(24);
    QVERIFY(editor.createBrushStroke({QVariantMap{{"x", 60}, {"y", 160}}, QVariantMap{{"x", 420}, {"y", 160}}}));
    EditorEngine engine;
    engine.rootContext()->setContextProperty("editor", &editor);
    engine.load(QUrl("qrc:/qml/Main.qml"));
    auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().value(0));
    QVERIFY(window && QTest::qWaitForWindowExposed(window));
    QVERIFY(window->setProperty("activeTool", "localEraser"));
    auto *overlay = findVisualItem(window->contentItem(), "drawingOverlay");
    QTRY_VERIFY(overlay && overlay->isVisible());
    const auto center = overlay->mapToScene({overlay->width() / 2, overlay->height() / 2}).toPoint();
    const auto erased = [&editor] { return editor.layers().first().toMap().value("clippedBrush").toBool(); };
    const auto from = center - QPoint(0, 30), to = center + QPoint(0, 30);
    QTest::mousePress(window, Qt::LeftButton, Qt::NoModifier, from);
    QCOMPARE(window->activeFocusItem(), overlay);
    QTest::mouseMove(window, to, 20);
    QVERIFY(erased());
    QTest::keyClick(window, Qt::Key_J, Qt::ControlModifier);
    QTest::mouseRelease(window, Qt::LeftButton, Qt::NoModifier, to);
    QCOMPARE(editor.layers().size(), 2);
    editor.undo();
    QCOMPARE(editor.layers().size(), 1);
    QVERIFY(erased());
    editor.undo();
    QVERIFY(!erased());
}

void UiTests::eyedropperSamplesCanvas() {
    EditorController editor;
    QVERIFY(editor.configureProject(3840, 2160, 30, 1000));
    const QList<QColor> stripes{QColor("#df3322"), QColor("#2255df"), QColor("#22df55")};
    for (int index = 0; index < stripes.size(); ++index) {
        editor.addShape("rectangle");
        const auto id = editor.selectedId();
        QVERIFY(editor.setLayerGeometry(id, 1920 + index + 0.5, 1080, 1, 120));
        editor.setLayerColor(id, stripes.at(index));
    }
    EditorEngine engine;
    engine.rootContext()->setContextProperty(QStringLiteral("editor"), &editor);
    engine.load(QUrl(QStringLiteral("qrc:/qml/Main.qml")));
    QVERIFY(!engine.rootObjects().isEmpty());
    QObject *root = engine.rootObjects().first();
    auto *window = qobject_cast<QQuickWindow *>(root);
    QVERIFY(root->setProperty("activeTool", QStringLiteral("eyedropper")));
    auto *canvas = findVisualItem(window->contentItem(), "compositeCanvas");
    zoomAndPanCanvas(window, canvas);
    const QPoint center = canvas->mapToScene({canvas->width() / 2, canvas->height() / 2}).toPoint();
    QWheelEvent wheel(center, window->mapToGlobal(center), {}, {0, 2400}, Qt::NoButton,
                      Qt::NoModifier, Qt::NoScrollPhase, false);
    QCoreApplication::sendEvent(window, &wheel);
    for (int index = 0; index < stripes.size(); ++index) {
        const auto local = QPointF(canvas->width() * (1920 + index + 0.5) / 3840, canvas->height() / 2);
        const QPoint at = canvas->mapToScene(local).toPoint();
        const auto displayedColor = [&] {
            const auto snapshot = window->grabWindow();
            if (snapshot.isNull()) return QColor();
            return snapshot.pixelColor(at.x() * snapshot.width() / window->width(),
                                       at.y() * snapshot.height() / window->height());
        };
        QTRY_COMPARE(displayedColor(), stripes.at(index));
        QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier, at);
        QTRY_COMPARE_WITH_TIMEOUT(editor.drawingColor(), stripes.at(index), 1500);
    }
}

void UiTests::toolGroupOpensContextMenu() {
    EditorController editor;
    EditorEngine engine;
    engine.rootContext()->setContextProperty(QStringLiteral("editor"), &editor);
    engine.load(QUrl(QStringLiteral("qrc:/qml/Main.qml")));
    QVERIFY(!engine.rootObjects().isEmpty());
    QObject *root = engine.rootObjects().first();
    auto *window = qobject_cast<QQuickWindow *>(root);
    QQuickItem *group = findVisualItem(window->contentItem(), QStringLiteral("toolGroup_rectangle"));
    QVERIFY(group);
    const QPoint p = group->mapToScene(QPointF(group->width() / 2, group->height() / 2)).toPoint();
    QTest::mouseClick(window, Qt::RightButton, Qt::NoModifier, p);
    QObject *option = group->findChild<QObject *>(QStringLiteral("tool_freePolygon"));
    QVERIFY(option);
    QVERIFY(QMetaObject::invokeMethod(option, "triggered"));
    QCOMPARE(root->property("activeTool").toString(), QStringLiteral("freePolygon"));
}

void UiTests::selectionToolsDrawAndClearRegions() {
    EditorController editor;
    EditorEngine engine;
    engine.rootContext()->setContextProperty(QStringLiteral("editor"), &editor);
    engine.load(QUrl(QStringLiteral("qrc:/qml/Main.qml")));
    QVERIFY(!engine.rootObjects().isEmpty());
    QObject *root = engine.rootObjects().first();
    auto *window = qobject_cast<QQuickWindow *>(root);
    QVERIFY(root->setProperty("activeTool", QStringLiteral("selectRect")));
    QQuickItem *overlay = nullptr;
    QTRY_VERIFY_WITH_TIMEOUT((overlay = findVisualItem(window->contentItem(), QStringLiteral("selectionOverlay"))) && overlay->isVisible(), 1000);
    const auto point = [overlay](int x, int y) { return overlay->mapToScene(QPointF(x, y)).toPoint(); };
    QTest::mousePress(window, Qt::LeftButton, Qt::NoModifier, point(40, 40));
    QTest::mouseMove(window, point(140, 140), 20);
    QTest::mouseRelease(window, Qt::LeftButton, Qt::NoModifier, point(140, 140));
    QCOMPARE(overlay->property("selection").value<QJSValue>().toVariant().toMap().value("type").toString(), QStringLiteral("rectangle"));
    QVERIFY(root->setProperty("activeTool", QStringLiteral("polygonLasso")));
    QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier, point(50, 50));
    QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier, point(150, 50));
    QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier, point(100, 150));
    QTest::keyClick(window, Qt::Key_Return);
    QCOMPARE(overlay->property("selection").value<QJSValue>().toVariant().toMap().value("type").toString(), QStringLiteral("polygon"));
    QTest::keyClick(window, Qt::Key_Escape);
    QVERIFY(overlay->property("selection").isNull());
}

void UiTests::rasterizedSelectionDragsAndDeletesFromCanvas() {
    QTemporaryDir directory;
    QImage source(80, 80, QImage::Format_ARGB32);
    source.fill(Qt::red);
    const auto file = directory.filePath("raster-test.png");
    QVERIFY(source.save(file));
    EditorController editor(nullptr, directory.path());
    QVERIFY(editor.configureProject(320, 180, 30, 2000));
    QVERIFY(editor.addImage(QUrl::fromLocalFile(file)));
    const auto id = editor.selectedId();
    QCOMPARE(editor.layers().first().toMap().value("width").toDouble(), 80.0);
    EditorEngine engine;
    engine.rootContext()->setContextProperty("editor", &editor);
    engine.load(QUrl("qrc:/qml/Main.qml"));
    auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().value(0));
    QVERIFY(window && QTest::qWaitForWindowExposed(window));
    auto *canvas = findVisualItem(window->contentItem(), "compositeCanvas");
    QVERIFY(canvas);
    QTest::mouseClick(window, Qt::RightButton, Qt::NoModifier,
        canvas->mapToScene({canvas->width() / 2, canvas->height() / 2}).toPoint());
    QQuickItem *rasterize = nullptr;
    QTRY_VERIFY((rasterize = findVisualItem(window->contentItem(), "rasterizeImageMenuItem")) && rasterize->isVisible());
    QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier,
        rasterize->mapToScene({rasterize->width() / 2, rasterize->height() / 2}).toPoint());
    QTRY_COMPARE(editor.layers().first().toMap().value("type").toString(), QString("bitmap"));
    QVERIFY(window->setProperty("activeTool", "selectRect"));
    const auto rendered = canvas->grabToImage(QSize(320, 180));
    QVERIFY(rendered && QTest::qWaitFor([&] { return !rendered->image().isNull(); }, 3000));
    QCOMPARE(rendered->image().pixelColor(rendered->image().width() / 2, rendered->image().height() / 2), QColor(Qt::red));
    auto *overlay = findVisualItem(window->contentItem(), "selectionOverlay");
    QVERIFY(overlay);
    const auto point = [overlay](int x, int y) {
        return overlay->mapToScene({overlay->width() * x / 320, overlay->height() * y / 180}).toPoint();
    };
    QTest::mousePress(window, Qt::LeftButton, Qt::NoModifier, point(124, 54));
    QTest::mouseMove(window, point(151, 85));
    QTest::mouseRelease(window, Qt::LeftButton, Qt::NoModifier, point(151, 85));
    QCOMPARE(overlay->property("bitmapTarget").toString(), id);
    QTest::mousePress(window, Qt::LeftButton, Qt::NoModifier, point(137, 67));
    QTest::mouseMove(window, point(107, 67));
    QTRY_VERIFY(!overlay->property("bitmapDraft").isNull());
    QTest::mouseRelease(window, Qt::LeftButton, Qt::NoModifier, point(107, 67));
    auto image = editor.bitmapImage(id);
    QVERIFY(image.width() > 80);
    QCOMPARE(image.pixelColor(12, 12), QColor(Qt::red));
    QTest::keyClick(window, Qt::Key_Delete);
    image = editor.bitmapImage(id);
    QCOMPARE(image.pixelColor(12, 12).alpha(), 0);
    QTest::mousePress(window, Qt::LeftButton, Qt::NoModifier, point(210, 120));
    QVERIFY(overlay->property("selection").isNull());
    QTest::mouseRelease(window, Qt::LeftButton, Qt::NoModifier, point(210, 120));
    QCOMPARE(editor.layers().size(), 1);
}

void UiTests::trackMenuOnlyOffersRasterizingOnImageClips() {
    QTemporaryDir directory;
    QImage source(40, 40, QImage::Format_ARGB32);
    source.fill(Qt::red);
    const QString path = directory.filePath("shared-image.png");
    QVERIFY(source.save(path));
    EditorController editor(nullptr, directory.path());
    QVERIFY(editor.addImage(QUrl::fromLocalFile(path)));
    const auto track = editor.selectedId();
    QVERIFY(editor.splitLayer(track, 60));
    const auto secondClip = editor.selectedId();
    QCOMPARE(editor.timelineRows().size(), 1);
    QCOMPARE(editor.timelineRows().first().toMap().value("clips").toList().size(), 2);
    EditorEngine engine;
    engine.rootContext()->setContextProperty("editor", &editor);
    engine.load(QUrl("qrc:/qml/Main.qml"));
    auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().value(0));
    QVERIFY(window && QTest::qWaitForWindowExposed(window));
    const auto rightClick = [window](QQuickItem *item) {
        QTest::mouseClick(window, Qt::RightButton, Qt::NoModifier,
                          item->mapToScene({item->width() / 2, item->height() / 2}).toPoint());
    };
    auto *name = findVisualItem(window->contentItem(), "timelineLayerName");
    QVERIFY(name);
    QCOMPARE(name->property("text").toString(), QStringLiteral("图层1"));
    rightClick(name);
    QObject *menu = nullptr;
    QTRY_VERIFY((menu = window->findChild<QObject *>("timelineLayerMenu")) && menu->property("visible").toBool());
    auto *rasterize = menu->findChild<QQuickItem *>("rasterizeImageMenuItem");
    QVERIFY(rasterize && !rasterize->isVisible());
    QCOMPARE(rasterize->height(), 0.);
    QTest::keyClick(window, Qt::Key_Escape);
    QTRY_VERIFY(!menu->property("visible").toBool());

    auto *second = findVisualItem(window->contentItem(), "timelineClipItem_" + secondClip);
    QVERIFY(second);
    auto *clip = findVisualItem(second, "timelineClip");
    QVERIFY(clip);
    rightClick(clip);
    QTRY_COMPARE(menu->property("scope").toString(), QString("clip"));
    QTRY_VERIFY(rasterize->isVisible() && rasterize->isEnabled());
    QCOMPARE(menu->property("targetId").toString(), secondClip);
}

void UiTests::shiftDrawsEqualSidesAndUpdatesLibrary() {
    QTemporaryDir directory;
    EditorController editor(nullptr, directory.path());
    editor.setDrawingStrokeColor(QColor(8, 16, 32, 160));
    editor.setDrawingStrokeWidth(12);
    EditorEngine engine;
    engine.rootContext()->setContextProperty("editor", &editor);
    engine.load(QUrl("qrc:/qml/Main.qml"));
    auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().value(0));
    QVERIFY(window && QTest::qWaitForWindowExposed(window));
    auto *overlay = findVisualItem(window->contentItem(), "drawingOverlay");
    QVERIFY(overlay);
    const auto point = [overlay](int x, int y) { return overlay->mapToScene({double(x), double(y)}).toPoint(); };
    for (const QString &type : {QString("rectangle"), QString("ellipse"), QString("polygon"), QString("triangle")}) {
        QVERIFY(window->setProperty("activeTool", type));
        QTest::mousePress(window, Qt::LeftButton, Qt::ShiftModifier, point(80, 65));
        QTest::mouseMove(window, point(145, 90));
        QTest::mouseRelease(window, Qt::LeftButton, Qt::ShiftModifier, point(145, 90));
        QVERIFY(!editor.layers().isEmpty());
        const auto layer = editor.layers().last().toMap();
        QCOMPARE(layer.value("width").toDouble(), layer.value("height").toDouble());
        QCOMPARE(layer.value("strokeColor").value<QColor>(), QColor(8, 16, 32, 160));
        QCOMPARE(layer.value("strokeWidth").toDouble(), 12.0);
    }
    const QString id = editor.layers().first().toMap().value("id").toString();
    editor.setLayerColor(id, QColor(17, 191, 34, 221));
    QCOMPARE(editor.assets().first().toMap().value("color").value<QColor>(), QColor(17, 191, 34, 221));
    editor.undo();
    QCOMPARE(editor.assets().first().toMap().value("color").value<QColor>(), editor.drawingColor());
}

void UiTests::svgImportRendersVectorAsset() {
    QTemporaryDir directory;
    QFile svg(directory.filePath(QStringLiteral("asset.svg")));
    QVERIFY(svg.open(QIODevice::WriteOnly));
    svg.write("<svg xmlns='http://www.w3.org/2000/svg' width='300' height='200'><rect width='300' height='200' fill='#d22020'/></svg>");
    svg.close();
    EditorController editor;
    QVERIFY(editor.addSvg(QUrl::fromLocalFile(svg.fileName())));
    editor.selectLayer(QString());
    EditorEngine engine;
    engine.rootContext()->setContextProperty(QStringLiteral("editor"), &editor);
    engine.load(QUrl(QStringLiteral("qrc:/qml/Main.qml")));
    QVERIFY(!engine.rootObjects().isEmpty());
    auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
    QQuickItem *item = nullptr;
    QTRY_VERIFY_WITH_TIMEOUT((item = findVisualItem(window->contentItem(), QStringLiteral("imageLayer"))) && item->property("status").toInt() == 1, 3000);
    QTest::qWait(100);
    const QColor color = window->grabWindow().pixelColor(item->mapToScene(QPointF(item->width() / 2, item->height() / 2)).toPoint());
    QVERIFY2(color.red() > color.green() + 80, "SVG 素材未显示其矢量内容");
}

void UiTests::assetLibraryKeepsImportedAndCreatedAssets() {
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    QImage image(40, 20, QImage::Format_RGB32);
    image.fill(Qt::magenta);
    const QString imagePath = directory.filePath(QStringLiteral("example.png"));
    QVERIFY(image.save(imagePath));
    QFile svg(directory.filePath(QStringLiteral("example.svg")));
    QVERIFY(svg.open(QIODevice::WriteOnly));
    QVERIFY(svg.write("<svg xmlns='http://www.w3.org/2000/svg' width='30' height='20'>"
                      "<rect width='30' height='20' fill='red'/></svg>") > 0);
    svg.close();

    EditorController editor(nullptr, directory.path());
    EditorEngine engine;
    engine.rootContext()->setContextProperty(QStringLiteral("editor"), &editor);
    engine.load(QUrl(QStringLiteral("qrc:/qml/Main.qml")));
    QVERIFY(!engine.rootObjects().isEmpty());
    auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
    QVERIFY(window);
    auto *library = window->findChild<QQuickItem *>(QStringLiteral("assetLibrary"));
    QVERIFY(library);
    auto *title = library->findChild<QObject *>(QStringLiteral("assetLibraryTitle"));
    QVERIFY(title);
    QCOMPARE(title->property("text").toString(), QStringLiteral("素材库"));
    auto *list = library->findChild<QQuickItem *>(QStringLiteral("assetLibraryList"));
    auto *tools = window->findChild<QQuickItem *>(QStringLiteral("toolRail"));
    QVERIFY(list && tools);
    QCOMPARE(list->property("count").toInt(), 0);
    QVERIFY(!library->findChild<QObject *>(QStringLiteral("importImage")));
    QVERIFY(tools->findChild<QObject *>(QStringLiteral("importImage")));
    QVERIFY(tools->findChild<QObject *>(QStringLiteral("importSvg")));
    QVERIFY(!window->findChild<QObject *>(QStringLiteral("assetCreationBar")));

    const QUrl imageUrl = QUrl::fromLocalFile(imagePath);
    QVERIFY(editor.addImage(imageUrl));
    editor.removeSelected();
    QVERIFY(editor.addImage(imageUrl));
    editor.removeSelected();
    QVERIFY(editor.addSvg(QUrl::fromLocalFile(svg.fileName())));
    editor.removeSelected();
    QVERIFY(editor.createShapeAt(QStringLiteral("rectangle"), 12, 34, 100, 80));
    editor.removeSelected();
    QCOMPARE(editor.layers().size(), 0);
    QTRY_COMPARE(list->property("count").toInt(), 3);

    const QUrl project = QUrl::fromLocalFile(directory.filePath(QStringLiteral("assets.luma")));
    QVERIFY(editor.saveAs(project));
    editor.newProject();
    QTRY_COMPARE(list->property("count").toInt(), 0);
    QVERIFY(editor.openProject(project));
    QTRY_COMPARE(list->property("count").toInt(), 3);
    auto *add = findVisualItem(list, QStringLiteral("addLibraryAsset_0"));
    QVERIFY(add);
    QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier,
                      add->mapToScene(QPointF(add->width() / 2, add->height() / 2)).toPoint());
    QTRY_COMPARE(editor.layers().size(), 1);
    QCOMPARE(editor.layers().first().toMap().value("sourceUrl").toUrl(), imageUrl);
    QCOMPARE(list->property("count").toInt(), 3);
    editor.undo();
    QCOMPARE(editor.layers().size(), 0);
    QCOMPARE(list->property("count").toInt(), 3);
}

void UiTests::removingLibraryAssetRemovesItsLayersButKeepsFile() {
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    QImage image(40, 20, QImage::Format_RGB32);
    image.fill(Qt::magenta);
    const QString imagePath = directory.filePath(QStringLiteral("used.png"));
    QVERIFY(image.save(imagePath));
    EditorController editor(nullptr, directory.path());
    QVERIFY(editor.addImage(QUrl::fromLocalFile(imagePath)));
    const QString originalId = editor.selectedId();
    const QString assetId = editor.assets().first().toMap().value("id").toString();
    QVERIFY(editor.addAssetToTimeline(assetId, 30));
    editor.selectLayer(originalId);
    editor.seekFrame(45);
    QVERIFY(editor.splitSelectedLayer());
    editor.addShape(QStringLiteral("rectangle"));
    const auto remaining = editor.layers().last();
    const QUrl project = QUrl::fromLocalFile(directory.filePath(QStringLiteral("deleted-asset.luma")));
    QVERIFY(editor.saveAs(project));
    QVERIFY(editor.openProject(project));
    const auto layers = editor.layers();
    QCOMPARE(layers.size(), 4);

    EditorEngine engine;
    engine.rootContext()->setContextProperty(QStringLiteral("editor"), &editor);
    engine.load(QUrl(QStringLiteral("qrc:/qml/Main.qml")));
    QVERIFY(!engine.rootObjects().isEmpty());
    auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
    QVERIFY(QTest::qWaitForWindowExposed(window));
    auto *list = findVisualItem(window->contentItem(), QStringLiteral("assetLibraryList"));
    QVERIFY(list);
    const auto click = [window](QQuickItem *item) {
        const QPointF localCenter(item->width() / 2, item->height() / 2);
        QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier, item->mapToScene(localCenter).toPoint());
    };
    auto *menuButton = findVisualItem(list, QStringLiteral("libraryAssetMenu_0"));
    QVERIFY(menuButton);
    click(menuButton);
    auto *remove = findVisualItem(window->contentItem(), QStringLiteral("removeLibraryAsset_0"));
    QVERIFY(remove && remove->isVisible());
    click(remove);
    QTRY_COMPARE(list->property("count").toInt(), 1);
    QCOMPARE(editor.layers(), QVariantList{remaining});
    const auto *canvasImage = findVisualItem(window->contentItem(), QStringLiteral("imageLayer"));
    QVERIFY(!canvasImage || !canvasImage->isVisible());
    QVERIFY(QFile::exists(imagePath));

    editor.undo();
    QTRY_COMPARE(list->property("count").toInt(), 2);
    QCOMPARE(editor.layers(), layers);
    editor.redo();
    QTRY_COMPARE(list->property("count").toInt(), 1);
    QCOMPARE(editor.layers(), QVariantList{remaining});

    QVERIFY(editor.saveAs(project));
    QVERIFY(editor.openProject(project));
    QCOMPARE(editor.layers(), QVariantList{remaining});
    QCOMPARE(editor.assets().size(), 1);
}

void UiTests::assetLibraryDragsToCanvasAndTimeline() {
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    QImage image(40, 20, QImage::Format_RGB32);
    image.fill(Qt::magenta);
    const QString imagePath = directory.filePath(QStringLiteral("drag.png"));
    QVERIFY(image.save(imagePath));
    EditorController editor(nullptr, directory.path());
    QVERIFY(editor.addImage(QUrl::fromLocalFile(imagePath)));
    editor.removeSelected();
    editor.addCamera();
    const QString camera = editor.selectedId();
    editor.moveLayer(camera, 1150, 470);

    EditorEngine engine;
    engine.rootContext()->setContextProperty(QStringLiteral("editor"), &editor);
    engine.load(QUrl(QStringLiteral("qrc:/qml/Main.qml")));
    QVERIFY(!engine.rootObjects().isEmpty());
    auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
    QVERIFY(QTest::qWaitForWindowExposed(window));
    auto *source = findVisualItem(window->contentItem(), QStringLiteral("dragLibraryAsset_0"));
    auto *canvas = findVisualItem(window->contentItem(), QStringLiteral("canvasAssetDrop"));
    auto *timeline = findVisualItem(window->contentItem(), QStringLiteral("timelineAssetDrop"));
    QVERIFY(source && canvas && timeline);
    zoomAndPanCanvas(window, canvas);
    const QPoint from = source->mapToScene(QPointF(24, source->height() / 2)).toPoint();
    const auto drag = [window, from](const QPoint &to) {
        QTest::mousePress(window, Qt::LeftButton, Qt::NoModifier, from);
        QTest::mouseMove(window, from + QPoint(16, 0), 20);
        QTest::mouseMove(window, to, 20);
        QTest::mouseRelease(window, Qt::LeftButton, Qt::NoModifier, to);
    };

    const QPoint canvasPoint = canvas->mapToScene(QPointF(canvas->width() * 0.28, canvas->height() * 0.66)).toPoint();
    drag(canvasPoint);
    QTRY_COMPARE(editor.layers().size(), 2);
    const auto canvasLayer = editor.projectedLayer(editor.selectedId(), editor.currentFrame());
    const QPointF local = canvas->mapFromScene(canvasPoint);
    QVERIFY(qAbs(canvasLayer.value("x").toDouble() - local.x() / canvas->width() * editor.projectWidth()) < 3);
    QVERIFY(qAbs(canvasLayer.value("y").toDouble() - local.y() / canvas->height() * editor.projectHeight()) < 3);
    editor.undo();
    QCOMPARE(editor.layers().size(), 1);
    editor.selectLayer(camera);
    editor.removeSelected();
    QCOMPARE(editor.layers().size(), 0);

    // Rounding this fractional timestamp up would hide the clip on its first frame.
    const QPoint timelinePoint = timeline->mapToScene(QPointF(timeline->width() * 47 / 150, timeline->height() * 0.75)).toPoint();
    drag(timelinePoint);
    QTRY_COMPARE(editor.layers().size(), 1);
    const auto timelineLayer = editor.layers().last().toMap();
    QCOMPARE(timelineLayer.value("startMs").toInt(), 1566);
    const QString id = timelineLayer.value("id").toString();
    QCOMPARE(editor.projectedLayer(id, 46).value("visible").toBool(), false);
    QCOMPARE(editor.projectedLayer(id, 47).value("visible").toBool(), true);
    QCOMPARE(editor.assets().size(), 1);
    editor.undo();
    QCOMPARE(editor.layers().size(), 0);
    drag(QPoint(16, window->height() - 12));
    QCOMPARE(editor.layers().size(), 0);
}

void UiTests::brushSelectionAndLocalEraserSurviveReopen() {
    QTemporaryDir directory;
    EditorController editor(nullptr, directory.path());
    QVERIFY(editor.configureProject(480, 320, 30, 2000));
    editor.setBrushWidth(24);
    editor.setDrawingColor(QColor("#df3322"));
    VideoExporter exporter(editor);
    EditorEngine engine;
    engine.rootContext()->setContextProperty("editor", &editor);
    engine.rootContext()->setContextProperty("videoExport", &exporter);
    engine.load(QUrl("qrc:/qml/Main.qml"));
    auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().value(0));
    QVERIFY(window && QTest::qWaitForWindowExposed(window));
    auto *canvas = findVisualItem(window->contentItem(), "compositeCanvas");
    QVERIFY(canvas);
    const auto point = [canvas](double x, double y) {
        return canvas->mapToScene({canvas->width() * x / 480, canvas->height() * y / 320}).toPoint();
    };
    const auto drag = [window, &point](QPoint from, QPoint to) {
        QTest::mousePress(window, Qt::LeftButton, Qt::NoModifier, point(from.x(), from.y()));
        QTest::mouseMove(window, point(to.x(), to.y()), 20);
        QTest::mouseRelease(window, Qt::LeftButton, Qt::NoModifier, point(to.x(), to.y()));
    };
    auto color = [canvas](int x, int y) {
        const auto capture = canvas->grabToImage(QSize(480, 320));
        if (!capture) return QColor();
        QSignalSpy ready(capture.data(), &QQuickItemGrabResult::ready);
        if (!ready.wait(2000)) return QColor();
        const auto grab = capture->image();
        const QPoint at(x * grab.width() / 480, y * grab.height() / 320);
        return grab.valid(at) ? grab.pixelColor(at) : QColor();
    };
    auto isPaint = [&color](int x) {
        const auto pixel = color(x, 160);
        return pixel.isValid() && pixel.red() > pixel.green() + 70;
    };
    QVERIFY(window->setProperty("activeTool", "selectRect"));
    drag({120, 90}, {360, 230});
    QVERIFY(window->setProperty("activeTool", "brush"));
    drag({60, 160}, {420, 160});
    QCOMPARE(editor.layers().size(), 1);
    QTRY_VERIFY(isPaint(160) && isPaint(320));
    QVERIFY(!isPaint(80) && !isPaint(400));
    const QString stroke = editor.selectedId();
    const QColor background = color(160, 190);
    QVERIFY(background.isValid());
    const QVariantList leftMask{QVariantMap{{"x", 130}, {"y", 110}}, QVariantMap{{"x", 260}, {"y", 110}},
                                QVariantMap{{"x", 260}, {"y", 210}}, QVariantMap{{"x", 130}, {"y", 210}}};
    QVERIFY(editor.setLayerMask(stroke, leftMask));
    QTRY_VERIFY(isPaint(160) && !isPaint(320));
    QCOMPARE(color(160, 190), background);
    QVERIFY(editor.clearLayerMask(stroke)); // A later layer mask may not restore paint outside the original selection.
    QTRY_VERIFY(isPaint(160) && isPaint(320));
    QVERIFY(!isPaint(80) && !isPaint(400));
    QVERIFY(editor.togglePropertyKey(stroke, "position", 3));
    QVERIFY(window->setProperty("activeTool", "localEraser"));
    drag({240, 120}, {240, 200});
    QTRY_VERIFY(!isPaint(240) && isPaint(160) && isPaint(320));
    QCOMPARE(editor.layers().size(), 1);
    QVERIFY(editor.hasPropertyKey(stroke, "position", 3));
    editor.undo();
    QTRY_VERIFY(isPaint(240));
    editor.redo();
    QTRY_VERIFY(!isPaint(240));
    const auto file = QUrl::fromLocalFile(directory.filePath("paint.luma"));
    QVERIFY(editor.saveAs(file));
    editor.newProject();
    QVERIFY(editor.openProject(file));
    QVERIFY(editor.hasPropertyKey(stroke, "position", 3));
    QTRY_VERIFY(!isPaint(240) && isPaint(160) && isPaint(320));
    QVERIFY(!isPaint(80) && !isPaint(400));

    editor.selectLayer(stroke);
    QVERIFY(window->setProperty("activeTool", "selectRect"));
    drag({140, 130}, {260, 190});
    QVERIFY(window->setProperty("activeTool", "localEraser"));
    editor.setBrushWidth(12);
    const auto cut = point(170, 160);
    QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier, cut);
    QTRY_VERIFY(!isPaint(170));
    const auto rim = color(170, 151);
    QVERIFY(rim.isValid() && rim.red() > rim.green() + 70);
    QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier, point(320, 160));
    QVERIFY(isPaint(320)); // Outside the active selection.
    editor.undo();
    QTRY_VERIFY(isPaint(170) && !isPaint(240));

    const auto ffmpeg = QStandardPaths::findExecutable("ffmpeg");
    if (ffmpeg.isEmpty()) return;
    const auto movie = directory.filePath("paint.mp4");
    QSignalSpy finished(&exporter, &VideoExporter::completed);
    QVERIFY(exporter.start(canvas, QUrl::fromLocalFile(movie), 480, 320, 1, 1, "cpu"));
    QTRY_COMPARE_WITH_TIMEOUT(finished.size(), 1, 15000);
    QVERIFY2(finished.first().first().toBool(), qPrintable(exporter.status()));
    QProcess read;
    read.start(ffmpeg, {"-v", "error", "-i", movie, "-frames:v", "1", "-pix_fmt", "rgb24",
                        "-f", "rawvideo", "pipe:1"});
    QVERIFY(read.waitForFinished(10000));
    QCOMPARE(read.exitCode(), 0);
    const auto frame = read.readAllStandardOutput();
    QCOMPARE(frame.size(), 480 * 320 * 3);
    auto encodedPaint = [&](int x) {
        const int pixel = (160 * 480 + x) * 3;
        return uchar(frame[pixel]) > uchar(frame[pixel + 1]) + 70;
    };
    QVERIFY(encodedPaint(170) && encodedPaint(320));
    QVERIFY(!encodedPaint(80) && !encodedPaint(240) && !encodedPaint(400));
}

void UiTests::selectedRegionCanBecomeLayerMask() {
    EditorController editor;
    editor.addShape(QStringLiteral("rectangle"));
    EditorEngine engine;
    engine.rootContext()->setContextProperty(QStringLiteral("editor"), &editor);
    engine.load(QUrl(QStringLiteral("qrc:/qml/Main.qml")));
    QVERIFY(!engine.rootObjects().isEmpty());
    QObject *root = engine.rootObjects().first();
    auto *window = qobject_cast<QQuickWindow *>(root);
    QVERIFY(root->setProperty("activeTool", QStringLiteral("selectRect")));
    zoomAndPanCanvas(window, findVisualItem(window->contentItem(), "compositeCanvas"));
    QQuickItem *overlay = nullptr;
    QTRY_VERIFY_WITH_TIMEOUT((overlay = findVisualItem(window->contentItem(), QStringLiteral("selectionOverlay"))) && overlay->isVisible(), 1000);
    const auto point = [overlay](int x, int y) { return overlay->mapToScene(QPointF(x, y)).toPoint(); };
    QTest::mousePress(window, Qt::LeftButton, Qt::NoModifier, point(250, 120));
    QTest::mouseMove(window, point(390, 300), 20);
    QTest::mouseRelease(window, Qt::LeftButton, Qt::NoModifier, point(390, 300));
    QObject *apply = root->findChild<QObject *>(QStringLiteral("applySelectionMask"));
    QVERIFY(apply && apply->property("visible").toBool());
    QVERIFY(QMetaObject::invokeMethod(apply, "clicked"));
    QCOMPARE(editor.layers().first().toMap().value("maskPoints").toList().size(), 4);
    editor.newProject();
    QVERIFY(overlay->property("selection").isNull());
    QVERIFY(!apply->property("visible").toBool());
}

void UiTests::selectionMaskFollowsOnlyItsClipOnASharedTrack() {
    QTemporaryDir directory;
    EditorController editor(nullptr, directory.path());
    editor.addShape("rectangle");
    const auto masked = editor.selectedId();
    QVERIFY(editor.setLayerTiming(masked, 0, 1000));
    const QVariantList mask{QVariantMap{{"x", 850}, {"y", 460}}, QVariantMap{{"x", 1050}, {"y", 460}},
        QVariantMap{{"x", 1050}, {"y", 620}}, QVariantMap{{"x", 850}, {"y", 620}}};
    QVERIFY(editor.setLayerMask(masked, mask));
    editor.addShape("ellipse");
    const auto unmasked = editor.selectedId();
    QVERIFY(editor.setLayerTiming(unmasked, 1800, 2900));
    QVERIFY(editor.moveClipToTrack(unmasked, masked, 1000));
    QCOMPARE(editor.timelineRows().size(), 1);
    editor.seekFrame(36);

    EditorEngine engine;
    engine.rootContext()->setContextProperty("editor", &editor);
    engine.load(QUrl("qrc:/qml/Main.qml"));
    auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().value(0));
    QVERIFY(window && QTest::qWaitForWindowExposed(window));
    const auto visual = [window](const QString &name) { return findVisualItem(window->contentItem(), name); };
    const auto clickRight = [window](QQuickItem *item) {
        QTest::mouseClick(window, Qt::RightButton, Qt::NoModifier,
                          item->mapToScene({item->width() / 2, item->height() / 2}).toPoint());
    };
    auto *first = visual("timelineClipItem_" + masked);
    auto *second = visual("timelineClipItem_" + unmasked);
    QVERIFY(first && second);
    auto *firstIcon = findVisualItem(first, "clipSelectionMaskMarker");
    auto *secondIcon = findVisualItem(second, "clipSelectionMaskMarker");
    QVERIFY(firstIcon && secondIcon);
    QVERIFY(firstIcon->isVisible() && !secondIcon->isVisible());
    QVERIFY(!visual("clearLayerMask"));
    auto *status = visual("clipMaskStatus");
    auto *remove = visual("clearClipMask");
    QVERIFY(status && remove && !remove->isVisible());
    QCOMPARE(status->property("text").toString(), QStringLiteral("未应用"));
    auto *trackName = visual("timelineLayerName");
    QVERIFY(trackName);
    clickRight(trackName);
    QObject *menu = nullptr;
    QTRY_VERIFY((menu = window->findChild<QObject *>("timelineLayerMenu")) && menu->property("visible").toBool());
    QCOMPARE(editor.selectedIds().size(), 2);
    auto *compositing = visual("clipCompositingMenuTrigger");
    auto *timing = visual("clipTimingMenuTrigger");
    QVERIFY(compositing && timing);
    QVERIFY(!compositing->isVisible() && !timing->isVisible());
    QCOMPARE(compositing->height(), 0.);
    QTest::keyClick(window, Qt::Key_Escape);
    QTRY_VERIFY(!menu->property("visible").toBool());

    auto *firstClip = findVisualItem(first, "timelineClip");
    QVERIFY(firstClip);
    clickRight(firstClip);
    QTRY_COMPARE(menu->property("scope").toString(), QString("clip"));
    QTRY_VERIFY(compositing->isVisible() && timing->isVisible());
    QTest::keyClick(window, Qt::Key_Escape);
    editor.selectLayer(masked);
    QTRY_VERIFY(remove->isVisible() && remove->isEnabled());
    QCOMPARE(status->property("text").toString(), QStringLiteral("已应用"));
    QVERIFY(QMetaObject::invokeMethod(remove, "clicked"));
    QTRY_VERIFY(!firstIcon->isVisible() && !secondIcon->isVisible());
    QCOMPARE(status->property("text").toString(), QStringLiteral("未应用"));
    editor.undo();
    QTRY_VERIFY(firstIcon->isVisible() && !secondIcon->isVisible());
    editor.selectLayer(unmasked);
    auto *expand = visual("toggleAnimationTracks");
    QVERIFY(expand && QMetaObject::invokeMethod(expand, "clicked"));
    QQuickItem *owner = nullptr;
    QTRY_VERIFY((owner = visual("clipKeyframeOwner")) && owner->isVisible());
    QCOMPARE(owner->property("text").toString(), QStringLiteral("片段 · ") + editor.selectedLayerData().toMap().value("name").toString());
}

void UiTests::completeSelectionMaskPreservesOutsideStroke() {
    QTemporaryDir directory;
    EditorController editor(nullptr, directory.path());
    QVERIFY(editor.configureProject(320, 180, 30, 1000));
    editor.addShape("ellipse");
    const auto id = editor.selectedId();
    QVERIFY(editor.setLayerGeometry(id, 160, 90, 80, 80));
    editor.setLayerColor(id, QColor(Qt::red));
    QVERIFY(editor.setLayerStroke(id, QColor(Qt::black), 16));
    EditorEngine engine;
    engine.rootContext()->setContextProperty("editor", &editor);
    engine.load(QUrl("qrc:/qml/Main.qml"));
    auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().value(0));
    QVERIFY(window && QTest::qWaitForWindowExposed(window));
    if (window->rendererInterface()->graphicsApi() == QSGRendererInterface::Software)
        QSKIP("Selection mask preview requires a Qt graphics backend");
    QVERIFY(window->setProperty("activeTool", "selectEllipse"));
    auto *canvas = findVisualItem(window->contentItem(), "compositeCanvas");
    auto *overlay = findVisualItem(window->contentItem(), "selectionOverlay");
    QVERIFY(canvas && overlay);
    const auto capture = [&]() -> QImage {
        const auto frame = canvas->grabToImage(QSize(320, 180));
        if (!frame || !QTest::qWaitFor([&] { return !frame->image().isNull(); }, 3000)) return {};
        return frame->image();
    };
    const auto sample = [](const QImage &image, int x, int y) {
        return image.pixelColor(x * image.width() / 320, y * image.height() / 180);
    };
    const QImage before = capture();
    QVERIFY(!before.isNull());
    QCOMPARE(sample(before, 114, 90), QColor(Qt::black));
    QCOMPARE(sample(before, 160, 90), QColor(Qt::red));
    const auto point = [overlay](int x, int y) {
        return overlay->mapToScene({overlay->width() * x / 320, overlay->height() * y / 180}).toPoint();
    };
    QTest::mousePress(window, Qt::LeftButton, Qt::NoModifier, point(88, 25));
    QTest::mouseMove(window, point(232, 155));
    QTest::mouseRelease(window, Qt::LeftButton, Qt::NoModifier, point(232, 155));
    auto *apply = window->findChild<QObject *>("applySelectionMask");
    QVERIFY(apply && apply->property("enabled").toBool() && QMetaObject::invokeMethod(apply, "clicked"));
    QTest::keyClick(window, Qt::Key_D, Qt::ControlModifier);
    const QImage masked = capture();
    QVERIFY(!masked.isNull());
    QCOMPARE(sample(masked, 114, 90), sample(before, 114, 90));
    QCOMPARE(sample(masked, 160, 44), sample(before, 160, 44));
    QCOMPARE(sample(masked, 160, 90), sample(before, 160, 90));

    const QVariantList half{QVariantMap{{"x", 90}, {"y", 30}}, QVariantMap{{"x", 160}, {"y", 30}},
        QVariantMap{{"x", 160}, {"y", 150}}, QVariantMap{{"x", 90}, {"y", 150}}};
    QVERIFY(editor.setLayerMask(id, half));
    const QImage cropped = capture();
    QVERIFY(!cropped.isNull());
    QCOMPARE(sample(cropped, 114, 90), sample(before, 114, 90));
    QCOMPARE(sample(cropped, 206, 90), sample(before, 225, 90));
}

void UiTests::timelineCanCreateGroup() {
    EditorController editor;
    editor.addShape(QStringLiteral("rectangle"));
    EditorEngine engine;
    engine.rootContext()->setContextProperty(QStringLiteral("editor"), &editor);
    engine.load(QUrl(QStringLiteral("qrc:/qml/Main.qml")));
    QVERIFY(!engine.rootObjects().isEmpty());
    auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
    QQuickItem *label = nullptr;
    QTRY_VERIFY_WITH_TIMEOUT((label = findVisualItem(window->contentItem(), QStringLiteral("timelineLayerName"))), 1000);
    QTest::mouseClick(window, Qt::RightButton, Qt::NoModifier, label->mapToScene(QPointF(label->width() / 2, label->height() / 2)).toPoint());
    QObject *action = nullptr;
    QTRY_VERIFY((action = window->findChild<QObject *>(QStringLiteral("createGroup"))) && action->property("enabled").toBool());
    QVERIFY(action->setProperty("highlighted", true));
    auto *caption = qvariant_cast<QQuickItem *>(action->property("contentItem"));
    auto *background = qvariant_cast<QQuickItem *>(action->property("background"));
    QVERIFY(caption && background);
    const QColor fg = caption->property("color").value<QColor>();
    const QColor bg = background->property("color").value<QColor>();
    QVERIFY2(qGray(fg.rgb()) - qGray(bg.rgb()) > 80, "菜单高亮时文字对比度不足");
    QVERIFY(QMetaObject::invokeMethod(action, "triggered"));
    QCOMPARE(editor.layers().size(), 2);
    QCOMPARE(editor.layers().first().toMap().value("type").toString(), QStringLiteral("group"));
}

void UiTests::groupCoverageStatsAndKeyframeNavigation() {
    QTemporaryDir directory;
    EditorController editor(nullptr, directory.path());
    editor.addShape("rectangle");
    const auto member = editor.selectedId();
    QVERIFY(editor.setLayerTiming(member, 300, 3600));
    QVERIFY(editor.togglePropertyKey(member, "position", 15));
    QVERIFY(editor.togglePropertyKey(member, "depth", 15));
    QVERIFY(editor.togglePropertyKey(member, "depth", 45));
    QVERIFY(editor.setLayerTiming(member, 300, 1300));
    QVERIFY(editor.createGroupForSelected());
    const auto group = editor.selectedId();
    QVERIFY(editor.setGroupCollapsed(group, true));
    editor.addShape("ellipse");
    const auto unrelated = editor.selectedId();
    QVERIFY(editor.togglePropertyKey(unrelated, "rotation", 60));
    editor.selectLayer(group);
    EditorEngine engine;
    engine.rootContext()->setContextProperty("editor", &editor);
    engine.load(QUrl("qrc:/qml/Main.qml"));
    auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().value(0));
    QVERIFY(window && QTest::qWaitForWindowExposed(window));
    const auto item = [window](const char *name) { return findVisualItem(window->contentItem(), name); };
    auto *stats = item("groupTrackCount");
    QVERIFY(stats && stats->isVisible());
    QCOMPARE(stats->property("text").toString(), QStringLiteral("1"));
    QVERIFY(!item("inspectorKey-groupAngle"));
    QQuickItem *bar = nullptr;
    QTRY_VERIFY((bar = item("groupTrackCoverage")) && bar->isVisible());
    QTRY_VERIFY(bar->property("available").toBool());
    const auto capture = bar->grabToImage();
    QVERIFY(capture);
    QTRY_VERIFY(!capture->image().isNull());
    const auto image = capture->image();
    QVERIFY(image.pixelColor(image.width() * 0.15, image.height() / 2).alpha() > 0);
    QCOMPARE(image.pixelColor(image.width() * 0.5, image.height() / 2).alpha(), 0);
    auto *previous = item("previousKeyframeButton");
    auto *next = item("nextKeyframeButton");
    QVERIFY(previous && next && !previous->isEnabled() && next->isEnabled());
    QVERIFY(QMetaObject::invokeMethod(next, "clicked"));
    QCOMPARE(editor.currentFrame(), 15);
    QVERIFY(!next->isEnabled());
    editor.selectLayer("");
    QVERIFY(next->isEnabled() && QMetaObject::invokeMethod(next, "clicked"));
    QCOMPARE(editor.currentFrame(), 60);
    QVERIFY(previous->isEnabled() && QMetaObject::invokeMethod(previous, "clicked"));
    QCOMPARE(editor.currentFrame(), 15);
}

void UiTests::nullBindingPickerAndCanvasControlMoveChild() {
    QTemporaryDir folder;
    EditorController editor(nullptr, folder.path());
    editor.addShape("rectangle");
    const auto child = editor.selectedId();
    EditorEngine engine;
    engine.rootContext()->setContextProperty("editor", &editor);
    engine.load(QUrl("qrc:/qml/Main.qml"));
    auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().value(0));
    QVERIFY(window && QTest::qWaitForWindowExposed(window));
    const auto item = [window](const QString &name) { return findVisualItem(window->contentItem(), name); };
    auto *add = item("addNullObject");
    QVERIFY(add && QMetaObject::invokeMethod(add, "clicked"));
    const auto control = editor.selectedId();
    QVERIFY(control != child);
    editor.selectLayer(child);
    auto *picker = item("layerParentPicker");
    QVERIFY(picker && picker->isVisible());
    QCOMPARE(picker->property("count").toInt(), 2);
    QVERIFY(QMetaObject::invokeMethod(picker, "activated", Q_ARG(int, 1)));
    QCOMPARE(editor.layers().first().toMap().value("parentId").toString(), control);
    QTRY_COMPARE(picker->property("currentIndex").toInt(), 1);
    editor.selectLayer(control);
    QQuickItem *marker = nullptr;
    QTRY_VERIFY((marker = item("nullCanvasControl")) && marker->isVisible());
    const auto pos = marker->mapToScene({marker->width() / 2, marker->height() / 2}).toPoint();
    const auto before = editor.projectedLayer(child, 0).value("x").toDouble();
    QTest::mousePress(window, Qt::LeftButton, Qt::NoModifier, pos);
    QTest::mouseMove(window, pos + QPoint(25, 0), 30);
    QTest::mouseRelease(window, Qt::LeftButton, Qt::NoModifier, pos + QPoint(25, 0));
    QTRY_VERIFY(editor.projectedLayer(child, 0).value("x").toDouble() > before + 1);
    editor.undo();
    QCOMPARE(editor.projectedLayer(child, 0).value("x").toDouble(), before);
    editor.selectLayer(child);
    QVERIFY(QMetaObject::invokeMethod(picker, "activated", Q_ARG(int, 0)));
    QVERIFY(editor.layers().first().toMap().value("parentId").toString().isEmpty());
}

void UiTests::toolbarUngroupsOnlyTheActiveGroupAndRespectsLockedSelection() {
    QTemporaryDir directory;
    EditorController editor(nullptr, directory.path());
    editor.addShape("rectangle");
    const auto member = editor.selectedId();
    QVERIFY(editor.createGroupForSelected());
    const auto group = editor.selectedId();
    editor.addShape("ellipse");
    const auto outside = editor.selectedId();
    EditorEngine engine;
    engine.rootContext()->setContextProperty("editor", &editor);
    engine.load(QUrl("qrc:/qml/Main.qml"));
    QVERIFY(!engine.rootObjects().isEmpty());
    auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
    QVERIFY(QTest::qWaitForWindowExposed(window));
    auto *button = findVisualItem(window->contentItem(), "removeLayerAction");
    QVERIFY(button);
    const auto click = [&] {
        QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier,
                          button->mapToScene({button->width() / 2, button->height() / 2}).toPoint());
    };
    editor.toggleLock(group);
    editor.selectLayer(member);
    editor.selectLayerRow(outside, true, false);
    QCOMPARE(editor.selectedId(), outside);
    QTRY_VERIFY(!button->isEnabled());
    QCOMPARE(button->property("text").toString(), QStringLiteral("删除所选"));
    click();
    QTest::keyClick(window, Qt::Key_Delete);
    QCOMPARE(editor.layers().size(), 3);

    editor.toggleLock(group);
    QTRY_VERIFY(button->isEnabled());
    click();
    QTRY_COMPARE(editor.layers().size(), 1);
    QCOMPARE(editor.layers().first().toMap().value("id").toString(), group);
    editor.undo();
    QCOMPARE(editor.layers().size(), 3);
    editor.selectLayer(outside);
    editor.selectLayerRow(group, true, false);
    QTRY_COMPARE(button->property("text").toString(), QStringLiteral("解散组"));
    click();
    QTRY_COMPARE(editor.layers().size(), 2);
    QCOMPARE(editor.layers().first().toMap().value("id").toString(), member);
    QVERIFY(editor.layers().first().toMap().value("groupId").toString().isEmpty());
    QCOMPARE(editor.layers().last().toMap().value("id").toString(), outside);
}

void UiTests::timelineSelectsRenamesAndGroupsLayers() {
    QTemporaryDir directory;
    EditorController editor(nullptr, directory.path());
    QStringList ids;
    for (int i = 0; i < 3; ++i) {
        editor.addShape("rectangle");
        ids.append(editor.selectedId());
    }
    EditorEngine engine;
    engine.rootContext()->setContextProperty("editor", &editor);
    engine.load(QUrl("qrc:/qml/Main.qml"));
    QVERIFY(!engine.rootObjects().isEmpty());
    auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
    QVERIFY(QTest::qWaitForWindowExposed(window));
    auto row = [window](const QString &id) { return findVisualItem(window->contentItem(), "timelineRow_" + id); };
    auto center = [](QQuickItem *item) { return item->mapToScene({item->width() / 2, item->height() / 2}).toPoint(); };
    auto click = [&](int index, Qt::KeyboardModifiers mods = Qt::NoModifier, Qt::MouseButton button = Qt::LeftButton) {
        auto *name = findVisualItem(row(ids[index]), "timelineLayerName");
        QVERIFY(name);
        QTest::mouseClick(window, button, mods, center(name));
    };
    QTRY_VERIFY(row(ids.last()));
    click(0);
    click(2, Qt::ShiftModifier);
    QCOMPARE(editor.selectedIds().size(), 3);
    click(1, Qt::ControlModifier);
    QCOMPARE(editor.selectedIds().size(), 2);
    QVERIFY(!editor.selectedIds().contains(ids[1]));
    for (const int index : {2, 1}) {
        click(index, Qt::NoModifier, Qt::RightButton);
        QObject *menu = nullptr;
        QTRY_VERIFY((menu = window->findChild<QObject *>("timelineLayerMenu")) && menu->property("visible").toBool());
        QCOMPARE(editor.selectedIds().size(), index == 2 ? 2 : 1);
        QTest::keyClick(window, Qt::Key_Escape);
        QTRY_VERIFY(!menu->property("visible").toBool());
    }
    QCOMPARE(editor.selectedId(), ids[1]);
    QTest::keyClick(window, Qt::Key_F2);
    QQuickItem *field = nullptr;
    QTRY_VERIFY((field = findVisualItem(window->contentItem(), "layerRenameInput")) && field->hasActiveFocus());
    QTest::keyClick(window, Qt::Key_Delete);
    QTest::keyClick(window, Qt::Key_J, Qt::ControlModifier);
    QTest::keyClick(window, Qt::Key_G, Qt::ControlModifier);
    QCOMPARE(editor.layers().size(), 3);
    QTest::keyClick(window, 'n');
    QTest::keyClick(window, 'e');
    QTest::keyClick(window, 'w');
    QTest::keyClick(window, Qt::Key_Return);
    QTRY_COMPARE(editor.timelineRows().at(1).toMap().value("name").toString(), QStringLiteral("new"));
    QCOMPARE(editor.layers().at(1).toMap().value("name").toString(), QStringLiteral("矩形 2"));

    click(0);
    click(1, Qt::ControlModifier);
    QTest::keyClick(window, Qt::Key_G, Qt::ControlModifier);
    QTRY_COMPARE(editor.layers().size(), 4);
    auto *list = findVisualItem(window->contentItem(), "timelineLayerList");
    QVERIFY(list);
    QTRY_COMPARE(list->property("count").toInt(), 4);
    QCOMPARE(editor.timelineRows().at(1).toMap().value("type").toString(), QString("group"));
    QQuickItem *fold = nullptr;
    QTRY_VERIFY((fold = findVisualItem(window->contentItem(), "toggleGroupCollapsed")));
    QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier, center(fold));
    QTRY_COMPARE(list->property("count").toInt(), 2);
    QVERIFY(editor.projectedLayer(ids[0], 0).value("visible").toBool());
    QVERIFY(editor.projectedLayer(ids[1], 0).value("visible").toBool());
    QTRY_VERIFY((fold = findVisualItem(window->contentItem(), "toggleGroupCollapsed")));
    QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier, center(fold));
    QTRY_COMPARE(list->property("count").toInt(), 4);
    click(0);
    QTest::keyClick(window, Qt::Key_J, Qt::ControlModifier);
    QTRY_COMPARE(editor.layers().size(), 5);
    QVERIFY(!ids.contains(editor.selectedId()));
}

void UiTests::timelineDragsSelectedRowsTogether() {
    QTemporaryDir directory;
    EditorController editor(nullptr, directory.path());
    QStringList ids;
    for (int i = 0; i < 3; ++i) {
        editor.addShape("rectangle");
        ids.append(editor.selectedId());
    }
    EditorEngine engine;
    engine.rootContext()->setContextProperty("editor", &editor);
    engine.load(QUrl("qrc:/qml/Main.qml"));
    QVERIFY(!engine.rootObjects().isEmpty());
    auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
    QVERIFY(QTest::qWaitForWindowExposed(window));
    const auto point = [window, &ids](int index, qreal y) {
        auto *row = findVisualItem(window->contentItem(), "timelineRow_" + ids[index]);
        auto *header = findVisualItem(row, "timelineLayerColumn");
        return header ? header->mapToScene({header->width() - 30, header->height() * y}).toPoint() : QPoint();
    };
    QTRY_VERIFY(!point(2, 0.2).isNull());
    const auto start = point(0, 0.5), end = point(2, 0.2);
    QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier, start);
    QTest::mouseClick(window, Qt::LeftButton, Qt::ControlModifier, point(1, 0.5));
    QCOMPARE(editor.selectedIds().size(), 2);
    auto *cue = findVisualItem(window->contentItem(), "layerInsertionLine");
    QVERIFY(cue);
    const auto before = editor.layers();
    for (bool cancel : {true, false}) {
        QTest::mousePress(window, Qt::LeftButton, Qt::NoModifier, start);
        QTest::mouseMove(window, end, 20);
        QTRY_VERIFY(cue->isVisible());
        if (cancel) QTest::keyClick(window, Qt::Key_Escape);
        QTest::mouseRelease(window, Qt::LeftButton, Qt::NoModifier, end);
        QTRY_VERIFY(!cue->isVisible());
        if (cancel) QCOMPARE(editor.layers(), before);
    }
    const auto layers = editor.layers();
    QCOMPARE(layers.at(0).toMap().value("id").toString(), ids[2]);
    QCOMPARE(layers.at(1).toMap().value("id").toString(), ids[0]);
    QCOMPARE(layers.at(2).toMap().value("id").toString(), ids[1]);
    QCOMPARE(editor.selectedIds().size(), 2);
    QTest::keyClick(window, Qt::Key_Z, Qt::ControlModifier);
    QTRY_COMPARE(editor.layers(), before);
}

void UiTests::timelineHeaderSelectsWithFivePixelInsets() {
    EditorController editor;
    editor.addShape(QStringLiteral("rectangle"));
    const QString first = editor.selectedId();
    editor.addShape(QStringLiteral("ellipse"));
    const QString second = editor.selectedId();

    EditorEngine engine;
    engine.rootContext()->setContextProperty(QStringLiteral("editor"), &editor);
    engine.load(QUrl(QStringLiteral("qrc:/qml/Main.qml")));
    QVERIFY(!engine.rootObjects().isEmpty());
    auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
    QVERIFY(QTest::qWaitForWindowExposed(window));
    auto *header = findVisualItem(window->contentItem(), QStringLiteral("timelineLayerColumn"));
    QVERIFY(header);
    const QPoint origin = header->mapToScene(QPointF()).toPoint();
    const auto hit = [window, origin](int y) {
        QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier, origin + QPoint(205, y));
    };
    const int height = qRound(header->height());

    editor.selectLayer(first);
    hit(4);
    QCOMPARE(editor.selectedId(), first);
    hit(5);
    QTRY_COMPARE(editor.selectedId(), second);
    editor.selectLayer(first);
    hit(height - 5);
    QCOMPARE(editor.selectedId(), first);
    hit(height - 6);
    QTRY_COMPARE(editor.selectedId(), second);

    editor.selectLayer(first);
    auto *lock = findVisualItem(window->contentItem(), QStringLiteral("layerLock"));
    QVERIFY(lock);
    const auto lockTop = lock->mapToScene(QPointF(lock->width() / 2, 0)).toPoint();
    QCOMPARE(lockTop.y(), origin.y() + 5);
    QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier, lockTop);
    QVERIFY(editor.layers().last().toMap().value("ownLocked").toBool());
    QCOMPARE(editor.selectedId(), first);
}

void UiTests::editingControlsAreLargeEnoughToSeeAndClick() {
    EditorController editor;
    editor.addShape(QStringLiteral("rectangle"));
    editor.addPositionKeyframe();
    EditorEngine engine;
    engine.rootContext()->setContextProperty(QStringLiteral("editor"), &editor);
    engine.load(QUrl(QStringLiteral("qrc:/qml/Main.qml")));
    QVERIFY(!engine.rootObjects().isEmpty());
    auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
    for (const QString &name : {QStringLiteral("layerVisibility"), QStringLiteral("layerLock"), QStringLiteral("addPositionKeyframe"), QStringLiteral("playButton")}) {
        QQuickItem *item = nullptr;
        QTRY_VERIFY_WITH_TIMEOUT((item = findVisualItem(window->contentItem(), name)), 1000);
        QVERIFY2(item->width() >= 40 && item->height() >= 40, qPrintable(name + QStringLiteral(" 点击区域过小")));
    }
    QQuickItem *marker = nullptr, *corner = nullptr;
    QTRY_VERIFY_WITH_TIMEOUT((marker = findVisualItem(window->contentItem(), QStringLiteral("timelineKeyframe"))), 1000);
    QTRY_VERIFY_WITH_TIMEOUT((corner = findVisualItem(window->contentItem(), QStringLiteral("transformCorner"))), 1000);
    QVERIFY(marker->width() >= 12 && marker->height() >= 12);
    QVERIFY(corner->width() >= 14 && corner->height() >= 14);
}

void UiTests::transformHandlesResizeAndRotate() {
    EditorController editor;
    editor.addShape(QStringLiteral("rectangle"));
    EditorEngine engine;
    engine.rootContext()->setContextProperty(QStringLiteral("editor"), &editor);
    engine.load(QUrl(QStringLiteral("qrc:/qml/Main.qml")));
    QVERIFY(!engine.rootObjects().isEmpty());
    auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
    QQuickItem *corner = nullptr;
    QTRY_VERIFY_WITH_TIMEOUT((corner = findVisualItem(window->contentItem(), QStringLiteral("transformCorner"))) && corner->isVisible(), 1000);
    const QPoint start = corner->mapToScene(QPointF(corner->width() / 2, corner->height() / 2)).toPoint();
    QTest::mousePress(window, Qt::LeftButton, Qt::NoModifier, start);
    QTest::mouseMove(window, start + QPoint(-25, -20), 30);
    QTest::mouseRelease(window, Qt::LeftButton, Qt::NoModifier, start + QPoint(-25, -20));
    QVERIFY2(editor.layers().first().toMap().value("width").toDouble() > 400, "拖动角点没有缩放图层");
    QQuickItem *shape = nullptr, *handle = nullptr;
    QTRY_VERIFY_WITH_TIMEOUT((shape = findVisualItem(window->contentItem(), QStringLiteral("canvasShape"))), 1000);
    QTRY_VERIFY_WITH_TIMEOUT((handle = findVisualItem(window->contentItem(), QStringLiteral("rotationHandle"))) && handle->isVisible(), 1000);
    const QPoint center = shape->mapToScene(QPointF(shape->width() / 2, shape->height() / 2)).toPoint();
    const QPoint rotateStart = handle->mapToScene(QPointF(handle->width() / 2, handle->height() / 2)).toPoint();
    const int radius = center.y() - rotateStart.y();
    QTest::mousePress(window, Qt::LeftButton, Qt::NoModifier, rotateStart);
    QTest::mouseMove(window, center + QPoint(radius, 0), 30);
    QTest::mouseRelease(window, Qt::LeftButton, Qt::NoModifier, center + QPoint(radius, 0));
    QVERIFY2(qAbs(editor.layers().first().toMap().value("rotation").toDouble()) > 45, "拖动外侧手柄没有旋转图层");
}

void UiTests::easingControlEditsSelectedPositionKey() {
    EditorController editor;
    editor.addShape(QStringLiteral("rectangle"));
    const QString id = editor.selectedId();
    editor.addPositionKeyframe();
    editor.seekFrame(90);
    editor.moveLayer(id, 1560, 540);
    EditorEngine engine;
    engine.rootContext()->setContextProperty(QStringLiteral("editor"), &editor);
    engine.load(QUrl(QStringLiteral("qrc:/qml/Main.qml")));
    QVERIFY(!engine.rootObjects().isEmpty());
    QObject *control = engine.rootObjects().first()->findChild<QObject *>(QStringLiteral("keyframeEasing"));
    QVERIFY(control);
    QVERIFY(control->property("visible").toBool());
    QVERIFY(QMetaObject::invokeMethod(control, "activated", Q_ARG(int, 1)));
    QCOMPARE(editor.positionKeyEasing(id, 90), QStringLiteral("ease-in"));
    QCOMPARE(editor.positionAtFrame(id, 45).value("x").toDouble(), 1110.0);
    editor.seekFrame(45);
    QVERIFY(!control->property("visible").toBool());
}

void UiTests::inspectorOpensEasingOnLaterKey() {
    QTemporaryDir directory;
    EditorController editor(nullptr, directory.path());
    editor.addShape("rectangle");
    const auto id = editor.selectedId();
    QVERIFY(editor.togglePropertyKey(id, "position", 0));
    QVERIFY(editor.togglePropertyKey(id, "position", 53));
    editor.seekFrame(53);
    EditorEngine engine;
    engine.rootContext()->setContextProperty("editor", &editor);
    engine.load(QUrl("qrc:/qml/Main.qml"));
    auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().value(0));
    QVERIFY(window && QTest::qWaitForWindowExposed(window));
    QQuickItem *edit = nullptr;
    for (auto *item : window->findChildren<QQuickItem *>()) {
        if (item->isVisible() && item->property("text") == QStringLiteral("编辑缓动曲线")
            && item->metaObject()->indexOfSignal("clicked()") >= 0) {
            edit = item;
            break;
        }
    }
    QVERIFY(edit && QMetaObject::invokeMethod(edit, "clicked"));
    QObject *dialog = nullptr;
    for (auto *child : window->findChildren<QObject *>()) {
        if (child->property("title") == QStringLiteral("编辑缓动曲线") && child->property("visible").toBool()) {
            dialog = child;
            break;
        }
    }
    QVERIFY2(dialog, "Inspector action did not open an easing dialog for frame 53");
    QCOMPARE(dialog->property("frame").toInt(), 53);
}

void UiTests::easingDialogAddsAndMovesNodes() {
    QTemporaryDir directory;
    EditorController editor(nullptr, directory.path());
    editor.addShape("rectangle");
    const auto id = editor.selectedId();
    QVERIFY(editor.togglePropertyKey(id, "position", 0));
    editor.seekFrame(60);
    const auto original = editor.positionAtFrame(id, 0).value("x").toDouble();
    editor.moveLayer(id, original + 400, 540);
    EditorEngine engine;
    engine.rootContext()->setContextProperty("editor", &editor);
    engine.load(QUrl("qrc:/qml/Main.qml"));
    auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().value(0));
    QVERIFY(window && QTest::qWaitForWindowExposed(window));
    auto *dialog = window->findChild<QObject *>("propertyEasingDialog");
    QVERIFY(dialog && QMetaObject::invokeMethod(dialog, "edit", Q_ARG(QVariant, QVariant(id)),
        Q_ARG(QVariant, QVariant("position")), Q_ARG(QVariant, QVariant(60)), Q_ARG(QVariant, QVariant(-1))));
    QTRY_VERIFY(dialog->property("visible").toBool());
    auto item = [window](const QString &name) { return findVisualItem(window->contentItem(), name); };
    auto center = [](QQuickItem *control) { return control->mapToScene({control->width() / 2, control->height() / 2}).toPoint(); };
    auto *graph = item("easingGraph");
    QVERIFY(graph);
    QVERIFY(dialog->property("width").toReal() >= 700);
    const auto presetHeight = graph->height();
    QQuickItem *add = nullptr;
    QTRY_VERIFY((add = item("addEasingNode")) && add->isVisible() && add->isEnabled());
    QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier, center(add));
    QQuickItem *node = nullptr;
    QTRY_VERIFY((node = item("easingNode1")) && node->isVisible());
    QTRY_VERIFY(graph->height() >= presetHeight + 70);
    const auto subdivided = dialog->property("curve").toString();
    QVERIFY(subdivided.startsWith("bezier-chain:"));
    for (int i = 1; i < 20; ++i) QVERIFY(qAbs(editor.easingProgress(subdivided, i / 20.0) - i / 20.0) < 0.000001);
    auto *remove = item("removeEasingNode");
    QVERIFY(remove && remove->isEnabled());
    QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier, center(remove));
    QTRY_VERIFY(!dialog->property("curve").toString().startsWith("bezier-chain:"));
    QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier, center(add));
    QTRY_VERIFY((node = item("easingNode1")) && node->isVisible());
    const auto from = center(node);
    const auto to = from - QPoint(0, 24);
    QTest::mousePress(window, Qt::LeftButton, Qt::NoModifier, from);
    QTest::mouseMove(window, to, 20);
    QTest::mouseRelease(window, Qt::LeftButton, Qt::NoModifier, to);
    const auto changed = dialog->property("curve").toString();
    QVERIFY(editor.easingProgress(changed, 0.5) > 0.6);
    QCOMPARE(editor.propertyKeyEasing(id, "position", 60), QString("linear"));
    auto *apply = item("applyEasingCurve");
    QVERIFY(apply);
    QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier, center(apply));
    QTRY_VERIFY(!dialog->property("visible").toBool());
    QCOMPARE(editor.propertyKeyEasing(id, "position", 60), changed);
    QVERIFY(editor.positionAtFrame(id, 30).value("x").toDouble() > original + 240);
}

void UiTests::clipCentersAndCombinesPropertyKeys() {
    QTemporaryDir directory;
    EditorController editor(nullptr, directory.path());
    editor.addShape("rectangle");
    const auto id = editor.selectedId();
    QVERIFY(editor.togglePropertyKey(id, "position", 30));
    QVERIFY(editor.togglePropertyKey(id, "depth", 30));
    QVERIFY(editor.togglePropertyKey(id, "depth", 60));
    EditorEngine engine;
    engine.rootContext()->setContextProperty("editor", &editor);
    engine.load(QUrl("qrc:/qml/Main.qml"));
    auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().value(0));
    QVERIFY(window && QTest::qWaitForWindowExposed(window));
    auto *clip = findVisualItem(window->contentItem(), "timelineClip");
    QVERIFY(clip);
    int count = 0;
    QQuickItem *lastKey = nullptr;
    for (auto *item : clip->childItems()) {
        if (item->objectName() != "timelineKeyframe") continue;
        ++count;
        QCOMPARE(item->y() + item->height() / 2, clip->height() / 2);
        if (!lastKey || item->x() > lastKey->x()) lastKey = item;
    }
    QCOMPARE(count, 2);
    QVERIFY(lastKey);
    const auto center = lastKey->mapToScene({lastKey->width() / 2, lastKey->height() / 2}).toPoint();
    QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier, center);
    QCOMPARE(editor.currentFrame(), 60);
}

void UiTests::zoomedRulerTicksLandOnFrames() {
    QTemporaryDir directory;
    EditorController editor(nullptr, directory.path());
    editor.configureProject(640, 480, 24, 5000);
    EditorEngine engine;
    engine.rootContext()->setContextProperty("editor", &editor);
    engine.load(QUrl("qrc:/qml/Main.qml"));
    auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().value(0));
    QVERIFY(window && QTest::qWaitForWindowExposed(window));
    auto *panel = findVisualItem(window->contentItem(), "timelinePanel");
    auto *ruler = findVisualItem(window->contentItem(), "timelineRuler");
    QVERIFY(panel && ruler && ruler->width() > 120);
    QVERIFY(panel->setProperty("range", QPointF(0.2125, 0.3125)));
    int count = 0;
    bool showsFrames = false;
    for (auto *tick : ruler->childItems()) {
        if (!tick->property("tick").isValid()) continue;
        ++count;
        const double frame = (1062.5 + tick->x() / ruler->width() * 500) * 24 / 1000;
        QVERIFY(qAbs(frame - std::round(frame)) < 0.00001);
        for (auto *label : tick->childItems())
            showsFrames |= label->isVisible() && label->property("text").toString().endsWith('f');
    }
    QVERIFY(count > 3);
    QVERIFY(showsFrames);
}

void UiTests::sixtyFpsScrollbarReusesRulerTicks() {
    QTemporaryDir directory;
    EditorController editor(nullptr, directory.path());
    QVERIFY(editor.configureProject(640, 480, 60, 10000));
    EditorEngine engine;
    engine.rootContext()->setContextProperty("editor", &editor);
    engine.load(QUrl("qrc:/qml/Main.qml"));
    auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().value(0));
    QVERIFY(window && QTest::qWaitForWindowExposed(window));
    auto item = [window](const QString &name) { return findVisualItem(window->contentItem(), name); };
    auto *panel = item("timelinePanel");
    auto *ruler = item("timelineRuler");
    auto *thumb = item("timelineScrollThumb");
    QVERIFY(panel && ruler && thumb && ruler->width() > 120);
    const double span = (std::floor(ruler->width() / 20) + 0.5) / 600;
    QVERIFY(panel->setProperty("range", QPointF(0.2, 0.2 + span)));
    QCOMPARE(panel->property("ticksPerLabel").toInt(), 5);
    QList<QPointer<QQuickItem>> ticks;
    for (auto *child : ruler->childItems())
        if (child->property("tick").isValid()) ticks.append(child);
    QVERIFY(ticks.size() > 10);
    const auto origin = thumb->mapToScene({thumb->width() / 2, thumb->height() / 2}).toPoint();
    QTest::mousePress(window, Qt::LeftButton, Qt::NoModifier, origin);
    for (int delta = 1; delta <= 36; ++delta) QTest::mouseMove(window, origin + QPoint(delta, 0), 1);
    QVERIFY(panel->property("range").toPointF().x() > 0.2);
    for (int delta = 32; delta >= -20; delta -= 4) QTest::mouseMove(window, origin + QPoint(delta, 0), 1);
    QTest::mouseRelease(window, Qt::LeftButton, Qt::NoModifier, origin - QPoint(20, 0));
    const auto panned = panel->property("range").toPointF();
    QVERIFY(panned.x() < 0.2);
    QVERIFY(qAbs(panned.y() - panned.x() - span) < 0.000001);
    for (const auto &tick : ticks) QVERIFY2(tick, "Horizontal panning rebuilt the ruler tick delegates");
}

void UiTests::effectTrackDrawsItsEasingCurve() {
    QTemporaryDir directory;
    EditorController editor(nullptr, directory.path());
    editor.addShape("rectangle");
    const auto id = editor.selectedId();
    const auto effect = editor.addLayerEffect(id, "gaussianBlur");
    QVERIFY(!effect.isEmpty());
    const auto radius = QStringLiteral("fx/") + effect + "/radius";
    QVERIFY(editor.togglePropertyKey(id, radius, 15));
    editor.seekFrame(75);
    QVERIFY(editor.editAnimatedProperty(id, radius, 40));
    EditorEngine engine;
    engine.rootContext()->setContextProperty("editor", &editor);
    engine.load(QUrl("qrc:/qml/Main.qml"));
    auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().value(0));
    QVERIFY(window && QTest::qWaitForWindowExposed(window));
    auto item = [window](const QString &name) { return findVisualItem(window->contentItem(), name); };
    auto *expand = item("toggleAnimationTracks");
    QVERIFY(expand && QMetaObject::invokeMethod(expand, "clicked"));
    QQuickItem *curve = nullptr;
    QTRY_VERIFY((curve = item("keyframeCurve-" + radius)) && curve->isVisible());
    auto *list = item("timelineLayerList");
    QVERIFY(list);
    QVERIFY(list->setProperty("contentY", qMax(0.0, list->property("contentHeight").toDouble() - list->height())));
    auto capture = [&]() -> QImage {
        QTest::qWait(50);
        const auto result = curve->grabToImage();
        if (!result) return {};
        QSignalSpy ready(result.get(), &QQuickItemGrabResult::ready);
        return ready.wait(2000) ? result->image() : QImage();
    };
    const auto linear = capture();
    QVERIFY(!linear.isNull());
    int colored = 0;
    for (int x = 0; x < linear.width(); ++x)
        for (int y = 0; y < linear.height(); ++y)
            if (linear.pixelColor(x, y).alpha() > 0) ++colored;
    QVERIFY(colored > 50);
    QVERIFY(editor.setPropertyKeyEasing(id, radius, 75, "cubic-in"));
    QTRY_VERIFY((curve = item("keyframeCurve-" + radius)) && curve->isVisible());
    const auto eased = capture();
    QVERIFY(!eased.isNull());
    QVERIFY(eased != linear);
}

void UiTests::missingMediaToolsPromptsBeforeImport() {
    QTemporaryDir directory;
    const auto path = qgetenv("PATH");
    const auto org = QCoreApplication::organizationName();
    const auto restore = qScopeGuard([&] { qputenv("PATH", path); QCoreApplication::setOrganizationName(org); });
    qputenv("PATH", QFile::encodeName(directory.path()));
    QCoreApplication::setOrganizationName("LumiMotion-Tests-" + QUuid::createUuid().toString(QUuid::WithoutBraces));
    QVERIFY(!MediaTools::available());
    EditorController editor(nullptr, directory.path());
    EditorEngine engine;
    engine.rootContext()->setContextProperty("editor", &editor);
    engine.load(QUrl("qrc:/qml/Main.qml"));
    auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().value(0));
    QVERIFY(window && QTest::qWaitForWindowExposed(window));
    auto *rail = findVisualItem(window->contentItem(), "toolRail");
    QVERIFY(rail);
    const auto media = QUrl::fromLocalFile(QFINDTESTDATA("../test-media/01-motion-sync-30fps.mp4"));
    QVERIFY(!media.isEmpty());
    QVERIFY(QMetaObject::invokeMethod(rail, "importMedia", Q_ARG(QVariant, QVariant(media))));
    auto *dialog = window->findChild<QObject *>("mediaToolsDialog");
    QTRY_VERIFY(dialog && dialog->property("visible").toBool());
    QVERIFY(editor.assets().isEmpty());
    auto *cancel = findVisualItem(window->contentItem(), "cancelMediaToolsInstall");
    QVERIFY(cancel && QMetaObject::invokeMethod(cancel, "clicked"));
    QTRY_VERIFY(!dialog->property("visible").toBool());
    QVERIFY(editor.assets().isEmpty());
    QVERIFY(!QFileInfo::exists(MediaTools::installDirectory()));
}

void UiTests::adobeShortcutsRespectSelectionAndFocus() {
    QTemporaryDir directory;
    EditorController editor(nullptr, directory.path());
    editor.addShape("rectangle");
    EditorEngine engine;
    engine.rootContext()->setContextProperty("editor", &editor);
    engine.load(QUrl("qrc:/qml/Main.qml"));
    auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().value(0));
    QVERIFY(window && QTest::qWaitForWindowExposed(window));
    const auto item = [window](const QString &name) { return findVisualItem(window->contentItem(), name); };
    QTest::keyClick(window, Qt::Key_M);
    QCOMPARE(window->property("activeTool").toString(), QStringLiteral("selectRect"));
    QTest::keyClick(window, Qt::Key_M, Qt::ShiftModifier);
    QCOMPARE(window->property("activeTool").toString(), QStringLiteral("selectEllipse"));
    QTest::keyClick(window, Qt::Key_A, Qt::ControlModifier);
    auto *selection = item("selectionOverlay");
    QVERIFY(selection && selection->isVisible());
    QTest::keyClick(window, Qt::Key_V);
    QTest::keyClick(window, Qt::Key_D, Qt::ControlModifier);
    QVERIFY(!selection->isVisible());
    QCOMPARE(editor.layers().size(), 1);
    QTest::keyClick(window, Qt::Key_J, Qt::ControlModifier);
    QCOMPARE(editor.layers().size(), 2);
    const auto selected = editor.selectedId();
    QTest::keyClick(window, Qt::Key_Right);
    QCOMPARE(editor.currentFrame(), 1);
    QTest::keyClick(window, Qt::Key_P, Qt::AltModifier | Qt::ShiftModifier);
    QVERIFY(editor.hasPositionKeyframe(selected, 1));
    QTest::keyClick(window, Qt::Key_K, Qt::ControlModifier);
    QCOMPARE(editor.layers().size(), 3);
    QTest::keyClick(window, Qt::Key_A, Qt::ControlModifier | Qt::AltModifier);
    QCOMPARE(editor.selectedIds().size(), 3);
    editor.seekFrame(15);
    QTest::keyClick(window, Qt::Key_BracketRight, Qt::AltModifier);
    QCOMPARE(editor.layers().last().toMap().value("endMs").toInt(), 533);
    QVERIFY(editor.createTextAt(100, 150));
    auto *text = item("layerText");
    QVERIFY(text && text->isVisible());
    text->forceActiveFocus();
    QTest::keyClick(window, Qt::Key_A, Qt::ControlModifier);
    for (auto key : {Qt::Key_M, Qt::Key_B, Qt::Key_L}) QTest::keyClick(window, key);
    QTest::keyClick(window, Qt::Key_D, Qt::ControlModifier);
    QCOMPARE(text->property("text").toString(), QStringLiteral("mbl"));
    QCOMPARE(window->property("activeTool").toString(), QStringLiteral("move"));
    QCOMPARE(editor.beatMarkers().size(), 0);
    QTest::keyClick(window, Qt::Key_K, Qt::ControlModifier | Qt::AltModifier);
    auto *help = window->findChild<QObject *>("keyboardShortcutsDialog");
    QVERIFY(help);
    QTRY_VERIFY(help->property("visible").toBool());
    QTest::keyClick(window, Qt::Key_B);
    QCOMPARE(window->property("activeTool").toString(), QStringLiteral("move"));
}

void UiTests::projectSettingsDialogAppliesValues() {
    EditorController editor;
    EditorEngine engine;
    engine.rootContext()->setContextProperty(QStringLiteral("editor"), &editor);
    engine.load(QUrl(QStringLiteral("qrc:/qml/Main.qml")));
    QVERIFY(!engine.rootObjects().isEmpty());
    QObject *root = engine.rootObjects().first();
    QObject *open = root->findChild<QObject *>(QStringLiteral("openProjectSettings"));
    QObject *dialog = root->findChild<QObject *>(QStringLiteral("projectSettingsDialog"));
    QVERIFY(dialog);
    QObject *width = dialog->findChild<QObject *>(QStringLiteral("projectWidth"));
    QObject *fps = dialog->findChild<QObject *>(QStringLiteral("projectFps"));
    QObject *duration = dialog->findChild<QObject *>(QStringLiteral("projectDuration"));
    QObject *apply = dialog->findChild<QObject *>(QStringLiteral("applyProjectSettings"));
    QVERIFY(open && width && fps && duration && apply);
    QVERIFY(QMetaObject::invokeMethod(open, "triggered"));
    QVERIFY(width->setProperty("value", 1280));
    QVERIFY(fps->setProperty("value", 60));
    QVERIFY(duration->setProperty("text", QStringLiteral("12.5")));
    QVERIFY(QMetaObject::invokeMethod(apply, "clicked"));
    QCOMPARE(editor.projectWidth(), 1280);
    QCOMPARE(editor.fps(), 60);
    QCOMPARE(editor.durationMs(), 12500);
}

void UiTests::welcomeCreatesAndReopensRecentProjects() {
    QTemporaryDir directory;
    EditorController editor(nullptr, directory.path());
    QVERIFY(QMetaObject::invokeMethod(&editor, "closeProject"));
    EditorEngine engine;
    engine.rootContext()->setContextProperty("editor", &editor);
    engine.load(QUrl("qrc:/qml/Main.qml"));
    auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().value(0));
    QVERIFY(window && QTest::qWaitForWindowExposed(window));
    const auto item = [window](const QString &name) { return findVisualItem(window->contentItem(), name); };
    const auto click = [window](QQuickItem *item) {
        QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier,
                          item->mapToScene({item->width() / 2, item->height() / 2}).toPoint());
    };
    auto *welcome = item("welcomeScreen");
    auto *workspace = item("editorWorkspace");
    auto *fileMenu = item("fileMenuButton");
    auto *projectMenu = item("projectMenuButton");
    QVERIFY(welcome && welcome->isVisible() && workspace && !workspace->isVisible());
    QVERIFY(fileMenu && projectMenu && !projectMenu->isEnabled());
    QTest::keyClick(window, Qt::Key_Space);
    QVERIFY(!editor.playing());
    click(fileMenu);
    QQuickItem *create = nullptr;
    QTRY_VERIFY((create = item("newProjectMenuItem")) && create->isVisible());
    auto *exportMenu = item("exportProjectMenuItem");
    QVERIFY(exportMenu && !exportMenu->isEnabled());
    click(create);
    auto *dialog = window->findChild<QObject *>("newProjectDialog");
    QVERIFY(dialog);
    QTRY_VERIFY(dialog->property("visible").toBool());
    QVERIFY(welcome->isVisible());
    QVERIFY(dialog->findChild<QObject *>("projectWidth")->setProperty("value", 800));
    QVERIFY(dialog->findChild<QObject *>("projectHeight")->setProperty("value", 600));
    QVERIFY(dialog->findChild<QObject *>("projectFps")->setProperty("value", 24));
    QVERIFY(dialog->findChild<QObject *>("projectDuration")->setProperty("text", QStringLiteral("8.25")));
    QQuickItem *apply = nullptr;
    QTRY_VERIFY((apply = item("createProject")) && apply->isVisible());
    click(apply);
    QTRY_VERIFY(workspace->isVisible() && !welcome->isVisible() && projectMenu->isEnabled());
    QCOMPARE(editor.projectWidth(), 800);
    QCOMPARE(editor.projectHeight(), 600);
    QCOMPARE(editor.fps(), 24);
    QCOMPARE(editor.durationMs(), 8250);
    QVERIFY(!editor.canUndo());
    const auto file = QUrl::fromLocalFile(directory.filePath("History Sample.luma"));
    QVERIFY(editor.saveAs(file));
    click(fileMenu);
    QQuickItem *close = nullptr;
    QTRY_VERIFY((close = item("closeProjectMenuItem")) && close->isVisible());
    click(close);
    QTRY_VERIFY(welcome->isVisible() && !workspace->isVisible());
    QQuickItem *recent = nullptr;
    QTRY_VERIFY((recent = item("recentProjectEntry")) && recent->isVisible());
    click(recent);
    QTRY_VERIFY(workspace->isVisible());
    QCOMPARE(editor.currentPath(), file.toLocalFile());
    QCOMPARE(editor.durationMs(), 8250);

    click(projectMenu);
    QQuickItem *properties = nullptr;
    QTRY_VERIFY((properties = item("openProjectSettings")) && properties->isVisible());
    click(properties);
    auto *edit = window->findChild<QObject *>("projectSettingsDialog");
    QVERIFY(edit);
    QTRY_VERIFY(edit->property("visible").toBool());
    auto *editWidth = edit->findChild<QObject *>("projectWidth");
    QVERIFY(editWidth);
    QCOMPARE(editWidth->property("value").toInt(), 800);
    QVERIFY(QMetaObject::invokeMethod(edit, "close"));
    editor.addShape("rectangle");
    QTest::keyClick(window, Qt::Key_N, Qt::ControlModifier);
    QTRY_VERIFY(dialog->property("visible").toBool());
    QCOMPARE(dialog->findChild<QObject *>("projectWidth")->property("value").toInt(), 1920);
    QTRY_VERIFY((apply = item("createProject")) && apply->isVisible());
    click(apply);
    QQuickItem *cancel = nullptr;
    QTRY_VERIFY((cancel = item("cancelUnsavedAction")) && cancel->isVisible());
    click(cancel);
    QCOMPARE(editor.currentPath(), file.toLocalFile());
    QCOMPARE(editor.layers().size(), 1);
}

void UiTests::opensExistingProjectFromWelcome_data() {
    QTest::addColumn<QString>("path");
    QTest::newRow("grouped sample") << QFINDTESTDATA("../test-media/character-grouped.luma");
    const auto reported = qEnvironmentVariable("LUMI_TEST_ISSUE_PROJECT");
    if (!reported.isEmpty()) QTest::newRow("reported text project") << reported;
}

void UiTests::opensExistingProjectFromWelcome() {
    QFETCH(QString, path);
    QVERIFY(QFileInfo(path).isFile());
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    EditorController editor(nullptr, directory.path());
    editor.closeProject();
    EditorEngine engine;
    engine.rootContext()->setContextProperty("editor", &editor);
    engine.load(QUrl("qrc:/qml/Main.qml"));
    auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().value(0));
    QVERIFY(window && QTest::qWaitForWindowExposed(window));
    auto *workspace = findVisualItem(window->contentItem(), "editorWorkspace");
    auto *welcome = findVisualItem(window->contentItem(), "welcomeScreen");
    QVERIFY(workspace && welcome && welcome->isVisible() && !workspace->isVisible());

    const QUrl file = QUrl::fromLocalFile(QFileInfo(path).absoluteFilePath());
    QVERIFY(QMetaObject::invokeMethod(window, "requestOpen", Q_ARG(QVariant, QVariant::fromValue(file))));
    QVERIFY2(editor.hasOpenProject(), qPrintable(editor.lastError()));
    QCOMPARE(editor.currentPath(), file.toLocalFile());
    QTRY_VERIFY(workspace->isVisible() && !welcome->isVisible());
    auto *canvas = findVisualItem(window->contentItem(), "compositeCanvas");
    auto *timeline = findVisualItem(window->contentItem(), "timelineLayerList");
    QVERIFY(canvas && canvas->isVisible() && timeline && timeline->isVisible());
    QTRY_VERIFY(timeline->property("count").toInt() > 0);
    const auto capture = canvas->grabToImage(QSize(320, 180));
    QVERIFY(capture);
    QTRY_VERIFY_WITH_TIMEOUT(!capture->image().isNull(), 5000);
}

void UiTests::addRectangleButtonAddsARealLayer() {
    EditorController editor;
    EditorEngine engine;
    engine.rootContext()->setContextProperty(QStringLiteral("editor"), &editor);
    engine.load(QUrl(QStringLiteral("qrc:/qml/Main.qml")));
    QVERIFY2(!engine.rootObjects().isEmpty(), "主窗口无法加载");
    auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
    QVERIFY(window);
    QVERIFY(clickToolMenuItem(window, QStringLiteral("toolGroup_rectangle"), QStringLiteral("addRectangle")));
    QCOMPARE(editor.layers().size(), 1);
    QCOMPARE(editor.layers().first().toMap().value("type").toString(), QStringLiteral("rectangle"));
    QTest::qWait(200);
    const QImage screenshot = window->grabWindow();
    QVERIFY(!screenshot.isNull());
    QVERIFY(screenshot.save(QStringLiteral("ui-preview.png")));
}

void UiTests::toolRailResizesAndShowsLabels() {
    EditorController editor;
    EditorEngine engine;
    engine.rootContext()->setContextProperty(QStringLiteral("editor"), &editor);
    engine.load(QUrl(QStringLiteral("qrc:/qml/Main.qml")));
    QVERIFY(!engine.rootObjects().isEmpty());
    auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
    QVERIFY(QTest::qWaitForWindowExposed(window));
    auto *rail = findVisualItem(window->contentItem(), QStringLiteral("toolRail"));
    auto *edge = findVisualItem(window->contentItem(), QStringLiteral("toolRailResizeHandle"));
    auto *label = findVisualItem(window->contentItem(), QStringLiteral("toolLabel_move"));
    QVERIFY(rail && edge && label);
    QCOMPARE(rail->width(), 48);
    QVERIFY(!label->isVisible());
    const auto resize = [window, edge](const QPoint &delta) {
        const QPoint from = edge->mapToScene(QPointF(edge->width() / 2, edge->height() / 2)).toPoint();
        QTest::mousePress(window, Qt::LeftButton, Qt::NoModifier, from);
        QTest::mouseMove(window, from + delta, 20);
        QTest::mouseRelease(window, Qt::LeftButton, Qt::NoModifier, from + delta);
    };
    resize(QPoint(300, 0));
    QTRY_COMPARE(rail->width(), 192);
    QVERIFY(label->isVisible());
    auto *icon = findVisualItem(window->contentItem(), QStringLiteral("toolIcon_move"));
    QVERIFY(icon);
    QVERIFY(label->mapToScene(QPointF()).x() > icon->mapToScene(QPointF(icon->width(), 0)).x());
    resize(QPoint(-180, 0));
    QTRY_COMPARE(rail->width(), 48);
    QVERIFY(!label->isVisible());
}

void UiTests::settingsApplyAutoSaveChoices() {
    QTemporaryDir directory;
    EditorController editor(nullptr, directory.path());
    EditorEngine engine;
    engine.rootContext()->setContextProperty(QStringLiteral("editor"), &editor);
    engine.load(QUrl(QStringLiteral("qrc:/qml/Main.qml")));
    QVERIFY(!engine.rootObjects().isEmpty());
    QObject *toggle = engine.rootObjects().first()->findChild<QObject *>(QStringLiteral("autoSaveToggle"));
    QObject *minutes = engine.rootObjects().first()->findChild<QObject *>(QStringLiteral("autoSaveMinutes"));
    QObject *apply = engine.rootObjects().first()->findChild<QObject *>(QStringLiteral("applyAutoSave"));
    QVERIFY(toggle);
    QVERIFY(minutes);
    QVERIFY(apply);
    QVERIFY(toggle->setProperty("checked", false));
    QVERIFY(minutes->setProperty("value", 7));
    QVERIFY(QMetaObject::invokeMethod(apply, "clicked"));
    QVERIFY(!editor.autoSaveEnabled());
    QCOMPARE(editor.autoSaveMinutes(), 7);
}

void UiTests::settingsTextIsReadableAgainstDarkBackground() {
    QTemporaryDir directory;
    EditorController editor(nullptr, directory.path());
    EditorEngine engine;
    engine.rootContext()->setContextProperty(QStringLiteral("editor"), &editor);
    engine.load(QUrl(QStringLiteral("qrc:/qml/Main.qml")));
    QVERIFY(!engine.rootObjects().isEmpty());
    QObject *toggle = engine.rootObjects().first()->findChild<QObject *>(QStringLiteral("autoSaveToggle"));
    QVERIFY(toggle);
    auto *label = qvariant_cast<QQuickItem *>(toggle->property("contentItem"));
    QVERIFY(label);
    const QColor color = qvariant_cast<QColor>(label->property("color"));
    QVERIFY(color.isValid());
    QVERIFY2(qGray(color.rgb()) > 160, "自动保存开关文字在深色背景上不可读");
}

void UiTests::oversizedTextPastePreservesPendingEdit() {
    QTemporaryDir directory;
    EditorController editor(nullptr, directory.path());
    QVERIFY(editor.createTextAt(200, 100));
    const auto path = QUrl::fromLocalFile(directory.filePath("text-limit.luma"));
    QVERIFY(editor.saveAs(path));
    EditorEngine engine;
    engine.rootContext()->setContextProperty("editor", &editor);
    engine.load(QUrl("qrc:/qml/Main.qml"));
    auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().value(0));
    QVERIFY(window && QTest::qWaitForWindowExposed(window));
    auto *input = window->findChild<QQuickItem *>("layerText");
    QVERIFY(input);
    input->forceActiveFocus();
    QTest::keyClick(window, Qt::Key_A, Qt::ControlModifier);
    QTest::keyClick(window, Qt::Key_X);
    QCOMPARE(input->property("text").toString(), QStringLiteral("x"));
    QInputMethodEvent paste;
    paste.setCommitString(QString(100000, QLatin1Char('a')));
    QCoreApplication::sendEvent(input, &paste);
    QCOMPARE(input->property("length").toInt(), 1);
    auto *notice = findVisualItem(window->contentItem(), "layerTextLimitNotice");
    QVERIFY(notice && notice->isVisible());
    QTest::keyClick(window, Qt::Key_S, Qt::ControlModifier);
    EditorController reopened;
    QVERIFY(reopened.openProject(path));
    QCOMPARE(reopened.layers().first().toMap().value("text").toString(), QStringLiteral("x"));
}

void UiTests::pendingTextSurvivesSaveAsAndClose() {
    EditorController editor;
    QVERIFY(editor.createTextAt(200, 100));
    EditorEngine engine;
    engine.rootContext()->setContextProperty(QStringLiteral("editor"), &editor);
    engine.load(QUrl(QStringLiteral("qrc:/qml/Main.qml")));
    QVERIFY(!engine.rootObjects().isEmpty());
    auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
    QVERIFY(QTest::qWaitForWindowExposed(window));
    auto *input = window->findChild<QQuickItem *>(QStringLiteral("layerText"));
    QVERIFY(input);
    auto *dialog = window->findChild<QObject *>(QStringLiteral("saveProjectDialog"));
    QVERIFY(dialog);
    // Keep the platform's asynchronous file-picker thread out of this QML interaction test.
    QVERIFY(dialog->setProperty("options", QStringLiteral("DontUseNativeDialog")));
    input->forceActiveFocus();
    QTest::keyClick(window, Qt::Key_A, Qt::ControlModifier);
    QTest::keyClick(window, Qt::Key_X);
    QTest::keyClick(window, Qt::Key_Y);
    QTest::keyClick(window, Qt::Key_S, Qt::ControlModifier);
    QTRY_VERIFY(dialog->property("visible").toBool());
    QTemporaryDir dir;
    const auto file = QUrl::fromLocalFile(dir.filePath("text.luma"));
    // Native pickers own their selection. Exercise the accepted destination handler directly.
    QVERIFY(QMetaObject::invokeMethod(dialog, "close"));
    QVERIFY(QMetaObject::invokeMethod(dialog, "saveSelection", Q_ARG(QVariant, QVariant(file))));
    EditorController reopened;
    QTRY_VERIFY(reopened.openProject(file));
    QCOMPARE(reopened.layers().first().toMap().value("text").toString(), QStringLiteral("xy"));
    QVERIFY(!editor.dirty());
    window->requestActivate();
    QTRY_VERIFY(window->isActive());
    input->forceActiveFocus();
    QTRY_VERIFY(input->hasActiveFocus());
    QCOMPARE(input->property("text").toString(), QStringLiteral("xy"));
    QVERIFY(input->setProperty("cursorPosition", 2));
    QTest::keyClick(window, Qt::Key_Z);
    QCOMPARE(input->property("text").toString(), QStringLiteral("xyz"));
    window->close();
    auto *prompt = window->findChild<QObject *>(QStringLiteral("unsavedDialog"));
    QVERIFY(prompt);
    QTRY_VERIFY(prompt->property("visible").toBool());
    QCOMPARE(editor.layers().first().toMap().value("text").toString(), QStringLiteral("xyz"));
}

void UiTests::saveShortcutCommitsPendingWidth() {
    EditorController editor;
    editor.addShape(QStringLiteral("rectangle"));
    QTemporaryDir dir;
    const auto file = QUrl::fromLocalFile(dir.filePath("pending.luma"));
    QVERIFY(editor.saveAs(file));
    EditorEngine engine;
    engine.rootContext()->setContextProperty(QStringLiteral("editor"), &editor);
    engine.load(QUrl(QStringLiteral("qrc:/qml/Main.qml")));
    QVERIFY(!engine.rootObjects().isEmpty());
    QObject *field = engine.rootObjects().first()->findChild<QObject *>(QStringLiteral("geometryWidth"));
    QVERIFY(field);
    auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
    QQuickItem *scrub = nullptr;
    QTRY_VERIFY_WITH_TIMEOUT((scrub = findVisualItem(window->contentItem(), QStringLiteral("geometryWidthScrub"))), 1000);
    QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier, scrub->mapToScene(QPointF(scrub->width() / 2, scrub->height() / 2)).toPoint());
    QTest::keyClick(window, Qt::Key_3);
    QTest::keyClick(window, Qt::Key_2);
    QTest::keyClick(window, Qt::Key_1);
    QTest::keyClick(window, Qt::Key_S, Qt::ControlModifier);
    QTRY_COMPARE(editor.layers().first().toMap().value("width").toDouble(), 321.0);
    EditorController reopened;
    QVERIFY(reopened.openProject(file));
    QCOMPARE(reopened.layers().first().toMap().value("width").toDouble(), 321.0);
    editor.undo();
    QCOMPARE(editor.layers().first().toMap().value("width").toDouble(), 400.0);
}

void UiTests::inspectorEditsSelectedShapeWidth() {
    EditorController editor;
    editor.addShape(QStringLiteral("rectangle"));
    EditorEngine engine;
    engine.rootContext()->setContextProperty(QStringLiteral("editor"), &editor);
    engine.load(QUrl(QStringLiteral("qrc:/qml/Main.qml")));
    QVERIFY(!engine.rootObjects().isEmpty());
    QObject *field = engine.rootObjects().first()->findChild<QObject *>(QStringLiteral("geometryWidth"));
    QVERIFY(field);
    auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
    QQuickItem *scrub = nullptr;
    QTRY_VERIFY_WITH_TIMEOUT((scrub = findVisualItem(window->contentItem(), QStringLiteral("geometryWidthScrub"))), 1000);
    QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier, scrub->mapToScene(QPointF(scrub->width() / 2, scrub->height() / 2)).toPoint());
    QVERIFY(field->setProperty("text", QStringLiteral("640")));
    QVERIFY(QMetaObject::invokeMethod(field, "editingFinished"));
    QCOMPARE(editor.layers().first().toMap().value("width").toDouble(), 640.0);
    const QString id = editor.layers().first().toMap().value("id").toString();
    editor.setLayerGeometry(id, 960, 540, 820, 240);
    QCOMPARE(field->property("text").toString(), QStringLiteral("820.0"));
}

void UiTests::playbackButtonControlsThePlayhead() {
    EditorController editor;
    EditorEngine engine;
    engine.rootContext()->setContextProperty(QStringLiteral("editor"), &editor);
    engine.load(QUrl(QStringLiteral("qrc:/qml/Main.qml")));
    QVERIFY(!engine.rootObjects().isEmpty());
    auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
    QVERIFY(QTest::qWaitForWindowExposed(window));
    auto *button = window->findChild<QQuickItem *>(QStringLiteral("playButton"));
    auto *previous = window->findChild<QQuickItem *>(QStringLiteral("previousFrameButton"));
    auto *next = window->findChild<QQuickItem *>(QStringLiteral("nextFrameButton"));
    QVERIFY(button && previous && next);
    const auto click = [window, button] {
        const QPointF center(button->width() / 2, button->height() / 2);
        QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier, button->mapToScene(center).toPoint());
    };
    const auto positions = [previous, button, next] {
        return QList<QPointF>{previous->mapToScene({}), button->mapToScene({}), next->mapToScene({})};
    };
    QCOMPARE(button->width(), 44);
    const auto before = positions();
    click();
    QVERIFY(editor.playing());
    QTRY_VERIFY_WITH_TIMEOUT(editor.currentFrame() > 0, 2000);
    QCOMPARE(button->property("text").toString(), QStringLiteral("暂停"));
    QCOMPARE(button->width(), 44);
    QCOMPARE(positions(), before);
    click();
    QVERIFY(!editor.playing());
}

void UiTests::positionKeyframesMoveTheCanvasShapeWhenScrubbing() {
    EditorController editor;
    editor.addShape(QStringLiteral("rectangle"));
    EditorEngine engine;
    engine.rootContext()->setContextProperty(QStringLiteral("editor"), &editor);
    engine.load(QUrl(QStringLiteral("qrc:/qml/Main.qml")));
    QVERIFY(!engine.rootObjects().isEmpty());
    QObject *button = engine.rootObjects().first()->findChild<QObject *>(QStringLiteral("addPositionKeyframe"));
    QVERIFY(button);
    QVERIFY(QMetaObject::invokeMethod(button, "clicked"));
    const QString id = editor.selectedId();
    QVERIFY(editor.hasPositionKeyframe(id, 0));
    QVERIFY(QMetaObject::invokeMethod(button, "clicked"));
    QVERIFY(!editor.hasPositionKeyframe(id, 0));
    QVERIFY(QMetaObject::invokeMethod(button, "clicked"));
    editor.seekFrame(90);
    editor.moveLayer(id, 1560, 540);
    editor.seekFrame(0);
    auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
    QVERIFY(window);
    QQuickItem *shape = nullptr;
    QTRY_VERIFY_WITH_TIMEOUT((shape = findVisualItem(window->contentItem(), QStringLiteral("canvasShape"))), 1000);
    const qreal start = shape->x();
    editor.seekFrame(45);
    QCoreApplication::processEvents();
    QVERIFY2(shape->x() > start, "拖动播放头时画布图形没有更新");
}

void UiTests::cameraButtonAppliesDepthToCanvas() {
    EditorController editor;
    editor.addShape(QStringLiteral("rectangle"));
    const QString shapeId = editor.selectedId();
    editor.setLayerDepth(shapeId, 1662.7688);
    EditorEngine engine;
    engine.rootContext()->setContextProperty(QStringLiteral("editor"), &editor);
    engine.load(QUrl(QStringLiteral("qrc:/qml/Main.qml")));
    QVERIFY(!engine.rootObjects().isEmpty());
    QObject *button = engine.rootObjects().first()->findChild<QObject *>(QStringLiteral("addCamera"));
    QVERIFY(button);
    QVERIFY(QMetaObject::invokeMethod(button, "clicked"));
    auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
    QVERIFY(window);
    QQuickItem *shape = nullptr;
    QTRY_VERIFY_WITH_TIMEOUT((shape = findVisualItem(window->contentItem(), QStringLiteral("canvasShape"))), 1000);
    const qreal halfWidth = shape->width();
    editor.setCameraPerspective(editor.selectedId(), false);
    QCoreApplication::processEvents();
    shape = findVisualItem(window->contentItem(), QStringLiteral("canvasShape"));
    QVERIFY(shape);
    QVERIFY2(shape->width() > halfWidth * 1.8, "切换投影模式时远景尺寸没有变化");
}

void UiTests::cameraKeyframeChangesKeepEditorControls() {
    QTemporaryDir directory;
    bool exceededPreviewLimit = false;
    EditorController editor(nullptr, directory.path());
    const auto input = qEnvironmentVariable("LUMIMOTION_CAMERA_TEST_PROJECT");
    QString camera;
    if (!input.isEmpty()) {
        QVERIFY(editor.openProject(QUrl::fromLocalFile(input)));
        camera = editor.activeCameraAtFrame(0).value("id").toString();
        editor.selectLayer(camera);
    } else {
        editor.addShape("rectangle");
        const auto image = editor.selectedId();
        editor.setLayerDepth(image, 300);
        editor.addCamera();
        camera = editor.selectedId();
        editor.setLayerDepth(camera, 280);
        QVERIFY(editor.togglePropertyKey(camera, "focusDistance", 0));
        QVERIFY(editor.setCameraEffect(camera, "focusDistance", 447));
        QVERIFY(editor.togglePropertyKey(camera, "blur", 0));
        QVERIFY(editor.setCameraEffect(camera, "blur", 45));
    }
    QVERIFY(!camera.isEmpty());
    editor.seekFrame(0);
    QVERIFY(editor.hasPropertyKey(camera, "focusDistance", 0));
    QVERIFY(editor.hasPropertyKey(camera, "blur", 0));
    EditorEngine engine;
    engine.rootContext()->setContextProperty("editor", &editor);
    engine.load(QUrl("qrc:/qml/Main.qml"));
    auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().value(0));
    QVERIFY(window && QTest::qWaitForWindowExposed(window));
    auto item = [window](const QString &name) { return findVisualItem(window->contentItem(), name); };
    const auto trackId = editor.selectedLayerData().toMap().value("trackId").toString();
    QVERIFY(item("timelinePanel") && QMetaObject::invokeMethod(item("timelinePanel"), "toggleTracks", Q_ARG(QVariant, QVariant(trackId))));
    QPointer<QQuickItem> focus, blur, focusTrack, blurTrack;
    QTRY_VERIFY((focus = item("camera-focusDistanceScrub")) && (blur = item("camera-blurScrub"))
        && (focusTrack = item("trackKeyButton-focusDistance")) && (blurTrack = item("trackKeyButton-blur")));

    QElapsedTimer elapsed;
    elapsed.start();
    editor.beginContinuousEdit();
    for (int i = 0; i < 10; ++i) {
        QVERIFY(editor.setCameraEffect(camera, "focusDistance", 650 + i * 15));
        QVERIFY(editor.setCameraEffect(camera, "blur", 30 + i));
        QCoreApplication::processEvents();
    }
    editor.endContinuousEdit();
    QTest::qWait(40);
    qInfo() << "20 camera keyframe edits and event processing in" << elapsed.elapsed() << "ms";
    QVERIFY2(focus && blur, "Camera property controls were destroyed while editing a keyframe");
    QVERIFY2(focusTrack && blurTrack, "Camera timeline tracks were destroyed while editing a keyframe");
    QCOMPARE(editor.propertyAtFrame(camera, "blur", 0).value("x").toDouble(), 39.0);
    editor.undo();
    QCOMPARE(editor.propertyAtFrame(camera, "blur", 0).value("x").toDouble(), 45.0);

    bool boundedLargerProjection = false;
    QList<QQuickItem *> items = {window->contentItem()};
    QList<QQuickItem *> buffers;
    while (!items.isEmpty()) {
        auto *source = items.takeLast();
        items.append(source->childItems());
        if (source->objectName() != "cameraEffectBuffer") continue;
        buffers.append(source);
        const auto checkExtent = [&, source] {
            const auto *effect = source->parentItem();
            if (effect) exceededPreviewLimit |= qMax(source->width(), source->height())
                > effect->property("previewEdgeLimit").toDouble() + .001;
        };
        connect(source, &QQuickItem::widthChanged, window, checkExtent);
        connect(source, &QQuickItem::heightChanged, window, checkExtent);
    }
    for (const int frame : {0, 4, 8, 30, 45}) {
        editor.seekFrame(frame);
        for (const auto *source : buffers) {
            auto *effect = source->parentItem();
            QVERIFY(effect);
            if (!effect->property("needsEffect").toBool()) continue;
            const auto extent = qMax(source->width(), source->height());
            QVERIFY(extent <= effect->property("previewEdgeLimit").toDouble() + .001);
            boundedLargerProjection |= extent + 1 < qMax(effect->width(), effect->height());
        }
        QCoreApplication::processEvents();
    }
    QVERIFY(boundedLargerProjection);
    QVERIFY(!exceededPreviewLimit);
}

void UiTests::fontPickerShowsLocalizedSamplesAndAppliesChoice() {
    const auto families = QFontDatabase::families();
    if (!families.contains("Consolas") || !families.contains("Microsoft YaHei UI"))
        QSKIP("Requires the Windows Consolas and Microsoft YaHei UI font families");
    FontCatalog catalog;
    QCOMPARE(catalog.sampleScript(QStringLiteral("日本語の書体")), int(QChar::Script_Hiragana));
    QCOMPARE(catalog.sampleScript(QStringLiteral("글꼴 미리보기")), int(QChar::Script_Hangul));
    if (families.contains("Yu Gothic UI"))
        QCOMPARE(catalog.sampleScript(catalog.previewSample("Yu Gothic UI", QChar::Script_Hiragana)), int(QChar::Script_Hiragana));
    if (families.contains("Malgun Gothic"))
        QCOMPARE(catalog.sampleScript(catalog.previewSample("Malgun Gothic", QChar::Script_Hangul)), int(QChar::Script_Hangul));
    if (families.contains("Traditional Arabic"))
        QCOMPARE(catalog.sampleScript(catalog.previewSample("Traditional Arabic", QChar::Script_Arabic)), int(QChar::Script_Arabic));

    QTemporaryDir directory;
    EditorController editor(nullptr, directory.path());
    QVERIFY(editor.createTextAt(300, 300));
    const auto id = editor.selectedId();
    QVERIFY(editor.setLayerText(id, QStringLiteral("字体选择示例"), 72));
    QVERIFY(editor.setLayerTypography(id, "", 2, 4));
    EditorEngine engine;
    engine.rootContext()->setContextProperty("editor", &editor);
    engine.load(QUrl("qrc:/qml/Main.qml"));
    auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().value(0));
    QVERIFY(window && QTest::qWaitForWindowExposed(window));
    auto *control = findVisualItem(window->contentItem(), "textFont");
    auto *popup = window->findChild<QObject *>("fontPickerPopup");
    QVERIFY(control && popup && QMetaObject::invokeMethod(control, "clicked"));
    QTRY_VERIFY(popup->property("visible").toBool());
    auto *search = popup->findChild<QQuickItem *>("fontSearch");
    auto *list = popup->findChild<QQuickItem *>("fontPreviewList");
    QVERIFY(search && list);
    const auto checkRow = [&](const QString &family, const QString &sample) {
        QVERIFY(search->setProperty("text", family));
        QTRY_COMPARE(list->property("count").toInt(), 1);
        auto *name = findVisualItem(list, "fontRowName");
        auto *preview = findVisualItem(list, "fontRowPreview");
        QVERIFY(name && preview);
        QCOMPARE(name->property("text").toString(), family);
        QCOMPARE(preview->property("text").toString(), sample);
        QVERIFY(preview->x() > name->x());
        QCOMPARE(preview->property("font").value<QFont>().family(), family);
    };
    checkRow("Microsoft YaHei UI", QStringLiteral("字体预览"));
    if (QTest::currentTestFailed()) return;
    checkRow("Consolas", "Aa Bb Cc");
    if (QTest::currentTestFailed()) return;
    search->forceActiveFocus();
    QTest::keyClick(window, Qt::Key_Return);
    QTRY_VERIFY(!popup->property("visible").toBool());
    const auto selected = editor.selectedLayerData().toMap();
    QCOMPARE(selected.value("fontFamily").toString(), QStringLiteral("Consolas"));
    QCOMPARE(selected.value("letterSpacing").toDouble(), 2.);
    QCOMPARE(selected.value("lineSpacing").toDouble(), 4.);
}

void UiTests::textToolEditsInPlaceAndCornerDragKeysFontSize() {
    QTemporaryDir directory;
    EditorController editor(nullptr, directory.path());
    QVERIFY(editor.createTextAt(480, 240));
    const auto id = editor.selectedId();
    QVERIFY(editor.setLayerTextContent(id, "Short"));
    const auto initial = editor.projectedLayer(id, 0);
    EditorEngine engine;
    engine.rootContext()->setContextProperty("editor", &editor);
    engine.load(QUrl("qrc:/qml/Main.qml"));
    auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().value(0));
    QVERIFY(window && QTest::qWaitForWindowExposed(window));
    const auto item = [window](const char *name) { return findVisualItem(window->contentItem(), name); };
    const auto center = [](QQuickItem *target) {
        return target->mapToScene({target->width() / 2, target->height() / 2});
    };
    auto *shape = item("canvasShape");
    QVERIFY(shape && window->setProperty("activeTool", "text"));
    QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier, center(shape).toPoint());
    QQuickItem *input = nullptr;
    QTRY_VERIFY((input = item("canvasTextInput")) && input->hasActiveFocus());
    QCOMPARE(editor.layers().size(), 1);
    QVERIFY(input->setProperty("text", "LumiMotion headline\nSecond line"));
    QTest::keyClick(window, Qt::Key_Return, Qt::ControlModifier);
    QTRY_COMPARE(editor.selectedLayerData().toMap().value("text").toString(), QStringLiteral("LumiMotion headline\nSecond line"));
    QVERIFY(editor.projectedLayer(id, 0).value("width").toDouble() > initial.value("width").toDouble() * 2);
    QVERIFY(editor.projectedLayer(id, 0).value("height").toDouble() > initial.value("height").toDouble());

    QVERIFY(window->setProperty("activeTool", "move"));
    const auto geometry = editor.projectedLayer(id, 0);
    QVERIFY(editor.setLayerAnchor(id, geometry.value("width").toDouble() * 0.25, geometry.value("height").toDouble() * 0.7));
    auto *key = item("inspectorKey-fontSize");
    QVERIFY(key && QMetaObject::invokeMethod(key, "clicked"));
    QVERIFY(editor.hasPropertyKey(id, "fontSize", 0));
    editor.seekFrame(30);
    auto *corner = item("transformCorner");
    auto *anchor = item("layerAnchor");
    QVERIFY(corner && anchor && corner->isVisible() && anchor->isVisible());
    const auto pivot = center(anchor);
    const auto start = center(corner);
    const auto goal = pivot + (start - pivot) * 1.45;
    QTest::mousePress(window, Qt::LeftButton, Qt::NoModifier, start.toPoint());
    QTest::mouseMove(window, goal.toPoint(), 20);
    QTest::mouseRelease(window, Qt::LeftButton, Qt::NoModifier, goal.toPoint());
    QVERIFY(editor.hasPropertyKey(id, "fontSize", 30));
    QVERIFY(std::abs(editor.propertyAtFrame(id, "fontSize", 30).value("x").toDouble() - 72. * 1.45) < 5);
    QVERIFY(QLineF(center(anchor), pivot).length() < 1);
    QCOMPARE(editor.propertyAtFrame(id, "fontSize", 0).value("x").toDouble(), 72.);
    editor.undo();
    QVERIFY(!editor.hasPropertyKey(id, "fontSize", 30));
    QVERIFY(QLineF(center(anchor), pivot).length() < 1);
}

void UiTests::textEffectsKeepGlyphsOutsideTextFrame() {
    QTemporaryDir directory;
    EditorController editor(nullptr, directory.path());
    QVERIFY(editor.configureProject(400, 240, 30, 1000));
    QVERIFY(editor.createTextAt(200, 65));
    const auto id = editor.selectedId();
    QVERIFY(editor.setLayerText(id, "gpQ", 90));
    QVERIFY(editor.setLayerGeometry(id, 200, 65, 280 / 1.25, 40 / 1.25));
    editor.setLayerColor(id, QColor("#004000"));
    editor.selectLayer("");
    EditorEngine engine;
    engine.rootContext()->setContextProperty("editor", &editor);
    engine.load(QUrl("qrc:/qml/Main.qml"));
    auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().value(0));
    QVERIFY(window && QTest::qWaitForWindowExposed(window));
    auto *canvas = findVisualItem(window->contentItem(), "compositeCanvas");
    QVERIFY(canvas);
    if (window->rendererInterface()->graphicsApi() == QSGRendererInterface::Software) QSKIP("Requires shaders");
    auto darkPixels = [&] {
        const auto grab = canvas->grabToImage(QSize(400, 240));
        if (!grab || !QTest::qWaitFor([&] { return !grab->image().isNull(); }, 3000)) return -1;
        const auto image = grab->image();
        int count = 0;
        for (int y = image.height() * 90 / 240; y < image.height() * 140 / 240; ++y)
            for (int x = 0; x < image.width(); ++x)
                if (image.pixelColor(x, y).red() < 100) ++count;
        return count;
    };
    const int unmasked = darkPixels();
    QVERIFY(unmasked > 100);
    const auto point = [](int x, int y) { return QVariantMap{{"x", x}, {"y", y}}; };
    QVERIFY(editor.setLayerMask(id, {point(30, 30), point(370, 30), point(370, 180), point(30, 180)}));
    QVERIFY(darkPixels() > unmasked * 0.85);
    QVERIFY(editor.clearLayerMask(id));
    const auto effect = editor.addLayerEffect(id, "gaussianBlur");
    QVERIFY(!effect.isEmpty());
    QVERIFY(editor.editAnimatedProperty(id, "fx/" + effect + "/radius", 1));
    QVERIFY(darkPixels() > unmasked * 0.85);
    QVERIFY(editor.setLayerTypography(id, "Consolas", 4, 6));
    QVERIFY(editor.setLayerStroke(id, QColor("#ff0000"), 9));
    auto *text = findVisualItem(window->contentItem(), "canvasArtworkText");
    QVERIFY(text);
    QCOMPARE(text->property("font").value<QFont>().family(), QStringLiteral("Consolas"));
    const auto grab = canvas->grabToImage(QSize(400, 240));
    QVERIFY(grab && QTest::qWaitFor([&] { return !grab->image().isNull(); }, 3000));
    const auto image = grab->image();
    int redPixels = 0;
    for (int y = 0; y < image.height(); ++y) {
        for (int x = 0; x < image.width(); ++x) {
            const auto pixel = image.pixelColor(x, y);
            if (pixel.red() > 180 && pixel.green() < 70) ++redPixels;
        }
    }
    QVERIFY(redPixels > 100);
}

void UiTests::reportedProjectExport() {
    const auto path = qEnvironmentVariable("LUMI_TEST_ISSUE_PROJECT");
    const auto output = qEnvironmentVariable("LUMI_TEST_ISSUE_OUTPUT");
    if (path.isEmpty() || output.isEmpty()) QSKIP("Set the local issue project and output directory to run this diagnosis.");
    QTemporaryDir directory;
    EditorController editor(nullptr, directory.path());
    QVERIFY2(editor.openProject(QUrl::fromLocalFile(path)), qPrintable(editor.lastError()));
    QCOMPARE(editor.fps(), 60);
    VideoExporter exporter(editor);
    EditorEngine engine;
    engine.rootContext()->setContextProperty("editor", &editor);
    engine.rootContext()->setContextProperty("videoExport", &exporter);
    engine.load(QUrl("qrc:/qml/Main.qml"));
    auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().value(0));
    QVERIFY(window && QTest::qWaitForWindowExposed(window));
    auto *canvas = findVisualItem(window->contentItem(), "compositeCanvas");
    QVERIFY(canvas);
    for (int run = 1; run <= 2; ++run) {
        QSignalSpy done(&exporter, &VideoExporter::completed);
        const auto file = QUrl::fromLocalFile(QDir(output).filePath(QString("issue-run-%1.mp4").arg(run)));
        QElapsedTimer elapsed;
        elapsed.start();
        QVERIFY(exporter.start(canvas, file, editor.projectWidth(), editor.projectHeight(), editor.fps(), 1, "cpu"));
        QTRY_COMPARE_WITH_TIMEOUT(done.size(), 1, 120000);
        QVERIFY2(done.first().first().toBool(), qPrintable(exporter.status()));
        qInfo("Issue export %d took %lld ms", run, elapsed.elapsed());
    }
}

void UiTests::reportMediaPlaybackCadence() {
    const auto path = qEnvironmentVariable("LUMI_TEST_ISSUE_MEDIA");
    if (path.isEmpty()) QSKIP("Set the media path for this diagnostic.");
    QTemporaryDir directory;
    EditorController editor(nullptr, directory.path());
    QVERIFY(editor.configureProject(1920, 1080, 60, 5000));
    QVERIFY(editor.addMedia(QUrl::fromLocalFile(path)));
    QTRY_COMPARE(editor.assets().size(), 1);
    QVERIFY(editor.addAssetToTimeline(editor.assets().first().toMap().value("id").toString(), 0));
    const auto video = editor.selectedId();
    EditorEngine engine;
    engine.rootContext()->setContextProperty("editor", &editor);
    engine.load(QUrl("qrc:/qml/Main.qml"));
    auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().value(0));
    QVERIFY(window && QTest::qWaitForWindowExposed(window));
    for (const bool audioOnly : {false, true}) {
        if (audioOnly) {
            QVERIFY(editor.detachVideoAudio(video));
            editor.toggleVisibility(video);
        }
        editor.seekFrame(30);
        const auto activePlayer = [&]() -> QQuickItem * {
            QList<QQuickItem *> items{window->contentItem()};
            while (!items.isEmpty()) {
                auto *item = items.takeLast();
                if (item->objectName() == "mediaPlayback" && item->property("enabledClip").toBool()) return item;
                items.append(item->childItems());
            }
            return nullptr;
        };
        QQuickItem *playback = nullptr;
        QTRY_VERIFY((playback = activePlayer()));
        QTRY_VERIFY_WITH_TIMEOUT(qAbs(playback->property("sourcePosition").toInt() - 500) < 60, 5000);
        QElapsedTimer elapsed;
        elapsed.start();
        editor.togglePlayback();
        int previous = -1, holds = 0, backwards = 0;
        qint64 sampleTime = 0, maxGap = 0;
        while (elapsed.elapsed() < 2800) {
            QTest::qWait(50);
            const int position = playback->property("sourcePosition").toInt();
            holds += position == previous;
            backwards += position < previous;
            previous = position;
            maxGap = qMax(maxGap, elapsed.elapsed() - sampleTime);
            sampleTime = elapsed.elapsed();
        }
        editor.togglePlayback();
        qInfo("%s: source %d ms, %d repeated and %d backward position samples, largest UI sample interval %lld ms",
              audioOnly ? "audio only" : "video and audio", previous, holds, backwards, maxGap);
        QVERIFY(previous > 2800);
    }
}

void UiTests::topTimelineLayerDrawsInFront() {
    QTemporaryDir directory;
    EditorController editor(nullptr, directory.path());
    QVERIFY(editor.configureProject(320, 180, 30, 1000));
    editor.addShape("rectangle");
    const auto lower = editor.selectedId();
    QVERIFY(editor.setLayerGeometry(lower, 160, 90, 120, 100));
    editor.setLayerColor(lower, QColor("#dd2222"));
    editor.addShape("rectangle");
    const auto upper = editor.selectedId();
    QVERIFY(editor.setLayerGeometry(upper, 160, 90, 140, 120));
    editor.setLayerColor(upper, QColor("#2255dd"));
    QCOMPARE(editor.timelineRows().first().toMap().value("id").toString(), upper);
    editor.selectLayer("");
    VideoExporter exporter(editor);
    EditorEngine engine;
    engine.rootContext()->setContextProperty("editor", &editor);
    engine.rootContext()->setContextProperty("videoExport", &exporter);
    engine.load(QUrl("qrc:/qml/Main.qml"));
    auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().value(0));
    QVERIFY(window && QTest::qWaitForWindowExposed(window));
    auto *canvas = findVisualItem(window->contentItem(), "compositeCanvas");
    QVERIFY(canvas);
    const auto sample = [&]() -> QColor {
        const auto capture = canvas->grabToImage(QSize(320, 180));
        if (!capture || !QTest::qWaitFor([&] { return !capture->image().isNull(); }, 2000)) return {};
        const auto image = capture->image();
        return image.pixelColor(image.width() / 2, image.height() / 2);
    };
    QCOMPARE(sample(), QColor("#2255dd"));
    const auto center = canvas->mapToScene({canvas->width() / 2, canvas->height() / 2}).toPoint();
    QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier, center);
    QCOMPARE(editor.selectedId(), upper);
    editor.selectLayer(lower);
    QVERIFY(editor.reorderSelectedTimelineRows(upper, false));
    editor.selectLayer("");
    QCOMPARE(editor.timelineRows().first().toMap().value("id").toString(), lower);
    QCOMPARE(sample(), QColor("#dd2222"));

    const QString file = directory.filePath("order.png");
    QSignalSpy finished(&exporter, &VideoExporter::completed);
    QVERIFY(exporter.startPng(canvas, QUrl::fromLocalFile(file), 320, 180));
    QTRY_COMPARE_WITH_TIMEOUT(finished.size(), 1, 10000);
    QVERIFY2(finished.first().first().toBool(), qPrintable(exporter.status()));
    const QImage exported(file);
    QVERIFY(!exported.isNull());
    QCOMPARE(exported.pixelColor(160, 90), QColor("#dd2222"));

    if (window->rendererInterface()->graphicsApi() != QSGRendererInterface::Software) {
        QVERIFY(editor.setLayerBlendMode(lower, 1));
        auto blend = sample();
        QVERIFY2(qAbs(blend.red() - 29) <= 3 && qAbs(blend.green() - 11) <= 3 && qAbs(blend.blue() - 29) <= 3,
                 qPrintable(blend.name()));
        QVERIFY(editor.setLayerBlendMode(upper, 2));
        QCOMPARE(sample(), blend);
    }
}

void UiTests::imageLayerAppearsInPreviewWithRelinkControl() {
    QTemporaryDir directory;
    const QString path = directory.filePath(QStringLiteral("source.png"));
    QImage image(80, 40, QImage::Format_ARGB32);
    image.fill(Qt::red);
    QVERIFY(image.save(path));
    EditorController editor(nullptr, directory.path());
    QVERIFY(editor.addImage(QUrl::fromLocalFile(path)));
    EditorEngine engine;
    engine.rootContext()->setContextProperty(QStringLiteral("editor"), &editor);
    engine.load(QUrl(QStringLiteral("qrc:/qml/Main.qml")));
    QVERIFY(!engine.rootObjects().isEmpty());
    auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
    QVERIFY(window);
    QQuickItem *imageItem = nullptr;
    QTRY_VERIFY_WITH_TIMEOUT((imageItem = findVisualItem(window->contentItem(), QStringLiteral("imageLayer"))), 1000);
    const QUrl preview = imageItem->property("source").toUrl();
    QCOMPARE(preview.scheme(), QStringLiteral("image"));
    QCOMPARE(preview.host(), QStringLiteral("lumi-media"));
    QTRY_COMPARE_WITH_TIMEOUT(imageItem->property("status").toInt(), 1, 3000);
    QVERIFY(engine.rootObjects().first()->findChild<QObject *>(QStringLiteral("relinkImage")));
}

void UiTests::transparentPngBlendsWithCanvas() {
    const auto path = QFINDTESTDATA("../test-media/03-alpha-target.png");
    QVERIFY(!path.isEmpty());
    QTemporaryDir directory;
    EditorController editor(nullptr, directory.path());
    QVERIFY(editor.configureProject(480, 320, 30, 5000));
    QVERIFY(editor.addImage(QUrl::fromLocalFile(path)));
    editor.selectLayer("");
    EditorEngine engine;
    engine.rootContext()->setContextProperty("editor", &editor);
    engine.load(QUrl("qrc:/qml/Main.qml"));
    QVERIFY(!engine.rootObjects().isEmpty());
    auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
    QVERIFY(QTest::qWaitForWindowExposed(window));
    auto *canvas = findVisualItem(window->contentItem(), "compositeCanvas");
    QQuickItem *image = nullptr;
    QTRY_VERIFY((image = findVisualItem(window->contentItem(), "imageLayer")));
    QTRY_COMPARE(image->property("status").toInt(), 1);
    QVERIFY(canvas);
    const auto capture = canvas->grabToImage(QSize(480, 320));
    QVERIFY(capture);
    QTRY_VERIFY_WITH_TIMEOUT(!capture->image().isNull(), 4000);
    const QImage result = capture->image();
    // grabToImage can return device pixels on a scaled Windows desktop.
    const auto sample = [&result](int x, int y) {
        return result.pixelColor(x * result.width() / 480, y * result.height() / 320);
    };
    const QColor background = canvas->property("color").value<QColor>();
    QCOMPARE(sample(24, 24), background);
    const auto mixed = sample(200, 175);
    QVERIFY(qAbs(mixed.red() - (background.red() + 62) / 2) < 4);
    QVERIFY(qAbs(mixed.green() - (background.green() + 145) / 2) < 4);
    QCOMPARE(sample(400, 160), QColor("#ffa500"));
}

void UiTests::timelineTrimsAndSplitsWithoutChangingAnimation() {
    QTemporaryDir directory;
    EditorController editor(nullptr, directory.path());
    editor.addShape(QStringLiteral("rectangle"));
    const QString originalId = editor.selectedId();
    editor.addPositionKeyframe();
    editor.seekFrame(90);
    editor.moveLayer(originalId, 1560, 540);
    QVERIFY(editor.setPositionKeyEasing(originalId, 90, QStringLiteral("ease-in")));
    const auto beforeCut = editor.positionAtFrame(originalId, 46);
    const auto atCut = editor.positionAtFrame(originalId, 47);

    EditorEngine engine;
    engine.rootContext()->setContextProperty(QStringLiteral("editor"), &editor);
    engine.load(QUrl(QStringLiteral("qrc:/qml/Main.qml")));
    QVERIFY(!engine.rootObjects().isEmpty());
    auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
    QVERIFY(QTest::qWaitForWindowExposed(window));
    auto *track = findVisualItem(window->contentItem(), QStringLiteral("timelineAssetDrop"));
    QVERIFY(track);
    const qreal trackWidth = track->width();
    const auto trim = [window, trackWidth](const QString &handleName, double fraction) {
        auto *handle = findVisualItem(window->contentItem(), handleName);
        if (!handle) return false;
        const QPoint from = handle->mapToScene(QPointF(handle->width() / 2, handle->height() / 2)).toPoint();
        const QPoint to = from + QPoint(qRound(trackWidth * fraction), 0);
        QTest::mousePress(window, Qt::LeftButton, Qt::NoModifier, from);
        QTest::mouseMove(window, to, 30);
        QTest::mouseRelease(window, Qt::LeftButton, Qt::NoModifier, to);
        return true;
    };
    const QString startHandle = QStringLiteral("clipStartHandle");
    const QString endHandle = QStringLiteral("clipEndHandle");
    QVERIFY(trim(startHandle, 0.2));
    QTRY_COMPARE(editor.layers().first().toMap().value("startMs").toInt(), 1000);
    QVERIFY(trim(endHandle, -0.5));
    QTRY_COMPARE(editor.layers().first().toMap().value("endMs").toInt(), 2500);
    QCOMPARE(editor.positionAtFrame(originalId, 47), atCut);
    QVERIFY(!findVisualItem(window->contentItem(), QStringLiteral("timelineKeyframe")));
    QVERIFY(trim(startHandle, -0.2));
    QTRY_COMPARE(editor.layers().first().toMap().value("startMs").toInt(), 0);
    QVERIFY(trim(endHandle, 0.5));
    QTRY_COMPARE(editor.layers().first().toMap().value("endMs").toInt(), 5000);
    QVERIFY(editor.hasPositionKeyframe(originalId, 90));

    auto *split = findVisualItem(window->contentItem(), QStringLiteral("splitLayer"));
    QVERIFY(split);
    editor.seekFrame(0);
    QVERIFY(!split->isEnabled());
    editor.seekFrame(47);
    QVERIFY(split->isEnabled());
    QTest::keyClick(window, Qt::Key_B, Qt::ControlModifier);
    QTRY_COMPARE(editor.layers().size(), 2);
    const QString rightId = editor.selectedId();
    QVERIFY(rightId != originalId);
    QCOMPARE(editor.layers().first().toMap().value("endMs").toInt(), 1566);
    QCOMPARE(editor.layers().last().toMap().value("startMs").toInt(), 1566);
    QCOMPARE(editor.positionAtFrame(originalId, 46), beforeCut);
    QCOMPARE(editor.positionAtFrame(rightId, 47), atCut);
    QVERIFY(editor.projectedLayer(originalId, 46).value("visible").toBool());
    QVERIFY(!editor.projectedLayer(originalId, 47).value("visible").toBool());
    QVERIFY(!editor.projectedLayer(rightId, 46).value("visible").toBool());
    QVERIFY(editor.projectedLayer(rightId, 47).value("visible").toBool());
    QCOMPARE(editor.assets().size(), 1);
    editor.undo();
    QCOMPARE(editor.layers().size(), 1);
    QCOMPARE(editor.layers().first().toMap().value("id").toString(), originalId);
    QCOMPARE(editor.layers().first().toMap().value("endMs").toInt(), 5000);
}

void UiTests::canvasNavigationAnchorsZoomAndRestoresFit() {
    QTemporaryDir directory;
    EditorController editor(nullptr, directory.path());
    editor.addShape("rectangle");
    const auto file = QUrl::fromLocalFile(directory.filePath("navigation.luma"));
    QVERIFY(editor.saveAs(file));
    QVERIFY(editor.openProject(file));
    editor.selectLayer(editor.layers().first().toMap()["id"].toString());
    const auto selected = editor.selectedId();
    const auto layers = editor.layers();
    const auto revision = editor.projectRevision();
    EditorEngine engine;
    engine.rootContext()->setContextProperty("editor", &editor);
    engine.load(QUrl("qrc:/qml/Main.qml"));
    auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().value(0));
    QVERIFY(window && QTest::qWaitForWindowExposed(window));
    auto item = [window](const char *name) { return findVisualItem(window->contentItem(), name); };
    auto *canvas = item("compositeCanvas");
    QVERIFY(canvas);
    auto span = [canvas] {
        return QLineF(canvas->mapToScene({0, 0}), canvas->mapToScene({canvas->width(), 0})).length();
    };
    const auto initialSpan = span();
    const auto initialOrigin = canvas->mapToScene({0, 0});
    const auto at = canvas->mapToScene({canvas->width() * 0.31, canvas->height() * 0.62}).toPoint();
    const auto canvasPoint = canvas->mapFromScene(at);
    QTest::mouseMove(window, at);
    QWheelEvent wheel(at, window->mapToGlobal(at), {}, {0, 120}, Qt::NoButton,
                      Qt::NoModifier, Qt::NoScrollPhase, false);
    QCoreApplication::sendEvent(window, &wheel);
    QVERIFY2(span() > initialSpan * 1.05, "Wheel over the preview should magnify the composition");
    QVERIFY(QLineF(canvas->mapToScene(canvasPoint), at).length() < 0.1);
    auto center = [](QQuickItem *i) {
        return i->mapToScene({i->width() / 2, i->height() / 2}).toPoint();
    };
    auto *plus = item("canvasZoomIn");
    auto *minus = item("canvasZoomOut");
    auto *fit = item("canvasFit");
    auto *label = item("canvasZoomLabel");
    QVERIFY(plus && minus && fit && label);
    const auto afterWheel = span();
    const auto percent = label->property("text").toString();
    const auto buttonPosition = center(plus);
    QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier, buttonPosition);
    QVERIFY(span() > afterWheel);
    QVERIFY(label->property("text").toString() != percent);
    QCOMPARE(center(plus), buttonPosition);
    QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier, center(minus));
    QVERIFY(qAbs(span() - afterWheel) < 0.1);
    // Drag over the selected shape and its anchor. Neither may receive the gesture.
    zoomAndPanCanvas(window, canvas);
    QCOMPARE(editor.selectedId(), selected);
    QCOMPARE(editor.layers(), layers);
    QCOMPARE(editor.projectRevision(), revision);
    QVERIFY(!editor.dirty());
    QVERIFY(!editor.canUndo());
    QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier, center(fit));
    QVERIFY(qAbs(span() - initialSpan) < 0.1);
    QVERIFY(QLineF(canvas->mapToScene({0, 0}), initialOrigin).length() < 0.1);
    QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier, center(plus));
    QVERIFY(editor.openProject(file));
    QVERIFY(qAbs(span() - initialSpan) < 0.1);
    QVERIFY(QLineF(canvas->mapToScene({0, 0}), initialOrigin).length() < 0.1);
}

void UiTests::canvasMiddleDragAndScrollBarsShareView() {
    QTemporaryDir directory;
    EditorController editor(nullptr, directory.path());
    editor.addShape("rectangle");
    const auto selected = editor.selectedId();
    const auto revision = editor.projectRevision();
    EditorEngine engine;
    engine.rootContext()->setContextProperty("editor", &editor);
    engine.load(QUrl("qrc:/qml/Main.qml"));
    auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().value(0));
    QVERIFY(window && QTest::qWaitForWindowExposed(window));
    const auto item = [window](const char *name) { return findVisualItem(window->contentItem(), name); };
    auto *canvas = item("compositeCanvas");
    auto *horizontal = item("canvasHorizontalScroll");
    auto *vertical = item("canvasVerticalScroll");
    auto *fit = item("canvasFit");
    QVERIFY(canvas && fit);
    const auto center = [](QQuickItem *target) {
        return target->mapToScene({target->width() / 2, target->height() / 2}).toPoint();
    };
    const auto origin = [&] { return canvas->mapToScene({0, 0}); };
    const auto initial = origin();
    const auto start = center(canvas);
    const QPoint pan(32, 24);
    QTest::mousePress(window, Qt::MiddleButton, Qt::NoModifier, start);
    QTest::mouseMove(window, start + pan);
    QTest::mouseRelease(window, Qt::MiddleButton, Qt::NoModifier, start + pan);
    QVERIFY(QLineF(origin() - initial, pan).length() < 1);
    QVERIFY(horizontal && vertical && horizontal->isVisible() && vertical->isVisible());
    const auto fraction = [](QQuickItem *bar) {
        return bar->property("position").toDouble() / (1 - bar->property("size").toDouble());
    };
    QVERIFY(fraction(horizontal) < 0.5);
    QVERIFY(fraction(vertical) < 0.5);

    QWheelEvent wheel(start, window->mapToGlobal(start), {}, {0, 360}, Qt::NoButton,
                      Qt::NoModifier, Qt::NoScrollPhase, false);
    QCoreApplication::sendEvent(window, &wheel);
    const qreal zoomedWidth = QLineF(origin(), canvas->mapToScene({canvas->width(), 0})).length();
    for (auto *bar : {horizontal, vertical}) {
        QCoreApplication::processEvents();
        auto *thumb = bar->property("contentItem").value<QQuickItem *>();
        QVERIFY(thumb);
        const auto before = origin();
        const auto from = center(thumb);
        const bool sideways = bar == horizontal;
        const auto end = sideways ? bar->mapToScene({bar->width() - 2, bar->height() / 2}).toPoint()
                                  : bar->mapToScene({bar->width() / 2, bar->height() - 2}).toPoint();
        QTest::mousePress(window, Qt::LeftButton, Qt::NoModifier, from);
        QTest::mouseMove(window, end);
        QTest::mouseRelease(window, Qt::LeftButton, Qt::NoModifier, end);
        QTRY_VERIFY(fraction(bar) > 0.98);
        QVERIFY(sideways ? origin().x() < before.x() - 5 : origin().y() < before.y() - 5);
        QVERIFY(qAbs(sideways ? origin().y() - before.y() : origin().x() - before.x()) < 0.1);
    }
    QVERIFY(qAbs(QLineF(origin(), canvas->mapToScene({canvas->width(), 0})).length() - zoomedWidth) < 0.1);
    QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier, center(fit));
    QTRY_VERIFY(QLineF(initial, origin()).length() < 0.1);
    QVERIFY(qAbs(fraction(horizontal) - 0.5) < 0.001 && qAbs(fraction(vertical) - 0.5) < 0.001);
    QVERIFY(!editor.playing());
    QCOMPARE(editor.selectedId(), selected);
    QCOMPARE(editor.projectRevision(), revision);
}

void UiTests::canvasNavigationRetainsFineLayerMovement() {
    EditorController editor;
    editor.addShape("rectangle");
    const auto id = editor.selectedId();
    const auto original = editor.positionAtFrame(id, 0);
    EditorEngine engine;
    engine.rootContext()->setContextProperty("editor", &editor);
    engine.load(QUrl("qrc:/qml/Main.qml"));
    auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().value(0));
    QVERIFY(window && QTest::qWaitForWindowExposed(window));
    auto *shape = findVisualItem(window->contentItem(), "canvasShape");
    auto *corner = findVisualItem(window->contentItem(), "transformCorner");
    auto *canvas = findVisualItem(window->contentItem(), "compositeCanvas");
    QVERIFY(shape && corner && canvas);
    auto screenWidth = [](QQuickItem *item) {
        return QLineF(item->mapToScene({0, 0}), item->mapToScene({item->width(), 0})).length();
    };
    const auto handleSize = screenWidth(corner);
    const auto start = shape->mapToScene({shape->width() / 4, shape->height() / 3}).toPoint();
    QWheelEvent wheel(start, window->mapToGlobal(start), {}, {0, 2400}, Qt::NoButton,
                      Qt::NoModifier, Qt::NoScrollPhase, false);
    QCoreApplication::sendEvent(window, &wheel);
    const qreal screenScale = screenWidth(canvas) / editor.projectWidth();
    QVERIFY(screenScale > 2);
    QVERIFY(qAbs(screenWidth(corner) - handleSize) < 0.01);
    QTest::mousePress(window, Qt::LeftButton, Qt::NoModifier, start);
    QTest::mouseMove(window, start + QPoint(2, 0));
    QTest::mouseRelease(window, Qt::LeftButton, Qt::NoModifier, start + QPoint(2, 0));
    const auto moved = editor.positionAtFrame(id, 0);
    QVERIFY(qAbs((moved["x"].toDouble() - original["x"].toDouble()) * screenScale - 2) < 0.02);
    QCOMPARE(moved["y"], original["y"]);
    editor.undo();
    QCOMPARE(editor.positionAtFrame(id, 0), original);
}

void UiTests::canvasNavigationKeepsSpaceInTextAndCancelsOnFocusLoss() {
    EditorController editor;
    QVERIFY(editor.createTextAt(200, 100));
    EditorEngine engine;
    engine.rootContext()->setContextProperty("editor", &editor);
    engine.load(QUrl("qrc:/qml/Main.qml"));
    auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().value(0));
    QVERIFY(window && QTest::qWaitForWindowExposed(window));
    auto *input = window->findChild<QQuickItem *>("layerText");
    auto *canvas = findVisualItem(window->contentItem(), "compositeCanvas");
    QVERIFY(input && canvas);
    const auto blank = canvas->mapToScene({canvas->width() / 2, canvas->height() / 2}).toPoint();
    QTest::mouseMove(window, blank);
    input->forceActiveFocus();
    QTest::keyClick(window, Qt::Key_A, Qt::ControlModifier);
    QTest::keyClick(window, Qt::Key_A);
    QTest::keyClick(window, Qt::Key_Space);
    QTest::keyClick(window, Qt::Key_B);
    QCOMPARE(input->property("text").toString(), QStringLiteral("a b"));
    canvas->forceActiveFocus();
    QCOMPARE(window->activeFocusItem(), canvas);
    const auto selection = editor.selectedId();
    QTest::mouseMove(window, blank - QPoint(2, 0));
    QTest::mouseMove(window, blank);
    QTest::keyPress(window, Qt::Key_Space);
    const QPoint pan(18, 9);
    const auto origin = canvas->mapToScene({0, 0});
    QTest::mousePress(window, Qt::LeftButton, Qt::NoModifier, blank);
    QTest::mouseMove(window, blank + pan);
    QVERIFY(QLineF(canvas->mapToScene({0, 0}) - origin, pan).length() < 1);
    // The key release can go to another app after Alt+Tab.
    QEvent deactivated(QEvent::WindowDeactivate);
    QCoreApplication::sendEvent(window, &deactivated);
    QTest::mouseMove(window, blank + pan * 2);
    QTest::mouseRelease(window, Qt::LeftButton, Qt::NoModifier, blank + pan * 2);
    QVERIFY(QLineF(canvas->mapToScene({0, 0}) - origin, pan).length() < 1);
    QCOMPARE(editor.selectedId(), selection);
    QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier, blank);
    QVERIFY(editor.selectedId().isEmpty());
    QTest::keyRelease(window, Qt::Key_Space);
}

void UiTests::spaceTogglesPlaybackWithoutDisruptingCanvasOrDialogs() {
    EditorController editor;
    QVERIFY(editor.createTextAt(200, 100));
    EditorEngine engine;
    engine.rootContext()->setContextProperty("editor", &editor);
    engine.load(QUrl("qrc:/qml/Main.qml"));
    auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().value(0));
    QVERIFY(window && QTest::qWaitForWindowExposed(window));
    auto *canvas = findVisualItem(window->contentItem(), "compositeCanvas");
    auto *play = findVisualItem(window->contentItem(), "playButton");
    auto *nextFrame = findVisualItem(window->contentItem(), "nextFrameButton");
    auto *text = window->findChild<QQuickItem *>("layerText");
    auto *prompt = window->findChild<QObject *>("unsavedDialog");
    QVERIFY(canvas && play && nextFrame && text && prompt);
    const auto center = [](QQuickItem *item) {
        return item->mapToScene({item->width() / 2, item->height() / 2}).toPoint();
    };

    QTest::mouseMove(window, center(play));
    play->forceActiveFocus();
    QTest::keyPress(window, Qt::Key_Space);
    QVERIFY(!editor.playing());
    QKeyEvent repeatedPress(QEvent::KeyPress, Qt::Key_Space, Qt::NoModifier, QStringLiteral(" "), true);
    QKeyEvent repeatedRelease(QEvent::KeyRelease, Qt::Key_Space, Qt::NoModifier, QStringLiteral(" "), true);
    QCoreApplication::sendEvent(window, &repeatedPress);
    QCoreApplication::sendEvent(window, &repeatedRelease);
    QVERIFY(!editor.playing());
    QTest::keyRelease(window, Qt::Key_Space);
    QVERIFY(editor.playing());
    QTest::keyClick(window, Qt::Key_Space);
    QVERIFY(!editor.playing());

    nextFrame->forceActiveFocus();
    QTest::keyClick(window, Qt::Key_Space);
    QVERIFY(editor.playing());
    QTest::keyClick(window, Qt::Key_Space);
    QVERIFY(!editor.playing());

    const QPoint pan(24, 12);
    const auto from = center(canvas);
    const auto initial = canvas->mapToScene({0, 0});
    QTest::mouseMove(window, from);
    QTest::keyClick(window, Qt::Key_Space);
    QVERIFY(editor.playing());
    QTest::keyClick(window, Qt::Key_Space);
    QVERIFY(!editor.playing());
    QTest::keyPress(window, Qt::Key_Space);
    QTest::mousePress(window, Qt::LeftButton, Qt::NoModifier, from);
    QTest::mouseMove(window, from + pan);
    QTest::mouseRelease(window, Qt::LeftButton, Qt::NoModifier, from + pan);
    QTest::keyRelease(window, Qt::Key_Space);
    QVERIFY(!editor.playing());
    QVERIFY(QLineF(canvas->mapToScene({0, 0}) - initial, pan).length() < 1.5);

    text->forceActiveFocus();
    QTest::keyClick(window, Qt::Key_A, Qt::ControlModifier);
    QTest::keyClick(window, Qt::Key_A);
    QTest::keyClick(window, Qt::Key_Space);
    QTest::keyClick(window, Qt::Key_B);
    QCOMPARE(text->property("text").toString(), QStringLiteral("a b"));
    QVERIFY(!editor.playing());
    canvas->forceActiveFocus();
    QVERIFY(QMetaObject::invokeMethod(prompt, "open"));
    QTRY_VERIFY(prompt->property("visible").toBool());
    QTest::keyClick(window, Qt::Key_Space);
    QVERIFY(!editor.playing());
    QVERIFY(QMetaObject::invokeMethod(prompt, "close"));
    QTRY_VERIFY(!prompt->property("visible").toBool());

    canvas->forceActiveFocus();
    QTest::keyPress(window, Qt::Key_Space);
    QEvent deactivated(QEvent::WindowDeactivate);
    QCoreApplication::sendEvent(window, &deactivated);
    QTest::keyRelease(window, Qt::Key_Space);
    QVERIFY(!editor.playing());
}

void UiTests::timelineBeatMarksPlaybackAndPersists() {
    QTest::failOnWarning(QRegularExpression(".*TimelineBeatMarkers.qml.*(ReferenceError|TypeError).*"));
    QTemporaryDir directory;
    EditorController editor(nullptr, directory.path());
    QVERIFY(editor.configureProject(640, 480, 10, 8000));
    const auto sample = QFINDTESTDATA("../test-media/04-sync-beeps.wav");
    QVERIFY(!sample.isEmpty());
    if (QStandardPaths::findExecutable("ffprobe").isEmpty()) QSKIP("ffprobe is required");
    QVERIFY(editor.addMedia(QUrl::fromLocalFile(sample)));
    QTRY_COMPARE(editor.assets().size(), 1);
    QVERIFY(editor.addAssetToTimeline(editor.assets().first().toMap().value("id").toString(), 0));
    EditorEngine engine;
    engine.rootContext()->setContextProperty("editor", &editor);
    engine.load(QUrl("qrc:/qml/Main.qml"));
    auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().value(0));
    QVERIFY(window && QTest::qWaitForWindowExposed(window));
    const auto item = [window](const QString &name) { return findVisualItem(window->contentItem(), name); };
    auto *add = item("addBeatMarker");
    auto *ruler = item("timelineRuler");
    auto *play = item("playButton");
    QVERIFY(add && ruler && play);
    const auto click = [window](QQuickItem *target) {
        QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier,
                          target->mapToScene({target->width() / 2, target->height() / 2}).toPoint());
    };
    const auto beats = [&] { return editor.property("beatMarkers").toList(); };
    click(add);
    QCOMPARE(beats(), QVariantList{0});
    editor.seekFrame(1);
    click(add);
    QCOMPARE(beats(), (QVariantList{0, 100}));
    click(play);
    QTRY_VERIFY(editor.currentFrame() >= 10);
    const int before = editor.currentFrame();
    QTest::keyClick(window, Qt::Key_M);
    QVERIFY(editor.playing());
    QTRY_COMPARE(beats().size(), 3);
    QVERIFY(beats().last().toInt() >= before * 100 && beats().last().toInt() <= editor.currentFrame() * 100);
    click(play);
    auto *marker = item("timelineBeatMarker");
    QVERIFY(marker);
    QTest::qWait(50);
    const QPoint from = marker->mapToScene({marker->width() / 2, marker->height() / 2}).toPoint();
    const QPoint to = ruler->mapToScene({ruler->width() / 4, ruler->mapFromScene(from).y()}).toPoint();
    QTest::mousePress(window, Qt::LeftButton, Qt::NoModifier, from);
    QTest::mouseMove(window, to, 20);
    QTest::mouseRelease(window, Qt::LeftButton, Qt::NoModifier, to);
    QTRY_VERIFY2(beats().contains(2000), qPrintable(QString::fromUtf8(QJsonDocument::fromVariant(beats()).toJson(QJsonDocument::Compact))));
    QVERIFY(!beats().contains(0) && beats().contains(100));
    editor.undo();
    QCOMPARE(beats().first().toInt(), 0);
    editor.redo();
    QVERIFY(beats().contains(2000));
    const auto prior = beats();
    const auto file = QUrl::fromLocalFile(directory.filePath("beats.luma"));
    QVERIFY(editor.saveAs(file));
    editor.newProject();
    QCOMPARE(beats().size(), 0);
    QVERIFY(editor.openProject(file));
    QCOMPARE(beats(), prior);
    editor.seekFrame(20);
    QQuickItem *playback = nullptr;
    QTRY_VERIFY((playback = item("mediaPlayback")));
    QTRY_COMPARE(playback->property("sourcePosition").toInt(), 2000);
    editor.selectLayer(editor.layers().first().toMap().value("id").toString());
    QTRY_VERIFY((marker = item("timelineBeatMarker")));
    QTest::qWait(50);
    const auto removed = marker->property("timeMs").toInt();
    click(marker);
    QTest::keyClick(window, Qt::Key_Delete);
    QTRY_VERIFY(!beats().contains(removed));
    QCOMPARE(editor.layers().size(), 1);
    QVERIFY(editor.createTextAt(40, 40));
    QQuickItem *text = nullptr;
    QTRY_VERIFY((text = item("layerText")) && text->isVisible());
    text->forceActiveFocus();
    const auto remaining = beats();
    const auto initial = text->property("text").toString();
    QTest::keyClick(window, Qt::Key_End);
    QTest::keyClick(window, Qt::Key_M);
    QCOMPARE(beats(), remaining);
    QVERIFY(text->property("text").toString() != initial);
}

void UiTests::timelineSnapsClipAndKeysToBeats() {
    QTemporaryDir directory;
    EditorController editor(nullptr, directory.path());
    editor.addShape("rectangle");
    const auto id = editor.selectedId();
    QVERIFY(editor.setLayerTiming(id, 0, 1000));
    QVERIFY(editor.togglePropertyKey(id, "position", 10));
    EditorEngine engine;
    engine.rootContext()->setContextProperty("editor", &editor);
    engine.load(QUrl("qrc:/qml/Main.qml"));
    auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().value(0));
    QVERIFY(window && QTest::qWaitForWindowExposed(window));
    const auto item = [window](const QString &name) { return findVisualItem(window->contentItem(), name); };
    auto *ruler = item("timelineRuler");
    auto *add = item("addBeatMarker");
    auto *toggle = item("snapToBeats");
    QQuickItem *clip = nullptr;
    QVERIFY(ruler && add && toggle);
    QTRY_VERIFY((clip = item("timelineClip")) && clip->width() > 100);
    const auto center = [](QQuickItem *part) { return part->mapToScene({part->width() / 2, part->height() / 2}).toPoint(); };
    const auto click = [&](QQuickItem *part) { QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier, center(part)); };
    const auto drag = [&](QQuickItem *part, int frames) {
        const auto from = center(part);
        const auto to = from + QPoint(qRound(frames * ruler->width() / 150.0), 0);
        QTest::mousePress(window, Qt::LeftButton, Qt::NoModifier, from);
        QTest::mouseMove(window, to, 20);
        QTest::mouseRelease(window, Qt::LeftButton, Qt::NoModifier, to);
    };
    editor.seekFrame(45);
    click(add);
    drag(clip, 14);
    QCOMPARE(editor.layers().first().toMap().value("startMs").toInt(), 500);
    editor.undo();
    click(toggle);
    drag(clip, 14);
    QCOMPARE(editor.layers().first().toMap().value("startMs").toInt(), 466);
    editor.undo();
    click(toggle);

    editor.seekFrame(20);
    click(add);
    auto *expand = item("toggleAnimationTracks");
    QVERIFY(expand && QMetaObject::invokeMethod(expand, "clicked"));
    QQuickItem *key = nullptr;
    QTRY_VERIFY((key = item("propertyKeyframe-position")));
    QTest::qWait(80);
    drag(key, 9);
    QVERIFY(editor.hasPropertyKey(id, "position", 20));
    QVERIFY(!editor.hasPropertyKey(id, "position", 19));

    editor.seekFrame(2);
    click(add);
    QVERIFY(editor.configureProject(1920, 1080, 24, 5000));
    QVERIFY(editor.moveLayerInTime(id, 1000));
    QTRY_VERIFY((clip = item("timelineClip")) && clip->x() > 100);
    const auto from = center(clip);
    const auto to = from - QPoint(qRound(920 * ruler->width() / 5000.0), 0);
    QTest::mousePress(window, Qt::LeftButton, Qt::NoModifier, from);
    QTest::mouseMove(window, to, 20);
    QTest::mouseRelease(window, Qt::LeftButton, Qt::NoModifier, to);
    QCOMPARE(editor.layers().first().toMap().value("startMs").toInt(), 66);
}

void UiTests::timelineViewportHandlesButtonsAndWheel() {
    QTemporaryDir directory;
    EditorController editor(nullptr, directory.path());
    for (int i = 0; i < 10; ++i) editor.addShape("rectangle");
    const auto layersBefore = editor.layers();
    EditorEngine engine;
    engine.rootContext()->setContextProperty("editor", &editor);
    engine.load(QUrl("qrc:/qml/Main.qml"));
    QVERIFY(!engine.rootObjects().isEmpty());
    auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
    QVERIFY(QTest::qWaitForWindowExposed(window));
    auto item = [window](const char *name) { return findVisualItem(window->contentItem(), name); };
    auto *panel = item("timelinePanel");
    auto *ruler = item("timelineRuler");
    auto *list = item("timelineLayerList");
    auto *left = item("timelineScrollStart");
    auto *right = item("timelineScrollEnd");
    auto *body = item("timelineScrollThumb");
    auto *plus = item("timelineZoomIn");
    auto *minus = item("timelineZoomOut");
    QVERIFY(panel && ruler && list && left && right && body && plus && minus);
    auto range = [panel] { return panel->property("range").toPointF(); };
    auto center = [](QQuickItem *i) {
        return i->mapToScene(QPointF(i->width() / 2, i->height() / 2)).toPoint();
    };
    auto drag = [&](QQuickItem *i, int dx) {
        const auto from = center(i);
        const auto to = from + QPoint(dx, 0);
        QTest::mousePress(window, Qt::LeftButton, Qt::NoModifier, from);
        QTest::mouseMove(window, to, 20);
        QTest::mouseRelease(window, Qt::LeftButton, Qt::NoModifier, to);
    };
    const auto dx = qRound(ruler->width() / 8);
    QCOMPARE(range(), QPointF(0, 1));
    drag(left, dx);
    QVERIFY(range().x() > 0.1);
    QCOMPARE(range().y(), 1.);
    auto start = range().x();
    drag(right, -dx);
    QCOMPARE(range().x(), start);
    QVERIFY(range().y() < 0.9);
    auto size = range().y() - range().x();
    drag(body, dx / 2);
    QVERIFY(range().x() > start);
    QVERIFY(qAbs(range().y() - range().x() - size) < 0.00001);
    QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier, center(plus));
    QVERIFY(range().y() - range().x() < size);
    QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier, center(minus));
    QVERIFY(qAbs(range().y() - range().x() - size) < 0.00001);

    const auto point = ruler->mapToScene(QPointF(ruler->width() / 3, ruler->height() / 2)).toPoint();
    auto wheel = [&](const QPoint &where, Qt::KeyboardModifiers mods, int angle) {
        QWheelEvent event(where, window->mapToGlobal(where), {}, {0, angle}, Qt::NoButton, mods, Qt::NoScrollPhase, false);
        QCoreApplication::sendEvent(window, &event);
    };
    QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier, point);
    const auto anchorFrame = editor.currentFrame();
    QVERIFY(anchorFrame > 0);
    wheel(point, Qt::ControlModifier, 120);
    QVERIFY(range().y() - range().x() < size);
    QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier, point);
    QCOMPARE(editor.currentFrame(), anchorFrame);
    start = range().x();
    const auto initialY = list->property("contentY").toReal();
    wheel(center(list), Qt::ShiftModifier, -120);
    QVERIFY(range().x() > start);
    QCOMPARE(list->property("contentY").toReal(), initialY);
    const auto beforeVertical = range();
    wheel(center(list), Qt::NoModifier, -120);
    QVERIFY(list->property("contentY").toReal() > initialY);
    QCOMPARE(range(), beforeVertical);
    const auto afterWheel = list->property("contentY").toReal();
    auto *verticalBar = item("timelineVerticalScroll");
    QVERIFY(verticalBar);
    QVERIFY(verticalBar->property("interactive").toBool());
    QQuickItem *verticalThumb = verticalBar->property("contentItem").value<QQuickItem *>();
    QVERIFY(verticalThumb && verticalThumb->isVisible());
    const auto thumbStart = center(verticalThumb);
    const auto thumbEnd = thumbStart + QPoint(0, qRound(verticalBar->height() * 0.25));
    QTest::mousePress(window, Qt::LeftButton, Qt::NoModifier, thumbStart);
    QTest::mouseMove(window, thumbEnd, 20);
    QTest::mouseRelease(window, Qt::LeftButton, Qt::NoModifier, thumbEnd);
    const auto afterVerticalThumb = list->property("contentY").toReal();
    QVERIFY(afterVerticalThumb > afterWheel);
    QCOMPARE(range(), beforeVertical);
    const auto empty = list->mapToScene({list->width() - 24, list->height() * 0.75}).toPoint();
    QTest::mousePress(window, Qt::LeftButton, Qt::NoModifier, empty);
    QTest::mouseMove(window, empty + QPoint(0, -60), 20);
    QTest::mouseRelease(window, Qt::LeftButton, Qt::NoModifier, empty + QPoint(0, -60));
    QCOMPARE(list->property("contentY").toReal(), afterVerticalThumb);
    QCOMPARE(editor.layers(), layersBefore);
}

void UiTests::timelineTrimsWhenPointerLeavesItsRow() {
    QTemporaryDir directory;
    EditorController editor(nullptr, directory.path());
    for (int i = 0; i < 10; ++i) editor.addShape("ellipse");
    editor.addShape("rectangle");
    const auto id = editor.selectedId();
    QVERIFY(editor.setLayerTiming(id, 1000, 4000));
    EditorEngine engine;
    engine.rootContext()->setContextProperty("editor", &editor);
    engine.load(QUrl("qrc:/qml/Main.qml"));
    auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().value(0));
    QVERIFY(window && QTest::qWaitForWindowExposed(window));
    const auto item = [window](const QString &name) { return findVisualItem(window->contentItem(), name); };
    auto *list = item("timelineLayerList");
    auto *timeline = item("timelineAssetDrop");
    auto *row = item("timelineRow_" + id);
    QVERIFY(list && timeline && row);
    const auto drag = [&](const QString &name, int timeDelta, int dy) {
        auto *handle = findVisualItem(row, name);
        if (!handle) return false;
        const auto from = handle->mapToScene({handle->width() / 2, handle->height() / 2}).toPoint();
        const auto to = from + QPoint(qRound(timeline->width() * timeDelta / editor.durationMs()), dy);
        QTest::mousePress(window, Qt::LeftButton, Qt::NoModifier, from);
        QTest::mouseMove(window, from + QPoint(0, dy), 20);
        QTest::mouseMove(window, to, 20);
        QTest::mouseRelease(window, Qt::LeftButton, Qt::NoModifier, to);
        return true;
    };
    const auto originalY = list->property("contentY").toReal();
    QVERIFY(drag("clipStartHandle", 500, -70));
    QTRY_COMPARE(editor.layers().last().toMap().value("startMs").toInt(), 1500);
    QVERIFY(drag("clipEndHandle", -500, 60));
    QTRY_COMPARE(editor.layers().last().toMap().value("endMs").toInt(), 3500);
    QCOMPARE(list->property("contentY").toReal(), originalY);
    editor.undo();
    editor.undo();
    QCOMPARE(editor.layers().last().toMap().value("startMs").toInt(), 1000);
    QCOMPARE(editor.layers().last().toMap().value("endMs").toInt(), 4000);
}

void UiTests::timelineClipDragPreviewsTrackAndCollision() {
    QTemporaryDir directory;
    EditorController editor(nullptr, directory.path());
    QVERIFY(editor.configureProject(640, 480, 10, 5000));
    editor.addShape("rectangle");
    const auto a = editor.selectedId();
    QVERIFY(editor.setLayerTiming(a, 1000, 2000));
    editor.addShape("ellipse");
    const auto b = editor.selectedId();
    QVERIFY(editor.setLayerTiming(b, 2800, 3800));
    EditorEngine engine;
    engine.rootContext()->setContextProperty("editor", &editor);
    engine.load(QUrl("qrc:/qml/Main.qml"));
    auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().value(0));
    QVERIFY(window && QTest::qWaitForWindowExposed(window));
    const auto item = [window](const QString &name) { return findVisualItem(window->contentItem(), name); };
    auto *track = item("timelineAssetDrop");
    auto *target = item("timelineRow_" + a);
    auto *source = findVisualItem(item("timelineRow_" + b), "timelineClip");
    QVERIFY(track && target && source);
    const auto from = source->mapToScene({source->width() / 2, source->height() / 2}).toPoint();
    const auto y = target->mapToScene({0, 27}).toPoint().y();
    const auto to = QPoint(from.x() - qRound(track->width() * 1300 / 5000), y);
    QTest::mousePress(window, Qt::LeftButton, Qt::NoModifier, from);
    QTest::mouseMove(window, to, 30);
    auto *ghost = item("timelineDraggedClip");
    auto *preview = item("timelineClipDropPreview");
    QVERIFY(ghost && preview);
    QTRY_VERIFY(ghost->isVisible() && preview->isVisible());
    QCOMPARE(preview->property("startMs").toInt(), 2000);
    QCOMPARE(preview->property("trackId").toString(), a);
    QCOMPARE(editor.timelineModel()->rowCount(), 2);
    {
        bool flashedAtOrigin = false;
        bool dropPreviewSurvivedRemoval = false;
        const auto opacityWatch = connect(source, &QQuickItem::opacityChanged, this, [&] {
            if (source->opacity() == 1 && editor.timelineModel()->rowCount() == 2)
                flashedAtOrigin = true;
        });
        const auto removalWatch = connect(editor.timelineModel(), &QAbstractItemModel::rowsAboutToBeRemoved, this, [&] {
            dropPreviewSurvivedRemoval = preview->isVisible() && ghost->isVisible()
                && qAbs(ghost->x() - preview->x()) < 0.1 && qAbs(ghost->y() - preview->y()) < 0.1;
        });
        const auto disconnectWatches = qScopeGuard([&] {
            disconnect(opacityWatch);
            disconnect(removalWatch);
        });
        QTest::mouseRelease(window, Qt::LeftButton, Qt::NoModifier, to);
        QTRY_COMPARE(editor.timelineModel()->rowCount(), 1);
        QVERIFY2(!flashedAtOrigin, "The source clip became fully visible before the cross-track move committed");
        QVERIFY(dropPreviewSurvivedRemoval);
    }
    QCOMPARE(editor.selectedId(), b);
    QCOMPARE(editor.layers().last().toMap().value("startMs").toInt(), 2000);
    QVERIFY(!preview->isVisible());
    editor.undo();
    QTRY_COMPARE(editor.timelineModel()->rowCount(), 2);
    QCOMPARE(editor.layers().last().toMap().value("startMs").toInt(), 2800);

    // A closer overlap cannot move to the left of A when the gap is too short.
    QVERIFY(editor.setLayerTiming(a, 700, 2000));
    QTRY_VERIFY((source = findVisualItem(item("timelineClipItem_" + b), "timelineClip")));
    const auto secondFrom = source->mapToScene({source->width() / 2, source->height() / 2}).toPoint();
    const auto fallback = QPoint(secondFrom.x() - qRound(track->width() * 1800 / 5000), y);
    QTest::mousePress(window, Qt::LeftButton, Qt::NoModifier, secondFrom);
    QTest::mouseMove(window, fallback, 30);
    QTRY_VERIFY(preview->isVisible());
    QCOMPARE(preview->property("trackId").toString(), b);
    QCOMPARE(preview->property("startMs").toInt(), 1000);
    {
        bool flashedAtOrigin = false;
        const auto watch = connect(source, &QQuickItem::opacityChanged, this, [&] {
            if (source->opacity() == 1 && editor.layers().last().toMap().value("startMs").toInt() == 2800)
                flashedAtOrigin = true;
        });
        const auto disconnectWatch = qScopeGuard([&] { disconnect(watch); });
        QTest::mouseRelease(window, Qt::LeftButton, Qt::NoModifier, fallback);
        QTRY_COMPARE(editor.layers().last().toMap().value("startMs").toInt(), 1000);
        QVERIFY2(!flashedAtOrigin, "The source clip became fully visible before the same-track move committed");
    }
    QCOMPARE(editor.timelineModel()->rowCount(), 2);

    QVERIFY(editor.moveClipToTrack(b, a, 2000));
    QTRY_VERIFY((source = findVisualItem(item("timelineClipItem_" + b), "timelineClip")));
    QTest::mouseClick(window, Qt::RightButton, Qt::NoModifier,
                      source->mapToScene({source->width() / 2, source->height() / 2}).toPoint());
    QQuickItem *detach = nullptr;
    QTRY_VERIFY((detach = item("separateClipTrack")) && detach->isVisible());
    QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier,
                      detach->mapToScene({detach->width() / 2, detach->height() / 2}).toPoint());
    QTRY_COMPARE(editor.timelineModel()->rowCount(), 2);
    QCOMPARE(editor.layers().last().toMap().value("startMs").toInt(), 2000);
}

void UiTests::timelineClipDragScrollsAtBothEdgesAndCanCancel() {
    QTemporaryDir directory;
    EditorController editor(nullptr, directory.path());
    QVERIFY(editor.configureProject(640, 480, 10, 5000));
    for (int i = 0; i < 16; ++i) {
        editor.addShape("rectangle");
        QVERIFY(editor.setLayerTiming(editor.selectedId(), 0, 500));
    }
    editor.addShape("ellipse");
    const auto draggedId = editor.selectedId();
    QVERIFY(editor.setLayerTiming(draggedId, 0, 500));
    const auto before = editor.layers();
    EditorEngine engine;
    engine.rootContext()->setContextProperty("editor", &editor);
    engine.load(QUrl("qrc:/qml/Main.qml"));
    auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().value(0));
    QVERIFY(window && QTest::qWaitForWindowExposed(window));
    const auto item = [window](const QString &name) { return findVisualItem(window->contentItem(), name); };
    auto *panel = item("timelinePanel");
    auto *area = item("timelineAssetDrop");
    auto *list = item("timelineLayerList");
    auto *clip = findVisualItem(item("timelineClipItem_" + draggedId), "timelineClip");
    auto *preview = item("timelineClipDropPreview");
    QVERIFY(panel && area && list && clip && preview);
    QVERIFY(panel->setProperty("range", QPointF(0, 0.5)));
    const auto from = clip->mapToScene({clip->width() / 2, clip->height() / 2}).toPoint();
    const QPoint edge(area->mapToScene({area->width() - 4, 0}).toPoint().x(),
                      list->mapToScene({0, list->height() - 4}).toPoint().y());
    const auto initialY = list->property("contentY").toReal();
    QTest::mousePress(window, Qt::LeftButton, Qt::NoModifier, from);
    QTest::mouseMove(window, edge, 30);
    QTRY_VERIFY(panel->property("range").toPointF().x() > 0.04);
    QTRY_VERIFY(list->property("contentY").toReal() > initialY + 54);
    QTRY_VERIFY(preview->isVisible() && preview->property("startMs").toInt() > 2000);
    QVERIFY(preview->property("trackId").toString() != draggedId);
    QCOMPARE(editor.layers(), before);
    QTest::keyClick(window, Qt::Key_Escape);
    QTRY_VERIFY(!preview->isVisible());
    QTest::mouseRelease(window, Qt::LeftButton, Qt::NoModifier, edge);
    QCOMPARE(editor.layers(), before);
}

void UiTests::timelineDisplaysLayerStartAndDuration() {
    EditorController editor;
    editor.addShape(QStringLiteral("rectangle"));
    const QString id = editor.selectedId();
    EditorEngine engine;
    engine.rootContext()->setContextProperty(QStringLiteral("editor"), &editor);
    engine.load(QUrl(QStringLiteral("qrc:/qml/Main.qml")));
    QVERIFY(!engine.rootObjects().isEmpty());
    auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
    QVERIFY(window);
    QQuickItem *clip = nullptr;
    QTRY_VERIFY_WITH_TIMEOUT((clip = findVisualItem(window->contentItem(), QStringLiteral("timelineClip"))), 1000);
    const qreal initialWidth = clip->width();
    const qreal initialX = clip->x();
    QVERIFY(editor.setLayerTiming(id, 1000, 3000));
    QCoreApplication::processEvents();
    clip = findVisualItem(window->contentItem(), QStringLiteral("timelineClip"));
    QVERIFY(clip);
    QVERIFY2(clip->x() > initialX, "图层开始时间没有反映在时间线上");
    QVERIFY2(clip->width() < initialWidth / 2, "图层时长没有反映在时间线上");
}

static void verifyWaveform(QQuickWindow *window, const QString &layerId,
                           QList<int> sounding, QList<int> silent) {
    const auto row = [&] { return findVisualItem(window->contentItem(), "timelineClipItem_" + layerId); };
    QQuickItem *item = nullptr;
    QTRY_VERIFY_WITH_TIMEOUT((item = findVisualItem(row(), "timelineWaveform")) && item->width() > 0, 2000);
    const auto clip = findVisualItem(row(), "timelineClip");
    QVERIFY(clip);
    const auto scale = clip->property("pixelsPerMs").toDouble();
    const auto hasInk = [item, clip, scale](const QImage &image, int timeMs) {
        const int x = qRound(item->mapFromItem(clip, QPointF(timeMs * scale, 0)).x() * image.width() / item->width());
        return x >= 0 && x < image.width() && image.pixelColor(x, image.height() / 2).alpha() > 0;
    };
    auto frame = item->grabToImage();
    QVERIFY(frame);
    QTRY_VERIFY(!frame->image().isNull());
    QImage image = frame->image();
    // The first render can occur while FFmpeg is still decoding the source.
    QElapsedTimer wait;
    wait.start();
    while (!hasInk(image, sounding.first()) && wait.elapsed() < 5000) {
        frame = item->grabToImage();
        QVERIFY(frame);
        QTRY_VERIFY(!frame->image().isNull());
        image = frame->image();
    }
    for (int timeMs : sounding) QVERIFY2(hasInk(image, timeMs), qPrintable(QString::number(timeMs)));
    for (int timeMs : silent) QVERIFY2(!hasInk(image, timeMs), qPrintable(QString::number(timeMs)));
}

void UiTests::timelineWaveformsFollowSourceTime() {
    if (QStandardPaths::findExecutable("ffmpeg").isEmpty() || QStandardPaths::findExecutable("ffprobe").isEmpty())
        QSKIP("FFmpeg and ffprobe are required for the waveform fixtures");
    const auto beeps = QFINDTESTDATA("../test-media/04-sync-beeps.wav");
    QVERIFY(!beeps.isEmpty());
    QTemporaryDir directory;
    EditorController editor(nullptr, directory.path());
    QVERIFY(editor.configureProject(640, 480, 10, 5000));
    QVERIFY(editor.addMedia(QUrl::fromLocalFile(beeps)));
    QTRY_COMPARE(editor.assets().size(), 1);
    QVERIFY(editor.addAssetToTimeline(editor.assets().first().toMap().value("id").toString(), 0));
    const auto id = editor.selectedId();
    const auto original = QUrl::fromLocalFile(directory.filePath("full-waveform.luma"));
    QVERIFY(editor.saveAs(original));
    QFile projectFile(original.toLocalFile());
    QVERIFY(projectFile.open(QIODevice::ReadOnly));
    auto project = QJsonDocument::fromJson(projectFile.readAll()).object();
    projectFile.close();
    auto layers = project.value("layers").toArray();
    QCOMPARE(layers.size(), 1);
    auto layer = layers.first().toObject();
    layer.insert("endMs", 750);
    layer.insert("mediaDurationMs", 750);
    layers[0] = layer;
    project.insert("layers", layers);
    QFile shorter(directory.filePath("shorter-metadata.luma"));
    QVERIFY(shorter.open(QIODevice::WriteOnly));
    QVERIFY(shorter.write(QJsonDocument(project).toJson()) > 0);
    shorter.close();
    QVERIFY(editor.openProject(QUrl::fromLocalFile(shorter.fileName())));

    EditorEngine engine;
    engine.rootContext()->setContextProperty("editor", &editor);
    engine.load(QUrl("qrc:/qml/Main.qml"));
    auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().value(0));
    QVERIFY(window && QTest::qWaitForWindowExposed(window));
    verifyWaveform(window, id, {70}, {400});
    if (QTest::currentTestFailed()) return;

    // Editing and recreating delegates for this source must reuse its decoded peaks.
    const auto savedPath = qgetenv("PATH");
    const auto restorePath = qScopeGuard([&] { qputenv("PATH", savedPath); });
    QVERIFY(qputenv("PATH", QDir::toNativeSeparators(directory.path()).toUtf8()));
    QVERIFY(QStandardPaths::findExecutable("ffmpeg").isEmpty());

    // An earlier project recorded a shorter duration for this exact same file.
    QVERIFY(editor.openProject(original));
    verifyWaveform(window, id, {70, 1070}, {400, 1500});
    if (QTest::currentTestFailed()) return;
    QVERIFY(editor.setLayerTiming(id, 300, 3800));
    verifyWaveform(window, id, {770, 1770}, {100, 1070});
    QVERIFY(editor.moveLayerInTime(id, 800));
    verifyWaveform(window, id, {770, 1770}, {100, 1070});
    const auto panel = findVisualItem(window->contentItem(), "timelinePanel");
    QVERIFY(panel);
    QVERIFY(panel->setProperty("range", QPointF(0.9, 1)));
    QTRY_VERIFY(!findVisualItem(findVisualItem(window->contentItem(), "timelineRow_" + id), "timelineWaveform"));
    QVERIFY(panel->setProperty("range", QPointF(0.26, 0.66)));
    verifyWaveform(window, id, {770, 1770}, {650, 1070});
    QVERIFY(panel->setProperty("range", QPointF(0, 1)));
    editor.seekFrame(19);
    QVERIFY(editor.splitSelectedLayer());
    verifyWaveform(window, id, {770}, {100, 1070});
    verifyWaveform(window, editor.selectedId(), {670, 1670}, {250, 950});
}

void UiTests::timelineWaveformsPreserveDelayedStereoPeaks() {
    const auto ffmpeg = QStandardPaths::findExecutable("ffmpeg");
    if (ffmpeg.isEmpty() || QStandardPaths::findExecutable("ffprobe").isEmpty())
        QSKIP("FFmpeg and ffprobe are required for the waveform fixtures");
    const auto silent = QFINDTESTDATA("../test-media/02-portrait-silent-24fps.mov");
    QVERIFY(!silent.isEmpty());
    QTemporaryDir directory;
    const auto delayed = directory.filePath("delayed-stereo.mov");
    QProcess create;
    create.start(ffmpeg, {"-v", "error", "-f", "lavfi", "-i", "color=s=64x48:r=4:d=2",
        "-itsoffset", "0.5", "-f", "lavfi", "-i",
        "aevalsrc=0.6*sin(2*PI*440*t)|-0.6*sin(2*PI*440*t):s=48000:d=1",
        "-c:v", "libx264", "-c:a", "pcm_s16le", delayed});
    QVERIFY(create.waitForFinished(10000));
    QVERIFY2(create.exitCode() == 0, create.readAllStandardError());

    EditorController editor(nullptr, directory.path());
    QVERIFY(editor.configureProject(640, 480, 10, 5000));
    QVERIFY(editor.addMedia(QUrl::fromLocalFile(silent)));
    QTRY_COMPARE(editor.assets().size(), 1);
    QVERIFY(editor.addAssetToTimeline(editor.assets().first().toMap().value("id").toString(), 0));
    const auto silentId = editor.selectedId();
    QVERIFY(editor.addMedia(QUrl::fromLocalFile(delayed)));
    QTRY_COMPARE(editor.assets().size(), 2);
    QVERIFY(editor.addAssetToTimeline(editor.assets().last().toMap().value("id").toString(), 0));
    const auto delayedId = editor.selectedId();

    EditorEngine engine;
    engine.rootContext()->setContextProperty("editor", &editor);
    engine.load(QUrl("qrc:/qml/Main.qml"));
    auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().value(0));
    QVERIFY(window && QTest::qWaitForWindowExposed(window));
    verifyWaveform(window, delayedId, {570, 1100}, {120, 400, 1700});
    const auto row = findVisualItem(window->contentItem(), "timelineRow_" + silentId);
    QVERIFY(row);
    QVERIFY(!findVisualItem(row, "timelineWaveform"));
}

void UiTests::pausedVideoFollowsClipMoveAndHistory() {
    const auto ffmpeg = QStandardPaths::findExecutable("ffmpeg");
    if (ffmpeg.isEmpty() || QStandardPaths::findExecutable("ffprobe").isEmpty())
        QSKIP("FFmpeg and ffprobe are required for the preview fixture");
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString path = directory.filePath("preview-colors.mp4");
    QProcess create;
    create.start(ffmpeg, {"-v", "error", "-f", "lavfi", "-i",
        "color=c=red:s=64x48:r=12:d=3,drawbox=color=lime:t=fill:enable='between(t,0.75,1.5)',"
        "drawbox=color=blue:t=fill:enable='gte(t,1.75)'",
        "-c:v", "libx264", "-pix_fmt", "yuv420p", path});
    QVERIFY(create.waitForFinished(10000));
    QVERIFY2(create.exitCode() == 0, create.readAllStandardError().constData());

    EditorController editor(nullptr, directory.path());
    QVERIFY(editor.configureProject(640, 480, 12, 5000));
    QVERIFY(editor.addMedia(QUrl::fromLocalFile(path)));
    QTRY_COMPARE(editor.assets().size(), 1);
    QVERIFY(editor.addAssetToTimeline(editor.assets().first().toMap().value("id").toString(), 0));
    const QString id = editor.selectedId();
    EditorEngine engine;
    engine.rootContext()->setContextProperty("editor", &editor);
    engine.load(QUrl("qrc:/qml/Main.qml"));
    QVERIFY(!engine.rootObjects().isEmpty());
    auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
    QVERIFY(window && QTest::qWaitForWindowExposed(window));
    auto *playback = findVisualItem(window->contentItem(), "mediaPlayback");
    QVERIFY(playback);
    auto *sink = playback->property("videoSink").value<QVideoSink *>();
    QVERIFY(sink);
    const auto sourcePosition = [playback] { return playback->property("sourcePosition").toInt(); };
    // Sample the decoded frame delivered to VideoOutput so this also runs offscreen.
    const auto previewColor = [sink]() -> QString {
        const QImage image = sink->videoFrame().toImage();
        if (image.isNull()) return {};
        const auto color = image.pixelColor(image.width() / 2, image.height() / 2);
        if (color.red() > 200 && color.green() < 50 && color.blue() < 50) return "red";
        if (color.green() > 200 && color.red() < 50 && color.blue() < 50) return "green";
        if (color.blue() > 200 && color.red() < 50 && color.green() < 50) return "blue";
        return color.name();
    };

    editor.seekFrame(24);
    QTRY_COMPARE_WITH_TIMEOUT(sourcePosition(), 2000, 4000);
    QTRY_COMPARE_WITH_TIMEOUT(previewColor(), QString("blue"), 4000);
    auto *clip = findVisualItem(window->contentItem(), "timelineClip");
    QVERIFY(clip);
    const QPoint from = clip->mapToScene({clip->width() / 2, clip->height() / 2}).toPoint();
    const QPoint delta(qRound(1000 * clip->property("pixelsPerMs").toReal()), 0);
    QTest::mousePress(window, Qt::LeftButton, Qt::NoModifier, from);
    QTest::mouseMove(window, from + delta / 2);
    QTest::mouseMove(window, from + delta);
    QTest::mouseRelease(window, Qt::LeftButton, Qt::NoModifier, from + delta);
    QCOMPARE(editor.layers().first().toMap().value("startMs").toInt(), 1000);
    QCOMPARE(editor.currentFrame(), 24);
    QVERIFY(!editor.playing());
    QTRY_COMPARE_WITH_TIMEOUT(sourcePosition(), 1000, 4000);
    QTRY_COMPARE_WITH_TIMEOUT(previewColor(), QString("green"), 4000);

    editor.undo();
    QTRY_COMPARE_WITH_TIMEOUT(previewColor(), QString("blue"), 4000);
    editor.redo();
    QTRY_COMPARE_WITH_TIMEOUT(previewColor(), QString("green"), 4000);

    // Trimming changes the clip bounds while the source origin remains at 1000 ms.
    QVERIFY(editor.setLayerTiming(id, 1500, 4000));
    QCOMPARE(editor.currentFrame(), 24);
    QCOMPARE(sourcePosition(), 1000);
    QCOMPARE(previewColor(), QString("green"));
    editor.seekFrame(18);
    QTRY_COMPARE_WITH_TIMEOUT(previewColor(), QString("red"), 4000);
    editor.togglePlayback();
    QTRY_COMPARE_WITH_TIMEOUT(previewColor(), QString("green"), 4000);
    editor.togglePlayback();
    QVERIFY(!editor.playing());
}

void UiTests::exportsManyShortAudioClips() {
    const auto ffmpeg = QStandardPaths::findExecutable("ffmpeg");
    if (ffmpeg.isEmpty()) QSKIP("FFmpeg is required for the large mix");
    const auto wav = QFINDTESTDATA("../test-media/04-sync-beeps.wav");
    QVERIFY(!wav.isEmpty());
    QTemporaryDir dir;
    Project project;
    project.width = 320;
    project.height = 180;
    project.fps = 60;
    for (int i = 0; i < 150; ++i) {
        Layer clip;
        clip.name = clip.type = "audio";
        clip.id = QString::number(i);
        clip.trackId = "audio-track";
        clip.sourcePath = QFileInfo(wav).absoluteFilePath();
        clip.mediaDurationMs = 8000;
        clip.mediaHasAudio = true;
        clip.startMs = i * 5000 / 150;
        clip.endMs = (i + 1) * 5000 / 150;
        project.layers.append(clip);
    }
    const auto path = dir.filePath("mix.luma");
    QVERIFY(ProjectStore::save(path, project));
    EditorController editor(nullptr, dir.path());
    QVERIFY2(editor.openProject(QUrl::fromLocalFile(path)), qPrintable(editor.lastError()));
    VideoExporter exporter(editor);
    EditorEngine engine;
    engine.rootContext()->setContextProperty("editor", &editor);
    engine.rootContext()->setContextProperty("videoExport", &exporter);
    engine.load(QUrl("qrc:/qml/Main.qml"));
    auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().value(0));
    QVERIFY(window && QTest::qWaitForWindowExposed(window));
    auto *canvas = findVisualItem(window->contentItem(), "compositeCanvas");
    const auto output = dir.filePath("mix.mp4");
    QSignalSpy done(&exporter, &VideoExporter::completed);
    QVERIFY(exporter.start(canvas, QUrl::fromLocalFile(output), 320, 180, 1, 1, "cpu"));
    QTRY_COMPARE_WITH_TIMEOUT(done.size(), 1, 60000);
    QVERIFY2(done.first().first().toBool(), qPrintable(exporter.status()));
    QProcess decode;
    decode.start(ffmpeg, {"-v", "error", "-i", output, "-map", "0:a:0", "-ac", "1", "-ar", "8000",
                         "-c:a", "pcm_s16le", "-f", "s16le", "pipe:1"});
    QVERIFY(decode.waitForFinished(10000));
    QCOMPARE(decode.exitCode(), 0);
    const auto samples = decode.readAllStandardOutput();
    QVERIFY(samples.size() >= 79000 && samples.size() <= 82000);
    int audible = 0;
    for (qsizetype i = 0; i + 1 < samples.size(); i += 2)
        audible += std::abs(int(qFromLittleEndian<qint16>(samples.constData() + i))) > 500;
    QVERIFY(audible > 1000);
}

QTEST_MAIN(UiTests)
#include "ui_tests.moc"
