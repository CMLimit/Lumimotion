#include "editorcontroller.h"
#include "mediasafety.h"

#include <QPainter>
#include <QPainterPath>
#include <QTransform>
#include <cmath>

namespace {
QPainterPath selectionPath(const QVariantList &points) {
    if (points.size() < 3 || points.size() > 2048) return {};
    QPolygonF polygon;
    polygon.reserve(points.size());
    for (const auto &entry : points) {
        const auto point = entry.toMap();
        bool validX = false, validY = false;
        const double x = point.value("x").toDouble(&validX), y = point.value("y").toDouble(&validY);
        if (!validX || !validY || !std::isfinite(x) || !std::isfinite(y) || std::abs(x) > 1000000 || std::abs(y) > 1000000)
            return {};
        polygon.append({x, y});
    }
    QPainterPath path;
    path.setFillRule(Qt::WindingFill);
    path.addPolygon(polygon);
    path.closeSubpath();
    return path;
}

struct BitmapSpace {
    QPointF unit;
    QRectF bounds;
    QTransform fromCanvas;

    static std::optional<BitmapSpace> at(const Layer &layer, const QVariantMap &pose) {
        if (!layer.bitmap || !pose.value("visible").toBool()) return {};
        const QRectF bounds = layer.bitmapBounds;
        const QSize size = layer.bitmap->image.size();
        const QPointF unit(bounds.width() / size.width(), bounds.height() / size.height());
        const double scale = pose.value("scale").toDouble();
        QTransform toCanvas;
        toCanvas.translate(pose.value("x").toDouble(), pose.value("y").toDouble());
        toCanvas.rotate(pose.value("rotation").toDouble());
        toCanvas.scale(scale * pose.value("width").toDouble(), scale * pose.value("height").toDouble());
        toCanvas.translate(bounds.x() - layer.anchorX, bounds.y() - layer.anchorY);
        toCanvas.scale(unit.x(), unit.y());
        bool invertible = false;
        const auto fromCanvas = toCanvas.inverted(&invertible);
        if (!invertible) return {};
        return BitmapSpace{unit, bounds, fromCanvas};
    }

    QPointF pixelDelta(QPointF delta) const {
        return fromCanvas.map(delta) - fromCanvas.map(QPointF{});
    }

    QRectF normalized(const QRect &pixels) const {
        return {bounds.x() + unit.x() * pixels.x(), bounds.y() + unit.y() * pixels.y(),
                unit.x() * pixels.width(), unit.y() * pixels.height()};
    }
};

struct CutPixels {
    QImage remaining;
    QImage selected;
    QRect area;
};

CutPixels cutPixels(const QImage &image, const QPainterPath &selection) {
    const QRectF clipped = selection.boundingRect().intersected(QRectF(image.rect()));
    if (clipped.isEmpty()) return {};
    const QRect area = clipped.toAlignedRect();
    QImage stencil(area.size(), QImage::Format_ARGB32_Premultiplied);
    if (stencil.isNull()) return {};
    stencil.fill(Qt::transparent);
    {
        QPainter paint(&stencil);
        paint.setRenderHint(QPainter::Antialiasing);
        paint.translate(-area.topLeft());
        paint.fillPath(selection, Qt::white);
    }
    QImage selected = image.copy(area);
    if (selected.isNull()) return {};
    bool hasPixels = false;
    for (int y = 0; y < selected.height() && !hasPixels; ++y) {
        const auto *ink = reinterpret_cast<const QRgb *>(selected.constScanLine(y));
        const auto *mask = reinterpret_cast<const QRgb *>(stencil.constScanLine(y));
        for (int x = 0; x < selected.width() && !hasPixels; ++x)
            hasPixels = qAlpha(ink[x]) && qAlpha(mask[x]);
    }
    if (!hasPixels) return {};
    QImage remaining = image.copy();
    if (remaining.isNull()) return {};
    {
        QPainter paint(&selected);
        paint.setCompositionMode(QPainter::CompositionMode_DestinationIn);
        paint.drawImage(QPoint(), stencil);
    }
    {
        QPainter paint(&remaining);
        paint.setCompositionMode(QPainter::CompositionMode_DestinationOut);
        paint.drawImage(area.topLeft(), stencil);
    }
    return {remaining, selected, area};
}
}

bool EditorController::rasterizeImage(const QString &id) {
    const auto *layer = std::as_const(*this).findLayer(id);
    if (!layer || layer->type != "image" || isEffectivelyLocked(*layer)) return false;
    const auto bitmap = BitmapArtwork::fromImage(MediaSafety::image(layer->sourcePath, false, {}));
    if (!bitmap) {
        m_error = QStringLiteral("无法栅格化图片。请检查图片是否存在以及是否超过位图大小限制。");
        emit projectChanged();
        return false;
    }
    remember();
    auto *converted = findLayer(id);
    converted->type = QStringLiteral("bitmap");
    converted->sourcePath.clear();
    converted->bitmap = bitmap;
    Layer asset = *converted;
    asset.name += QStringLiteral(" · 位图");
    converted->assetId = m_project.registerAsset(asset);
    m_error.clear();
    selectOnly(id);
    emit assetsChanged();
    notifyLayerUpdate(id);
    return true;
}

QString EditorController::bitmapSelectionTarget(const QVariantList &points) const {
    if (m_playing || points.isEmpty()) return {};
    const auto selection = selectionPath(points);
    if (selection.isEmpty()) return {};
    const auto covers = [&](const Layer &layer) {
        if (!layer.bitmap || isEffectivelyLocked(layer)) return false;
        const auto space = BitmapSpace::at(layer, projectedLayer(layer.id, m_currentFrame));
        return space && space->fromCanvas.map(selection).intersects(QRectF(layer.bitmap->image.rect()));
    };
    if (const auto *layer = findLayer(m_selectedId); layer && covers(*layer)) return layer->id;
    for (auto layer = m_project.layers.crbegin(); layer != m_project.layers.crend(); ++layer)
        if (covers(*layer)) return layer->id;
    return {};
}

QImage EditorController::bitmapImage(const QString &id) const {
    const auto *layer = findLayer(id);
    return layer && layer->bitmap ? layer->bitmap->image : QImage{};
}

QImage EditorController::bitmapThumbnail(const QString &assetId) const {
    const auto &assets = m_project.assets;
    const auto asset = std::find_if(assets.cbegin(), assets.cend(),
                                  [&assetId](const Layer &entry) { return entry.id == assetId; });
    return asset != assets.cend() && asset->bitmap ? asset->bitmap->thumbnail : QImage{};
}

QVariantMap EditorController::bitmapSelectionPreview(const QString &id, const QVariantList &points) {
    clearBitmapSelectionPreview();
    const auto *layer = findLayer(id);
    if (!layer || !layer->bitmap || isEffectivelyLocked(*layer) || m_playing) return {};
    const auto space = BitmapSpace::at(*layer, projectedLayer(id, m_currentFrame));
    if (!space) return {};
    const auto cut = cutPixels(layer->bitmap->image, space->fromCanvas.map(selectionPath(points)));
    if (cut.area.isEmpty()) return {};
    m_bitmapPreviewRemaining = cut.remaining;
    m_bitmapPreviewFloating = cut.selected;
    const auto delta = [&](QPointF value) {
        const auto pixel = space->pixelDelta(value);
        return QPointF(pixel.x() * space->unit.x(), pixel.y() * space->unit.y());
    };
    return {{"id", id}, {"bounds", space->normalized(cut.area)},
            {"deltaX", delta({1, 0})}, {"deltaY", delta({0, 1})}};
}

QImage EditorController::bitmapSelectionPreviewImage(bool floating) const {
    return floating ? m_bitmapPreviewFloating : m_bitmapPreviewRemaining;
}

void EditorController::clearBitmapSelectionPreview() {
    m_bitmapPreviewRemaining = {};
    m_bitmapPreviewFloating = {};
}

bool EditorController::moveBitmapSelection(const QString &id, const QVariantList &points, double dx, double dy) {
    if (!std::isfinite(dx) || !std::isfinite(dy)) return false;
    return editBitmapSelection(id, points, QPointF(dx, dy));
}

bool EditorController::deleteBitmapSelection(const QString &id, const QVariantList &points) {
    return editBitmapSelection(id, points, std::nullopt);
}

bool EditorController::editBitmapSelection(const QString &id, const QVariantList &points, std::optional<QPointF> offset) {
    const auto *layer = std::as_const(*this).findLayer(id);
    if (!layer || !layer->bitmap || isEffectivelyLocked(*layer) || m_playing) return false;
    const auto space = BitmapSpace::at(*layer, projectedLayer(id, m_currentFrame));
    if (!space) return false;
    QPoint delta;
    if (offset) {
        const auto pixels = space->pixelDelta(*offset);
        if (!std::isfinite(pixels.x()) || !std::isfinite(pixels.y())
            || std::abs(pixels.x()) > BitmapArtwork::MaxPixels || std::abs(pixels.y()) > BitmapArtwork::MaxPixels) return false;
        delta = pixels.toPoint();
        if (delta.isNull()) return false;
    }
    const auto cut = cutPixels(layer->bitmap->image, space->fromCanvas.map(selectionPath(points)));
    if (cut.area.isEmpty()) return false;

    QRect extent = cut.remaining.rect();
    QImage image = cut.remaining;
    if (offset) {
        const QRect destination = cut.area.translated(delta);
        extent = extent.united(destination);
        if (!BitmapArtwork::validSize(extent.size())) return false;
        image = QImage(extent.size(), QImage::Format_ARGB32_Premultiplied);
        if (image.isNull()) return false;
        image.fill(Qt::transparent);
        QPainter paint(&image);
        paint.drawImage(-extent.topLeft(), cut.remaining);
        paint.drawImage(destination.topLeft() - extent.topLeft(), cut.selected);
    }
    const auto bitmap = BitmapArtwork::fromImage(image);
    if (!bitmap) return false;
    remember();
    auto *edited = findLayer(id);
    edited->bitmap = bitmap;
    edited->bitmapBounds = space->normalized(extent);
    syncArtworkAsset(*edited);
    selectOnly(id);
    notifyLayerUpdate(id);
    return true;
}
