#include "mediasafety.h"
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QImageReader>
#include <QPainter>
#include <QStringList>
#include <QSvgRenderer>
#include <QXmlStreamReader>
#ifdef Q_OS_WIN
#include <qt_windows.h>
#endif

QString MediaSafety::localPath(const QString &path) {
    const QString separated = QDir::fromNativeSeparators(path);
    if (separated.isEmpty() || separated.contains(QChar::Null) || separated.startsWith("//")) return {};
#ifdef Q_OS_WIN
    if (separated.size() < 4 || !((separated[0] >= 'A' && separated[0] <= 'Z')
        || (separated[0] >= 'a' && separated[0] <= 'z')) || separated[1] != ':' || separated[2] != '/'
        || separated.indexOf(':', 2) != -1) return {};
    const QString clean = QDir::cleanPath(separated);
    QString prefix = QDir::toNativeSeparators(clean.left(3));
    const auto native = [](const QString &value) { return reinterpret_cast<LPCWSTR>(value.utf16()); };
    const UINT drive = GetDriveTypeW(native(prefix));
    if (drive != DRIVE_FIXED && drive != DRIVE_REMOVABLE && drive != DRIVE_CDROM && drive != DRIVE_RAMDISK) return {};
    const auto components = clean.mid(3).split('/', Qt::SkipEmptyParts);
    if (components.isEmpty()) return {};
    for (const QString &component : components) {
        if (component.endsWith('.') || component.endsWith(' ')) return {};
        const QString device = component.section('.', 0, 0).toUpper();
        const bool numberedDevice = device.size() == 4 && device[3].isDigit()
            && (device.startsWith("COM") || device.startsWith("LPT"));
        if (numberedDevice || device == "NUL" || device == "CON" || device == "AUX" || device == "PRN"
            || device == "CONIN$" || device == "CONOUT$") return {};
        if (!prefix.endsWith('\\')) prefix += '\\';
        prefix += component;
        const DWORD attributes = GetFileAttributesW(native(prefix));
        if (attributes == INVALID_FILE_ATTRIBUTES || (attributes & FILE_ATTRIBUTE_REPARSE_POINT)) return {};
    }
    return QFileInfo(clean).isFile() ? clean : QString();
#else
    if (!QDir::isAbsolutePath(separated) || !separated.startsWith('/')) return {};
    const QString clean = QDir::cleanPath(separated);
    return QFileInfo(clean).isFile() ? clean : QString();
#endif
}

namespace {
bool rasterFormat(QImageReader &reader) {
    reader.setDecideFormatFromContent(true);
    const auto format = reader.format();
    return format == "png" || format == "jpeg" || format == "bmp" || format == "webp"
        || format == "gif" || format == "tiff" || format == "ico";
}

bool usableSize(const QSize &size) {
    return size.isValid() && !size.isEmpty() && qint64(size.width()) * size.height() <= 32 * 1024 * 1024;
}
}

QByteArray MediaSafety::svgData(const QString &path) {
    const QString safePath = localPath(path);
    if (safePath.isEmpty()) return {};
    constexpr qsizetype limit = 8 * 1024 * 1024;
    QFile file(safePath);
    if (!file.open(QIODevice::ReadOnly) || file.size() > limit) return {};
    const QByteArray bytes = file.read(limit + 1);
    if (bytes.size() > limit || file.error() != QFileDevice::NoError) return {};
    QXmlStreamReader xml(bytes);
    int depth = 0;
    int elements = 0;
    while (!xml.atEnd()) {
        xml.readNext();
        if (xml.isDTD() || xml.isEntityReference() || xml.isProcessingInstruction()) return {};
        if (xml.isEndElement()) --depth;
        if (!xml.isStartElement()) continue;
        if (++elements > 50000 || ++depth > 64 || (elements == 1 && xml.name() != u"svg")) return {};
        // Qt may load image references while parsing, including filter definitions.
        if (xml.name() == u"image" || xml.name() == u"feImage") return {};
        for (const auto &attribute : xml.attributes()) {
            if ((attribute.name() == u"href" || attribute.name() == u"src")
                && !attribute.value().trimmed().startsWith(u'#')) return {};
        }
    }
    return !xml.hasError() && elements > 0 ? bytes : QByteArray();
}

QSize MediaSafety::imageSize(const QString &path, bool svg) {
    if (svg) {
        const auto bytes = svgData(path);
        if (bytes.isEmpty()) return {};
        const QSvgRenderer renderer(bytes);
        return renderer.isValid() && usableSize(renderer.defaultSize()) ? renderer.defaultSize() : QSize();
    }
    const QString safePath = localPath(path);
    if (safePath.isEmpty()) return {};
    QImageReader reader(safePath);
    if (!rasterFormat(reader) || !reader.canRead()) return {};
    const QSize size = reader.size();
    return usableSize(size) ? size : QSize();
}

QImage MediaSafety::image(const QString &path, bool svg, const QSize &requestedSize) {
    if (svg) {
        const auto bytes = svgData(path);
        if (bytes.isEmpty()) return {};
        QSvgRenderer renderer(bytes);
        QSize size = renderer.defaultSize();
        if (!renderer.isValid() || !usableSize(size)) return {};
        if (usableSize(requestedSize)) size.scale(requestedSize, Qt::KeepAspectRatio);
        QImage result(size, QImage::Format_ARGB32_Premultiplied);
        result.fill(Qt::transparent);
        QPainter painter(&result);
        renderer.render(&painter);
        return result;
    }
    const QString safePath = localPath(path);
    if (safePath.isEmpty()) return {};
    QImageReader reader(safePath);
    if (!rasterFormat(reader) || !usableSize(reader.size())) return {};
    if (usableSize(requestedSize)) reader.setScaledSize(reader.size().scaled(requestedSize, Qt::KeepAspectRatio));
    return reader.read();
}

QString MediaSafety::previewUrl(const QString &path, bool svg) {
    if (path.isEmpty()) return {};
    return QStringLiteral("image://lumi-media/") + (svg ? QStringLiteral("s/") : QStringLiteral("r/"))
        + QString::fromLatin1(path.toUtf8().toBase64(QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals));
}
