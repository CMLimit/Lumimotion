#include "videoexporter.h"
#include "core/stagedoutput.h"
#include "core/editorcontroller.h"
#include "core/mediasource.h"
#include "core/mediatools.h"
#include "core/positiontrack.h"
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QFutureWatcher>
#include <QQuickItemGrabResult>
#include <QQuickWindow>
#include <QRegularExpression>
#include <QSaveFile>
#include <QTimer>
#include <QtConcurrentRun>
#include <QtEndian>
#include <QtMath>
#include <array>
#include <atomic>
#include <bit>
#include <cmath>
#include <optional>
#include <utility>

namespace {
QString seconds(double ms) { return QString::number(ms / 1000, 'f', 6); }

const QString VolumeTrack = QStringLiteral("volume");

bool hasVolumeEnvelope(const Layer &clip) {
    const auto keys = clip.animation.constFind(VolumeTrack);
    return clip.mediaHasAudio && !clip.audioMuted
        && (clip.audioFades.active() || (keys != clip.animation.cend() && keys->size() > 1));
}

QString volumeEnvelopePath(const QTemporaryDir &directory, qsizetype clipIndex) {
    return directory.filePath(QStringLiteral("gain-%1.f32").arg(clipIndex));
}

bool writeVolumeEnvelope(const Layer &clip, const QString &path, const std::atomic_bool &cancelled) {
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly)) return false;
    const auto keys = clip.animation.value(VolumeTrack);
    std::array<quint32, 4096> chunk;
    // One sample per project millisecond, with endpoint padding for resampling.
    const int count = clip.endMs - clip.startMs + 2;
    for (int offset = 0; offset < count;) {
        if (cancelled.load()) return false;
        const int size = qMin(int(chunk.size()), count - offset);
        for (int i = 0; i < size; ++i) {
            const double time = qMin(clip.endMs, clip.startMs + offset + i);
            const float gain = float(PositionTrack::evaluate(keys, time, {clip.volume, 0}).x() / 100
                * clip.audioFades.gain(time - clip.mediaOriginMs));
            chunk[i] = qToLittleEndian(std::bit_cast<quint32>(gain));
        }
        const qint64 bytes = qint64(size) * sizeof(quint32);
        if (file.write(reinterpret_cast<const char *>(chunk.data()), bytes) != bytes) return false;
        offset += size;
    }
    return file.flush();
}

struct AudioInputs {
    QStringList args;
    QStringList filters;
    QString streams;
    int inputIndex = -1;
    int audioCount = 0;

    bool append(const Layer &clip, qsizetype index, const QTemporaryDir &directory) {
        if (!clip.mediaHasAudio) return true;
        const auto media = MediaSource::identify(clip.sourcePath);
        if (media.path.isEmpty()) return false;
        const int sourceStartMs = clip.startMs - clip.mediaOriginMs;
        // Compressed audio needs decoder preroll. Apply the exact cut to the decoded samples.
        const int prerollMs = qMin(sourceStartMs, 1000);
        const int seekMs = sourceStartMs - prerollMs;
        args << "-protocol_whitelist" << "file" << "-f" << media.demuxer;
        if (seekMs > 0) args << "-ss" << seconds(seekMs);
        args << "-t" << seconds(prerollMs + clip.endMs - clip.startMs) << "-i" << media.path;
        const int audioInput = ++inputIndex;
        const QString label = QStringLiteral("[a%1]").arg(++audioCount);
        const QString delay = QStringLiteral("adelay=%1:all=1%2").arg(clip.startMs).arg(label);
        // Keep the source-relative time so the resampler can fill a late audio start with silence.
        const QString prepared = QStringLiteral("[%1:a:0]atrim=start=%2,asetpts=PTS-%2/TB,"
            "aresample=48000:async=1:first_pts=0,aformat=channel_layouts=stereo")
            .arg(audioInput).arg(seconds(prerollMs));
        if (hasVolumeEnvelope(clip)) {
            args << "-protocol_whitelist" << "file" << "-f" << "f32le" << "-ar" << "1000" << "-ac" << "1"
                 << "-i" << volumeEnvelopePath(directory, index);
            const QString audio = QStringLiteral("[clip%1]").arg(audioCount);
            const QString gain = QStringLiteral("[gain%1]").arg(audioCount);
            filters << prepared + audio;
            // Interpolate between gain samples without overshoot or attenuating constant gain.
            filters << QStringLiteral("[%1:a:0]aresample=48000:filter_size=2:phase_shift=0:linear_interp=1,"
                "pan=stereo|c0=c0|c1=c0%2")
                .arg(++inputIndex).arg(gain);
            filters << audio + gain + QStringLiteral("amultiply,") + delay;
        } else {
            const double gain = clip.audioMuted ? 0 : PositionTrack::value(clip, VolumeTrack, clip.startMs).x() / 100;
            const QString volume = gain == 1 ? QString() : QStringLiteral("volume=%1,").arg(gain, 0, 'g', 15);
            filters << prepared + ',' + volume + delay;
        }
        streams += label;
        return true;
    }

    void appendMixFile(const QString &path) {
        args << "-i" << path;
        const QString label = QStringLiteral("[a%1]").arg(++audioCount);
        filters << QStringLiteral("[%1:a:0]anull%2").arg(++inputIndex).arg(label);
        streams += label;
    }

    QStringList mixOptions(bool finalMix) {
        if (audioCount == 0) return {};
        const auto tail = finalMix ? QStringLiteral(",apad,alimiter=limit=0.95:level=0:latency=1[audio]")
                                   : QStringLiteral("[audio]");
        filters << streams + QStringLiteral("amix=inputs=%1:duration=longest:normalize=0").arg(audioCount) + tail;
        return args + QStringList{"-filter_complex", filters.join(';'), "-map", "[audio]"};
    }
};

QStringList ffmpegArguments() {
    return {"-hide_banner", "-loglevel", "error", "-nostdin", "-y"};
}

QString encoderError(QProcess &process) {
    return process.errorString() + QStringLiteral(" ") + QString::fromLocal8Bit(
        process.readAllStandardError()).trimmed().right(900);
}

bool renderAudioMix(const QString &ffmpeg, AudioInputs &inputs, const QString &output,
                    const std::atomic_bool &cancelled, QString &error) {
    QProcess encoder;
    encoder.start(ffmpeg, ffmpegArguments() + inputs.mixOptions(false)
        + QStringList{"-c:a", "pcm_f32le", "-rf64", "auto", output});
    while (encoder.state() != QProcess::NotRunning && !cancelled.load()) encoder.waitForFinished(50);
    if (cancelled.load()) {
        encoder.kill();
        encoder.waitForFinished(1000);
        return false;
    }
    if (encoder.error() != QProcess::FailedToStart && encoder.exitStatus() == QProcess::NormalExit
        && encoder.exitCode() == 0 && QFileInfo(output).size() > 0) return true;
    error = QStringLiteral("无法准备音频混音。") + encoderError(encoder);
    return false;
}

QStringList prepareAudio(const QVector<Layer> &clips, const QTemporaryDir &directory,
                         const QString &ffmpeg, const std::atomic_bool &cancelled, QString &error) {
    AudioInputs audio;
    audio.inputIndex = 0;
    qsizetype index = 0;
    for (const auto &clip : clips) {
        if (cancelled.load()) return {};
        if (hasVolumeEnvelope(clip) && !writeVolumeEnvelope(clip, volumeEnvelopePath(directory, index), cancelled)) {
            error = QStringLiteral("无法生成音量曲线：") + clip.name;
            return {};
        }
        if (!audio.append(clip, index++, directory)) {
            error = QStringLiteral("导出素材不可用：") + clip.name;
            return {};
        }
    }
    const auto options = audio.mixOptions(true);
    // Leave room for Windows quoting, the executable path, and video arguments.
    qsizetype commandUnits = 0;
    for (const auto &arg : options) commandUnits += 2 * arg.size() + 3;
    if (commandUnits < 24000 && audio.audioCount <= 32) return options;

    // Mix bounded batches into lossless floating-point stems. Apply the peak
    // limiter only after summing all stems, so clip gain and overlap stay intact.
    constexpr int batchSize = 12;
    QStringList stems;
    int serial = 0;
    AudioInputs batch;
    const auto saveBatch = [&]() -> QString {
        const auto path = directory.filePath(QStringLiteral("audio-mix-%1.wav").arg(++serial));
        if (!renderAudioMix(ffmpeg, batch, path, cancelled, error)) return {};
        batch = AudioInputs{};
        return path;
    };
    for (qsizetype i = 0; i < clips.size(); ++i) {
        if (cancelled.load()) return {};
        if (!batch.append(clips.at(i), i, directory)) {
            error = QStringLiteral("导出素材不可用：") + clips.at(i).name;
            return {};
        }
        if (batch.audioCount == batchSize) {
            auto path = saveBatch();
            if (path.isEmpty()) return {};
            stems.append(path);
        }
    }
    if (batch.audioCount) {
        auto path = saveBatch();
        if (path.isEmpty()) return {};
        stems.append(path);
    }
    while (stems.size() > batchSize) {
        QStringList reduced;
        for (qsizetype first = 0; first < stems.size(); first += batchSize) {
            if (cancelled.load()) return {};
            const auto end = qMin(first + batchSize, stems.size());
            for (auto i = first; i < end; ++i) batch.appendMixFile(stems.at(i));
            const auto path = saveBatch();
            if (path.isEmpty()) return {};
            reduced.append(path);
            for (auto i = first; i < end; ++i) QFile::remove(stems.at(i));
        }
        stems = std::move(reduced);
    }
    // Input 0 of the final process carries raw video from the canvas.
    AudioInputs finalAudio;
    finalAudio.inputIndex = 0;
    for (const auto &stem : stems) finalAudio.appendMixFile(stem);
    return finalAudio.mixOptions(true);
}

struct EncoderSetup {
    QString encoder;
    QString error;
    QStringList audioOptions;
};

QStringList encodingOptions(const QString &encoder, const QSize &size, int fps, int quality) {
    QStringList options{"-c:v", encoder, "-pix_fmt", "yuv420p"};
    if (encoder == "libx264") return options + QStringList{"-preset", "veryfast", "-crf", QString::number(26 - quality * 4)};
    if (encoder == "h264_mf") options << "-hw_encoding" << "1";
    const int kilobits = qBound(700, int(double(size.width()) * size.height() * fps * (0.07 + quality * 0.06) / 1000), 80000);
    return options + QStringList{"-b:v", QString::number(kilobits) + "k"};
}

QString chooseEncoder(const QString &ffmpeg, const QString &mode, const QSize &size, int fps, int quality) {
    const QStringList hardware{"h264_nvenc", "h264_qsv", "h264_amf", "h264_mf"};
    const QString sizeOption = QStringLiteral("color=c=black:s=%1x%2:r=%3").arg(size.width()).arg(size.height()).arg(fps);
    QStringList candidates;
    if (mode != "cpu") candidates = hardware;
    if (mode != "gpu") candidates.append("libx264");
    for (const auto &candidate : candidates) {
        QProcess test;
        test.start(ffmpeg, QStringList{"-hide_banner", "-v", "error", "-f", "lavfi", "-i", sizeOption, "-frames:v", "1"}
                   + encodingOptions(candidate, size, fps, quality) + QStringList{"-f", "null", "-"});
        if (test.waitForFinished(2500) && test.exitStatus() == QProcess::NormalExit && test.exitCode() == 0)
            return candidate;
        if (test.state() != QProcess::NotRunning) { test.kill(); test.waitForFinished(1000); }
    }
    return {};
}

QSize projectedVideoSize(const QVariantMap &layer, const QSizeF &outputScale) {
    // Non-proportional exports scale the two rotated layer axes differently.
    const double angle = qDegreesToRadians(layer.value("rotation").toDouble());
    const double c = std::cos(angle), s = std::sin(angle);
    const double scale = layer.value("scale").toDouble();
    const double width = layer.value("width").toDouble() * scale * std::hypot(c * outputScale.width(), s * outputScale.height());
    const double height = layer.value("height").toDouble() * scale * std::hypot(s * outputScale.width(), c * outputScale.height());
    return {int(qBound(1., std::ceil(width), 4096.)), int(qBound(1., std::ceil(height), 4096.))};
}

std::optional<QImage> decode(const QString &ffmpeg, const MediaSource &media, qint64 timeNs,
                             const QSize &size, const std::atomic_bool &cancelled, qint64 &firstPts) {
    if (timeNs < firstPts) return QImage{};
    // Keep the keyframe preroll and shift the requested source time to PTS 0.
    // Rounding up puts every future source PTS above 0, so the frame emitted
    // at PTS 0 is the last one already on screen. Scale only that frame.
    const QString filter = QStringLiteral("settb=1/1000000000,setpts=PTS-%1,split[sample][first];"
        "[first]trim=end_frame=1,select='gt(pts,0)',metadata=mode=add:key=export_seek:value=1,"
        "metadata=mode=print:file='pipe\\:2':direct=1,nullsink;"
        "[sample]fps=1:round=up,trim=start_pts=0:end_pts=1,scale=w='min(iw,%2)':h='min(ih,%3)'")
        .arg(timeNs).arg(size.width()).arg(size.height());
    QElapsedTimer timer;
    timer.start();
    const auto stopped = [&] { return cancelled.load() || timer.hasExpired(5000); };
    for (qint64 prerollNs = 1000000; !stopped(); prerollNs *= 4) {
        const qint64 seekNs = qMax(qint64(0), timeNs - prerollNs);
        QProcess process;
        process.start(ffmpeg, {"-hide_banner", "-v", "error", "-nostdin", "-copyts", "-start_at_zero",
            "-protocol_whitelist", "file", "-f", media.demuxer, "-ss", seconds(seekNs / 1000000.),
            "-noaccurate_seek", "-i", media.path, "-map", "0:V:0", "-frames:v", "1", "-vf", filter,
            "-threads", "1", "-vcodec", "png", "-f", "image2pipe", "pipe:1"});
        while (process.state() != QProcess::NotRunning && !stopped())
            process.waitForFinished(50);
        if (process.state() != QProcess::NotRunning) {
            process.kill();
            process.waitForFinished(1000);
            return std::nullopt;
        }
        if (process.error() == QProcess::FailedToStart ||
            process.exitStatus() != QProcess::NormalExit || process.exitCode() != 0) return std::nullopt;
        const QByteArray pixels = process.readAllStandardOutput();
        if (!pixels.isEmpty()) {
            QImage image = QImage::fromData(pixels, "PNG");
            if (image.isNull()) return std::nullopt;
            return image;
        }
        // A MOV seek can start at a keyframe with a future presentation time.
        // Only retry when the first decoded picture was ahead of the sample.
        static const QRegularExpression marker(R"(frame:\s*0\s+pts:\s*([1-9]\d*)\s+pts_time:)");
        const auto first = marker.match(QString::fromUtf8(process.readAllStandardError()));
        if (!first.hasMatch()) return QImage{};
        if (!seekNs) {
            firstPts = timeNs + first.captured(1).toLongLong();
            return QImage{};
        }
    }
    return std::nullopt;
}

bool publish(const QString &temporary, const QString &destination) {
    QFile input(temporary);
    QSaveFile output(destination);
    if (!input.open(QIODevice::ReadOnly) || !output.open(QIODevice::WriteOnly)) return false;
    while (!input.atEnd()) {
        const QByteArray chunk = input.read(1024 * 1024);
        if (chunk.isEmpty() || output.write(chunk) != chunk.size()) return false;
    }
    return output.commit();
}

QImage recoverAlpha(QImage white, const QImage &black) {
    white = white.convertToFormat(QImage::Format_ARGB32);
    for (int y = 0; y < white.height(); ++y) {
        const auto *dark = reinterpret_cast<const QRgb *>(black.constScanLine(y));
        auto *result = reinterpret_cast<QRgb *>(white.scanLine(y));
        for (int x = 0; x < white.width(); ++x) {
            // White contributes its intensity in proportion to the uncovered fraction.
            const int uncovered = qRed(result[x]) - qRed(dark[x]) + qGreen(result[x]) - qGreen(dark[x])
                + qBlue(result[x]) - qBlue(dark[x]);
            const int alpha = 255 - qBound(0, (uncovered + 1) / 3, 255);
            result[x] = qUnpremultiply(qRgba(qMin(alpha, qRed(dark[x])), qMin(alpha, qGreen(dark[x])),
                                           qMin(alpha, qBlue(dark[x])), alpha));
        }
    }
    return white;
}
}

struct VideoExporter::DecodeState {
    std::atomic_bool cancelled{false};
    QHash<QString, qint64> firstPts; // Accessed by one decode worker at a time.
};

VideoExporter::VideoExporter(EditorController &editor) : m_editor(editor) {
    connect(&m_encoder, &QProcess::started, this, &VideoExporter::advance);
    connect(&m_encoder, &QIODevice::bytesWritten, this, [this] { advance(); });
    connect(&m_encoder, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
        if (m_busy && error == QProcess::FailedToStart) finish(false, QStringLiteral("无法启动 FFmpeg。") + m_encoder.errorString());
    });
    connect(&m_encoder, &QProcess::finished, this, [this](int code, QProcess::ExitStatus exitStatus) {
        if (!m_busy) return;
        if (m_aborted) { finish(false, m_status); return; }
        if (code != 0 || exitStatus != QProcess::NormalExit || !m_eof) {
            const auto detail = QString::fromLocal8Bit(m_encoder.readAllStandardError()).trimmed().right(900);
            finish(false, QStringLiteral("FFmpeg 编码失败。") + detail);
            return;
        }
        m_status = QStringLiteral("正在保存输出文件…");
        emit stateChanged();
        auto *watcher = new QFutureWatcher<bool>(this);
        connect(watcher, &QFutureWatcher<bool>::finished, this, [this, watcher] {
            const bool ok = watcher->result();
            watcher->deleteLater();
            finish(ok, ok ? QStringLiteral("导出完成。") : QStringLiteral("无法写入输出文件，原文件已保留。"));
        });
        watcher->setFuture(QtConcurrent::run([directory = m_temp, output = m_output] {
            return publish(directory->filePath("render.mp4"), output);
        }));
    });
}

VideoExporter::~VideoExporter() {
    if (m_decodeState) m_decodeState->cancelled.store(true);
    if (m_encoder.state() != QProcess::NotRunning) {
        m_encoder.disconnect(this);
        m_encoder.kill();
        m_encoder.waitForFinished(1500);
    }
}

QColor VideoExporter::captureBackground() const {
    if (m_outputFormat == OutputFormat::Mp4) return QColor(240, 241, 241);
    return m_blackPass.isNull() ? Qt::transparent : Qt::white;
}

bool VideoExporter::reject(const QString &message) {
    m_status = message;
    emit stateChanged();
    return false;
}

bool VideoExporter::canRender(QQuickItem *canvas) {
    if (m_editor.requiresShaderRendering() && (!canvas->window()
        || canvas->window()->rendererInterface()->graphicsApi() == QSGRendererInterface::Software))
        return reject(QStringLiteral("当前画布的渲染后端无法合成工程的蒙版、混合模式、图层效果、景深或雾。"));
    return true;
}

void VideoExporter::beginCapture(QQuickItem *canvas, const QString &destination, QSize size, int fps,
                                OutputFormat format, const QString &ffmpeg, QVector<Layer> clips,
                                std::shared_ptr<QTemporaryDir> temporary) {
    m_temp = std::move(temporary);
    m_canvas = canvas;
    m_output = destination;
    m_ffmpeg = ffmpeg;
    m_size = m_captureSize = size;
    m_fps = fps;
    m_outputFormat = format;
    m_durationMs = m_editor.durationMs();
    m_stillTimeMs = m_editor.previewTimeMs();
    m_total = format == OutputFormat::Png ? 1 : int((qint64(m_durationMs) * fps + 999) / 1000);
    m_frame = 0;
    m_clips = std::move(clips);
    m_frames.clear();
    m_decodeState = std::make_shared<DecodeState>();
    if (m_editor.playing()) m_editor.togglePlayback();
    m_projectRevision = m_editor.projectRevision();
    ++m_generation;
    m_busy = true;
    m_pending = m_eof = m_aborted = false;
}

bool VideoExporter::start(QQuickItem *canvas, const QUrl &file, int width, int height, int fps, int quality, const QString &mode) {
    if (m_busy) return false;
    const auto ffmpeg = MediaTools::executable(QStringLiteral("ffmpeg"));
    if (!canvas || !file.isLocalFile() || width < 2 || height < 2 || width > 4096 || height > 4096
        || width % 2 || height % 2 || fps < 1 || fps > 120 || quality < 0 || quality > 2
        || (mode != "auto" && mode != "gpu" && mode != "cpu") || ffmpeg.isEmpty()) {
        m_status = ffmpeg.isEmpty() ? QStringLiteral("找不到 FFmpeg。请安装 LumiMotion 的音视频支持或将 FFmpeg 加入 PATH。")
                                    : QStringLiteral("导出尺寸须为 2 至 4096 间的偶数，且帧率须为 1 至 120。");
        emit stateChanged();
        return false;
    }
    const QFileInfo output(file.toLocalFile());
    if (output.suffix().compare("mp4", Qt::CaseInsensitive) != 0) {
        m_status = QStringLiteral("请选择扩展名为 .mp4 的输出文件。");
        emit stateChanged();
        return false;
    }
    if (!canRender(canvas)) return false;
    if (m_editor.isLinkedSourcePath(output.absoluteFilePath())) {
        m_status = QStringLiteral("输出文件与工程引用的素材相同。");
        emit stateChanged();
        return false;
    }
    const auto missing = m_editor.missingSourceForExport(true);
    if (!missing.isEmpty()) return reject(missing);
    const auto clips = m_editor.visibleMediaClips();
    auto temp = std::make_shared<QTemporaryDir>(output.dir().filePath(".lumimotion-XXXXXX"));
    if (!temp->isValid()) {
        m_status = QStringLiteral("无法在输出目录写入临时文件。");
        emit stateChanged();
        return false;
    }
    beginCapture(canvas, output.absoluteFilePath(), {width, height}, fps, OutputFormat::Mp4, ffmpeg, clips, std::move(temp));
    m_quality = quality;
    m_status = QStringLiteral("正在检测编码器…");
    auto *watcher = new QFutureWatcher<EncoderSetup>(this);
    const int generation = m_generation;
    connect(watcher, &QFutureWatcher<EncoderSetup>::finished, this, [this, watcher, generation, mode] {
        const auto setup = watcher->result();
        watcher->deleteLater();
        if (!m_busy || generation != m_generation) return;
        if (!setup.error.isEmpty()) fail(setup.error);
        else if (setup.encoder.isEmpty()) fail(mode == "gpu" ? QStringLiteral("当前设备无法使用硬件 H.264 编码。")
                                                  : QStringLiteral("当前 FFmpeg 无法初始化 H.264 编码。"));
        else launchEncoder(setup.encoder, setup.audioOptions);
    });
    watcher->setFuture(QtConcurrent::run([ffmpeg, mode, size = m_size, fps, quality,
                                         clips, directory = m_temp, state = m_decodeState] {
        EncoderSetup setup{chooseEncoder(ffmpeg, mode, size, fps, quality), {}, {}};
        if (setup.encoder.isEmpty()) return setup;
        setup.audioOptions = prepareAudio(clips, *directory, ffmpeg, state->cancelled, setup.error);
        return setup;
    }));
    emit stateChanged();
    return true;
}

bool VideoExporter::startPng(QQuickItem *canvas, const QUrl &file, int width, int height) {
    return startImages(canvas, file, {width, height}, m_editor.fps(), OutputFormat::Png);
}

bool VideoExporter::startPngSequence(QQuickItem *canvas, const QUrl &folder, int width, int height, int fps) {
    return startImages(canvas, folder, {width, height}, fps, OutputFormat::PngSequence);
}

QVector<Layer> VideoExporter::imageExportVideoClips(bool single) const {
    const double time = m_editor.previewTimeMs();
    auto clips = m_editor.visibleMediaClips();
    clips.removeIf([=](const Layer &clip) {
        return clip.type != "video" || (single && (time < clip.startMs || time >= clip.endMs));
    });
    return clips;
}

bool VideoExporter::imageExportUsesVideo(bool single) const {
    return !imageExportVideoClips(single).isEmpty();
}

bool VideoExporter::startImages(QQuickItem *canvas, const QUrl &location, QSize size, int fps, OutputFormat format) {
    if (m_busy) return false;
    if (!canvas || !location.isLocalFile() || size.isEmpty() || size.width() > 4096 || size.height() > 4096
        || fps < 1 || fps > 120)
        return reject(QStringLiteral("PNG 尺寸须为 1 至 4096，序列帧率须为 1 至 120。"));
    if (!canRender(canvas)) return false;
    const auto path = location.toLocalFile();
    const QFileInfo output(path);
    const bool single = format == OutputFormat::Png;
    const QDir parent = single ? output.absoluteDir() : QDir(path);
    if (!parent.exists() || (!single && !output.isDir()))
        return reject(QStringLiteral("请选择已存在的输出目录。"));
    if (single && output.suffix().compare("png", Qt::CaseInsensitive) != 0)
        return reject(QStringLiteral("请选择扩展名为 .png 的输出文件。"));
    if (single && m_editor.isLinkedSourcePath(output.absoluteFilePath()))
        return reject(QStringLiteral("输出文件与工程引用的素材相同。"));
    const double time = m_editor.previewTimeMs();
    const auto missing = m_editor.missingSourceForExport(false, single ? std::optional(time) : std::nullopt);
    if (!missing.isEmpty()) return reject(missing);
    const auto destination = single ? output.absoluteFilePath() : unusedOutputDirectory(parent, QStringLiteral("PNG 序列"));
    if (destination.isEmpty()) return reject(QStringLiteral("无法分配 PNG 序列目录。"));
    auto clips = imageExportVideoClips(single);
    const auto ffmpeg = clips.isEmpty() ? QString{} : MediaTools::executable(QStringLiteral("ffmpeg"));
    if (!clips.isEmpty() && ffmpeg.isEmpty())
        return reject(QStringLiteral("PNG 中包含视频素材，需要 FFmpeg 来读取视频帧。"));
    auto temporary = std::make_shared<QTemporaryDir>(parent.filePath(".lumimotion-png-XXXXXX"));
    if (!temporary->isValid() || (!single && !QDir(temporary->path()).mkdir("frames")))
        return reject(QStringLiteral("无法在输出目录创建临时文件。"));
    beginCapture(canvas, destination, size, fps, format, ffmpeg, std::move(clips), std::move(temporary));
    m_status = QStringLiteral("正在导出 PNG…");
    emit stateChanged();
    QTimer::singleShot(0, this, &VideoExporter::advance);
    return true;
}

void VideoExporter::launchEncoder(const QString &encoder, const QStringList &audioOptions) {
    QStringList args{"-hide_banner", "-loglevel", "error", "-nostdin", "-y", "-f", "rawvideo", "-pixel_format", "bgra",
        "-video_size", QStringLiteral("%1x%2").arg(m_size.width()).arg(m_size.height()),
        "-framerate", QString::number(m_fps), "-i", "pipe:0"};
    if (!audioOptions.isEmpty())
        args << audioOptions << "-c:a" << "aac" << "-b:a" << "192k";
    args << "-map" << "0:v:0";
    args += encodingOptions(encoder, m_size, m_fps, m_quality);
    args << "-t" << seconds(m_durationMs) << "-movflags" << "+faststart" << m_temp->filePath("render.mp4");
    m_status = QStringLiteral("正在导出（%1）…").arg(encoder);
    m_encoder.start(m_ffmpeg, args);
    emit stateChanged();
}

void VideoExporter::advance() {
    if (!m_busy || m_aborted || m_pending || m_eof) return;
    if (!m_canvas || m_editor.projectRevision() != m_projectRevision) { fail(QStringLiteral("导出期间工程或预览发生了变化。")); return; }
    const bool videoOutput = m_outputFormat == OutputFormat::Mp4;
    if (videoOutput && (m_encoder.state() != QProcess::Running
        || m_encoder.bytesToWrite() > qint64(m_size.width()) * m_size.height() * 4)) return;
    if (m_frame >= m_total) {
        m_eof = true;
        if (videoOutput) m_encoder.closeWriteChannel();
        else publishImages();
        return;
    }
    m_pending = true;
    m_captureRetries = 0;
    const bool still = m_outputFormat == OutputFormat::Png;
    const double time = still ? m_stillTimeMs : double(m_frame) * 1000 / m_fps;
    struct VideoSample { Layer clip; QSize size; };
    QVector<VideoSample> video;
    const QSizeF outputScale(double(m_size.width()) / m_editor.projectWidth(),
                             double(m_size.height()) / m_editor.projectHeight());
    for (const auto &clip : std::as_const(m_clips)) {
        if (clip.type != "video" || time < clip.startMs || time >= clip.endMs) continue;
        const auto layer = m_editor.projectedLayerAtTime(clip.id, time, false);
        if (layer.value("visible").toBool()) video.append({clip, projectedVideoSize(layer, outputScale)});
    }
    if (video.isEmpty()) {
        m_editor.setRenderTime(time);
        grab();
        return;
    }
    using DecodeResult = QPair<QHash<QString, QImage>, QString>;
    auto *watcher = new QFutureWatcher<DecodeResult>(this);
    const int generation = m_generation;
    connect(watcher, &QFutureWatcher<DecodeResult>::finished, this, [this, watcher, generation, time] {
        auto result = watcher->result();
        watcher->deleteLater();
        if (!m_busy || generation != m_generation || m_aborted) return;
        if (!result.second.isEmpty()) { fail(result.second); return; }
        m_frames = std::move(result.first);
        ++m_visualRevision;
        emit visualsChanged();
        m_editor.setRenderTime(time);
        grab();
    });
    const qint64 outputTimeNs = still ? qRound64(m_stillTimeMs * 1000000)
        : (qint64(m_frame) * 1000000000 + m_fps / 2) / m_fps;
    watcher->setFuture(QtConcurrent::run([video = std::move(video), outputTimeNs, ffmpeg = m_ffmpeg,
                                           state = m_decodeState] {
        DecodeResult result;
        for (const auto &[clip, size] : video) {
            if (state->cancelled.load()) return DecodeResult{};
            const auto media = MediaSource::identify(clip.sourcePath);
            const qint64 sourceTimeNs = outputTimeNs - qint64(clip.mediaOriginMs) * 1000000;
            auto image = media.path.isEmpty() ? std::nullopt :
                decode(ffmpeg, media, sourceTimeNs, size, state->cancelled, state->firstPts[media.path]);
            if (!image) return DecodeResult{{}, QStringLiteral("无法读取视频帧：") + clip.name};
            result.first.insert(clip.id, std::move(*image));
        }
        return result;
    }));
}

void VideoExporter::grab() {
    if (!m_canvas || !m_canvas->window()) { fail(QStringLiteral("预览已关闭。")); return; }
    // grabToImage takes whole logical pixels. Pad the right and bottom edges to
    // the nearest attainable physical dimensions, keeping the artwork pixel-aligned.
    const auto dpr = m_canvas->window()->effectiveDevicePixelRatio();
    const QSize logicalSize(qCeil(m_size.width() / dpr), qCeil(m_size.height() / dpr));
    const QSize physicalSize = logicalSize * dpr;
    if (physicalSize != m_captureSize) {
        m_captureSize = physicalSize;
        emit stateChanged();
    }
    const auto result = m_canvas->grabToImage(logicalSize);
    if (!result) { retryCapture(); return; }
    const int generation = m_generation;
    m_grab = result;
    connect(result.data(), &QQuickItemGrabResult::ready, this, [this, generation] {
        if (!m_busy || generation != m_generation || m_aborted) return;
        const auto ready = std::exchange(m_grab, {});
        QImage image = ready->image();
        if (image.isNull()) { retryCapture(); return; }
        // A backend may enforce a minimum framebuffer size for very small exports.
        if (image.size() != m_captureSize)
            image = image.scaled(m_captureSize, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
        if (m_captureSize != m_size) image = image.copy(QRect(QPoint(), m_size));
        if (m_outputFormat != OutputFormat::Mp4) {
            if (m_blackPass.isNull() && !image.hasAlphaChannel()) {
                // Qt Quick Software can return RGB32 when any opaque item intersects a transparent grab.
                // Its transparent clear becomes black. A second grab over white recovers coverage.
                m_blackPass = image.convertToFormat(QImage::Format_RGB32);
                emit stateChanged();
                QTimer::singleShot(0, this, [this, generation] {
                    if (m_busy && generation == m_generation) grab();
                });
                return;
            }
            writeImageFrame(std::move(image), std::exchange(m_blackPass, {}));
            return;
        }
        image = image.convertToFormat(QImage::Format_ARGB32);
        const qint64 bytes = image.sizeInBytes();
        if (m_encoder.write(reinterpret_cast<const char *>(image.constBits()), bytes) != bytes) {
            fail(QStringLiteral("无法将画布帧写入编码器。"));
            return;
        }
        advanceFrame();
    });
    const QWeakPointer<QQuickItemGrabResult> pending = result;
    QTimer::singleShot(10000, this, [this, generation, pending] {
        if (m_busy && generation == m_generation && m_grab && pending.toStrongRef() == m_grab) {
            m_grab->disconnect(this);
            m_grab.reset();
            retryCapture();
        }
    });
}

void VideoExporter::retryCapture() {
    if (++m_captureRetries > 2) {
        fail(QStringLiteral("无法生成第 %1 帧。请保持窗口可见，或降低导出尺寸后重试。").arg(m_frame + 1));
        return;
    }
    const int generation = m_generation;
    QTimer::singleShot(50, this, [this, generation] {
        if (m_busy && !m_aborted && generation == m_generation) grab();
    });
}

void VideoExporter::advanceFrame() {
    ++m_frame;
    m_pending = false;
    emit stateChanged();
    QTimer::singleShot(0, this, &VideoExporter::advance);
}

void VideoExporter::writeImageFrame(QImage image, QImage blackPass) {
    const auto framePath = m_outputFormat == OutputFormat::Png ? QStringLiteral("still.png")
        : QStringLiteral("frames/frame-%1.png").arg(m_frame + 1, 6, 10, QLatin1Char('0'));
    auto *watcher = new QFutureWatcher<bool>(this);
    const int generation = m_generation;
    connect(watcher, &QFutureWatcher<bool>::finished, this, [this, watcher, generation] {
        const bool ok = watcher->result();
        watcher->deleteLater();
        if (!m_busy || generation != m_generation) return;
        if (ok) advanceFrame();
        else fail(QStringLiteral("无法写入 PNG 帧。请检查输出目录的可用空间。"));
    });
    watcher->setFuture(QtConcurrent::run([image = std::move(image), blackPass = std::move(blackPass),
                                        framePath, directory = m_temp]() mutable {
        if (!blackPass.isNull()) image = recoverAlpha(std::move(image), blackPass);
        return image.save(directory->filePath(framePath), "PNG");
    }));
}

void VideoExporter::publishImages() {
    m_status = QStringLiteral("正在保存 PNG 输出…");
    emit stateChanged();
    auto *watcher = new QFutureWatcher<bool>(this);
    connect(watcher, &QFutureWatcher<bool>::finished, this, [this, watcher] {
        const bool ok = watcher->result();
        watcher->deleteLater();
        finish(ok, ok ? QStringLiteral("已保存至 ") + QDir::toNativeSeparators(m_output)
                      : QStringLiteral("无法保存 PNG 输出，原文件已保留。"));
    });
    watcher->setFuture(QtConcurrent::run([directory = m_temp, output = m_output, single = m_outputFormat == OutputFormat::Png] {
        return single ? publish(directory->filePath("still.png"), output)
                      : QDir().rename(directory->filePath("frames"), output);
    }));
}

void VideoExporter::cancel() {
    if (m_busy && !(m_eof && m_encoder.state() == QProcess::NotRunning))
        fail(QStringLiteral("已取消导出，原文件已保留。"));
}

void VideoExporter::fail(const QString &message) {
    m_status = message;
    m_aborted = true;
    m_decodeState->cancelled.store(true);
    if (m_encoder.state() == QProcess::NotRunning) finish(false, message);
    else m_encoder.kill();
}

void VideoExporter::finish(bool success, const QString &status) {
    ++m_generation;
    m_busy = false;
    m_status = status;
    m_decodeState->cancelled.store(true);
    m_decodeState.reset();
    m_frames.clear();
    m_blackPass = {};
    m_grab.reset();
    ++m_visualRevision;
    m_temp.reset();
    m_editor.setRenderTime(-1);
    emit visualsChanged();
    emit stateChanged();
    emit completed(success);
}
