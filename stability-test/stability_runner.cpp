#include "core/editorcontroller.h"
#include "core/mediasafety.h"
#include "core/projectstore.h"
#include "ui/editorengine.h"
#include "ui/focuscommitfilter.h"
#include "ui/videoexporter.h"

#include <QDateTime>
#include <QDir>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QGuiApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QQmlContext>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QRandomGenerator>
#include <QSaveFile>
#include <QSettings>
#include <QTextStream>
#include <QTimer>
#include <atomic>
#include <windows.h>
#include <psapi.h>

namespace {
constexpr int SceneCount = 24;
constexpr quint32 Seed = 0x1a119e;

int sceneStart(int scene) {
    return scene == SceneCount - 1 ? Project::MaxDurationMs - 30000 : scene * 300000;
}

bool writeJson(const QString &path, const QJsonObject &object) {
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly)) return false;
    const QByteArray bytes = QJsonDocument(object).toJson();
    return file.write(bytes) == bytes.size() && file.commit();
}

bool importTimedMedia(EditorController &editor, const QUrl &url) {
    QEventLoop waiting;
    bool imported = false;
    QObject::connect(&editor, &EditorController::assetsChanged, &waiting, [&] {
        imported = true;
        waiting.quit();
    });
    QObject::connect(&editor, &EditorController::mediaImportFailed, &waiting, &QEventLoop::quit);
    QTimer::singleShot(12000, &waiting, &QEventLoop::quit);
    if (!editor.addMedia(url)) return false;
    waiting.exec();
    return imported;
}

bool prepare(const QDir &root) {
    const QString path = root.filePath("two-hour.luma");
    EditorController editor(nullptr, root.filePath("prepare-recovery"));
    if (!editor.createProject(1920, 1080, 30, Project::MaxDurationMs)) return false;
    QJsonArray imports;
    const QDir media(root.filePath("media"));
    for (const auto &file : media.entryInfoList(QDir::Files, QDir::Name)) {
        const QString extension = file.suffix().toLower();
        if (extension == "json") continue;
        const bool svg = extension == "svg";
        const bool timed = QStringList{"mp4", "mov", "m4a", "mp3", "wav"}.contains(extension);
        const auto url = QUrl::fromLocalFile(file.absoluteFilePath());
        const bool imported = timed ? importTimedMedia(editor, url) : svg ? editor.addSvg(url) : editor.addImage(url);
        const bool decoded = imported && (timed || !MediaSafety::image(file.absoluteFilePath(), svg, {}).isNull());
        QJsonObject item{{"file", file.fileName()}, {"imported", imported}};
        if (!timed) item.insert("decoded", decoded);
        if (!decoded) item.insert("error", imported ? "Qt image decode failed" : editor.lastError());
        imports.append(item);
    }
    Project project;
    QString error;
    if (!editor.saveAs(QUrl::fromLocalFile(path)) || !ProjectStore::load(path, &project, &error)) {
        qCritical().noquote() << "Fixture import/save failed:" << editor.lastError() << error;
        return false;
    }
    project.name = QStringLiteral("2 小时稳定性测试");
    project.layers.clear();
    QVector<Layer> images, videos, audio;
    for (const auto &asset : project.assets) {
        if (asset.type == "video") videos.append(asset);
        else if (asset.type == "audio") audio.append(asset);
        else images.append(asset);
    }
    if (images.isEmpty() || videos.size() != 2 || audio.size() != 3) {
        writeJson(root.filePath("imports.json"), {{"files", imports}});
        return false;
    }
    Layer background;
    background.id = "background";
    background.name = QStringLiteral("贯穿全程的背景");
    background.width = project.width * 2;
    background.height = project.height * 2;
    background.color = QColor("#102241");
    background.endMs = project.durationMs;
    project.layers.append(background);
    Layer camera;
    camera.id = "camera";
    camera.name = QStringLiteral("主摄像机");
    camera.type = "camera";
    camera.depth = -1663;
    camera.endMs = project.durationMs;
    for (int i = 0; i <= SceneCount; ++i) {
        const int time = i == SceneCount ? project.durationMs - 1000 : sceneStart(i);
        camera.positionKeys.append({double(time), QPointF(960 + 12 * (i % 4), 540 - 10 * (i % 3)), "linear"});
    }
    project.defaultCameraId = camera.id;
    project.layers.append(camera);
    QRandomGenerator random(Seed);
    for (int scene = 0; scene < SceneCount; ++scene) {
        const int start = sceneStart(scene);
        int number = 0;
        auto add = [&](Layer layer, int end) {
            layer.assetId = layer.id;
            layer.id = QStringLiteral("scene-%1-%2").arg(scene).arg(++number);
            layer.startMs = start;
            layer.endMs = end;
            layer.mediaOriginMs = start;
            layer.x = 350 + random.bounded(1220);
            layer.y = 220 + random.bounded(640);
            layer.depth = random.bounded(350);
            if (layer.isMedia()) {
                layer.endMs = qMin(end, start + layer.mediaDurationMs);
                if (layer.mediaHasAudio) {
                    layer.volume = 4;
                    layer.audioFades = {600, 900, 0, layer.endMs - start};
                }
            }
            if (layer.hasArtwork()) {
                layer.width *= 0.68;
                layer.height *= 0.68;
                layer.positionKeys = {
                    {double(start), QPointF(layer.x, layer.y), "linear"},
                    {double(start + 8000), QPointF(layer.x + 95, layer.y - 72), "ease-in-out"},
                    {double(start + 23000), QPointF(layer.x - 65, layer.y + 48), "linear"}
                };
            }
            project.layers.append(std::move(layer));
        };
        for (const auto &video : videos) add(video, start + 26000);
        for (int i = 0; i < 3; ++i) add(images[(scene * 3 + i) % images.size()], start + 27000);
        add(audio[scene % audio.size()], start + 26000);
        for (int i = 0; i < 3; ++i) {
            Layer shape;
            shape.type = i == 0 ? "ellipse" : i == 1 ? "polygon" : "rectangle";
            shape.name = QStringLiteral("场景 %1 · 图形 %2").arg(scene + 1).arg(i + 1);
            shape.color = QColor::fromHsv(random.bounded(360), 170, 230, 200);
            add(shape, start + 27000);
        }
    }
    const qsizetype expected = project.layers.size();
    if (!ProjectStore::save(path, project, &error) || !ProjectStore::load(path, &project, &error)
        || project.layers.size() != expected || project.durationMs != Project::MaxDurationMs) {
        qCritical().noquote() << "Fixture round trip failed:" << error;
        return false;
    }
    return writeJson(root.filePath("imports.json"), {{"files", imports}, {"layers", project.layers.size()},
                     {"assets", project.assets.size()}, {"durationMs", project.durationMs}, {"seed", int(Seed)}});
}

struct Sample {
    double workingMiB = 0;
    double privateMiB = 0;
    qint64 cpuMs = 0;
};

Sample processSample() {
    const HANDLE process = GetCurrentProcess();
    PROCESS_MEMORY_COUNTERS_EX memory{};
    const bool gotMemory = GetProcessMemoryInfo(process, reinterpret_cast<PROCESS_MEMORY_COUNTERS *>(&memory), sizeof(memory));
    FILETIME created{}, exited{}, kernel{}, user{};
    const auto ticks = [](FILETIME time) {
        return (quint64(time.dwHighDateTime) << 32) + time.dwLowDateTime;
    };
    const qint64 cpu = GetProcessTimes(process, &created, &exited, &kernel, &user)
        ? qint64((ticks(kernel) + ticks(user)) / 10000) : 0;
    constexpr double BytesInMiB = 1024 * 1024;
    return {gotMemory ? memory.WorkingSetSize / BytesInMiB : 0.0,
            gotMemory ? memory.PrivateUsage / BytesInMiB : 0.0, cpu};
}

bool verifySaved(EditorController &editor, const QString &path, qsizetype &savedLayers) {
    Project project;
    QString error;
    if (!editor.saveAs(QUrl::fromLocalFile(path)) || !ProjectStore::load(path, &project, &error)) {
        qCritical().noquote() << "Save/reopen failed:" << editor.lastError() << error;
        return false;
    }
    savedLayers = project.layers.size();
    return project.durationMs == Project::MaxDurationMs && project.layers.size() == editor.timelineModel()->rowCount()
        && !project.assets.isEmpty() && !project.layers[1].positionKeys.isEmpty();
}

int run(QGuiApplication &app, const QDir &root, const QDir &output, int seconds) {
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, output.filePath("settings"));
    QQuickStyle::setStyle(QStringLiteral("Basic"));
    FocusCommitFilter focusFilter;
    app.installEventFilter(&focusFilter);
    EditorController editor(nullptr, output.filePath("recovery"));
    editor.closeProject();
    VideoExporter exporter(editor);
    EditorEngine engine;
    engine.rootContext()->setContextProperty("editor", &editor);
    engine.rootContext()->setContextProperty("videoExport", &exporter);
    engine.load(QUrl("qrc:/qml/Main.qml"));
    if (engine.rootObjects().isEmpty()) return 1;
    auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().constFirst());
    if (!window || !editor.openProject(QUrl::fromLocalFile(root.filePath("two-hour.luma")))) return 2;
    window->show();
    window->requestActivate();
    editor.configureAutoSave(true, 1);

    const QString workingPath = output.filePath("working.luma");
    QFile samples(output.filePath("metrics.csv"));
    QFile edits(output.filePath("edits.csv"));
    if (!samples.open(QIODevice::WriteOnly | QIODevice::Text) || !edits.open(QIODevice::WriteOnly | QIODevice::Text)) return 3;
    QTextStream metrics(&samples), editsLog(&edits);
    metrics << "elapsed_ms,working_mib,private_mib,cpu_ms,rendered_frames,max_event_delay_ms,playhead_frame,exposed,playing,recovery_files\n" << Qt::flush;
    editsLog << "elapsed_ms,scene,edit_ms,save_reload_ms,ok,max_action_ms,slowest_action\n" << Qt::flush;
    std::atomic<qint64> frames = 0;
    QObject::connect(window, &QQuickWindow::frameSwapped, window, [&] { ++frames; }, Qt::DirectConnection);
    QElapsedTimer clock;
    const QString started = QDateTime::currentDateTimeUtc().toString(Qt::ISODate);
    clock.start();
    qint64 lastTick = 0, maxDelay = 0, intervalDelay = 0, nextSample = 0, nextEdit = 0;
    int stallsOverOneSecond = 0;
    qint64 playbackMs = 0;
    int cycles = 0, saves = 0, failures = 0, maxPlayhead = 0, captureCount = 0;
    int canvasResets = 0, timelineResets = 0;
    QObject::connect(editor.layerModel(), &QAbstractItemModel::modelReset, &app, [&] { ++canvasResets; });
    QObject::connect(editor.timelineModel(), &QAbstractItemModel::modelReset, &app, [&] { ++timelineResets; });
    bool finished = false, exposed = false, wasPlaying = false, tailChecked = false;
    double peakWorking = 0, peakPrivate = 0;
    qsizetype savedLayers = 0;
    QRandomGenerator random(Seed);
    QTimer timer;
    timer.setTimerType(Qt::PreciseTimer);
    timer.setInterval(200);
    QObject::connect(&timer, &QTimer::timeout, &app, [&] {
        const qint64 now = clock.elapsed();
        const qint64 elapsedSinceTick = now - lastTick;
        if (wasPlaying) playbackMs += elapsedSinceTick;
        lastTick = now;
        exposed |= window->isExposed();
        const qint64 delay = qMax(qint64(0), elapsedSinceTick - timer.interval());
        intervalDelay = qMax(intervalDelay, delay);
        maxDelay = qMax(maxDelay, delay);
        if (delay >= 1000) ++stallsOverOneSecond;
        maxPlayhead = qMax(maxPlayhead, editor.currentFrame());
        if (now >= nextSample) {
            const Sample memory = processSample();
            peakWorking = qMax(peakWorking, memory.workingMiB);
            peakPrivate = qMax(peakPrivate, memory.privateMiB);
            metrics << now << ',' << memory.workingMiB << ',' << memory.privateMiB << ',' << memory.cpuMs
                    << ',' << frames.load() << ',' << intervalDelay << ',' << editor.currentFrame() << ','
                    << window->isExposed() << ',' << editor.playing() << ',' << editor.recoveryEntries().size() << '\n' << Qt::flush;
            intervalDelay = 0;
            nextSample = now + 5000;
        }
        if (now >= qint64(seconds) * 1000) {
            timer.stop();
            if (editor.playing()) editor.togglePlayback();
            editor.seekFrame(editor.maxFrame());
            tailChecked = editor.currentFrame() == 215999;
            maxPlayhead = qMax(maxPlayhead, editor.currentFrame());
            const auto recoveries = editor.recoveryEntries();
            Project recovered;
            const bool recoveryOk = !recoveries.isEmpty()
                && ProjectStore::load(recoveries.constFirst().toMap().value("path").toString(), &recovered)
                && recovered.durationMs == Project::MaxDurationMs;
            const bool finalSaved = verifySaved(editor, workingPath, savedLayers);
            saves += finalSaved;
            const bool d3d11 = window->rendererInterface()->graphicsApi() == QSGRendererInterface::Direct3D11;
            const bool ok = finalSaved && !failures && tailChecked && exposed && d3d11 && frames.load() > 0
                && (seconds < 75 || recoveryOk);
            finished = writeJson(output.filePath("summary.json"), {
                {"success", ok}, {"startedUtc", started}, {"finishedUtc", QDateTime::currentDateTimeUtc().toString(Qt::ISODate)},
                {"requestedSeconds", seconds}, {"realElapsedMs", now}, {"playingMs", playbackMs},
                {"projectDurationMs", editor.durationMs()}, {"seed", int(Seed)}, {"d3d11", d3d11},
                {"windowExposed", exposed}, {"renderedFrames", frames.load()}, {"maxPlayheadFrame", maxPlayhead},
                {"peakWorkingMiB", peakWorking}, {"peakPrivateMiB", peakPrivate}, {"maxEventDelayMs", maxDelay},
                {"eventDelaysOverOneSecond", stallsOverOneSecond},
                {"canvasModelResets", canvasResets}, {"timelineModelResets", timelineResets},
                {"editCycles", cycles}, {"editFailures", failures}, {"verifiedSaves", saves},
                {"savedLayers", savedLayers}, {"recoveryFiles", recoveries.size()}, {"recoveryReadback", recoveryOk},
                {"windowCaptures", captureCount}, {"lastFrameSeek", tailChecked}
            });
            app.exit(ok && finished ? 0 : 4);
            return;
        }
        if (now >= nextEdit) {
            if (editor.playing()) editor.togglePlayback();
            const int scene = cycles % SceneCount;
            const int start = sceneStart(scene) + 1000 + random.bounded(4000);
            editor.seekFrame(start * 30 / 1000);
            const qint64 editStarted = clock.elapsed();
            qint64 maxActionMs = 0;
            const char *slowestAction = "";
            const auto timed = [&](const char *name, const auto &action) {
                const qint64 startedAction = clock.elapsed();
                const bool succeeded = action();
                const qint64 elapsed = clock.elapsed() - startedAction;
                if (elapsed > maxActionMs) {
                    maxActionMs = elapsed;
                    slowestAction = name;
                }
                return succeeded;
            };
            const QStringList shapes{"rectangle", "ellipse", "polygon", "path"};
            bool ok = timed("add", [&] {
                editor.addShape(shapes[random.bounded(int(shapes.size()))]);
                return !editor.selectedId().isEmpty();
            });
            const QString id = editor.selectedId();
            ok &= timed("trim", [&] { return editor.setLayerTiming(id, start, start + 16000); });
            ok &= timed("geometry", [&] {
                return editor.setLayerGeometry(id, 260 + random.bounded(1420), 180 + random.bounded(720), 180, 180);
            });
            const int firstKeyFrame = editor.currentFrame() + 1;
            ok &= timed("key", [&] { return editor.togglePropertyKey(id, "position", firstKeyFrame); });
            ok &= editor.hasPropertyKey(id, "position", firstKeyFrame);
            editor.seekFrame(firstKeyFrame + 9);
            ok &= timed("position", [&] {
                return editor.editAnimatedProperty(id, "position", 300 + random.bounded(1300), 180 + random.bounded(700));
            });
            ok &= editor.hasPropertyKey(id, "position", editor.currentFrame());
            ok &= timed("undo", [&] { editor.undo(); return !editor.hasPropertyKey(id, "position", editor.currentFrame()); });
            ok &= timed("redo", [&] { editor.redo(); return editor.hasPropertyKey(id, "position", editor.currentFrame()); });
            if (cycles % 4 == 1) {
                ok &= timed("split", [&] { return editor.splitLayer(id, editor.currentFrame() + 60); });
                ok &= timed("undo-split", [&] { editor.undo(); return editor.hasPropertyKey(id, "position", editor.currentFrame()); });
            }
            if (cycles % 5 == 2) {
                editor.selectLayer(id);
                ok &= timed("duplicate", [&] { return editor.duplicateSelectedLayers(); });
                timed("remove-copy", [&] { editor.removeSelected(); return true; });
            }
            if (cycles % 4 != 0) {
                editor.selectLayer(id);
                timed("remove", [&] { editor.removeSelected(); return true; });
            }
            ++cycles;
            const qint64 editMs = clock.elapsed() - editStarted;
            qint64 saveMs = -1;
            if (cycles % 7 == 0) {
                const qint64 saveStarted = clock.elapsed();
                const bool saved = verifySaved(editor, workingPath, savedLayers);
                ok &= saved;
                saves += saved;
                saveMs = clock.elapsed() - saveStarted;
            }
            failures += !ok;
            editsLog << now << ',' << scene + 1 << ',' << editMs << ',' << saveMs << ',' << ok
                     << ',' << maxActionMs << ',' << slowestAction << '\n' << Qt::flush;
            nextEdit = now + 13000;
            editor.togglePlayback();
            if ((cycles == 1 || cycles % 46 == 0) && window->isExposed()) {
                QTimer::singleShot(2000, window, [&, captureCycle = cycles] {
                    const auto image = window->grabWindow();
                    if (!image.isNull() && image.save(output.filePath(QStringLiteral("window-%1.png").arg(captureCycle))))
                        ++captureCount;
                });
            }
        }
        wasPlaying = editor.playing();
    });
    timer.start();
    const int code = app.exec();
    QObject::disconnect(window, nullptr, window, nullptr);
    return finished ? code : 5;
}
}

int main(int argc, char **argv) {
    qputenv("QT_MEDIA_BACKEND", "ffmpeg");
    qputenv("QT_FFMPEG_PROTOCOL_WHITELIST", "file");
    QGuiApplication app(argc, argv);
    QCoreApplication::setOrganizationName("LumiMotionStability");
    QCoreApplication::setApplicationName("LumiMotionStability");
    const auto args = app.arguments();
    if (args.size() == 3 && args[1] == "--prepare") return prepare(QDir(args[2])) ? 0 : 6;
    if (args.size() != 5 || args[1] != "--run") return 7;
    QDir output(args[3]);
    bool durationOk = false;
    const int seconds = args[4].toInt(&durationOk);
    if (!durationOk || seconds < 3 || !QDir().mkpath(output.absolutePath())) return 8;
    return run(app, QDir(args[2]), output, seconds);
}
