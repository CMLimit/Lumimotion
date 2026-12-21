#pragma once

#include <QPointer>
#include <QQuickItem>
#include <QQuickWindow>

// Observe Space on the window so tapping can control playback and a canvas
// gesture can pan without taking keyboard focus from the drawing tool.
class CanvasNavigationInput : public QQuickItem {
    Q_OBJECT
    Q_PROPERTY(bool spaceEnabled READ spaceEnabled WRITE setSpaceEnabled NOTIFY spaceEnabledChanged)
public:
    explicit CanvasNavigationInput(QQuickItem *parent = nullptr);
    bool spaceEnabled() const { return m_spaceEnabled; }
    void setSpaceEnabled(bool enabled);
signals:
    void spaceEnabledChanged();
    void spaceTapped();
    void panBy(QPointF delta);
    void zoomAt(QPointF position, qreal steps);
protected:
    bool eventFilter(QObject *watched, QEvent *event) override;
    void wheelEvent(QWheelEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void mouseUngrabEvent() override;
private:
    void setSpaceHeld(bool held);
    void cancelPan();
    void updatePanCursor();
    QPointer<QQuickWindow> m_window;
    QPointF m_lastDrag;
    Qt::MouseButton m_panButton = Qt::NoButton;
    bool m_spaceHeld = false;
    bool m_spaceUsedForPan = false;
    bool m_spaceEnabled = true;
};
