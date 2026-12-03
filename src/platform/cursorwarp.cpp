#include "cursorwarp.h"
#include <QCursor>
#include <QGuiApplication>
#include <cmath>

void CursorWarp::move(double x, double y) {
    if (!std::isfinite(x) || !std::isfinite(y) || QGuiApplication::platformName() == QLatin1String("offscreen")) return;
    QCursor::setPos(qRound(x), qRound(y));
}
