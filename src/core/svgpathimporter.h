#pragma once
#include <QColor>
#include <QPointF>
#include <QString>
#include <QVector>

struct ImportedSvgPath {
    QVector<QPointF> points;
    QVector<QPointF> inHandles;
    QVector<QPointF> outHandles;
    QColor fill;
    bool closed = true;
};

class SvgPathImporter {
public:
    static bool load(const QString &path, ImportedSvgPath *result, QString *error);
};
