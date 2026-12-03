#include "editorcontroller.h"
#include "mediasource.h"

#include <QFutureWatcher>
#include <QtConcurrentRun>
#include <algorithm>

bool EditorController::relinkMedia(const QString &id, const QUrl &url, bool fromLibrary) {
    const auto findAsset = [this](const QString &assetId) {
        return std::find_if(m_project.assets.cbegin(), m_project.assets.cend(),
                            [&](const Layer &asset) { return asset.id == assetId; });
    };
    const auto index = m_layerIndices.value(id, -1);
    const Layer *clip = !fromLibrary && index >= 0 ? &m_project.layers.at(index) : nullptr;
    const auto assetId = fromLibrary ? id : clip ? clip->assetId : QString{};
    const auto asset = findAsset(assetId);
    const Layer *source = asset == m_project.assets.cend() ? clip : &*asset;
    if (!source || !source->isMedia() || !url.isLocalFile() || (clip && isEffectivelyLocked(*clip))) {
        m_error = QStringLiteral("请选择可重新关联的音视频片段和本机文件。");
        emit projectChanged();
        return false;
    }

    using Result = QPair<MediaSource, QString>;
    const auto session = m_recoverySession;
    const auto sourceId = source->id;
    const auto originalPath = source->sourcePath;
    auto *watcher = new QFutureWatcher<Result>(this);
    connect(watcher, &QFutureWatcher<Result>::finished, this,
        [this, watcher, session, findAsset, sourceId, assetId, originalPath] {
        const auto [replacement, error] = watcher->result();
        watcher->deleteLater();
        if (session != m_recoverySession) return;
        const auto currentAsset = findAsset(assetId);
        const int clipIndex = m_layerIndices.value(sourceId, -1);
        const auto *current = assetId.isEmpty()
            ? (clipIndex >= 0 ? &m_project.layers.at(clipIndex) : nullptr)
            : (currentAsset != m_project.assets.cend() ? &*currentAsset : nullptr);
        if (!current || current->sourcePath != originalPath) return;
        const auto fail = [this](const QString &message) {
            m_error = message;
            emit projectChanged();
            emit mediaImportFailed();
        };
        if (!error.isEmpty()) { fail(error); return; }
        const auto compatible = [&](const Layer &item) {
            const bool fromVideo = item.type == "video" || (item.type == "audio" && current->type == "video" && !assetId.isEmpty());
            return fromVideo == !replacement.videoSize.isEmpty()
                && replacement.durationMs >= item.mediaDurationMs && (!item.mediaHasAudio || replacement.audio);
        };
        const auto isInstance = [&](const Layer &item) {
            return assetId.isEmpty() ? item.id == sourceId : item.assetId == assetId;
        };
        if (!compatible(*current) || std::any_of(m_project.layers.cbegin(), m_project.layers.cend(),
                [&](const Layer &item) { return isInstance(item) && !compatible(item); })) {
            fail(QStringLiteral("替换素材需保持音视频类型及原有音轨，时长须至少与原素材相同。"));
            return;
        }
        if (current->sourcePath != replacement.path) {
            const auto assetIndex = currentAsset == m_project.assets.cend() ? -1 : currentAsset - m_project.assets.cbegin();
            remember();
            if (assetIndex >= 0) {
                auto &updated = m_project.assets[assetIndex];
                updated.sourcePath = replacement.path;
                updated.mediaDurationMs = replacement.durationMs;
                updated.mediaHasAudio = replacement.audio;
            }
            for (auto &item : m_project.layers) {
                if (!isInstance(item)) continue;
                item.sourcePath = replacement.path;
                item.mediaDurationMs = replacement.durationMs;
            }
        }
        m_error.clear();
        emit assetsChanged();
        emit projectChanged();
    });
    watcher->setFuture(QtConcurrent::run([path = url.toLocalFile()] {
        QString error;
        const auto source = MediaSource::probe(path, &error);
        return Result(source, error);
    }));
    return true;
}
