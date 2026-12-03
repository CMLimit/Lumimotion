#include "recoverystore.h"
#include "projectstore.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QUuid>

bool RecoveryStore::writeSnapshot(const QString &directory, const Project &project, QString *error) {
    QDir dir;
    if (!dir.mkpath(directory)) {
        if (error) *error = QStringLiteral("无法创建自动保存目录");
        return false;
    }
    dir.setPath(directory);
    const QString name = QStringLiteral("recovery-%1-%2.luma")
        .arg(QDateTime::currentDateTimeUtc().toString(QStringLiteral("yyyyMMddhhmmsszzz")),
             QUuid::createUuid().toString(QUuid::WithoutBraces));
    if (!ProjectStore::save(dir.filePath(name), project, error)) return false;
    const QStringList files = snapshots(directory);
    for (qsizetype i = 20; i < files.size(); ++i) QFile::remove(files[i]);
    return true;
}

QStringList RecoveryStore::snapshots(const QString &directory) {
    const QDir dir(directory);
    const QStringList names = dir.entryList({QStringLiteral("recovery-*.luma")}, QDir::Files,
                                             QDir::Name | QDir::Reversed);
    QStringList paths;
    for (const QString &name : names) paths.append(dir.filePath(name));
    return paths;
}
