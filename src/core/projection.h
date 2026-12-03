#pragma once
#include <QPointF>
#include "project.h"

struct CameraPose {
    double x = 960;
    double y = 540;
    double z = -1662.7688;
    double fov = 60;
    bool perspective = true;
    double roll = 0;
    CameraEffects effects;
};

struct ProjectionResult {
    QPointF center;
    double scale = 1;
    bool visible = true;
};

class Projection {
public:
    static ProjectionResult project(int width, int height, const CameraPose &camera,
                                    const QPointF &position, double depth);
    static QPointF rotate(const QPointF &point, double degrees);
};
