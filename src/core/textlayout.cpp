#include "textlayout.h"

TextLayout::Bounds TextLayout::prepare(QTextLayout &layout, QString text, const QFont &font,
                                      double wrapWidth, double lineSpacing) {
    text.replace(QStringLiteral("\r\n"), QStringLiteral("\n"));
    text.replace(QChar::CarriageReturn, QChar::LineFeed);
    text.replace(QChar::LineFeed, QChar::LineSeparator);
    layout.setText(text);
    layout.setFont(font);
    layout.setCacheEnabled(true);
    QTextOption option;
    option.setWrapMode(wrapWidth > 0 ? QTextOption::WrapAtWordBoundaryOrAnywhere : QTextOption::NoWrap);
    if (wrapWidth <= 0) option.setAlignment(Qt::AlignLeft | Qt::AlignAbsolute);
    layout.setTextOption(option);
    QRectF ink;
    double width = 0, height = 0, y = 0;
    layout.beginLayout();
    for (auto line = layout.createLine(); line.isValid(); line = layout.createLine()) {
        line.setLineWidth(wrapWidth > 0 ? wrapWidth : 1000000.);
        line.setPosition({0, y});
        if (line.naturalTextWidth() > 0) ink |= line.naturalTextRect();
        width = qMax(width, line.horizontalAdvance());
        height = qMax(height, y + line.height());
        y += qMax(1., line.height() + lineSpacing);
    }
    layout.endLayout();
    const double minimum = qMax(1., font.pixelSize() / 3.);
    return {ink, QSizeF(qBound(minimum, width, 1000000.), qBound(minimum, height, 1000000.))};
}
