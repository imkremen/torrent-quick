#pragma once

#include <memory>

#include <QObject>
#include <QSettings>
#include <QtQmlIntegration>

/** What the window itself remembers from one start to the next: its place, columns, and how it uses the tray. */
class Memory : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Made at the start")

public:
    /** Without a file all is forgotten at the end. */
    explicit Memory(const QString &file = {}, QObject *parent = nullptr);

    Q_INVOKABLE QVariant value(const QString &name, const QVariant &usual = {}) const;
    Q_INVOKABLE void setValue(const QString &name, const QVariant &value);

signals:
    void changed(const QString &name);

private:
    std::unique_ptr<QSettings> m_file;
    QVariantMap m_values;
};
