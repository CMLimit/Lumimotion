#pragma once
#include "bitmapartwork.h"

#include <QColor>
#include <QMap>
#include <QString>
#include <QVector>
#include <QPointF>
#include <QPolygonF>
#include <array>
#include <optional>

struct PositionKeyframe {
    double timeMs = 0;
    QPointF position;
    QString easing = QStringLiteral("linear");
};

struct CameraEffects {
    static constexpr double MaxBlur = 100;
    double focusDistance = 1663;
    double focusRange = 500;
    double blur = 0;
    double fogStart = 1800;
    double fogRange = 2500;
    double fog = 0;
    QColor fogColor = QColor("#c3d4df");
};

struct LayerEffect {
    QString id;
    QString type;
    bool enabled = true;
    std::array<double, 4> values{};
    std::optional<qint64> timeOriginMs;
};

// An XY similarity transform with an independent depth offset.
struct LayerPlacement {
    QPointF offset;
    double scale = 1;
    double angle = 0;
    double depth = 0;
    QPointF map(QPointF point) const;
    LayerPlacement followedBy(const LayerPlacement &outer) const;
    LayerPlacement inverted() const;
    bool valid() const;
    bool operator==(const LayerPlacement &) const = default;
};

struct AudioFades {
    static constexpr int MaxMs = 3600000;
    int fadeInMs = 0;
    int fadeOutMs = 0;
    int sourceStartMs = 0;
    int sourceEndMs = 0;
    bool active() const { return fadeInMs > 0 || fadeOutMs > 0; }
    double gain(double sourceTimeMs) const;
    bool operator==(const AudioFades &) const = default;
};

struct Layer {
    QString id;
    QString name;
    QString type = QStringLiteral("rectangle");
    QString groupId;
    QString parentId;
    LayerPlacement parentOffset;
    bool inheritParentDepth = true;
    QString trackId;
    LayerPlacement placement;
    bool collapsed = false;
    QString assetId;
    double x = 960;
    double y = 540;
    double width = 400;
    double height = 240;
    QColor color = QColor(QStringLiteral("#55dcc1"));
    QColor strokeColor = QColor(QStringLiteral("#1f806e"));
    double strokeWidth = 0;
    bool visible = true;
    bool locked = false;
    double rotation = 0;
    double opacity = 100;
    QString text = QStringLiteral("双击此处编辑文字");
    double fontSize = 72;
    double textLayoutSize = 0;
    bool autoTextBounds = false;
    double textReferenceSize() const { return textLayoutSize > 0 ? textLayoutSize : fontSize; }
    QString fontFamily;
    double letterSpacing = 0;
    double lineSpacing = 0;
    static constexpr double MaxTextSpacing = 1000;
    double depth = 0;
    double fov = 60;
    bool perspective = true;
    CameraEffects effects;
    QVector<LayerEffect> layerEffects;
    double anchorX = 0.5;
    double anchorY = 0.5;
    int polygonSides = 5;
    bool pathClosed = true;
    bool brushStroke = false;
    QVector<QPointF> pathPoints;
    QVector<QPointF> pathInHandles;
    QVector<QPointF> pathOutHandles;
    QString pathGuideId;
    QPointF pathBindingPosition;
    double pathProgress = 0;
    double drawProgress = 100;
    bool orientToPath = false;
    QVector<QPointF> maskPoints;
    QString matteId;
    double matteFeather = 0;
    bool matteInverted = false;
    int blendMode = 0;
    QPolygonF brushSelection;
    QVector<QPolygonF> brushErasures;
    static constexpr qsizetype MaxBrushEraseVertices = 8192;
    static constexpr double MaxBrushEraseCoordinate = 1000000;
    QString sourcePath;
    QSharedPointer<const BitmapArtwork> bitmap;
    QRectF bitmapBounds{0, 0, 1, 1};
    int startMs = 0;
    int endMs = 5000;
    int mediaDurationMs = 0;
    int mediaOriginMs = 0;
    bool mediaHasAudio = false;
    bool audioMuted = false;
    double volume = 100;
    AudioFades audioFades;
    QVector<PositionKeyframe> positionKeys;
    QMap<QString, QVector<PositionKeyframe>> animation;

    bool isVectorBrush() const { return type == QLatin1String("path") && brushStroke && !pathClosed; }
    bool isMedia() const { return type == QLatin1String("video") || type == QLatin1String("audio"); }
    bool canBeParented() const { return type != QLatin1String("group") && type != QLatin1String("audio"); }
    bool hasArtwork() const { return canBeParented() && type != QLatin1String("camera") && type != QLatin1String("null"); }
    bool hasEditableStroke() const {
        return type == QLatin1String("rectangle") || type == QLatin1String("ellipse")
            || type == QLatin1String("polygon") || type == QLatin1String("path") || type == QLatin1String("text");
    }
    bool hasEditableFill() const {
        return hasEditableStroke() && (type != QLatin1String("path") || pathClosed);
    }
    static constexpr double MaxStrokeWidth = 10000;
    static constexpr double MaxMatteFeather = 96;
    static constexpr int MaxBlendMode = 3;
    static constexpr int MaxLayerEffects = 12;
    bool hasLinkedFile() const { return type == QLatin1String("image") || type == QLatin1String("svg") || isMedia(); }
    const QString &timelineTrackId() const { return trackId.isEmpty() ? id : trackId; }
};

struct Project {
    static constexpr qsizetype MaxKeyframes = 200000;
    static constexpr int MaxDurationMs = 7200000;
    QString name = QStringLiteral("未命名项目");
    int width = 1920;
    int height = 1080;
    int fps = 30;
    int durationMs = 5000;
    QVector<Layer> layers;
    QVector<Layer> assets;
    QMap<QString, QString> trackNames;
    QString defaultCameraId;
    QVector<int> beatMarkers; // Sorted, unique project timestamps in [0, durationMs).

    static bool validSettings(int width, int height, int fps, int durationMs) {
        return width >= 1 && width <= 8192 && height >= 1 && height <= 8192
            && fps >= 1 && fps <= 120 && durationMs >= 1000 && durationMs <= MaxDurationMs;
    }
    QString registerAsset(const Layer &artwork, bool *created = nullptr);
    static qsizetype keyframeCount(const Layer &layer);
    qsizetype keyframeCount() const;
    void syncTrackNames();
    static void normalizeGroupHeaders(QVector<Layer> &rows);
    static void splitTracksByGroup(QVector<Layer> &rows);
};
