#include "maker.h"

#include <cstdio>
#include <cstdlib>

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QObject>

#include "base/bittorrent/torrentcreator.h"
#include "threads.h"

using namespace Qt::Literals;

namespace
{
    void say(const QByteArray &line)
    {
        std::fwrite(line.constData(), 1, size_t(line.size()), stdout);
        std::fputc('\n', stdout);
        std::fflush(stdout);
    }

    QStringList strings(const QJsonValue &value)
    {
        QStringList result;
        for (const QJsonValue &one : value.toArray())
            result.append(one.toString());
        return result;
    }
}

void Maker::run(const QString &job)
{
    waitForThreadsOfLibtorrent();
    const QJsonObject wanted = QJsonDocument::fromJson(QByteArray::fromBase64(job.toLatin1())).object();
    BitTorrent::TorrentCreatorParams params;
    params.sourcePath = Path(wanted.value(u"path").toString());
    params.torrentFilePath = Path(wanted.value(u"file").toString());
    params.torrentFormat = BitTorrent::TorrentFormat(wanted.value(u"format").toInt(2));
    params.pieceSize = wanted.value(u"pieceSize").toInt();
    params.isPrivate = wanted.value(u"private").toBool();
    params.ignoreDotfiles = !wanted.value(u"dotfiles").toBool();
    params.trackers = strings(wanted.value(u"trackers"));
    params.urlSeeds = strings(wanted.value(u"webSeeds"));
    params.comment = wanted.value(u"comment").toString();
    params.source = wanted.value(u"source").toString();

    // The program ends inside of the signals: nothing may go on that is not needed any more.
    BitTorrent::TorrentCreator creator {params};
    // It is this thread that works, so the signals come at once.
    QObject::connect(&creator, &BitTorrent::TorrentCreator::progressUpdated, &creator, [](const int percent) { say("progress " + QByteArray::number(percent)); });
    QObject::connect(&creator, &BitTorrent::TorrentCreator::creationFailure, &creator, [](const QString &why)
    {
        say("failed " + why.toUtf8().toBase64());
        std::_Exit(1);
    });
    QObject::connect(&creator, &BitTorrent::TorrentCreator::creationSuccess, &creator, [](const BitTorrent::TorrentCreatorResult &result)
    {
        say("done " + result.torrentFilePath.data().toUtf8().toBase64() + ' ' + result.savePath.data().toUtf8().toBase64());
        std::_Exit(0);
    });
    creator.run();
    std::_Exit(2);
}
