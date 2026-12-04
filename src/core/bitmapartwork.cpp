#include "bitmapartwork.h"

#include <QBuffer>
#include <QCryptographicHash>
#include <QImageReader>

namespace {
QSharedPointer<const BitmapArtwork> makeBitmap(const QImage &image, const QByteArray &png) {
    if (image.isNull() || png.isEmpty() || png.size() > BitmapArtwork::MaxPngBytes) return {};
    const auto id = QString::fromLatin1(QCryptographicHash::hash(png, QCryptographicHash::Sha256).toHex());
    const auto thumbnail = image.width() > 64 || image.height() > 64
        ? image.scaled(64, 64, Qt::KeepAspectRatio, Qt::SmoothTransformation) : image;
    return QSharedPointer<BitmapArtwork>::create(image, thumbnail, png, id);
}
}

bool BitmapArtwork::validSize(const QSize &size) {
    return !size.isEmpty() && qint64(size.width()) * size.height() <= MaxPixels;
}

QSharedPointer<const BitmapArtwork> BitmapArtwork::fromImage(const QImage &source) {
    if (!validSize(source.size())) return {};
    const auto image = source.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    QByteArray png;
    QBuffer buffer(&png);
    if (!buffer.open(QIODevice::WriteOnly) || !image.save(&buffer, "PNG")) return {};
    return makeBitmap(image, png);
}

QSharedPointer<const BitmapArtwork> BitmapArtwork::fromPng(const QByteArray &png, qint64 pixelBudget) {
    if (png.isEmpty() || png.size() > MaxPngBytes) return {};
    QBuffer buffer;
    buffer.setData(png);
    if (!buffer.open(QIODevice::ReadOnly)) return {};
    QImageReader reader(&buffer, "PNG");
    const auto size = reader.size();
    if (!validSize(size) || qint64(size.width()) * size.height() > pixelBudget) return {};
    return makeBitmap(reader.read().convertToFormat(QImage::Format_ARGB32_Premultiplied), png);
}
