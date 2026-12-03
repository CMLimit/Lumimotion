#pragma once

#include <QDir>
#include <QFileInfo>

inline QString unusedOutputDirectory(const QDir &parent, const QString &baseName) {
    for (int index = 1; index <= 10000; ++index) {
        const auto path = parent.filePath(index == 1 ? baseName : QStringLiteral("%1 (%2)").arg(baseName).arg(index));
        const QFileInfo entry(path);
        if (!entry.exists() && !entry.isSymLink()) return path;
    }
    return {};
}
