#include "projection.h"
#include <algorithm>
#include <cmath>
#include <numbers>

QPointF Projection::rotate(const QPointF &point, double degrees) {
    const double angle = std::remainder(degrees, 360.0) * std::numbers::pi / 180.0;
    const double c = std::cos(angle), s = std::sin(angle);
    return {point.x() * c - point.y() * s, point.x() * s + point.y() * c};
}

ProjectionResult Projection::project(int width, int height, const CameraPose &camera,
                                     const QPointF &position, double depth) {
    if (width <= 0 || height <= 0 || !std::isfinite(depth) || !std::isfinite(camera.z)
        || !std::isfinite(camera.x) || !std::isfinite(camera.y) || !std::isfinite(camera.roll)
        || !std::isfinite(position.x()) || !std::isfinite(position.y())) return {{}, 1, false};
    double scale = 1;
    if (camera.perspective) {
        const double distance = depth - camera.z;
        if (distance <= 0 || !std::isfinite(camera.fov) || camera.fov <= 0 || camera.fov >= 180)
            return {{}, 1, false};
        const double f = std::max(width, height) / (2 * std::tan(camera.fov * std::numbers::pi / 360.0));
        scale = f / distance;
    }
    const QPointF offset = rotate((position - QPointF(camera.x, camera.y)) * scale, -camera.roll);
    const QPointF center = QPointF(width / 2.0, height / 2.0) + offset;
    return {center, scale, std::isfinite(center.x()) && std::isfinite(center.y()) && std::isfinite(scale)};
}
