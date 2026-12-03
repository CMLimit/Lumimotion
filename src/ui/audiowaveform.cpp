#include "audiowaveform.h"
#include "core/mediasafety.h"
#include "core/mediasource.h"

#include <QCache>
#include <QCoreApplication>
#include <QDateTime>
#include <QElapsedTimer>
#include <QFileInfo>
#include <QFutureWatcher>
#include <QHash>
#include <QPainter>
#include <QProcess>
#include <QStandardPaths>
#include <QtConcurrentRun>
#include <algorithm>
#include <atomic>
#include <bit>
#include <cmath>
#include <memory>
#include <utility>
#include <vector>

class WaveformEnvelope {
public:
    WaveformEnvelope(int durationMs, int bucketMs, const std::vector<quint8> &peaks)
        : m_durationMs(durationMs), m_bucketMs(bucketMs), m_leaves(int(std::bit_ceil(peaks.size()))),
          m_tree(2 * m_leaves) {
        std::copy(peaks.begin(), peaks.end(), m_tree.begin() + m_leaves);
        for (int node = m_leaves - 1; node > 0; --node)
            m_tree[node] = qMax(m_tree[2 * node], m_tree[2 * node + 1]);
    }

    quint8 peak(double startMs, double endMs) const {
        if (endMs <= 0 || startMs >= m_durationMs) return 0;
        int first = m_leaves + int(std::floor(qMax(0., startMs) / m_bucketMs));
        int last = m_leaves + int(std::ceil(qMin(double(m_durationMs), endMs) / m_bucketMs));
        quint8 peak = 0;
        // Use the maximum tree to skip whole runs of source buckets at low zoom.
        for (; first < last; first /= 2, last /= 2) {
            if (first % 2) peak = qMax(peak, m_tree[first++]);
            if (last % 2) peak = qMax(peak, m_tree[--last]);
        }
        return peak;
    }

    qsizetype bytes() const { return qsizetype(m_tree.size()); }

private:
    int m_durationMs;
    int m_bucketMs;
    int m_leaves;
    std::vector<quint8> m_tree;
};

namespace {
using Envelope = QSharedPointer<const WaveformEnvelope>;
using StopFlag = std::shared_ptr<std::atomic_bool>;
constexpr qint64 MaxSourceBytes = 8LL * 1024 * 1024 * 1024;
constexpr int MaxBuckets = 262144;
constexpr int DecodeTimeoutMs = 45000;

struct SourceStamp {
    QString path;
    qint64 bytes;
    qint64 modified;

    bool operator==(const SourceStamp &) const = default;
};

size_t qHash(const SourceStamp &source, size_t seed = 0) {
    return qHashMulti(seed, source.path, source.bytes, source.modified);
}

SourceStamp sourceStamp(const QString &path) {
    const auto safePath = MediaSafety::localPath(path);
    if (safePath.isEmpty()) return {};
    const QFileInfo file(safePath);
    if (file.size() <= 0 || file.size() > MaxSourceBytes) return {};
    return {file.canonicalFilePath(), file.size(), file.lastModified().toMSecsSinceEpoch()};
}

Envelope decodeWaveform(const SourceStamp &source, const StopFlag &stop) {
    const QString ffmpeg = QStandardPaths::findExecutable(QStringLiteral("ffmpeg"));
    if (ffmpeg.isEmpty() || *stop) return {};
    // Use the file's duration so older project metadata can't shorten a shared envelope.
    const MediaSource media = MediaSource::probe(source.path, nullptr);
    if (!media.audio || *stop || !(sourceStamp(media.path) == source)) return {};
    const int durationMs = media.durationMs;

    const int bucketMs = qMax(10, (durationMs + MaxBuckets - 1) / MaxBuckets);
    const int samplesPerBucket = bucketMs * 48;
    std::vector<quint8> peaks((durationMs + bucketMs - 1) / bucketMs);
    // The first audio stream matches playback/export. Keep its channel layout
    // and source-relative timestamps, including a late start inside a video.
    const auto filters = QStringLiteral("aresample=48000:async=1:first_pts=0,asetnsamples=n=%1:p=0,asettb=1/48000,"
        "astats=metadata=1:reset=1:measure_perchannel=none:measure_overall=Peak_level,"
        "ametadata=print:key=lavfi.astats.Overall.Peak_level:file='pipe\\:1'").arg(samplesPerBucket);
    QProcess process;
    process.setStandardErrorFile(QProcess::nullDevice());
    process.start(ffmpeg, {"-v", "error", "-nostdin", "-max_alloc", "134217728", "-filter_threads", "1",
        "-protocol_whitelist", "file", "-threads", "1", "-f", media.demuxer,
        "-t", QString::number(durationMs / 1000., 'f', 3), "-i", media.path,
        "-map", "0:a:0", "-vn", "-af", filters, "-f", "null", "-"});
    const bool started = process.waitForStarted(2000);

    QElapsedTimer elapsed;
    elapsed.start();
    QByteArray pending;
    char chunk[16384];
    qsizetype recordCount = 0;
    bool valid = started;
    bool drained = false;
    int bucket = -1;
    constexpr QByteArrayView peakKey = "lavfi.astats.Overall.Peak_level=";
    while (valid && !*stop && elapsed.elapsed() < DecodeTimeoutMs) {
        if (!process.bytesAvailable()) {
            if (process.state() == QProcess::NotRunning) {
                drained = true;
                break;
            }
            process.waitForReadyRead(250);
        }
        const auto length = process.read(chunk, sizeof(chunk));
        if (length <= 0) continue;
        pending.append(chunk, length);
        qsizetype start = 0;
        for (qsizetype newline; (newline = pending.indexOf('\n', start)) >= 0; start = newline + 1) {
            const auto line = QByteArrayView(pending).sliced(start, newline - start).trimmed();
            if (line.startsWith("frame:")) {
                const auto pts = line.indexOf("pts:");
                const auto end = line.indexOf("pts_time:");
                bool ok = false;
                const auto sample = pts >= 0 && end > pts + 4
                    ? line.sliced(pts + 4, end - pts - 4).toByteArray().toLongLong(&ok) : -1;
                bucket = ok && sample >= 0 && sample / samplesPerBucket < qint64(peaks.size())
                    ? int(sample / samplesPerBucket) : -1;
            } else if (line.startsWith(peakKey)) {
                if (++recordCount > qsizetype(peaks.size()) + 2) {
                    valid = false;
                    break;
                }
                bool ok = false;
                const double decibels = line.sliced(peakKey.size()).toByteArray().toDouble(&ok);
                if (bucket >= 0 && ok && std::isfinite(decibels)) {
                    const auto value = quint8(qRound(255 * std::pow(10., qMin(0., decibels) / 20.)));
                    peaks[bucket] = qMax(peaks[bucket], value);
                }
            }
        }
        pending.remove(0, start);
        valid = valid && pending.size() <= 256;
    }
    if (process.state() != QProcess::NotRunning) {
        process.kill();
        process.waitForFinished(1000);
        return {};
    }
    if (!valid || !drained || *stop || !recordCount || !pending.isEmpty()
        || process.exitStatus() != QProcess::NormalExit || process.exitCode() != 0
        || !(sourceStamp(source.path) == source)) return {};
    return QSharedPointer<WaveformEnvelope>::create(durationMs, bucketMs, peaks);
}
}

class WaveformCache : public QObject {
public:
    explicit WaveformCache(QObject *parent) : QObject(parent) {}
    ~WaveformCache() override {
        for (const auto &job : std::as_const(m_pending))
            if (job.stop) job.stop->store(true);
    }

    void subscribe(const SourceStamp &stamp, AudioWaveform *item) {
        if (const auto *cached = m_ready.object(stamp)) {
            item->setEnvelope(*cached);
            return;
        }
        m_pending[stamp].items.append(item);
        startNext();
    }

    void unsubscribe(AudioWaveform *item) {
        for (auto job = m_pending.begin(); job != m_pending.end();) {
            job->items.removeAll(item);
            if (job->items.isEmpty() && !job->stop) job = m_pending.erase(job);
            else ++job;
        }
    }

private:
    struct Job {
        QList<QPointer<AudioWaveform>> items;
        StopFlag stop;
    };

    void startNext() {
        constexpr int MaxDecoders = 2;
        for (auto job = m_pending.begin(); job != m_pending.end() && m_active < MaxDecoders; ++job) {
            if (job->stop) continue;
            job->stop = std::make_shared<std::atomic_bool>(false);
            const auto stamp = job.key();
            auto *watcher = new QFutureWatcher<Envelope>(this);
            connect(watcher, &QFutureWatcher<Envelope>::finished, this, [this, watcher, stamp] {
                const auto result = watcher->result();
                watcher->deleteLater();
                const auto job = m_pending.take(stamp);
                --m_active;
                const auto cost = result ? qMax<qsizetype>(32768, result->bytes()) : 32768;
                m_ready.insert(stamp, new Envelope(result), cost);
                for (const auto &item : job.items)
                    if (item) item->setEnvelope(result);
                startNext();
            });
            ++m_active;
            watcher->setFuture(QtConcurrent::run([stamp, stop = job->stop] {
                return decodeWaveform(stamp, stop);
            }));
        }
    }

    QHash<SourceStamp, Job> m_pending;
    QCache<SourceStamp, Envelope> m_ready{24 * 1024 * 1024};
    int m_active = 0;
};

AudioWaveform::AudioWaveform(QQuickItem *parent) : QQuickPaintedItem(parent) {}

AudioWaveform::~AudioWaveform() {
    if (m_cache) m_cache->unsubscribe(this);
}

void AudioWaveform::setSource(const QUrl &source) {
    if (m_source == source) return;
    m_source = source;
    emit sourceChanged();

    if (m_cache) m_cache->unsubscribe(this);
    setEnvelope({});
    if (m_refreshQueued) return;
    m_refreshQueued = true;
    QMetaObject::invokeMethod(this, [this] {
        m_refreshQueued = false;
        if (!m_source.isLocalFile()) return;
        const auto stamp = sourceStamp(m_source.toLocalFile());
        if (stamp.path.isEmpty()) return;
        static auto *cache = new WaveformCache(QCoreApplication::instance());
        m_cache = cache;
        m_cache->subscribe(stamp, this);
    }, Qt::QueuedConnection);
}

void AudioWaveform::setSourceRange(QPointF range) {
    if (m_sourceRange == range) return;
    m_sourceRange = range;
    emit sourceRangeChanged();
    update();
}

void AudioWaveform::setColor(const QColor &color) {
    if (m_color == color) return;
    m_color = color;
    emit colorChanged();
    update();
}

void AudioWaveform::setEnvelope(Envelope envelope) {
    m_envelope = std::move(envelope);
    update();
}

void AudioWaveform::paint(QPainter *painter) {
    if (!m_envelope || width() <= 0 || height() <= 0 || m_sourceRange.x() >= m_sourceRange.y()
        || !std::isfinite(m_sourceRange.x()) || !std::isfinite(m_sourceRange.y())) return;
    const double msPerPixel = (m_sourceRange.y() - m_sourceRange.x()) / width();
    for (int x = 0; x < width(); ++x) {
        const double start = m_sourceRange.x() + x * msPerPixel;
        const double end = m_sourceRange.x() + qMin(double(x + 1), width()) * msPerPixel;
        const quint8 value = m_envelope->peak(start, end);
        if (!value) continue;
        const double amplitude = qMax(1., height() * value / 255.);
        painter->fillRect(QRectF(x, (height() - amplitude) / 2, 1, amplitude), m_color);
    }
}
