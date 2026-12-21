#include "canvasnavigationinput.h"
#include <QEvent>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QWheelEvent>

CanvasNavigationInput::CanvasNavigationInput(QQuickItem *parent) : QQuickItem(parent) {
    setAcceptedMouseButtons(Qt::MiddleButton);
    connect(this, &QQuickItem::windowChanged, this, [this](QQuickWindow *window) {
        if (m_window) m_window->removeEventFilter(this);
        cancelPan();
        setSpaceHeld(false);
        m_window = window;
        if (window) window->installEventFilter(this);
    });
    connect(this, &QQuickItem::enabledChanged, this, [this] {
        if (!isEnabled()) { cancelPan(); setSpaceHeld(false); }
    });
    connect(this, &QQuickItem::visibleChanged, this, [this] {
        if (!isVisible()) { cancelPan(); setSpaceHeld(false); }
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
    m_spaceUsedForPan = held && m_panButton != Qt::NoButton;
    setAcceptedMouseButtons(held ? Qt::LeftButton | Qt::MiddleButton : Qt::MiddleButton);
    if (!held && m_panButton == Qt::LeftButton) cancelPan();
    updatePanCursor();
}

void CanvasNavigationInput::cancelPan() {
    if (m_panButton == Qt::NoButton) return;
    m_panButton = Qt::NoButton;
    if (m_window && m_window->mouseGrabberItem() == this) ungrabMouse();
    updatePanCursor();
}

void CanvasNavigationInput::updatePanCursor() {
    if (m_panButton != Qt::NoButton) setCursor(Qt::ClosedHandCursor);
    else if (m_spaceHeld) setCursor(Qt::OpenHandCursor);
    else unsetCursor();
}

bool CanvasNavigationInput::eventFilter(QObject *watched, QEvent *event) {
    if (watched != m_window) return false;
    switch (event->type()) {
    case QEvent::WindowDeactivate:
    case QEvent::FocusOut:
        cancelPan();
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
    if (m_panButton == Qt::NoButton) {
        if (event->button() != Qt::MiddleButton && !(m_spaceHeld && event->button() == Qt::LeftButton)) {
            event->ignore();
            return;
        }
        m_panButton = event->button();
        m_spaceUsedForPan = m_spaceHeld;
        m_lastDrag = event->position();
        updatePanCursor();
    }
    event->accept();
}

void CanvasNavigationInput::mouseMoveEvent(QMouseEvent *event) {
    if (m_panButton != Qt::NoButton) {
        const auto position = event->position();
        emit panBy(position - m_lastDrag);
        m_lastDrag = position;
    }
}

void CanvasNavigationInput::mouseReleaseEvent(QMouseEvent *event) {
    if (event->button() != m_panButton) return;
    mouseMoveEvent(event);
    mouseUngrabEvent();
}

void CanvasNavigationInput::mouseUngrabEvent() {
    m_panButton = Qt::NoButton;
    updatePanCursor();
}
