#pragma once
#include <QImage>
#include <QQuickItem>
#include <QQuickWindow>
#include <QSGImageNode>

class RenderedMedia : public QQuickItem {
    Q_OBJECT
    Q_PROPERTY(QImage image READ image WRITE setImage NOTIFY imageChanged)
public:
    explicit RenderedMedia(QQuickItem *parent = nullptr) : QQuickItem(parent) {
        setFlag(ItemHasContents);
    }
    QImage image() const { return m_image; }
    void setImage(const QImage &image) {
        if (m_image.cacheKey() == image.cacheKey()) return;
        m_image = image;
        update();
        emit imageChanged();
    }
signals:
    void imageChanged();
protected:
    void geometryChange(const QRectF &next, const QRectF &previous) override {
        QQuickItem::geometryChange(next, previous);
        if (next.size() != previous.size()) update();
    }
    QSGNode *updatePaintNode(QSGNode *oldNode, UpdatePaintNodeData *) override {
        if (oldNode && m_uploadedKey == m_image.cacheKey()) {
            static_cast<QSGImageNode *>(oldNode)->setRect(boundingRect());
            return oldNode;
        }
        delete oldNode;
        if (m_image.isNull()) return nullptr;
        // Upload decoded pixels directly so a high-DPI screen cannot enlarge the texture.
        auto *texture = window()->createTextureFromImage(m_image);
        if (!texture) return nullptr;
        auto *node = window()->createImageNode();
        node->setOwnsTexture(true);
        node->setTexture(texture);
        node->setFiltering(QSGTexture::Linear);
        node->setRect(boundingRect());
        m_uploadedKey = m_image.cacheKey();
        return node;
    }
private:
    QImage m_image;
    qint64 m_uploadedKey = 0;
};
