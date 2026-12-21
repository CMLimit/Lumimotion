#pragma once

#include "core/textlayout.h"

#include <QHash>
#include <QObject>
#include <QStringList>

class FontCatalog : public QObject {
    Q_OBJECT
    Q_PROPERTY(QStringList families READ families NOTIFY databaseChanged)
    Q_PROPERTY(QString defaultFamily READ defaultFamily CONSTANT)

public:
    explicit FontCatalog(QObject *parent = nullptr);
    QStringList families() const;
    QString defaultFamily() const { return TextLayout::DefaultFamily; }
    Q_INVOKABLE int sampleScript(const QString &text) const;
    Q_INVOKABLE QString previewSample(const QString &family, int script);

signals:
    void databaseChanged();

private:
    QHash<QString, QHash<int, QString>> m_samples;
};
