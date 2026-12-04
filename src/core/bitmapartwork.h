#pragma once

#include <QImage>
#include <QSharedPointer>

struct BitmapArtwork {
    static constexpr qsizetype MaxPngBytes = 40 * 1024 * 1024;
    static constexpr qint64 MaxPixels = 32 * 1024 * 1024;
    static constexpr qint64 MaxProjectPixels = 4 * MaxPixels;

    QImage image;
    QImage thumbnail;
    QByteArray png;
    QString id;

    static bool validSize(const QSize &size);
    static QSharedPointer<const BitmapArtwork> fromImage(const QImage &image);
    static QSharedPointer<const BitmapArtwork> fromPng(const QByteArray &png, qint64 pixelBudget);
};
