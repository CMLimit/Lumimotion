#pragma once

#include "project.h"

class ProjectStore {
public:
    static bool save(const QString &path, const Project &project, QString *error = nullptr);
    static bool load(const QString &path, Project *project, QString *error = nullptr);
};
