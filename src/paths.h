#pragma once

#include <QDir>
#include <QUrl>
#include <QtQmlIntegration>

/** Names of files as people write them. */
class Paths : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

public:
    Q_INVOKABLE static QString local(const QUrl &file) { return QDir::toNativeSeparators(file.toLocalFile()); }
};
