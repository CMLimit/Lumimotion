#pragma once

#include <QPainterPath>
#include <QQuickPaintedItem>
#include <QTextLayout>

class TextArtwork : public QQuickPaintedItem {
    Q_OBJECT
    Q_PROPERTY(QString text MEMBER m_text NOTIFY layoutChanged)
    Q_PROPERTY(QFont font MEMBER m_font NOTIFY layoutChanged)
    Q_PROPERTY(qreal wrapWidth MEMBER m_wrapWidth NOTIFY layoutChanged)
    Q_PROPERTY(qreal lineSpacing MEMBER m_lineSpacing NOTIFY layoutChanged)
    Q_PROPERTY(QColor fill MEMBER m_fill NOTIFY appearanceChanged)
    Q_PROPERTY(QColor stroke MEMBER m_stroke NOTIFY appearanceChanged)
    Q_PROPERTY(qreal strokeWidth MEMBER m_strokeWidth NOTIFY appearanceChanged)
    Q_PROPERTY(QRectF inkRect READ inkRect NOTIFY inkRectChanged)
public:
    explicit TextArtwork(QQuickItem *parent = nullptr);
    QRectF inkRect() const { return m_inkRect; }
    void paint(QPainter *painter) override;

signals:
    void layoutChanged();
    void appearanceChanged();
    void inkRectChanged();

protected:
    void updatePolish() override;

private:
    QString m_text;
    QFont m_font;
    qreal m_wrapWidth = 1, m_lineSpacing = 0, m_strokeWidth = 0;
    QColor m_fill, m_stroke;
    QTextLayout m_layout;
    QRectF m_textRect, m_inkRect;
    QPainterPath m_outline;
    bool m_layoutDirty = true, m_outlineDirty = true;
};
