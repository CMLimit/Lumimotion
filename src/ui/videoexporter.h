#pragma once
#include "core/project.h"
#include <QImage>
#include <QObject>
#include <QPointer>
#include <QProcess>
#include <QQuickItem>
#include <QTemporaryDir>
#include <memory>

class EditorController;
class QQuickItemGrabResult;

class VideoExporter final : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool busy READ busy NOTIFY stateChanged)
    Q_PROPERTY(QSize frameSize READ frameSize NOTIFY stateChanged)
    Q_PROPERTY(QSize captureSize READ captureSize NOTIFY stateChanged)
    Q_PROPERTY(double progress READ progress NOTIFY stateChanged)
    Q_PROPERTY(QString status READ status NOTIFY stateChanged)
    Q_PROPERTY(QColor captureBackground READ captureBackground NOTIFY stateChanged)
    Q_PROPERTY(int visualRevision READ visualRevision NOTIFY visualsChanged)
public:
    explicit VideoExporter(EditorController &editor);
    ~VideoExporter() override;
    bool busy() const { return m_busy; }
    QSize frameSize() const { return m_size; }
    QSize captureSize() const { return m_captureSize; }
    double progress() const { return m_total ? double(m_frame) / m_total : 0; }
    QString status() const { return m_status; }
    QColor captureBackground() const;
    int visualRevision() const { return m_visualRevision; }
    Q_INVOKABLE QImage mediaFrame(const QString &id) const { return m_frames.value(id); }
    Q_INVOKABLE bool imageExportUsesVideo(bool single) const;
    Q_INVOKABLE bool start(QQuickItem *canvas, const QUrl &file, int width, int height, int fps, int quality, const QString &mode);
    Q_INVOKABLE bool startPng(QQuickItem *canvas, const QUrl &file, int width, int height);
    Q_INVOKABLE bool startPngSequence(QQuickItem *canvas, const QUrl &folder, int width, int height, int fps);
    Q_INVOKABLE void cancel();

signals:
    void stateChanged();
    void visualsChanged();
    void completed(bool success);

private:
    enum class OutputFormat { Mp4, Png, PngSequence };
    struct DecodeState;
    bool canRender(QQuickItem *canvas);
    bool startImages(QQuickItem *canvas, const QUrl &location, QSize size, int fps, OutputFormat format);
    QVector<Layer> imageExportVideoClips(bool single) const;
    void beginCapture(QQuickItem *canvas, const QString &destination, QSize size, int fps, OutputFormat format,
                      const QString &ffmpeg, QVector<Layer> clips, std::shared_ptr<QTemporaryDir> temporary);
    void writeImageFrame(QImage image, QImage blackPass);
    void publishImages();
    void advanceFrame();
    bool reject(const QString &message);
    void launchEncoder(const QString &encoder, const QStringList &audioOptions);
    void advance();
    void grab();
    void retryCapture();
    void fail(const QString &message);
    void finish(bool success, const QString &status);

    EditorController &m_editor;
    QPointer<QQuickItem> m_canvas;
    QSharedPointer<QQuickItemGrabResult> m_grab;
    QProcess m_encoder;
    std::shared_ptr<QTemporaryDir> m_temp;
    std::shared_ptr<DecodeState> m_decodeState;
    QVector<Layer> m_clips;
    QHash<QString, QImage> m_frames;
    QImage m_blackPass;
    QSize m_size, m_captureSize;
    QString m_ffmpeg, m_output, m_status;
    int m_fps = 30, m_quality = 1, m_frame = 0, m_total = 0;
    int m_visualRevision = 0, m_generation = 0;
    int m_captureRetries = 0;
    quint64 m_projectRevision = 0;
    bool m_busy = false, m_pending = false, m_eof = false, m_aborted = false;
    int m_durationMs = 0;
    double m_stillTimeMs = 0;
    OutputFormat m_outputFormat = OutputFormat::Mp4;
};
