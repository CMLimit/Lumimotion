#pragma once
#include "project.h"
#include <QStringList>

class RecoveryStore {
public:
    static bool writeSnapshot(const QString &directory, const Project &project, QString *error = nullptr);
    static QStringList snapshots(const QString &directory);
};
