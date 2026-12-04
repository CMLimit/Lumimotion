#pragma once

#include <QPointF>
#include <QString>
#include <QVector>
#include <array>
#include <functional>

namespace EasingCurve {
inline constexpr int MaxSegments = 32;
using Segment = std::array<QPointF, 3>; // Two control points followed by the end anchor.
using Segments = QVector<Segment>;

const Segments &decoded(const QString &easing);
QString encode(const Segments &segments);
double value(const Segments &segments, double progress);
bool insertNode(Segments &segments, double progress);
Segments approximate(const std::function<double(double)> &valueAt);
}
