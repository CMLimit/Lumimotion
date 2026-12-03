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
        m_image = image;
        update();
        emit imageChanged();
    }
signals:
    void imageChanged();
protected:
    QSGNode *updatePaintNode(QSGNode *oldNode, UpdatePaintNodeData *) override {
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
        return node;
    }
private:
    QImage m_image;
};
