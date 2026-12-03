#include "svgpathimporter.h"
#include "mediasafety.h"
#include <QRegularExpression>
#include <QSvgRenderer>
#include <QXmlStreamReader>
#include <cmath>

namespace {
bool fail(QString *error, const QString &message) { if (error) *error = message; return false; }
bool commandToken(const QString &token) { return token.size() == 1 && token[0].isLetter(); }
}

bool SvgPathImporter::load(const QString &path, ImportedSvgPath *result, QString *error) {
    if (!result) return fail(error, QStringLiteral("没有可接收的路径"));
    const QByteArray data = MediaSafety::svgData(path);
    if (data.isEmpty() || data.size() > 2 * 1024 * 1024)
        return fail(error, QStringLiteral("无法读取 SVG、文件过大或包含不支持的引用"));
    QSvgRenderer renderer(data);
    if (!renderer.isValid()) return fail(error, QStringLiteral("SVG 文件无效"));
    const QRectF view = renderer.viewBoxF();
    const QSize size = renderer.defaultSize();
    if (view.width() <= 0 || view.height() <= 0 || size.width() <= 0 || size.height() <= 0
        || std::abs(view.width() / view.height() - double(size.width()) / size.height()) > 1e-5)
        return fail(error, QStringLiteral("此 SVG 的视图比例暂不支持转换"));
    QXmlStreamReader xml(data);
    QString definition, fill = QStringLiteral("black");
    bool foundRoot = false, foundPath = false;
    while (!xml.atEnd()) {
        xml.readNext();
        if (xml.isDTD() || xml.isEntityReference()) return fail(error, QStringLiteral("SVG 包含不支持的实体或 DTD"));
        if (!xml.isStartElement()) continue;
        const QString name = xml.name().toString();
        if (!foundRoot && name == QLatin1String("svg")) {
            foundRoot = true;
            for (const auto &attribute : xml.attributes()) {
                const QString key = attribute.name().toString();
                if (key != QLatin1String("width") && key != QLatin1String("height") && key != QLatin1String("viewBox")
                    && key != QLatin1String("version") && key != QLatin1String("id") && key != QLatin1String("baseProfile"))
                    return fail(error, QStringLiteral("SVG 包含暂不支持的根属性：") + key);
            }
        } else if (name == QLatin1String("title") || name == QLatin1String("desc")) {
            xml.skipCurrentElement();
        } else if (name == QLatin1String("path") && foundRoot && !foundPath) {
            foundPath = true;
            for (const auto &attribute : xml.attributes()) {
                const QString key = attribute.name().toString(), value = attribute.value().toString().trimmed();
                if (key == QLatin1String("d")) definition = value;
                else if (key == QLatin1String("fill")) fill = value;
                else if (key == QLatin1String("stroke") && value == QLatin1String("none")) {}
                else if (key != QLatin1String("id")) return fail(error, QStringLiteral("SVG 路径包含暂不支持的样式或属性：") + key);
            }
        } else return fail(error, QStringLiteral("目前仅支持转换包含一个路径的简单 SVG"));
    }
    if (xml.hasError() || !foundPath || definition.isEmpty()) return fail(error, QStringLiteral("SVG 路径无效"));
    QColor color = fill == QLatin1String("none") ? QColor(Qt::transparent) : QColor(fill);
    if (!color.isValid()) return fail(error, QStringLiteral("暂不支持此 SVG 的填充颜色"));
    static const QRegularExpression tokenPattern(QStringLiteral(R"([MmLlHhVvCcZz]|[-+]?(?:\d*\.\d+|\d+\.?\d*)(?:[eE][-+]?\d+)?)"));
    static const QRegularExpression separator(QStringLiteral(R"(^[\s,]*$)"));
    QStringList tokens;
    auto matches = tokenPattern.globalMatch(definition);
    int end = 0;
    while (matches.hasNext()) {
        const auto match = matches.next();
        if (!separator.match(definition.mid(end, match.capturedStart() - end)).hasMatch()) return fail(error, QStringLiteral("SVG 路径含不支持的命令"));
        tokens.append(match.captured()); end = match.capturedEnd();
    }
    if (!separator.match(definition.mid(end)).hasMatch() || tokens.isEmpty()) return fail(error, QStringLiteral("SVG 路径含不支持的命令"));
    ImportedSvgPath imported; imported.fill = color; imported.closed = false;
    QPointF current;
    QChar command;
    int index = 0;
    auto number = [&](double *value) {
        if (index >= tokens.size() || commandToken(tokens[index])) return false;
        bool ok = false; *value = tokens[index++].toDouble(&ok);
        return ok && std::isfinite(*value);
    };
    auto appendPoint = [&](const QPointF &point, const QPointF &in = QPointF()) {
        imported.points.append(point); imported.inHandles.append(in); imported.outHandles.append(QPointF());
    };
    while (index < tokens.size()) {
        if (commandToken(tokens[index])) {
            command = tokens[index++][0];
            if (command.toUpper() == QLatin1Char('Z')) {
                if (imported.points.size() < 3 || index != tokens.size()) return fail(error, QStringLiteral("不支持多个子路径"));
                imported.closed = true; break;
            }
        }
        const QChar type = command.toUpper(); const bool relative = command.isLower();
        if (type != QLatin1Char('M') && imported.points.isEmpty()) return fail(error, QStringLiteral("SVG 路径缺少起点"));
        double x, y;
        if (type == QLatin1Char('M') || type == QLatin1Char('L')) {
            if (!number(&x) || !number(&y)) return fail(error, QStringLiteral("SVG 路径坐标无效"));
            const QPointF p = QPointF(x, y) + (relative ? current : QPointF());
            if (type == QLatin1Char('M') && !imported.points.isEmpty()) return fail(error, QStringLiteral("不支持多个子路径"));
            appendPoint(p); current = p;
            if (type == QLatin1Char('M')) command = relative ? QLatin1Char('l') : QLatin1Char('L');
        } else if (type == QLatin1Char('H') || type == QLatin1Char('V')) {
            if (!number(&x)) return fail(error, QStringLiteral("SVG 路径坐标无效"));
            QPointF p = current;
            if (type == QLatin1Char('H')) p.setX(relative ? current.x() + x : x); else p.setY(relative ? current.y() + x : x);
            appendPoint(p); current = p;
        } else if (type == QLatin1Char('C')) {
            double x1, y1, x2, y2;
            if (!number(&x1) || !number(&y1) || !number(&x2) || !number(&y2) || !number(&x) || !number(&y)) return fail(error, QStringLiteral("SVG 曲线坐标无效"));
            const QPointF origin = relative ? current : QPointF();
            const QPointF a = QPointF(x1, y1) + origin, b = QPointF(x2, y2) + origin, p = QPointF(x, y) + origin;
            imported.outHandles.last() = a - current; appendPoint(p, b - p); current = p;
        } else return fail(error, QStringLiteral("SVG 路径含不支持的命令"));
        if (imported.points.size() > 512) return fail(error, QStringLiteral("SVG 路径锚点过多"));
    }
    if (imported.points.size() < (imported.closed ? 3 : 2) || (!imported.closed && color.alpha() != 0))
        return fail(error, QStringLiteral("开放路径的填充暂不支持转换"));
    for (int i = 0; i < imported.points.size(); ++i) {
        QPointF p((imported.points[i].x() - view.x()) / view.width(), (imported.points[i].y() - view.y()) / view.height());
        QPointF in(imported.inHandles[i].x() / view.width(), imported.inHandles[i].y() / view.height());
        QPointF out(imported.outHandles[i].x() / view.width(), imported.outHandles[i].y() / view.height());
        for (const QPointF &v : {p, p + in, p + out})
            if (!std::isfinite(v.x()) || !std::isfinite(v.y()) || std::abs(v.x()) > 8 || std::abs(v.y()) > 8)
                return fail(error, QStringLiteral("SVG 路径超出支持范围"));
        imported.points[i] = p; imported.inHandles[i] = in; imported.outHandles[i] = out;
    }
    *result = std::move(imported);
    if (error) error->clear();
    return true;
}
