#include "textartwork.h"
#include "core/textlayout.h"

#include <QGlyphRun>
#include <QPainter>
#include <QtMath>

TextArtwork::TextArtwork(QQuickItem *parent) : QQuickPaintedItem(parent) {
    setAntialiasing(true);
    connect(this, &TextArtwork::layoutChanged, this, [this] {
        m_layoutDirty = true;
        polish();
    });
    connect(this, &TextArtwork::appearanceChanged, this, [this] { polish(); });
}

void TextArtwork::updatePolish() {
    if (m_layoutDirty) {
        m_textRect = TextLayout::prepare(m_layout, m_text, m_font, m_wrapWidth, m_lineSpacing).ink;
        m_layoutDirty = false;
        m_outlineDirty = true;
    }
    const bool outlined = m_strokeWidth > 0 && m_stroke.alpha() > 0;
    if (outlined && m_outlineDirty) {
        m_outline = {};
        m_outline.setFillRule(Qt::WindingFill);
        for (const auto &run : m_layout.glyphRuns()) {
            const auto font = run.rawFont();
            const auto indexes = run.glyphIndexes();
            const auto positions = run.positions();
            for (qsizetype i = 0; i < indexes.size(); ++i)
                m_outline.addPath(font.pathForGlyph(indexes.at(i)).translated(positions.at(i)));
        }
        m_outlineDirty = false;
    }
    // Keep glyph overhang, descenders and the outside half of the stroke in the capture.
    const QRectF content = outlined ? m_textRect | m_outline.boundingRect() : m_textRect;
    const qreal padding = 2 + qMax(0., m_font.pixelSize() * 0.1) + (outlined ? m_strokeWidth / 2 : 0);
    const QRectF bounds = content.isEmpty() ? QRectF{} : content.adjusted(-padding, -padding, padding, padding);
    if (bounds != m_inkRect) {
        m_inkRect = bounds;
        emit inkRectChanged();
    }
    update();
}

void TextArtwork::paint(QPainter *painter) {
    painter->translate(-m_inkRect.topLeft());
    painter->setRenderHint(QPainter::Antialiasing);
    painter->setRenderHint(QPainter::TextAntialiasing);
    if (m_strokeWidth > 0 && m_stroke.alpha() > 0)
        painter->strokePath(m_outline, QPen(m_stroke, m_strokeWidth, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    painter->setPen(m_fill);
    m_layout.draw(painter, {});
}
