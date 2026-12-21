#pragma once

#include <QRectF>
#include <QTextLayout>

namespace TextLayout {
inline const QString DefaultFamily = QStringLiteral("Microsoft YaHei UI");

struct Bounds {
    QRectF ink;
    QSizeF frame;
};

Bounds prepare(QTextLayout &layout, QString text, const QFont &font, double wrapWidth, double lineSpacing);
}
