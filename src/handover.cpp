#include "handover.h"

#include <QCryptographicHash>
#include <QDir>
#include <QElapsedTimer>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocalSocket>
#include <QThread>

#ifdef Q_OS_WIN
#include <windows.h>
#endif

using namespace Qt::Literals;

namespace
{
    constexpr qint64 mostBytes = 1 << 20;

    QString nameFor(const QString &folder)
    {
        const QByteArray hash = QCryptographicHash::hash(QDir(folder).absolutePath().toUtf8(), QCryptographicHash::Sha256).toHex().first(24);
        return u"torrent-quick-"_s + QString::fromLatin1(hash);
    }
}

Handover::Handover(const QString &folder, QObject *parent)
    : QObject(parent)
{
    m_server.setSocketOptions(QLocalServer::UserAccessOption);
    connect(&m_server, &QLocalServer::newConnection, this, [this]
    {
        while (QLocalSocket *socket = m_server.nextPendingConnection())
        {
            connect(socket, &QLocalSocket::readyRead, this, [this, socket] { read(socket); });
            connect(socket, &QLocalSocket::disconnected, socket, &QObject::deleteLater);
            read(socket);
        }
    });
    // The folder is locked by us, so what lies there under this name is left from a crash.
    QLocalServer::removeServer(nameFor(folder));
    if (!m_server.listen(nameFor(folder)))
        qWarning("Other starts cannot hand over torrents: %s", qPrintable(m_server.errorString()));
}

void Handover::read(QLocalSocket *socket)
{
    if (!socket->canReadLine())
    {
        if (socket->bytesAvailable() > mostBytes)
            socket->abort();
        return;
    }
    const QJsonDocument message = QJsonDocument::fromJson(socket->readLine(mostBytes));
    if (!message.isObject())
    {
        socket->abort();
        return;
    }
    socket->write("taken\n");
    socket->flush();
    QStringList sources;
    for (const QJsonValue &one : message[u"sources"_s].toArray())
        sources.append(one.toString());
    emit taken(sources, message[u"options"_s].toObject().toVariantMap());
}

bool Handover::give(const QString &folder, const QStringList &sources, const QVariantMap &options)
{
    const QByteArray message = QJsonDocument(QJsonObject {{u"sources"_s, QJsonArray::fromStringList(sources)}, {u"options"_s, QJsonObject::fromVariantMap(options)}}).toJson(QJsonDocument::Compact) + '\n';
    if (message.size() > mostBytes)
        return false;
    // The other one may just be starting too.
    QElapsedTimer waited;
    waited.start();
    while (waited.elapsed() < 3000)
    {
        QLocalSocket socket;
        socket.connectToServer(nameFor(folder));
        if (socket.waitForConnected(500))
        {
#ifdef Q_OS_WIN
            AllowSetForegroundWindow(ASFW_ANY); // or its window could not come to the front
#endif
            socket.write(message);
            return socket.waitForReadyRead(5000) && socket.readLine() == "taken\n";
        }
        QThread::msleep(100);
    }
    return false;
}
