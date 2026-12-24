#pragma once

#include <QLocalServer>
#include <QVariantMap>

/** Lets a second start give its torrents to the program that runs already. Only programs of the same user can. */
class Handover final : public QObject
{
    Q_OBJECT

public:
    /** folder: the one both would use; programs with different folders have nothing to do with each other. */
    explicit Handover(const QString &folder, QObject *parent = nullptr);

    /** options: how to add them, as for Engine::add(). Whether the running one has taken them. */
    static bool give(const QString &folder, const QStringList &sources, const QVariantMap &options = {});

signals:
    void taken(const QStringList &sources, const QVariantMap &options);

private:
    void read(QLocalSocket *socket);

    QLocalServer m_server;
};
