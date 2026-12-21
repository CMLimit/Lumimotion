#pragma once
#include "core/mediasafety.h"
#include "core/mediasource.h"
#include "audiowaveform.h"
#include "canvascolorsampler.h"
#include "renderedmedia.h"
#include "textartwork.h"
#include "fontcatalog.h"
#include "canvasnavigationinput.h"
#include "mediatoolsinstaller.h"
#include <QQmlApplicationEngine>
#include <QQuickImageProvider>
#include <qqml.h>

class EditorEngine final : public QQmlApplicationEngine {
    class Provider final : public QQuickImageProvider {
    public:
        Provider() : QQuickImageProvider(QQuickImageProvider::Image) {}
        QImage requestImage(const QString &id, QSize *size, const QSize &requestedSize) override {
            if (!id.startsWith("s/") && !id.startsWith("r/") && !id.startsWith("v/")) return {};
            const auto encoded = id.section('/', 1, 1).toLatin1();
            const auto path = QString::fromUtf8(QByteArray::fromBase64(encoded, QByteArray::Base64UrlEncoding));
            const auto image = id[0] == 'v' ? MediaSource::thumbnail(path) : MediaSafety::image(path, id[0] == 's', requestedSize);
            if (size) *size = image.size();
            return image;
        }
    };
public:
    EditorEngine() {
        static const int sampler = qmlRegisterSingletonType<CanvasColorSampler>("LumiMotion.Native", 1, 0,
            "CanvasColorSampler", [](QQmlEngine *, QJSEngine *) { return new CanvasColorSampler; });
        Q_UNUSED(sampler);
        static const int registered = qmlRegisterType<RenderedMedia>("LumiMotion.Native", 1, 0, "RenderedMedia");
        Q_UNUSED(registered);
        static const int textArtwork = qmlRegisterType<TextArtwork>("LumiMotion.Native", 1, 0, "TextArtwork");
        Q_UNUSED(textArtwork);
        static const int fonts = qmlRegisterSingletonType<FontCatalog>("LumiMotion.Native", 1, 0,
            "FontCatalog", [](QQmlEngine *, QJSEngine *) { return new FontCatalog; });
        Q_UNUSED(fonts);
        static const int navigation = qmlRegisterType<CanvasNavigationInput>("LumiMotion.Native", 1, 0, "CanvasNavigationInput");
        Q_UNUSED(navigation);
        static const int waveform = qmlRegisterType<AudioWaveform>("LumiMotion.Native", 1, 0, "AudioWaveform");
        Q_UNUSED(waveform);
        static const int installer = qmlRegisterType<MediaToolsInstaller>("LumiMotion.Native", 1, 0, "MediaToolsInstaller");
        Q_UNUSED(installer);
        addImageProvider(QStringLiteral("lumi-media"), new Provider);
    }
};
