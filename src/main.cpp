#include <QGuiApplication>
#include <QIcon>
#include "ui/editorengine.h"
#include <QQmlContext>
#include <QQuickStyle>
#include "core/editorcontroller.h"
#include "ui/focuscommitfilter.h"
#include "ui/videoexporter.h"

int main(int argc, char *argv[]) {
    qputenv("QT_MEDIA_BACKEND", "ffmpeg");
    qputenv("QT_FFMPEG_PROTOCOL_WHITELIST", "file");
    QGuiApplication app(argc, argv);
    app.setWindowIcon(QIcon(QStringLiteral(":/branding/lumimotion-icon-background.png")));
    FocusCommitFilter focusCommitFilter;
    app.installEventFilter(&focusCommitFilter);
    QCoreApplication::setOrganizationName(QStringLiteral("LumiMotion"));
    QCoreApplication::setApplicationName(QStringLiteral("LumiMotion"));
    QQuickStyle::setStyle(QStringLiteral("Basic"));
    EditorController editor;
    editor.closeProject();
    VideoExporter exporter(editor);
    EditorEngine engine;
    engine.rootContext()->setContextProperty(QStringLiteral("editor"), &editor);
    engine.rootContext()->setContextProperty(QStringLiteral("videoExport"), &exporter);
    engine.load(QUrl(QStringLiteral("qrc:/qml/Main.qml")));
    if (engine.rootObjects().isEmpty()) return 1;
    return app.exec();
}
