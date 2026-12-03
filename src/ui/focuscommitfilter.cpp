#include "focuscommitfilter.h"
#include <QEvent>
#include <QGuiApplication>
#include <QInputMethod>
#include <QMouseEvent>
#include <QPointer>
#include <QQuickItem>
#include <QQuickWindow>

bool FocusCommitFilter::eventFilter(QObject *watched, QEvent *event) {
    if (event->type() != QEvent::MouseButtonPress) return false;
    auto *window = qobject_cast<QQuickWindow *>(watched);
    if (!window) return false;
    QPointer<QQuickItem> input = window->activeFocusItem();
    if (!input || !input->property("isPropertyInput").toBool()) return false;
    const auto *press = static_cast<QMouseEvent *>(event);
    const QPointF scenePosition = press->position();
    const QPointF position = input->mapFromScene(scenePosition);
    if (position.x() >= 0 && position.y() >= 0 && position.x() <= input->width() && position.y() <= input->height()) return false;
    QPointer<QQuickItem> addKeyButton;
    if (press->button() == Qt::LeftButton) {
        // ApplicationWindow puts its transparent popup overlay above the editing surface.
        auto *surface = window->property("contentItem").value<QQuickItem *>();
        for (auto *item = surface ? surface : window->contentItem(); item;) {
            const QVariant keyHere = item->property("keyHere");
            if (keyHere.isValid() && !keyHere.toBool() && item->isEnabled()) {
                addKeyButton = item;
                break;
            }
            const auto local = item->mapFromScene(scenePosition);
            item = item->childAt(local.x(), local.y());
        }
    }
    QGuiApplication::inputMethod()->commit();
    if (input && window->activeFocusItem() == input)
        QMetaObject::invokeMethod(input, "commitValue", Qt::DirectConnection);
    window->contentItem()->forceActiveFocus();
    // Committing an animated value may already create the key requested by this press.
    return addKeyButton && addKeyButton->property("keyHere").toBool();
}
