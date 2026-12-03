#include "editorcontroller.h"
#include "mediasafety.h"
#include "projectstore.h"
#include "stagedoutput.h"

#include <QFile>
#include <QHash>
#include <QFutureWatcher>
#include <QRegularExpression>
#include <QTemporaryDir>
#include <QtConcurrentRun>

namespace {
QString writePackage(const QString &parentFolder, Project project, QString &error) {
    const QDir parent(parentFolder);
    const auto destination = unusedOutputDirectory(parent, QStringLiteral("LUMIMOTION 工程包"));
    if (!parent.exists() || destination.isEmpty()) {
        error = QStringLiteral("请选择可用于存放工程包的目录。");
        return {};
    }
    QTemporaryDir staging(parent.filePath(".lumimotion-package-XXXXXX"));
    if (!staging.isValid() || !QDir(staging.path()).mkdir("media")) {
        error = QStringLiteral("无法在目标目录创建工程包。");
        return {};
    }
    QHash<QString, QString> copies;
    const auto copyLinks = [&](QVector<Layer> &items) {
        for (auto &layer : items) {
            if (!layer.hasLinkedFile()) continue;
            const auto existing = copies.constFind(layer.sourcePath);
            if (existing != copies.cend()) { layer.sourcePath = existing.value(); continue; }
            const auto path = MediaSafety::localPath(layer.sourcePath);
            if (path.isEmpty()) {
                error = QStringLiteral("请先重新关联缺失素材：") + layer.name;
                return false;
            }
            static const QRegularExpression safeExtension(QStringLiteral("^[a-zA-Z0-9]{1,12}$"));
            const auto suffix = QFileInfo(path).suffix();
            const auto copy = staging.filePath(QStringLiteral("media/%1%2").arg(copies.size() + 1, 4, 10, QLatin1Char('0'))
                .arg(safeExtension.match(suffix).hasMatch() ? "." + suffix : QString{}));
            if (!QFile::copy(path, copy)) {
                error = QStringLiteral("无法复制素材：") + layer.name;
                return false;
            }
            copies.insert(layer.sourcePath, copy);
            layer.sourcePath = copy;
        }
        return true;
    };
    if (!copyLinks(project.layers) || !copyLinks(project.assets)) return {};
    const QString fileName = QStringLiteral("project.luma");
    if (!ProjectStore::save(staging.filePath(fileName), project, &error)) return {};
    if (!QDir().rename(staging.path(), destination)) {
        error = QStringLiteral("无法发布工程包，目标目录可能已存在。");
        return {};
    }
    staging.setAutoRemove(false);
    return QDir(destination).filePath(fileName);
}
}

bool EditorController::packageProject(const QUrl &parentFolder) {
    if (m_packaging || !m_hasOpenProject) return false;
    m_packagedProjectPath.clear();
    if (!parentFolder.isLocalFile() || !QFileInfo(parentFolder.toLocalFile()).isDir()) {
        m_packageStatus = QStringLiteral("请选择用于存放工程包的本机目录。");
        emit packageChanged();
        return false;
    }
    m_packaging = true;
    m_packageStatus = QStringLiteral("正在复制工程与素材…");
    emit packageChanged();
    using Result = QPair<QString, QString>;
    auto *watcher = new QFutureWatcher<Result>(this);
    connect(watcher, &QFutureWatcher<Result>::finished, this, [this, watcher] {
        const auto [path, error] = watcher->result();
        watcher->deleteLater();
        m_packaging = false;
        m_packagedProjectPath = path;
        m_packageStatus = path.isEmpty() ? error : QStringLiteral("工程包已保存。");
        emit packageChanged();
    });
    watcher->setFuture(QtConcurrent::run([folder = parentFolder.toLocalFile(), snapshot = m_project]() mutable {
        QString error;
        const auto path = writePackage(folder, std::move(snapshot), error);
        return Result(path, error);
    }));
    return true;
}
