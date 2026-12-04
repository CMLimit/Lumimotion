#include "mediasource.h"
#include "mediasafety.h"
#include "mediatools.h"
#include <QFile>
#include <QFileInfo>
#include <QDateTime>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <cmath>

MediaSource MediaSource::identify(const QString &path) {
    const auto local = MediaSafety::localPath(path);
    if (local.isEmpty()) return {};
    QFile file(local);
    if (!file.open(QIODevice::ReadOnly)) return {};
    const QByteArray header = file.read(16);
    if (header.size() < 12) return {};
    if (header.mid(4, 4) == "ftyp") return {local, "mov"};
    if (header.startsWith("RIFF") && header.mid(8, 4) == "WAVE") return {local, "wav"};
    if (header.startsWith("ID3") || (quint8(header[0]) == 0xff && (quint8(header[1]) & 0xe0) == 0xe0))
        return {local, "mp3"};
    return {};
}

MediaSource MediaSource::probe(const QString &path, QString *error) {
    const auto fail = [error](const QString &message) {
        if (error) *error = message;
        return MediaSource{};
    };
    MediaSource media = identify(path);
    if (media.path.isEmpty()) return fail(QStringLiteral("请选择本机上的 MP4、MOV、M4A、MP3 或 WAV 文件。"));
    const QString ffprobe = MediaTools::executable(QStringLiteral("ffprobe"));
    if (ffprobe.isEmpty()) return fail(QStringLiteral("找不到 ffprobe。请安装 LumiMotion 的音视频支持或将 FFmpeg 加入 PATH。"));
    QProcess probe;
    probe.setProcessChannelMode(QProcess::SeparateChannels);
    probe.start(ffprobe, {"-v", "error", "-protocol_whitelist", "file", "-f", media.demuxer,
        "-show_entries", "format=duration:stream=codec_type,width,height:stream_disposition=attached_pic", "-of", "json", media.path});
    if (!probe.waitForFinished(5000)) {
        if (probe.state() != QProcess::NotRunning) { probe.kill(); probe.waitForFinished(1000); }
        return fail(QStringLiteral("读取音视频素材超时。"));
    }
    if (probe.exitStatus() != QProcess::NormalExit || probe.exitCode() != 0)
        return fail(QStringLiteral("无法读取音视频素材。"));
    const auto root = QJsonDocument::fromJson(probe.readAllStandardOutput()).object();
    const double seconds = root.value("format").toObject().value("duration").toString().toDouble();
    if (!std::isfinite(seconds) || seconds <= 0 || seconds > 24 * 3600)
        return fail(QStringLiteral("素材时长无效或超过 24 小时。"));
    media.durationMs = int(std::ceil(seconds * 1000));
    for (const auto &value : root.value("streams").toArray()) {
        const auto stream = value.toObject();
        const QString type = stream.value("codec_type").toString();
        if (type == "audio") media.audio = true;
        if (type == "video" && media.videoSize.isEmpty() && stream.value("disposition").toObject().value("attached_pic").toInt() == 0)
            media.videoSize = QSize(stream.value("width").toInt(), stream.value("height").toInt());
    }
    if (media.videoSize.width() > 8192 || media.videoSize.height() > 8192)
        return fail(QStringLiteral("视频素材尺寸过大。"));
    if (!media.audio && media.videoSize.isEmpty()) return fail(QStringLiteral("素材中没有音频或图像。"));
    if (error) error->clear();
    return media;
}

QString MediaSource::thumbnailUrl(const QString &safePath) {
    if (safePath.isEmpty()) return {};
    const QFileInfo file(safePath);
    return QStringLiteral("image://lumi-media/v/%1/%2-%3")
        .arg(QString::fromLatin1(safePath.toUtf8().toBase64(QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals)))
        .arg(file.size()).arg(file.lastModified().toMSecsSinceEpoch());
}

QImage MediaSource::thumbnail(const QString &path) {
    const auto media = identify(path);
    const auto ffmpeg = MediaTools::executable(QStringLiteral("ffmpeg"));
    if (media.path.isEmpty() || ffmpeg.isEmpty()) return {};
    QProcess process;
    process.setStandardErrorFile(QProcess::nullDevice());
    process.start(ffmpeg, {"-v", "error", "-nostdin", "-protocol_whitelist", "file", "-f", media.demuxer,
        "-i", media.path, "-map", "0:V:0", "-frames:v", "1",
        "-vf", "scale=160:100:force_original_aspect_ratio=decrease:force_divisible_by=2,setsar=1",
        "-threads", "1", "-c:v", "png", "-f", "image2pipe", "pipe:1"});
    if (!process.waitForFinished(3000)) {
        process.kill();
        process.waitForFinished(1000);
        return {};
    }
    if (process.exitStatus() != QProcess::NormalExit || process.exitCode() != 0) return {};
    return QImage::fromData(process.readAllStandardOutput(), "PNG");
}
