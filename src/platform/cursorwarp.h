#pragma once
#include <QObject>

class CursorWarp : public QObject {
    Q_OBJECT
public:
    using QObject::QObject;
    Q_INVOKABLE void move(double x, double y);
};
