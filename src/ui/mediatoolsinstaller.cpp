#include "mediatoolsinstaller.h"
#include "core/mediatools.h"

#include <QCryptographicHash>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QPromise>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QtConcurrentRun>
#ifdef Q_OS_WIN
#include <qt_windows.h>
#endif

namespace {
const QStringList ArchiveUrls = {
    QStringLiteral("https://www.gyan.dev/ffmpeg/builds/packages/ffmpeg-9.1-essentials_build.7z"),
    QStringLiteral("https://github.com/GyanD/codexffmpeg/releases/download/9.1/ffmpeg-9.1-essentials_build.7z"),
};
const QByteArray ArchiveSha256 = QByteArray::fromHex("835b9a733445ba7a56a37a26cf7bde84e2f3ce7da2a8ec984276bb2abb1b922c");
const QString ArchiveFolder = QStringLiteral("ffmpeg-9.1-essentials_build");
constexpr qint64 ArchiveSize = 36671021;
constexpr qint64 MaxArchiveSize = 64 * 1024 * 1024;

bool run(const QString &program, const QStringList &arguments, const QString &workingDirectory,
         const std::atomic_bool &cancelled, int timeoutMs, const QString &archive = {}, QPromise<QString> *promise = nullptr) {
    if (cancelled) return false;
    QProcess process;
#ifdef Q_OS_WIN
    process.setCreateProcessArgumentsModifier([](QProcess::CreateProcessArguments *arguments) {
        arguments->flags |= CREATE_NO_WINDOW;
    });
#endif
    process.setWorkingDirectory(workingDirectory);
    process.setStandardOutputFile(QProcess::nullDevice());
    process.setStandardErrorFile(QProcess::nullDevice());
    process.start(program, arguments);
    if (!process.waitForStarted(5000)) return false;
    QElapsedTimer elapsed;
    elapsed.start();
    while (process.state() != QProcess::NotRunning) {
        const qint64 bytes = archive.isEmpty() ? 0 : QFileInfo(archive).size();
        if (cancelled || elapsed.elapsed() >= timeoutMs || bytes > MaxArchiveSize) {
            process.kill();
            process.waitForFinished(3000);
            return false;
        }
        if (promise) promise->setProgressValue(qMin(95, int(bytes * 95 / ArchiveSize)));
        process.waitForFinished(150);
    }
    return !cancelled && process.exitStatus() == QProcess::NormalExit && process.exitCode() == 0;
}

QString installTools(const QString &destination, const std::atomic_bool &cancelled, QPromise<QString> &promise) {
#ifndef Q_OS_WIN
    Q_UNUSED(destination);
    Q_UNUSED(cancelled);
    Q_UNUSED(promise);
    return QStringLiteral("当前系统请自行安装 FFmpeg，并将其加入 PATH。");
#else
    const auto windows = qEnvironmentVariable("SystemRoot");
    const auto system = QDir(windows).filePath("System32");
    const auto curl = QStandardPaths::findExecutable(QStringLiteral("curl.exe"), {system});
    const auto tar = QStandardPaths::findExecutable(QStringLiteral("tar.exe"), {system});
    if (windows.isEmpty() || curl.isEmpty() || tar.isEmpty())
        return QStringLiteral("找不到 Windows 自带的 curl.exe 或 tar.exe。可手动安装 FFmpeg 并加入 PATH。");
    if (destination.isEmpty()) return QStringLiteral("无法找到 LumiMotion 的本地数据目录。");
    QDir parent = QFileInfo(destination).absoluteDir();
    if (!parent.mkpath(".")) return QStringLiteral("无法创建音视频工具目录。");
    QTemporaryDir staging(parent.filePath(".ffmpeg-XXXXXX"));
    if (!staging.isValid()) return QStringLiteral("无法创建下载临时目录。");
    const auto archive = staging.filePath("ffmpeg.7z");
    bool verified = false, downloaded = false;
    for (const auto &url : ArchiveUrls) {
        if (cancelled) return {};
        QFile::remove(archive);
        if (!run(curl, {"-q", "--fail", "--silent", "--location", "--proto", "=https", "--proto-redir", "=https",
                        "--connect-timeout", "15", "--speed-limit", "256", "--speed-time", "30", "--max-time", "3600",
                        "--max-filesize", QString::number(MaxArchiveSize), "--output", archive, url},
                 staging.path(), cancelled, 3605000, archive, &promise)) continue;
        downloaded = true;
        QFile file(archive);
        QCryptographicHash hash(QCryptographicHash::Sha256);
        verified = file.open(QIODevice::ReadOnly) && file.size() <= MaxArchiveSize && hash.addData(&file) && hash.result() == ArchiveSha256;
        if (verified) break;
    }
    if (!verified) return downloaded ? QStringLiteral("FFmpeg 下载校验失败，请重试。")
        : QStringLiteral("下载 FFmpeg 失败。请检查网络连接后重试。");
    promise.setProgressValue(96);
    const QString ffmpeg = ArchiveFolder + "/bin/ffmpeg.exe";
    const QString ffprobe = ArchiveFolder + "/bin/ffprobe.exe";
    if (!run(tar, {"-x", "-f", archive, "-C", staging.path(), "--", ffmpeg, ffprobe, ArchiveFolder + "/LICENSE"},
             staging.path(), cancelled, 120000))
        return QStringLiteral("无法解压 FFmpeg。请检查剩余磁盘空间后重试。");
    promise.setProgressValue(99);
    if (!run(staging.filePath(ffmpeg), {"-version"}, staging.path(), cancelled, 10000)
        || !run(staging.filePath(ffprobe), {"-version"}, staging.path(), cancelled, 10000))
        return QStringLiteral("无法运行下载的 FFmpeg 或 ffprobe。");
    if (cancelled) return {};
    if (MediaTools::available() || QDir().rename(staging.filePath(ArchiveFolder), destination)) return {};
    // Another LumiMotion window may have published the same verified tools while this one downloaded.
    if (MediaTools::available()) return {};
    return QStringLiteral("无法在 LumiMotion 的本地数据目录中安装 FFmpeg。");
#endif
}
}

MediaToolsInstaller::MediaToolsInstaller(QObject *parent) : QObject(parent) {
    connect(&m_job, &QFutureWatcher<QString>::progressValueChanged, this, [this](int progress) {
        m_progress = progress;
        emit progressChanged();
    });
    connect(&m_job, &QFutureWatcher<QString>::finished, this, [this] {
        m_busy = false;
        const bool cancelled = *m_cancelled;
        m_error = cancelled ? QString() : m_job.result();
        m_cancelled.reset();
        emit stateChanged();
        if (!cancelled && m_error.isEmpty()) emit completed();
    });
}

MediaToolsInstaller::~MediaToolsInstaller() { cancel(); }

bool MediaToolsInstaller::available() const { return MediaTools::available(); }

void MediaToolsInstaller::install() {
    if (m_busy) return;
    if (available()) { emit completed(); return; }
    m_error.clear();
    m_busy = true;
    m_progress = 0;
    m_cancelled = std::make_shared<std::atomic_bool>(false);
    m_job.setFuture(QtConcurrent::run([destination = MediaTools::installDirectory(), cancelled = m_cancelled](QPromise<QString> &promise) {
        promise.setProgressRange(0, 100);
        promise.addResult(installTools(destination, *cancelled, promise));
    }));
    emit progressChanged();
    emit stateChanged();
}

void MediaToolsInstaller::cancel() {
    if (m_cancelled) *m_cancelled = true;
}

void MediaToolsInstaller::clearError() {
    if (m_error.isEmpty()) return;
    m_error.clear();
    emit stateChanged();
}
