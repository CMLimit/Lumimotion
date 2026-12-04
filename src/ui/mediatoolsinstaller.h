#pragma once

#include <QFutureWatcher>
#include <QObject>
#include <atomic>
#include <memory>

class MediaToolsInstaller : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool busy READ busy NOTIFY stateChanged)
    Q_PROPERTY(QString error READ error NOTIFY stateChanged)
    Q_PROPERTY(int progress READ progress NOTIFY progressChanged)
public:
    explicit MediaToolsInstaller(QObject *parent = nullptr);
    ~MediaToolsInstaller() override;
    bool busy() const { return m_busy; }
    QString error() const { return m_error; }
    int progress() const { return m_progress; }
    Q_INVOKABLE bool available() const;
    Q_INVOKABLE void install();
    Q_INVOKABLE void cancel();
    Q_INVOKABLE void clearError();
signals:
    void stateChanged();
    void progressChanged();
    void completed();
private:
    QFutureWatcher<QString> m_job;
    std::shared_ptr<std::atomic_bool> m_cancelled;
    QString m_error;
    int m_progress = 0;
    bool m_busy = false;
};
