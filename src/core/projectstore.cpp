#include "projectstore.h"
#include "positiontrack.h"
#include "layereffects.h"

#include <QFile>
#include <QFileInfo>
#include <QDir>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QSaveFile>
#include <QSet>
#include <cmath>
#include <algorithm>

namespace {
constexpr int CurrentVersion = 24;
constexpr qint64 MaxProjectBytes = 64 * 1024 * 1024;
using Bitmaps = QHash<QString, QSharedPointer<const BitmapArtwork>>;

bool fail(QString *error, const QString &message) {
    if (error) *error = message;
    return false;
}

bool finiteNumber(const QJsonObject &object, const char *key, double *value) {
    const QJsonValue entry = object.value(QLatin1String(key));
    if (!entry.isDouble() || !std::isfinite(entry.toDouble())) return false;
    *value = entry.toDouble();
    return true;
}

bool positiveInteger(const QJsonObject &object, const char *key, int *value) {
    double number;
    if (!finiteNumber(object, key, &number) || number < 1 || number > 100000000 || std::floor(number) != number)
        return false;
    *value = int(number);
    return true;
}

bool validBeatMarkers(const Project &project) {
    int previous = -1;
    for (int timeMs : project.beatMarkers) {
        if (timeMs <= previous || timeMs >= project.durationMs) return false;
        previous = timeMs;
    }
    return true;
}

bool readBeatMarkers(const QJsonValue &value, Project &project) {
    if (!value.isArray()) return false;
    const QJsonArray values = value.toArray();
    if (values.size() > project.durationMs) return false;
    auto &markers = project.beatMarkers;
    markers.reserve(values.size());
    for (const auto &entry : values) {
        const int timeMs = entry.toInt(-1);
        if (timeMs < 0 || timeMs >= project.durationMs) return false;
        markers.append(timeMs);
    }
    std::sort(markers.begin(), markers.end());
    return validBeatMarkers(project);
}

bool readBrushPolygon(const QJsonArray &points, double coordinateLimit, QPolygonF &polygon) {
    polygon.reserve(points.size());
    for (const auto &point : points) {
        const auto pair = point.toArray();
        if (pair.size() != 2 || !pair.at(0).isDouble() || !pair.at(1).isDouble()) return false;
        const double x = pair.at(0).toDouble(), y = pair.at(1).toDouble();
        if (!std::isfinite(x) || !std::isfinite(y) || std::abs(x) > coordinateLimit || std::abs(y) > coordinateLimit)
            return false;
        polygon.append({x, y});
    }
    return true;
}

QJsonArray writeKeys(const QVector<PositionKeyframe> &keys) {
    QJsonArray entries;
    for (const PositionKeyframe &key : keys)
        entries.append(QJsonObject{{"timeMs", key.timeMs}, {"x", key.position.x()}, {"y", key.position.y()}, {"easing", key.easing}});
    return entries;
}

QJsonObject writePlacement(const LayerPlacement &pose) {
    QJsonObject result{{"x", pose.offset.x()}, {"y", pose.offset.y()}, {"scale", pose.scale}, {"angle", pose.angle}};
    if (pose.depth != 0) result.insert("depth", pose.depth);
    return result;
}

QJsonArray writeEffects(const QVector<LayerEffect> &effects) {
    QJsonArray result;
    for (const auto &effect : effects) {
        QJsonObject values;
        const auto *type = LayerEffects::definition(effect.type);
        for (size_t slot = 0; slot < type->parameters.size(); ++slot)
            values.insert(QLatin1String(type->parameters[slot].name), effect.values[slot]);
        QJsonObject object{{"id", effect.id}, {"type", effect.type}, {"enabled", effect.enabled}, {"values", values}};
        if (effect.timeOriginMs) object.insert("timeOriginMs", *effect.timeOriginMs);
        result.append(object);
    }
    return result;
}

bool readEffects(const QJsonValue &value, int version, QVector<LayerEffect> &effects) {
    const auto list = value.toArray();
    if (!value.isArray() || list.size() > Layer::MaxLayerEffects) return false;
    QSet<QString> ids;
    for (const auto &item : list) {
        const auto object = item.toObject();
        LayerEffect effect{object.value("id").toString(), object.value("type").toString()};
        const auto *type = LayerEffects::definition(effect.type);
        if (!type || !LayerEffects::validId(effect.id) || ids.contains(effect.id) || !object.value("enabled").isBool()) return false;
        if (type->procedural) {
            constexpr qint64 exactLimit = qint64(1) << 52;
            const qint64 origin = object.value("timeOriginMs").toInteger(std::numeric_limits<qint64>::min());
            if (version < 15 || origin < -exactLimit || origin > exactLimit) return false;
            effect.timeOriginMs = origin;
        }
        effect.enabled = object.value("enabled").toBool();
        const auto values = object.value("values").toObject();
        if (values.size() != qsizetype(type->parameters.size())) return false;
        for (size_t slot = 0; slot < type->parameters.size(); ++slot) {
            const auto &parameter = type->parameters[slot];
            const auto number = values.value(QLatin1String(parameter.name));
            if (!number.isDouble() || !parameter.accepts({number.toDouble(), 0})) return false;
            effect.values[slot] = number.toDouble();
        }
        ids.insert(effect.id);
        effects.append(std::move(effect));
    }
    return true;
}

bool readPlacement(const QJsonValue &value, LayerPlacement &pose) {
    const auto data = value.toObject();
    double x, y;
    if (!finiteNumber(data, "x", &x) || !finiteNumber(data, "y", &y) || !finiteNumber(data, "scale", &pose.scale)
        || !finiteNumber(data, "angle", &pose.angle)
        || (data.contains("depth") && !finiteNumber(data, "depth", &pose.depth))) return false;
    pose.offset = {x, y};
    return pose.valid();
}

bool validRelativeSource(const QString &path) {
    if (!path.startsWith(QLatin1String("media/"))) return false;
    const auto name = path.mid(6);
    return !name.isEmpty() && !name.contains('/') && !name.contains('\\') && !name.contains(':')
        && !name.contains(QChar::Null) && !name.endsWith('.') && !name.endsWith(' ');
}

QJsonArray writeLayers(const QVector<Layer> &items, bool includeTiming, const QDir &projectDir) {
    QJsonArray layers;
    for (const Layer &layer : items) {
        QJsonArray points;
        QJsonArray mask;
        for (const QPointF &point : layer.maskPoints) mask.append(QJsonObject{{"x", point.x()}, {"y", point.y()}});
        for (int i = 0; i < layer.pathPoints.size(); ++i) {
            const QPointF point = layer.pathPoints.at(i), in = layer.pathInHandles.value(i), out = layer.pathOutHandles.value(i);
            points.append(QJsonObject{{"x", point.x()}, {"y", point.y()}, {"inX", in.x()}, {"inY", in.y()}, {"outX", out.x()}, {"outY", out.y()}});
        }
        QJsonObject object{{"id", layer.id}, {"name", layer.name}, {"type", layer.type}, {"groupId", layer.groupId},
            {"x", layer.x}, {"y", layer.y}, {"width", layer.width}, {"height", layer.height},
            {"color", layer.color.name(QColor::HexArgb)}, {"visible", layer.visible},
            {"locked", layer.locked}, {"rotation", layer.rotation}, {"opacity", layer.opacity}, {"text", layer.text}, {"fontSize", layer.fontSize},
            {"strokeColor", layer.strokeColor.name(QColor::HexArgb)}, {"strokeWidth", layer.strokeWidth}, {"pathClosed", layer.pathClosed}, {"brushStroke", layer.brushStroke},
            {"depth", layer.depth}, {"fov", layer.fov}, {"perspective", layer.perspective}, {"sourcePath", layer.sourcePath},
            {"anchorX", layer.anchorX}, {"anchorY", layer.anchorY}, {"polygonSides", layer.polygonSides}, {"pathPoints", points},
            {"maskPoints", mask}};
        if (!layer.fontFamily.isEmpty()) object.insert("fontFamily", layer.fontFamily);
        if (layer.letterSpacing != 0) object.insert("letterSpacing", layer.letterSpacing);
        if (layer.lineSpacing != 0) object.insert("lineSpacing", layer.lineSpacing);
        if (layer.type == "text") {
            object.insert("textLayoutSize", layer.textReferenceSize());
            if (layer.autoTextBounds) object.insert("autoTextBounds", true);
        }
        if (layer.hasLinkedFile() && QDir::isAbsolutePath(layer.sourcePath)) {
            const auto relative = projectDir.relativeFilePath(QDir::cleanPath(QDir::fromNativeSeparators(layer.sourcePath)));
            if (validRelativeSource(relative)) {
                object.insert("sourcePath", relative);
                object.insert("relativeSource", true);
            }
        }
        if (layer.bitmap) {
            const auto rect = layer.bitmapBounds;
            object.insert("bitmapId", layer.bitmap->id);
            object.insert("bitmapBounds", QJsonObject{{"x", rect.x()}, {"y", rect.y()}, {"width", rect.width()}, {"height", rect.height()}});
        }
        if (!layer.brushSelection.isEmpty()) {
            QJsonArray selection;
            for (const auto &point : layer.brushSelection) selection.append(QJsonArray{point.x(), point.y()});
            object.insert("brushSelection", selection);
        }
        if (!layer.brushErasures.isEmpty()) {
            QJsonArray rings;
            for (const auto &ring : layer.brushErasures) {
                QJsonArray points;
                for (const auto &point : ring) points.append(QJsonArray{point.x(), point.y()});
                rings.append(points);
            }
            object.insert("brushErasures", rings);
        }
        if (layer.isMedia()) {
            object.insert("mediaDurationMs", layer.mediaDurationMs);
            object.insert("mediaOriginMs", layer.mediaOriginMs);
            object.insert("mediaHasAudio", layer.mediaHasAudio);
            if (includeTiming && layer.audioMuted) object.insert("audioMuted", true);
            if (includeTiming && layer.volume != 100) object.insert("volume", layer.volume);
            if (includeTiming && layer.audioFades.active()) {
                const auto &fades = layer.audioFades;
                object.insert("audioFades", QJsonObject{{"inMs", fades.fadeInMs}, {"outMs", fades.fadeOutMs},
                    {"startMs", fades.sourceStartMs}, {"endMs", fades.sourceEndMs}});
            }
        }
        if (includeTiming) {
            if (!layer.trackId.isEmpty()) object.insert("trackId", layer.trackId);
            if (layer.placement != LayerPlacement{}) object.insert("placement", writePlacement(layer.placement));
            if (!layer.parentId.isEmpty()) object.insert("parentId", layer.parentId);
            if (!layer.parentId.isEmpty() && !layer.inheritParentDepth) object.insert("inheritParentDepth", false);
            if (!layer.matteId.isEmpty()) object.insert("matte", QJsonObject{
                {"source", layer.matteId}, {"inverted", layer.matteInverted}, {"feather", layer.matteFeather}});
            if (!layer.pathGuideId.isEmpty()) object.insert("pathGuide", QJsonObject{
                {"source", layer.pathGuideId}, {"x", layer.pathBindingPosition.x()}, {"y", layer.pathBindingPosition.y()},
                {"orient", layer.orientToPath}});
            if (layer.pathProgress != 0) object.insert("pathProgress", layer.pathProgress);
            if (layer.drawProgress != 100) object.insert("drawProgress", layer.drawProgress);
            if (layer.blendMode != 0) object.insert("blendMode", layer.blendMode);
            if (!layer.layerEffects.isEmpty()) object.insert("layerEffects", writeEffects(layer.layerEffects));
            if (layer.parentOffset != LayerPlacement{}) object.insert("parentOffset", writePlacement(layer.parentOffset));
            if (layer.type == "group" && layer.collapsed) object.insert("collapsed", true);
            if (!layer.assetId.isEmpty()) object.insert("assetId", layer.assetId);
            object.insert("startMs", layer.startMs);
            object.insert("endMs", layer.endMs);
            object.insert("positionKeys", writeKeys(layer.positionKeys));
            QJsonObject tracks;
            for (auto track = layer.animation.cbegin(); track != layer.animation.cend(); ++track)
                if (!track.value().isEmpty()) tracks.insert(track.key(), writeKeys(track.value()));
            if (!tracks.isEmpty()) object.insert("animation", tracks);
            if (layer.type == "camera") {
                const auto &fx = layer.effects;
                object.insert("cameraEffects", QJsonObject{{"focusDistance", fx.focusDistance}, {"focusRange", fx.focusRange},
                    {"blur", fx.blur}, {"fogStart", fx.fogStart}, {"fogRange", fx.fogRange}, {"fog", fx.fog},
                    {"fogColor", fx.fogColor.name(QColor::HexRgb)}});
            }
        }
        layers.append(object);
    }
    return layers;
}

bool readKeys(const QJsonValue &value, const Layer &layer, int version, const QString &property,
              QVector<PositionKeyframe> &keys, qsizetype &remainingKeys, QString *error) {
    if (!value.isArray()) return fail(error, QStringLiteral("关键帧数据无效"));
    const auto entries = value.toArray();
    if (entries.size() > remainingKeys) return fail(error, QStringLiteral("工程关键帧过多"));
    remainingKeys -= entries.size();
    keys.reserve(entries.size());
    for (const QJsonValue &keyValue : entries) {
        if (!keyValue.isObject()) return fail(error, QStringLiteral("关键帧无效"));
        const QJsonObject key = keyValue.toObject();
        double timeMs, x, y;
        if (!finiteNumber(key, version == 1 ? "time" : "timeMs", &timeMs)
            || !finiteNumber(key, "x", &x) || !finiteNumber(key, "y", &y)
            || !PositionTrack::validValue(layer, property, {x, y}))
            return fail(error, QStringLiteral("关键帧属性无效"));
        if (version == 1) {
            if (timeMs < 0 || timeMs > 1) return fail(error, QStringLiteral("位置关键帧比例无效"));
            timeMs = layer.startMs + timeMs * (layer.endMs - layer.startMs);
        }
        PositionKeyframe frame{timeMs, QPointF(x, y)};
        if (key.contains("easing")) {
            frame.easing = key.value("easing").toString();
            if (!PositionTrack::validEasing(frame.easing)) return fail(error, QStringLiteral("关键帧缓动无效"));
        }
        keys.append(std::move(frame));
    }
    std::sort(keys.begin(), keys.end(), [](const auto &a, const auto &b) { return a.timeMs < b.timeMs; });
    const auto duplicate = std::adjacent_find(keys.cbegin(), keys.cend(),
        [](const auto &a, const auto &b) { return std::abs(b.timeMs - a.timeMs) < 1e-9; });
    return duplicate == keys.cend() || fail(error, QStringLiteral("关键帧时间重复"));
}

bool readLayers(const QJsonArray &items, int durationMs, int version, const QDir &projectDir, const Bitmaps &bitmaps, QVector<Layer> &layers,
                qsizetype &remainingKeys, QString *error) {
    QSet<QString> ids;
    for (const QJsonValue &value : items) {
        if (!value.isObject()) return fail(error, QStringLiteral("图层数据无效"));
        const QJsonObject object = value.toObject();
        Layer layer;
        layer.endMs = durationMs;
        layer.id = object.value("id").toString();
        layer.name = object.value("name").toString();
        layer.type = object.value("type").toString();
        if (object.contains("groupId") && !object.value("groupId").isString()) return fail(error, QStringLiteral("图层分组无效"));
        layer.groupId = object.value("groupId").toString();
        if (version >= 8 && object.contains("trackId")) {
            if (!object.value("trackId").isString() || object.value("trackId").toString().isEmpty()
                || layer.type == QLatin1String("group")) return fail(error, QStringLiteral("时间轴轨道无效"));
            layer.trackId = object.value("trackId").toString();
        }
        if (version >= 5 && object.contains("placement") && !readPlacement(object.value("placement"), layer.placement))
            return fail(error, QStringLiteral("图层的组变换无效"));
        if (version >= 11 && object.contains("parentId")) {
            layer.parentId = object.value("parentId").toString();
            if (!layer.canBeParented() || layer.parentId.isEmpty()) return fail(error, QStringLiteral("父级图层无效"));
            if (version >= 24 && object.contains("inheritParentDepth") && !object.value("inheritParentDepth").isBool())
                return fail(error, QStringLiteral("父级深度设置无效"));
            layer.inheritParentDepth = version >= 22 && object.value("inheritParentDepth").toBool(true);
        }
        if (version >= 11 && object.contains("parentOffset")
            && (!layer.canBeParented() || !readPlacement(object.value("parentOffset"), layer.parentOffset)))
            return fail(error, QStringLiteral("父级绑定补偿无效"));
        if (version >= 5 && object.contains("collapsed")) {
            if (layer.type != "group" || !object.value("collapsed").isBool())
                return fail(error, QStringLiteral("组的折叠状态无效"));
            layer.collapsed = object.value("collapsed").toBool();
        }
        if (version >= 3 && object.contains("assetId")) {
            if (!object.value("assetId").isString()) return fail(error, QStringLiteral("图层的素材关联无效"));
            layer.assetId = object.value("assetId").toString();
        }
        layer.sourcePath = object.value("sourcePath").toString();
        if (version >= 17 && object.contains("relativeSource")) {
            if (!layer.hasLinkedFile() || object.value("relativeSource") != QJsonValue(true)
                || !validRelativeSource(layer.sourcePath))
                return fail(error, QStringLiteral("工程包素材路径无效"));
            layer.sourcePath = projectDir.absoluteFilePath(layer.sourcePath);
        }
        layer.color = QColor(object.value("color").toString());
        if (layer.id.isEmpty() || ids.contains(layer.id) || !object.value("name").isString()
            || (layer.type != "rectangle" && layer.type != "ellipse" && layer.type != "camera"
                && layer.type != "image" && layer.type != "svg" && layer.type != "polygon"
                && layer.type != "path" && layer.type != "text" && layer.type != "group"
                && !(version >= 11 && layer.type == "null")
                && !(version >= 4 && layer.isMedia()) && !(version >= 21 && layer.type == "bitmap"))
            || (layer.hasLinkedFile() && layer.sourcePath.isEmpty())
            || !layer.color.isValid() || !object.value("visible").isBool()
            || !finiteNumber(object, "x", &layer.x) || !finiteNumber(object, "y", &layer.y)
            || !finiteNumber(object, "width", &layer.width) || !finiteNumber(object, "height", &layer.height)
            || layer.width <= 0 || layer.height <= 0)
            return fail(error, QStringLiteral("图层属性无效"));
        if (layer.type == "bitmap") {
            layer.bitmap = bitmaps.value(object.value("bitmapId").toString());
            const auto bounds = object.value("bitmapBounds").toObject();
            double x, y, width, height;
            if (!layer.bitmap || !finiteNumber(bounds, "x", &x) || !finiteNumber(bounds, "y", &y)
                || !finiteNumber(bounds, "width", &width) || !finiteNumber(bounds, "height", &height)
                || std::abs(x) > 1000000 || std::abs(y) > 1000000
                || width <= 0 || height <= 0 || width > 1000000 || height > 1000000)
                return fail(error, QStringLiteral("位图素材数据无效"));
            layer.bitmapBounds = {x, y, width, height};
        }
        if (layer.type == "null" && (!PositionTrack::validValue("uniformScale", {layer.width, 0}) || layer.width != layer.height))
            return fail(error, QStringLiteral("空对象缩放无效"));
        layer.visible = object.value("visible").toBool();
        if ((object.contains("locked") && !object.value("locked").isBool())
            || (object.contains("rotation") && !finiteNumber(object, "rotation", &layer.rotation))
            || (object.contains("text") && !object.value("text").isString())
            || (object.contains("fontSize") && (!finiteNumber(object, "fontSize", &layer.fontSize) || layer.fontSize < 1 || layer.fontSize > 10000)))
            return fail(error, QStringLiteral("图层变换或文字无效"));
        if (object.contains("locked")) layer.locked = object.value("locked").toBool();
        if (object.contains("text")) layer.text = object.value("text").toString();
        if (layer.type == "text") {
            layer.textLayoutSize = layer.fontSize;
            if (version >= 23) {
                if ((object.contains("textLayoutSize") && (!finiteNumber(object, "textLayoutSize", &layer.textLayoutSize)
                        || layer.textLayoutSize < 1 || layer.textLayoutSize > 10000))
                    || (object.contains("autoTextBounds") && !object.value("autoTextBounds").isBool()))
                    return fail(error, QStringLiteral("文字框属性无效"));
                layer.autoTextBounds = object.value("autoTextBounds").toBool();
            }
        }
        if (version >= 22 && layer.type == "text") {
            if ((object.contains("fontFamily") && !object.value("fontFamily").isString())
                || (object.contains("letterSpacing") && (!finiteNumber(object, "letterSpacing", &layer.letterSpacing)
                    || std::abs(layer.letterSpacing) > Layer::MaxTextSpacing))
                || (object.contains("lineSpacing") && (!finiteNumber(object, "lineSpacing", &layer.lineSpacing)
                    || std::abs(layer.lineSpacing) > Layer::MaxTextSpacing)))
                return fail(error, QStringLiteral("文字排版属性无效"));
            layer.fontFamily = object.value("fontFamily").toString();
            if (layer.fontFamily.size() > 256) return fail(error, QStringLiteral("文字字体名称过长"));
        }
        if (object.contains("strokeColor")) {
            layer.strokeColor = QColor(object.value("strokeColor").toString());
            if (!layer.strokeColor.isValid()) return fail(error, QStringLiteral("描边颜色无效"));
        }
        if (object.contains("strokeWidth") && (!finiteNumber(object, "strokeWidth", &layer.strokeWidth) || layer.strokeWidth < 0 || layer.strokeWidth > Layer::MaxStrokeWidth))
            return fail(error, QStringLiteral("描边宽度无效"));
        if (object.contains("pathClosed") && !object.value("pathClosed").isBool()) return fail(error, QStringLiteral("路径闭合状态无效"));
        if (object.contains("pathClosed")) layer.pathClosed = object.value("pathClosed").toBool();
        if (object.contains("brushStroke") && !object.value("brushStroke").isBool()) return fail(error, QStringLiteral("画笔图层无效"));
        if (object.contains("brushStroke")) layer.brushStroke = object.value("brushStroke").toBool();
        if ((object.contains("anchorX") && (!finiteNumber(object, "anchorX", &layer.anchorX) || std::abs(layer.anchorX) > 10000))
            || (object.contains("anchorY") && (!finiteNumber(object, "anchorY", &layer.anchorY) || std::abs(layer.anchorY) > 10000)))
            return fail(error, QStringLiteral("图层锚点无效"));
        if (object.contains("polygonSides") && (!positiveInteger(object, "polygonSides", &layer.polygonSides) || layer.polygonSides < 3 || layer.polygonSides > 64))
            return fail(error, QStringLiteral("多边形边数无效"));
        if (version >= 12 && object.contains("matte")) {
            const auto data = object.value("matte").toObject();
            layer.matteId = data.value("source").toString();
            if (!layer.hasArtwork() || layer.matteId.isEmpty() || !data.value("inverted").isBool()
                || !finiteNumber(data, "feather", &layer.matteFeather)
                || layer.matteFeather < 0 || layer.matteFeather > Layer::MaxMatteFeather)
                return fail(error, QStringLiteral("图层蒙版设置无效"));
            layer.matteInverted = data.value("inverted").toBool();
        }
        if (version >= 16 && object.contains("pathGuide")) {
            const auto guide = object.value("pathGuide").toObject();
            layer.pathGuideId = guide.value("source").toString();
            double x = 0, y = 0;
            if (!layer.hasArtwork() || layer.pathGuideId.isEmpty() || !guide.value("orient").isBool()
                || !finiteNumber(guide, "x", &x) || !finiteNumber(guide, "y", &y))
                return fail(error, QStringLiteral("运动路径绑定无效"));
            layer.orientToPath = guide.value("orient").toBool();
            layer.pathBindingPosition = {x, y};
        }
        if (version >= 16 && object.contains("pathProgress")
            && (!layer.hasArtwork() || !finiteNumber(object, "pathProgress", &layer.pathProgress)
                || !PositionTrack::validValue("pathProgress", {layer.pathProgress, 0})))
            return fail(error, QStringLiteral("路径进度无效"));
        if (version >= 16 && object.contains("drawProgress")
            && (layer.type != "path" || !finiteNumber(object, "drawProgress", &layer.drawProgress)
                || !PositionTrack::validValue("drawProgress", {layer.drawProgress, 0})))
            return fail(error, QStringLiteral("描线进度无效"));
        if (version >= 12 && object.contains("blendMode")) {
            double mode;
            if (!layer.hasArtwork() || !finiteNumber(object, "blendMode", &mode)
                || mode < 0 || mode > Layer::MaxBlendMode || std::floor(mode) != mode)
                return fail(error, QStringLiteral("图层混合模式无效"));
            layer.blendMode = int(mode);
        }
        if (object.contains("maskPoints")) {
            if (!object.value("maskPoints").isArray()) return fail(error, QStringLiteral("蒙版数据无效"));
            const QJsonArray mask = object.value("maskPoints").toArray();
            if ((!mask.isEmpty() && mask.size() < 3) || mask.size() > 2048) return fail(error, QStringLiteral("蒙版锚点数量无效"));
            for (const QJsonValue &value : mask) {
                if (!value.isObject()) return fail(error, QStringLiteral("蒙版锚点无效"));
                double x, y;
                const QJsonObject point = value.toObject();
                if (!finiteNumber(point, "x", &x) || !finiteNumber(point, "y", &y) || std::abs(x) > 10000 || std::abs(y) > 10000)
                    return fail(error, QStringLiteral("蒙版锚点无效"));
                layer.maskPoints.append(QPointF(x, y));
            }
        }
        if (version >= 6 && object.contains("brushSelection")) {
            const auto points = object.value("brushSelection").toArray();
            if (!layer.isVectorBrush() || points.size() < 3 || points.size() > 2048
                || !readBrushPolygon(points, 10000, layer.brushSelection))
                return fail(error, QStringLiteral("画笔选区数据无效"));
        }
        if (version >= 6 && object.contains("brushErasures")) {
            const auto stored = object.value("brushErasures");
            if (!stored.isArray() || !layer.isVectorBrush()) return fail(error, QStringLiteral("局部擦除数据无效"));
            qsizetype vertices = 0;
            for (const auto &entry : stored.toArray()) {
                const auto ring = entry.toArray();
                vertices += ring.size();
                if (ring.size() < 3 || vertices > Layer::MaxBrushEraseVertices)
                    return fail(error, QStringLiteral("局部擦除锚点数量无效"));
                QPolygonF polygon;
                if (!readBrushPolygon(ring, Layer::MaxBrushEraseCoordinate, polygon))
                    return fail(error, QStringLiteral("局部擦除锚点无效"));
                layer.brushErasures.append(std::move(polygon));
            }
        }
        if (object.contains("pathPoints")) {
            if (!object.value("pathPoints").isArray()) return fail(error, QStringLiteral("矢量路径无效"));
            const QJsonArray points = object.value("pathPoints").toArray();
            if (points.size() > 512) return fail(error, QStringLiteral("矢量锚点过多"));
            for (const QJsonValue &value : points) {
                if (!value.isObject()) return fail(error, QStringLiteral("矢量锚点无效"));
                double x, y;
                const QJsonObject point = value.toObject();
                if (!finiteNumber(point, "x", &x) || !finiteNumber(point, "y", &y) || std::abs(x) > 8 || std::abs(y) > 8)
                    return fail(error, QStringLiteral("矢量锚点无效"));
                double inX = 0, inY = 0, outX = 0, outY = 0;
                if ((point.contains("inX") && !finiteNumber(point, "inX", &inX))
                    || (point.contains("inY") && !finiteNumber(point, "inY", &inY))
                    || (point.contains("outX") && !finiteNumber(point, "outX", &outX))
                    || (point.contains("outY") && !finiteNumber(point, "outY", &outY))
                    || std::abs(x + inX) > 8 || std::abs(y + inY) > 8
                    || std::abs(x + outX) > 8 || std::abs(y + outY) > 8)
                    return fail(error, QStringLiteral("矢量控制手柄无效"));
                layer.pathPoints.append(QPointF(x, y));
                layer.pathInHandles.append(QPointF(inX, inY));
                layer.pathOutHandles.append(QPointF(outX, outY));
            }
        }
        if (layer.type == QLatin1String("path") && layer.pathPoints.size() < (layer.pathClosed ? 3 : 2))
            return fail(error, QStringLiteral("矢量路径锚点不足"));
        if ((object.contains("depth") && !finiteNumber(object, "depth", &layer.depth))
            || (object.contains("fov") && (!finiteNumber(object, "fov", &layer.fov) || layer.fov < 1 || layer.fov > 179))
            || (object.contains("perspective") && !object.value("perspective").isBool()))
            return fail(error, QStringLiteral("摄像机或深度属性无效"));
        if (object.contains("perspective")) layer.perspective = object.value("perspective").toBool();
        if (version >= 4 && object.contains("cameraEffects")) {
            if (!object.value("cameraEffects").isObject() || layer.type != "camera")
                return fail(error, QStringLiteral("摄像机效果无效"));
            const auto effects = object.value("cameraEffects").toObject();
            auto &fx = layer.effects;
            fx.fogColor = QColor(effects.value("fogColor").toString());
            if (!finiteNumber(effects, "focusDistance", &fx.focusDistance) || fx.focusDistance < 0 || fx.focusDistance > 1000000
                || !finiteNumber(effects, "focusRange", &fx.focusRange) || fx.focusRange < 0 || fx.focusRange > 1000000
                || !finiteNumber(effects, "blur", &fx.blur) || fx.blur < 0 || fx.blur > CameraEffects::MaxBlur
                || !finiteNumber(effects, "fogStart", &fx.fogStart) || fx.fogStart < 0 || fx.fogStart > 1000000
                || !finiteNumber(effects, "fogRange", &fx.fogRange) || fx.fogRange < 1 || fx.fogRange > 1000000
                || !finiteNumber(effects, "fog", &fx.fog) || fx.fog < 0 || fx.fog > 100 || !fx.fogColor.isValid())
                return fail(error, QStringLiteral("摄像机效果属性无效"));
        }
        // Group headers span the project, regardless of endpoints stored in older files.
        if (layer.type != QLatin1String("group")) {
            if (object.contains("startMs")) {
                double start;
                if (!finiteNumber(object, "startMs", &start) || start < 0 || start > durationMs || std::floor(start) != start)
                    return fail(error, QStringLiteral("图层起始时间无效"));
                layer.startMs = int(start);
            }
            if (object.contains("endMs") && !positiveInteger(object, "endMs", &layer.endMs))
                return fail(error, QStringLiteral("图层结束时间无效"));
            if (layer.startMs >= layer.endMs || layer.endMs > durationMs)
                return fail(error, QStringLiteral("图层时间范围无效"));
        }
        if (layer.isMedia()) {
            double origin = 0;
            if (!positiveInteger(object, "mediaDurationMs", &layer.mediaDurationMs) || layer.mediaDurationMs > 86400000
                || !finiteNumber(object, "mediaOriginMs", &origin) || origin < -86400000 || origin > durationMs
                || std::floor(origin) != origin || !object.value("mediaHasAudio").isBool())
                return fail(error, QStringLiteral("音视频素材时间无效"));
            layer.mediaOriginMs = int(origin);
            layer.mediaHasAudio = object.value("mediaHasAudio").toBool();
            if (object.contains("startMs") && (layer.startMs < origin || layer.endMs > origin + layer.mediaDurationMs))
                return fail(error, QStringLiteral("片段超出原素材时长"));
        }
        if (object.contains("opacity") && (!finiteNumber(object, "opacity", &layer.opacity) || layer.opacity < 0 || layer.opacity > 100))
            return fail(error, QStringLiteral("不透明度无效"));
        if (version >= 9 && (object.contains("audioMuted") || object.contains("volume"))) {
            if (!layer.isMedia() || (object.contains("audioMuted") && !object.value("audioMuted").isBool())
                || (object.contains("volume") && (!finiteNumber(object, "volume", &layer.volume)
                    || !PositionTrack::validValue("volume", {layer.volume, 0}))))
                return fail(error, QStringLiteral("音量或静音属性无效"));
            layer.audioMuted = object.value("audioMuted").toBool();
        }
        if (version >= 19 && object.contains("audioFades")) {
            const auto data = object.value("audioFades").toObject();
            const AudioFades fades{data.value("inMs").toInt(-1), data.value("outMs").toInt(-1),
                data.value("startMs").toInt(-1), data.value("endMs").toInt(-1)};
            if (!layer.isMedia() || !layer.mediaHasAudio || fades.fadeInMs < 0 || fades.fadeInMs > AudioFades::MaxMs
                || fades.fadeOutMs < 0 || fades.fadeOutMs > AudioFades::MaxMs || !fades.active()
                || fades.sourceStartMs < 0 || fades.sourceStartMs >= fades.sourceEndMs
                || fades.sourceEndMs > layer.mediaDurationMs)
                return fail(error, QStringLiteral("音频渐入渐出设置无效"));
            layer.audioFades = fades;
        }
        if (version >= 13 && object.contains("layerEffects")
            && (!layer.hasArtwork() || !readEffects(object.value("layerEffects"), version, layer.layerEffects)))
            return fail(error, QStringLiteral("图层效果数据无效"));
        if (object.contains("positionKeys")
            && !readKeys(object.value("positionKeys"), layer, version, "position", layer.positionKeys, remainingKeys, error))
            return false;
        if (version >= 4 && object.contains("animation")) {
            if (!object.value("animation").isObject()) return fail(error, QStringLiteral("属性动画无效"));
            const auto tracks = object.value("animation").toObject();
            for (auto track = tracks.constBegin(); track != tracks.constEnd(); ++track) {
                const QString property = track.key();
                if (property == "fontSize" && version < 23) return fail(error, QStringLiteral("属性轨道无效"));
                if (property != "rotation" && property != "scale" && property != "opacity" && property != "depth"
                    && property != "fov" && !(property == "volume" && version >= 9 && layer.isMedia())
                    && !(version >= 10 && layer.type == "camera" && PositionTrack::isCameraEffect(property))
                    && !(version >= 11 && (layer.type == "group" || layer.type == "null") && property == "uniformScale")
                    && !(version >= 13 && LayerEffects::resolveTrack(layer, property).parameter)
                    && !(version >= 16 && ((property == "pathProgress" && layer.hasArtwork())
                                          || (property == "drawProgress" && layer.type == "path")))
                    && !(version >= 20 && PositionTrack::supportsAppearanceTrack(layer, property)))
                    return fail(error, QStringLiteral("属性轨道无效"));
                if (!readKeys(track.value(), layer, version, property, layer.animation[property], remainingKeys, error))
                    return false;
            }
        }
        ids.insert(layer.id);
        layers.append(std::move(layer));
    }
    return true;
}

bool validTimelineTracks(const QVector<Layer> &layers) {
    QSet<QString> seen;
    for (int first = 0; first < layers.size();) {
        const Layer &head = layers.at(first);
        const auto &track = head.timelineTrackId();
        if (seen.contains(track)) return false;
        seen.insert(track);
        int end = first + 1;
        while (end < layers.size() && layers.at(end).timelineTrackId() == track) ++end;
        if (end - first > 1) {
            if (head.type == QLatin1String("group")) return false;
            QVector<QPair<int, int>> intervals;
            intervals.reserve(end - first);
            const bool camera = head.type == QLatin1String("camera");
            for (int i = first; i < end; ++i) {
                const auto &clip = layers.at(i);
                if (clip.type == QLatin1String("group") || clip.groupId != head.groupId
                    || (clip.type == QLatin1String("camera")) != camera) return false;
                intervals.append({clip.startMs, clip.endMs});
            }
            std::sort(intervals.begin(), intervals.end());
            for (int i = 1; i < intervals.size(); ++i)
                if (intervals.at(i - 1).second > intervals.at(i).first) return false;
        }
        first = end;
    }
    return true;
}

bool validParentLinks(const QVector<Layer> &layers) {
    QHash<QString, const Layer *> nodes;
    for (const auto &layer : layers) nodes.insert(layer.id, &layer);
    QSet<QString> checked;
    for (const auto &layer : layers) {
        QSet<QString> visiting;
        const Layer *node = &layer;
        while (!node->parentId.isEmpty() && !checked.contains(node->id)) {
            if (visiting.contains(node->id)) return false;
            visiting.insert(node->id);
            node = nodes.value(node->parentId);
            if (!node || !node->canBeParented()) return false;
        }
        checked.unite(visiting);
    }
    return true;
}

bool validMatteLinks(const QVector<Layer> &layers) {
    QSet<QString> sources;
    for (const Layer &layer : layers)
        if (layer.hasArtwork() && layer.matteId.isEmpty()) sources.insert(layer.id);
    return std::all_of(layers.cbegin(), layers.cend(), [&](const Layer &layer) {
        return layer.matteId.isEmpty() || sources.contains(layer.matteId);
    });
}

bool validPathLinks(const QVector<Layer> &layers) {
    QSet<QString> guides;
    for (const auto &layer : layers)
        if (layer.type == "path" && layer.pathGuideId.isEmpty()) guides.insert(layer.id);
    return std::all_of(layers.cbegin(), layers.cend(), [&](const Layer &layer) {
        return layer.pathGuideId.isEmpty() || guides.contains(layer.pathGuideId);
    });
}

void restoreLegacyAssetLinks(Project &project) {
    // Generated names do not identify the artwork behind a layer.
    QHash<QPair<QString, QString>, QString> assetIds;
    for (const Layer &asset : std::as_const(project.assets)) {
        if (!asset.hasLinkedFile()) continue;
        const QPair<QString, QString> key{asset.type, asset.sourcePath};
        assetIds.insert(key, assetIds.contains(key) ? QString() : asset.id);
    }
    for (Layer &layer : project.layers)
        if (layer.hasLinkedFile()) layer.assetId = assetIds.value({layer.type, layer.sourcePath});
}
}

bool ProjectStore::save(const QString &path, const Project &project, QString *error) {
    if (!Project::validSettings(project.width, project.height, project.fps, project.durationMs))
        return fail(error, QStringLiteral("项目设置超出允许范围"));
    if (!validBeatMarkers(project)) return fail(error, QStringLiteral("节拍标记数据无效"));
    qsizetype remainingKeys = Project::MaxKeyframes;
    for (const Layer &layer : project.layers) {
        if (layer.positionKeys.size() > remainingKeys) return fail(error, QStringLiteral("工程关键帧过多"));
        remainingKeys -= layer.positionKeys.size();
        for (const auto &track : layer.animation) {
            if (track.size() > remainingKeys) return fail(error, QStringLiteral("工程关键帧过多"));
            remainingKeys -= track.size();
        }
    }
    const QDir projectDir = QFileInfo(path).absoluteDir();
    QJsonObject root{{"format", "luma-motion"}, {"version", CurrentVersion}, {"name", project.name},
        {"width", project.width}, {"height", project.height}, {"fps", project.fps},
        {"durationMs", project.durationMs}, {"layers", writeLayers(project.layers, true, projectDir)},
        {"assets", writeLayers(project.assets, false, projectDir)}};
    QJsonObject bitmaps;
    qint64 pixels = 0;
    qint64 encodedBytes = 0;
    for (const auto *items : {&project.assets, &project.layers}) {
        for (const auto &item : *items) {
            const auto &bitmap = item.bitmap;
            if (!bitmap || bitmaps.contains(bitmap->id)) continue;
            pixels += qint64(bitmap->image.width()) * bitmap->image.height();
            encodedBytes += ((bitmap->png.size() + 2) / 3) * 4;
            if (pixels > BitmapArtwork::MaxProjectPixels || encodedBytes > MaxProjectBytes)
                return fail(error, QStringLiteral("项目中的位图素材过大，未覆盖原文件"));
            bitmaps.insert(bitmap->id, QString::fromLatin1(bitmap->png.toBase64()));
        }
    }
    if (!bitmaps.isEmpty()) root.insert("bitmaps", bitmaps);
    if (!project.trackNames.isEmpty()) {
        QJsonObject names;
        for (auto it = project.trackNames.cbegin(); it != project.trackNames.cend(); ++it)
            names.insert(it.key(), it.value());
        root.insert("trackNames", names);
    }
    if (!project.defaultCameraId.isEmpty()) root.insert("defaultCameraId", project.defaultCameraId);
    if (!project.beatMarkers.isEmpty()) {
        QJsonArray markers;
        for (int timeMs : project.beatMarkers) markers.append(timeMs);
        root.insert("beatMarkers", markers);
    }
    const QByteArray data = QJsonDocument(root).toJson(QJsonDocument::Compact);
    if (data.size() > MaxProjectBytes) return fail(error, QStringLiteral("工程文件过大，未覆盖原文件"));
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly)) return fail(error, file.errorString());
    if (file.write(data) != data.size() || !file.commit()) return fail(error, file.errorString());
    if (error) error->clear();
    return true;
}

bool ProjectStore::load(const QString &path, Project *project, QString *error) {
    if (!project) return fail(error, QStringLiteral("没有可接收的项目"));
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) return fail(error, file.errorString());
    if (file.size() > MaxProjectBytes) return fail(error, QStringLiteral("项目文件过大"));
    const QByteArray bytes = file.read(MaxProjectBytes + 1);
    if (bytes.size() > MaxProjectBytes) return fail(error, QStringLiteral("项目文件过大"));
    if (file.error() != QFileDevice::NoError) return fail(error, file.errorString());
    QJsonParseError parseError;
    const QJsonDocument document = QJsonDocument::fromJson(bytes, &parseError);
    if (parseError.error != QJsonParseError::NoError || !document.isObject())
        return fail(error, QStringLiteral("项目文件不是有效的 JSON"));
    const QJsonObject root = document.object();
    const int version = root.value("version").toInt(-1);
    if (root.value("format").toString() != QLatin1String("luma-motion") || version < 1 || version > CurrentVersion)
        return fail(error, QStringLiteral("不支持的项目格式或版本"));
    Project loaded;
    if (!root.value("name").isString() || !root.value("layers").isArray()
        || !positiveInteger(root, "width", &loaded.width) || !positiveInteger(root, "height", &loaded.height)
        || !positiveInteger(root, "fps", &loaded.fps) || !positiveInteger(root, "durationMs", &loaded.durationMs)
        || !Project::validSettings(loaded.width, loaded.height, loaded.fps, loaded.durationMs))
        return fail(error, QStringLiteral("项目属性无效"));
    loaded.name = root.value("name").toString();
    if (version >= 7 && root.contains("beatMarkers") && !readBeatMarkers(root.value("beatMarkers"), loaded))
        return fail(error, QStringLiteral("节拍标记数据无效"));
    qsizetype remainingKeys = Project::MaxKeyframes;
    const QDir projectDir = QFileInfo(path).absoluteDir();
    Bitmaps bitmaps;
    if (version >= 21 && root.contains("bitmaps")) {
        if (!root.value("bitmaps").isObject()) return fail(error, QStringLiteral("位图库数据无效"));
        const auto entries = root.value("bitmaps").toObject();
        qint64 remainingPixels = BitmapArtwork::MaxProjectPixels;
        for (auto entry = entries.constBegin(); entry != entries.constEnd(); ++entry) {
            const auto png = QByteArray::fromBase64Encoding(entry.value().toString().toLatin1(), QByteArray::AbortOnBase64DecodingErrors);
            const auto bitmap = png ? BitmapArtwork::fromPng(png.decoded, remainingPixels) : nullptr;
            if (!bitmap || bitmap->id != entry.key()) return fail(error, QStringLiteral("位图数据无法读取"));
            remainingPixels -= qint64(bitmap->image.width()) * bitmap->image.height();
            bitmaps.insert(entry.key(), bitmap);
        }
    }
    if (!readLayers(root.value("layers").toArray(), loaded.durationMs, version, projectDir, bitmaps, loaded.layers, remainingKeys, error)) return false;
    if (!validParentLinks(loaded.layers)) return fail(error, QStringLiteral("父级绑定有循环或引用不存在的图层"));
    if (!validMatteLinks(loaded.layers)) return fail(error, QStringLiteral("蒙版源不存在或包含嵌套引用"));
    if (!validPathLinks(loaded.layers)) return fail(error, QStringLiteral("运动路径不存在或包含嵌套引用"));
    QHash<QString, QString> layerTypes;
    for (const Layer &layer : loaded.layers) layerTypes.insert(layer.id, layer.type);
    if (version >= 10 && root.contains("defaultCameraId")) {
        loaded.defaultCameraId = root.value("defaultCameraId").toString();
        if (layerTypes.value(loaded.defaultCameraId) != "camera") return fail(error, QStringLiteral("默认摄像机无效"));
    }
    for (const Layer &layer : loaded.layers) {
        if (layer.groupId.isEmpty()) continue;
        if (layer.type == QLatin1String("group")) return fail(error, QStringLiteral("暂不支持嵌套组"));
        if (layerTypes.value(layer.groupId) != QLatin1String("group")) return fail(error, QStringLiteral("图层所属的组不存在"));
    }
    if (root.contains("assets")) {
        if (!root.value("assets").isArray()) return fail(error, QStringLiteral("素材库数据无效"));
        if (!readLayers(root.value("assets").toArray(), loaded.durationMs, version, projectDir, bitmaps, loaded.assets, remainingKeys, error)) return false;
        if (version < 3) restoreLegacyAssetLinks(loaded);
    } else if (version < 3) {
        for (Layer &layer : loaded.layers) layer.assetId = loaded.registerAsset(layer);
    }
    QHash<QString, QString> assetTypes;
    for (const Layer &asset : std::as_const(loaded.assets)) {
        if (asset.type == "camera" || asset.type == "group" || asset.type == "null" || !asset.trackId.isEmpty()
            || !asset.parentId.isEmpty() || asset.parentOffset != LayerPlacement{} || !asset.matteId.isEmpty() || asset.blendMode != 0
            || !asset.layerEffects.isEmpty() || !asset.pathGuideId.isEmpty() || asset.pathProgress != 0 || asset.drawProgress != 100
            || asset.animation.contains("pathProgress") || asset.animation.contains("drawProgress") || asset.audioFades.active())
            return fail(error, QStringLiteral("素材库中存在不支持的对象"));
        assetTypes.insert(asset.id, asset.type);
    }
    for (const Layer &layer : std::as_const(loaded.layers)) {
        if (layer.assetId.isEmpty()) continue;
        const auto assetType = assetTypes.value(layer.assetId);
        const bool detachedAudio = version >= 18 && layer.type == "audio" && layer.mediaHasAudio && assetType == "video";
        if (assetType != layer.type && !detachedAudio)
            return fail(error, QStringLiteral("图层关联的素材不存在或类型不匹配"));
    }
    Project::normalizeGroupHeaders(loaded.layers);
    if (!validTimelineTracks(loaded.layers)) return fail(error, QStringLiteral("时间轴轨道中存在重叠或类型不匹配的片段"));
    if (root.contains("trackNames")) {
        if (!root.value("trackNames").isObject()) return fail(error, QStringLiteral("图层名称数据无效"));
        QSet<QString> tracks;
        for (const auto &layer : std::as_const(loaded.layers))
            if (layer.type != QLatin1String("group")) tracks.insert(layer.timelineTrackId());
        const auto names = root.value("trackNames").toObject();
        for (auto it = names.constBegin(); it != names.constEnd(); ++it) {
            const QString name = it.value().toString().trimmed();
            if (!tracks.contains(it.key()) || name.isEmpty() || name.size() > 256)
                return fail(error, QStringLiteral("图层名称数据无效"));
            loaded.trackNames.insert(it.key(), name);
        }
    }
    *project = std::move(loaded);
    if (error) error->clear();
    return true;
}
