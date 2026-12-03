#pragma once

#include <QPainterPath>
#include <QVariantList>

struct Layer;

namespace VectorPath {
QPainterPath centerline(const Layer &layer, const QSizeF &size, const QVariantList &edited = {});
QPainterPath prefix(const QPainterPath &path, double progress);
QString toSvg(const QPainterPath &path);
}
