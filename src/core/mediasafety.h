#pragma once
#include <QImage>
#include <QString>

namespace MediaSafety {
// Rejected paths must never be passed to a file API.
QString localPath(const QString &path);
QByteArray svgData(const QString &path);
QSize imageSize(const QString &path, bool svg);
QImage image(const QString &path, bool svg, const QSize &requestedSize);
QString previewUrl(const QString &path, bool svg);
}
