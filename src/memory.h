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

    /** Name it in a binding that uses value(), and the binding follows. */
    Q_PROPERTY(int revision READ revision NOTIFY changed)

public:
    /** Without a file all is forgotten at the end. */
    explicit Memory(const QString &file = {}, QObject *parent = nullptr);

    Q_INVOKABLE QVariant value(const QString &name, const QVariant &usual = {}) const;
    Q_INVOKABLE void setValue(const QString &name, const QVariant &value);

    int revision() const { return m_revision; }

signals:
    void changed(const QString &name);

private:
    std::unique_ptr<QSettings> m_file;
    QVariantMap m_values;
    int m_revision = 0;
};
