#pragma once

#include <QString>

namespace MediaTools {
QString installDirectory();
QString executable(const QString &name);
bool available();
}
