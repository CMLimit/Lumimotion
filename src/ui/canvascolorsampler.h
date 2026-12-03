#pragma once
#include <QColor>
#include <QImage>
#include <QObject>
#include <QQuickItem>
#include <QQuickWindow>

class CanvasColorSampler : public QObject {
    Q_OBJECT
public:
    Q_INVOKABLE QColor colorAt(QQuickItem *canvas, QPointF local) const {
        auto *window = canvas ? canvas->window() : nullptr;
        if (!window || !window->isExposed() || !canvas->isVisible() || !canvas->contains(local))
            return {};
        const QPointF scene = canvas->mapToScene(local);
        for (auto *item = canvas->parentItem(); item; item = item->parentItem()) {
            if (item->clip() && !item->contains(item->mapFromScene(scene))) return {};
        }
        if (scene.x() < 0 || scene.y() < 0 || scene.x() >= window->width() || scene.y() >= window->height())
            return {};

        // The window already contains the zoomed and clipped composition.
        const QImage frame = window->grabWindow();
        if (frame.isNull()) return {};
        return frame.pixelColor(int(scene.x() * frame.width() / window->width()),
                                int(scene.y() * frame.height() / window->height()));
    }
};
