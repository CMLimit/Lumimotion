#pragma once
#include <QSize>
#include <QString>
#include <QImage>

struct MediaSource {
    QString path;
    QString demuxer;
    QSize videoSize;
    int durationMs = 0;
    bool audio = false;

    static MediaSource identify(const QString &path);
    static MediaSource probe(const QString &path, QString *error);
    static QString thumbnailUrl(const QString &safePath);
    static QImage thumbnail(const QString &path);
};
