#pragma once

#include <QColor>
#include <QPointer>
#include <QQuickPaintedItem>
#include <QSharedPointer>
#include <QUrl>

class WaveformCache;
class WaveformEnvelope;

class AudioWaveform : public QQuickPaintedItem {
    Q_OBJECT
    Q_PROPERTY(QUrl source READ source WRITE setSource NOTIFY sourceChanged)
    Q_PROPERTY(QPointF sourceRange READ sourceRange WRITE setSourceRange NOTIFY sourceRangeChanged)
    Q_PROPERTY(QColor color READ color WRITE setColor NOTIFY colorChanged)

public:
    explicit AudioWaveform(QQuickItem *parent = nullptr);
    ~AudioWaveform() override;

    QUrl source() const { return m_source; }
    QPointF sourceRange() const { return m_sourceRange; }
    QColor color() const { return m_color; }

    void setSource(const QUrl &source);
    void setSourceRange(QPointF range);
    void setColor(const QColor &color);
    void paint(QPainter *painter) override;

signals:
    void sourceChanged();
    void sourceRangeChanged();
    void colorChanged();

private:
    friend class WaveformCache;
    void setEnvelope(QSharedPointer<const WaveformEnvelope> envelope);

    QUrl m_source;
    QPointF m_sourceRange;
    QColor m_color;
    bool m_refreshQueued = false;
    QPointer<WaveformCache> m_cache;
    QSharedPointer<const WaveformEnvelope> m_envelope;
};
