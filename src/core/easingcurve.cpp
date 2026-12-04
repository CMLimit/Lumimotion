#include "easingcurve.h"

#include <QHash>
#include <QStringList>
#include <algorithm>
#include <cmath>

namespace {
using EasingCurve::Segment;
using EasingCurve::Segments;
constexpr QPointF Start(0, 0);
constexpr QPointF End(1, 1);

bool monotoneTime(double begin, const Segment &segment) {
    // The derivative of a cubic is a quadratic Bézier. Test its endpoints and interior minimum.
    const double a = segment[0].x() - begin;
    const double b = segment[1].x() - segment[0].x();
    const double c = segment[2].x() - segment[1].x();
    constexpr double tolerance = 1e-12;
    if (a < -tolerance || c < -tolerance) return false;
    const double curvature = a - 2 * b + c;
    if (curvature <= 0) return true;
    const double t = (a - b) / curvature;
    if (t <= 0 || t >= 1) return true;
    const double s = 1 - t;
    return s * s * a + 2 * s * t * b + t * t * c >= -tolerance;
}

bool valid(const Segments &segments) {
    if (segments.isEmpty() || segments.size() > EasingCurve::MaxSegments) return false;
    const auto &end = segments.last()[2];
    if (end.x() != 1 || end.y() != 1) return false;
    double begin = 0;
    for (const auto &segment : segments) {
        for (const auto &point : segment) {
            if (!std::isfinite(point.x()) || !std::isfinite(point.y()) || point.x() < 0 || point.x() > 1
                || point.y() < -1 || point.y() > 2) return false;
        }
        if (segment[2].x() <= begin || !monotoneTime(begin, segment)) return false;
        begin = segment[2].x();
    }
    return true;
}

Segments decode(const QString &easing) {
    const bool single = easing.startsWith(QLatin1String("bezier:"));
    if (single ? easing.size() > 96 : (!easing.startsWith(QLatin1String("bezier-chain:")) || easing.size() > 4608))
        return {};
    const auto rows = QStringView(easing).sliced(single ? 7 : 13).split(u';');
    if (single ? rows.size() != 1 : rows.size() > EasingCurve::MaxSegments) return {};
    Segments segments;
    segments.reserve(rows.size());
    for (const auto row : rows) {
        const auto fields = row.split(u',');
        if (fields.size() != (single ? 4 : 6)) return {};
        Segment segment{Start, Start, End};
        for (qsizetype i = 0; i < fields.size(); i += 2) {
            bool xOk = false, yOk = false;
            const double x = fields[i].toDouble(&xOk);
            const double y = fields[i + 1].toDouble(&yOk);
            if (!xOk || !yOk || (single && (y < 0 || y > 1))) return {};
            segment[size_t(i / 2)] = {x, y};
        }
        segments.append(segment);
    }
    return valid(segments) ? segments : Segments{};
}

double cubic(double a, double b, double c, double d, double t) {
    const double s = 1 - t;
    return s * s * s * a + 3 * s * s * t * b + 3 * s * t * t * c + t * t * t * d;
}

double parameter(double start, const Segment &segment, double x) {
    double low = 0, high = 1;
    for (int i = 0; i < 32; ++i) {
        const double t = (low + high) / 2;
        if (cubic(start, segment[0].x(), segment[1].x(), segment[2].x(), t) < x) low = t;
        else high = t;
    }
    return (low + high) / 2;
}

qsizetype segmentAt(const Segments &segments, double x) {
    return std::lower_bound(segments.cbegin(), segments.cend(), x,
        [](const Segment &segment, double time) { return segment[2].x() < time; }) - segments.cbegin();
}

QPointF mix(const QPointF &a, const QPointF &b, double t) {
    return {std::lerp(a.x(), b.x(), t), std::lerp(a.y(), b.y(), t)};
}
}

const Segments &EasingCurve::decoded(const QString &easing) {
    // Keep parsing off the path of repeated preview/export samples, with a bounded cache per thread.
    thread_local QHash<QString, Segments> cache;
    if (const auto entry = cache.constFind(easing); entry != cache.cend()) return *entry;
    if (cache.size() >= 64) cache.clear();
    return *cache.insert(easing, decode(easing));
}

QString EasingCurve::encode(const Segments &segments) {
    if (!valid(segments)) return {};
    const auto inUnit = [](double y) { return y >= 0 && y <= 1; };
    const bool single = segments.size() == 1 && inUnit(segments[0][0].y()) && inUnit(segments[0][1].y());
    QStringList rows;
    for (const auto &segment : segments) {
        QStringList fields;
        for (size_t i = 0; i < (single ? 2u : 3u); ++i) {
            fields.append(QString::number(segment[i].x(), 'g', 16));
            fields.append(QString::number(segment[i].y(), 'g', 16));
        }
        rows.append(fields.join(u','));
    }
    return (single ? QLatin1String("bezier:") : QLatin1String("bezier-chain:")) + rows.join(u';');
}

double EasingCurve::value(const Segments &segments, double progress) {
    if (segments.isEmpty() || !(progress > 0 && progress < 1)) return progress;
    const auto i = segmentAt(segments, progress);
    const auto &segment = segments[i];
    if (progress == segment[2].x()) return segment[2].y();
    const QPointF start = i == 0 ? Start : segments[i - 1][2];
    return cubic(start.y(), segment[0].y(), segment[1].y(), segment[2].y(), parameter(start.x(), segment, progress));
}

bool EasingCurve::insertNode(Segments &segments, double progress) {
    if (segments.isEmpty() || segments.size() >= MaxSegments || !(progress > 0 && progress < 1)) return false;
    const auto i = segmentAt(segments, progress);
    const auto [first, second, end] = segments[i];
    const QPointF start = i == 0 ? Start : segments[i - 1][2];
    constexpr double minimumDistance = 0.003;
    if (progress - start.x() < minimumDistance || end.x() - progress < minimumDistance) return false;
    const double t = parameter(start.x(), segments[i], progress);
    const QPointF a = mix(start, first, t), b = mix(first, second, t), c = mix(second, end, t);
    const QPointF d = mix(a, b, t), e = mix(b, c, t);
    // Subdivide the existing cubic so inserting an anchor preserves its shape and tangent.
    const QPointF node = mix(d, e, t);
    segments[i] = {a, d, node};
    segments.insert(i + 1, Segment{e, c, end});
    return true;
}

Segments EasingCurve::approximate(const std::function<double(double)> &valueAt) {
    Segments segments;
    const auto slope = [&](double x) {
        constexpr double step = 0.0001;
        const double left = qMax(0.0, x - step), right = qMin(1.0, x + step);
        return (valueAt(right) - valueAt(left)) / (right - left);
    };
    const auto fit = [&](const auto &self, double x0, double x1, int depth) -> void {
        const double y0 = valueAt(x0), y1 = valueAt(x1);
        const double h = (x1 - x0) / 3;
        const double a = qBound(-1.0, y0 + h * slope(x0), 2.0);
        const double b = qBound(-1.0, y1 - h * slope(x1), 2.0);
        if (depth < 4) {
            for (const double sample : {0.125, 0.25, 0.375, 0.5, 0.625, 0.75, 0.875}) {
                if (std::abs(valueAt(std::lerp(x0, x1, sample)) - cubic(y0, a, b, y1, sample)) <= 0.004) continue;
                const double mid = (x0 + x1) / 2;
                self(self, x0, mid, depth + 1);
                self(self, mid, x1, depth + 1);
                return;
            }
        }
        segments.append(Segment{QPointF(x0 + h, a), QPointF(x1 - h, b), QPointF(x1, y1)});
    };
    fit(fit, 0, 1, 0);
    return segments;
}
