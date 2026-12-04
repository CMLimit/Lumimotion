#include "mediatools.h"

#include <QDir>
#include <QFileInfo>
#include <QStandardPaths>

QString MediaTools::installDirectory() {
    const auto data = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
    return data.isEmpty() ? QString() : QDir(data).filePath(QStringLiteral("tools/ffmpeg"));
}

QString MediaTools::executable(const QString &name) {
    const auto system = QStandardPaths::findExecutable(name);
    if (!system.isEmpty()) return system;
    const auto managed = installDirectory();
    if (managed.isEmpty()) return {};
    const auto path = QStandardPaths::findExecutable(name, {QDir(managed).filePath("bin")});
    return !path.isEmpty() && !QFileInfo(path).isSymLink() ? path : QString();
}

bool MediaTools::available() {
    return !executable(QStringLiteral("ffmpeg")).isEmpty() && !executable(QStringLiteral("ffprobe")).isEmpty();
}
