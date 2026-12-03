#include "canvasnavigationinput.h"
#include <QEvent>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QWheelEvent>

CanvasNavigationInput::CanvasNavigationInput(QQuickItem *parent) : QQuickItem(parent) {
    setAcceptedMouseButtons(Qt::NoButton);
    connect(this, &QQuickItem::windowChanged, this, [this](QQuickWindow *window) {
        if (m_window) m_window->removeEventFilter(this);
        setSpaceHeld(false);
        m_window = window;
        if (window) window->installEventFilter(this);
    });
    connect(this, &QQuickItem::enabledChanged, this, [this] {
        if (!isEnabled()) setSpaceHeld(false);
    });
    connect(this, &QQuickItem::visibleChanged, this, [this] {
        if (!isVisible()) setSpaceHeld(false);
    });
}

void CanvasNavigationInput::setSpaceEnabled(bool enabled) {
    if (enabled == m_spaceEnabled) return;
    m_spaceEnabled = enabled;
    if (!enabled) setSpaceHeld(false);
    emit spaceEnabledChanged();
}

void CanvasNavigationInput::setSpaceHeld(bool held) {
    if (held == m_spaceHeld) return;
    m_spaceHeld = held;
    m_spaceUsedForPan = false;
    setAcceptedMouseButtons(held ? Qt::LeftButton : Qt::NoButton);
    if (held) {
        setCursor(Qt::OpenHandCursor);
    } else {
        if (m_dragging && m_window && m_window->mouseGrabberItem() == this) ungrabMouse();
        m_dragging = false;
        unsetCursor();
    }
}

bool CanvasNavigationInput::eventFilter(QObject *watched, QEvent *event) {
    if (watched != m_window) return false;
    switch (event->type()) {
    case QEvent::WindowDeactivate:
    case QEvent::FocusOut:
        setSpaceHeld(false);
        break;
    case QEvent::ShortcutOverride:
    case QEvent::KeyPress:
    case QEvent::KeyRelease: {
        auto *key = static_cast<QKeyEvent *>(event);
        if (key->key() != Qt::Key_Space) break;
        if (event->type() == QEvent::KeyRelease) {
            if (!m_spaceHeld) break;
            if (!key->isAutoRepeat()) {
                const bool tapped = !m_spaceUsedForPan && key->modifiers() == Qt::NoModifier;
                setSpaceHeld(false);
                if (tapped) emit spaceTapped();
            }
        } else {
            if (!m_spaceHeld && (!isEnabled() || !isVisible() || !m_spaceEnabled
                    || key->modifiers() != Qt::NoModifier)) break;
            if (event->type() == QEvent::KeyPress && !key->isAutoRepeat()) setSpaceHeld(true);
        }
        key->accept();
        return true;
    }
    default: break;
    }
    return false;
}

void CanvasNavigationInput::wheelEvent(QWheelEvent *event) {
    const qreal steps = event->angleDelta().y() != 0
        ? event->angleDelta().y() / 120.0 : event->pixelDelta().y() / 120.0;
    if (!qFuzzyIsNull(steps)) emit zoomAt(event->position(), steps);
    event->accept();
}

void CanvasNavigationInput::mousePressEvent(QMouseEvent *event) {
    if (!m_spaceHeld || event->button() != Qt::LeftButton) { event->ignore(); return; }
    m_spaceUsedForPan = true;
    m_dragging = true;
    m_lastDrag = event->position();
    setCursor(Qt::ClosedHandCursor);
    event->accept();
}

void CanvasNavigationInput::mouseMoveEvent(QMouseEvent *event) {
    if (m_dragging) {
        const auto position = event->position();
        emit panBy(position - m_lastDrag);
        m_lastDrag = position;
    }
}

void CanvasNavigationInput::mouseReleaseEvent(QMouseEvent *event) {
    mouseMoveEvent(event);
    mouseUngrabEvent();
}

void CanvasNavigationInput::mouseUngrabEvent() {
    m_dragging = false;
    if (m_spaceHeld) setCursor(Qt::OpenHandCursor);
}
