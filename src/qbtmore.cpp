// The parts of QbtEngine that are not about single torrents: the log, sums, the password, and the end of all work.

#include "qbtengine.h"

#include <QLocale>

#include "adder.h"
#include "base/bittorrent/cachestatus.h"
#include "base/bittorrent/session.h"
#include "base/bittorrent/sessionstatus.h"
#include "base/bittorrent/torrent.h"
#include "base/logger.h"
#include "base/preferences.h"
#include "base/types.h"
#include "base/utils/misc.h"
#include "base/utils/os.h"
#include "base/utils/password.h"
#include "base/version.h"
#include "takeover.h"

using namespace Qt::Literals;

QVariantList QbtEngine::journal(const QString &kind) const
{
    QVariantList lines;
    const auto add = [&](const int id, const qint64 time, const int level, const QString &second, const QString &third)
    {
        lines.append(QVariantMap {{u"id"_s, QString::number(id)}, {u"fixed"_s, false}, {u"level"_s, level}
            , {u"cells"_s, QStringList {QLocale().toString(QDateTime::fromSecsSinceEpoch(time), QLocale::ShortFormat), second, third}}, {u"keys"_s, QVariantList {id, second, third}}});
    };
    if (kind == u"peers")
    {
        for (const Log::Peer &peer : Logger::instance()->getPeers())
            add(peer.id, peer.timestamp, 0, peer.ip, peer.blocked ? tr("Kept out: %1").arg(peer.reason) : tr("Banned"));
        return lines;
    }
    const QStringList levels {tr("Usual"), tr("Note"), tr("Warning"), tr("Error")};
    for (const Log::Msg &message : Logger::instance()->getMessages())
    {
        const int level = message.type == Log::CRITICAL ? 3 : message.type == Log::WARNING ? 2 : message.type == Log::INFO ? 1 : 0;
        add(message.id, message.timestamp, level, levels.at(level), message.message);
    }
    return lines;
}

QVariantList QbtEngine::statistics() const
{
    const BitTorrent::SessionStatus &status = BitTorrent::Session::instance()->status();
    const BitTorrent::CacheStatus &cache = BitTorrent::Session::instance()->cacheStatus();
    QVariantList lines;
    const auto heading = [&](const QString &name) { lines.append(QVariantMap {{u"name"_s, name}}); };
    const auto add = [&](const QString &name, const QString &value) { lines.append(QVariantMap {{u"name"_s, name}, {u"value"_s, value}}); };
    const auto number = [](const qint64 value) { return QLocale().toString(value); };
    const auto share = [&](const qint64 queue) { return QLocale().toString(status.peersCount > 0 && queue > 0 ? 100.0 * queue / status.peersCount : 0.0, 'f', 1) + u" %"_s; };
    heading(tr("Of all time"));
    add(tr("Downloaded"), TorrentModel::bytes(status.allTimeDownload));
    add(tr("Uploaded"), TorrentModel::bytes(status.allTimeUpload));
    add(tr("Ratio"), status.allTimeDownload > 0 && status.allTimeUpload > 0 ? QLocale().toString(double(status.allTimeUpload) / status.allTimeDownload, 'f', 2) : u"–"_s);
    heading(tr("Since the start"));
    add(tr("Downloaded"), TorrentModel::bytes(status.totalDownload));
    add(tr("Uploaded"), TorrentModel::bytes(status.totalUpload));
    add(tr("Thrown away"), TorrentModel::bytes(status.totalWasted));
    add(tr("Connected peers"), number(status.peersCount));
    heading(tr("Memory and disk"));
    add(tr("Memory for pieces"), TorrentModel::bytes(cache.totalUsedBuffers * 16 * 1024));
    add(tr("Peers waiting for writing"), share(status.diskWriteQueue));
    add(tr("Peers waiting for reading"), share(status.diskReadQueue));
    add(tr("Waiting for the disk"), number(cache.jobQueueLength));
    add(tr("Waiting to be written"), TorrentModel::bytes(cache.queuedBytes));
    add(tr("Time of a disk job"), tr("%1 µs").arg(number(cache.averageJobTime)));
    add(tr("Trackers waiting to be told"), number(status.queuedTrackerAnnounces));
    return lines;
}

QString QbtEngine::madeOf() const
{
    return u"qBittorrent %1 · libtorrent %2 · Qt %3 · Boost %4 · OpenSSL %5 · zlib %6"_s.arg(QStringLiteral(QBT_VERSION_2), Utils::Misc::libtorrentVersionString(), QString::fromLatin1(qVersion())
        , Utils::Misc::boostVersionString(), Utils::Misc::opensslVersionString(), Utils::Misc::zlibVersionString());
}

QVariantMap QbtEngine::connection() const
{
    const auto *session = BitTorrent::Session::instance();
    return {{u"state"_s, !session->isListening() ? 0 : session->status().hasIncomingConnections ? 2 : 1}, {u"nodes"_s, session->isDHTEnabled() ? session->status().dhtNodes : -1}};
}

void QbtEngine::finishWith(const QString &action)
{
    // Once is what was asked for; the next time somebody has to choose it again, as in qBittorrent.
    if (action != u"exit")
    {
        const auto wanted = action == u"suspend" ? ShutdownDialogAction::Suspend : action == u"hibernate" ? ShutdownDialogAction::Hibernate : action == u"reboot" ? ShutdownDialogAction::Reboot : ShutdownDialogAction::Shutdown;
        if (wanted == ShutdownDialogAction::Shutdown || wanted == ShutdownDialogAction::Reboot)
            change({{u"whenDone"_s, 0}});
        Utils::OS::shutdownComputer(wanted);
    }
}

bool QbtEngine::hasPassword() const
{
    return !Preferences::instance()->getUILockPassword().isEmpty();
}

bool QbtEngine::isLocked() const
{
    return hasPassword() && Preferences::instance()->isUILocked();
}

void QbtEngine::setPassword(const QString &password)
{
    Preferences::instance()->setUILockPassword(password.isEmpty() ? QByteArray() : Utils::Password::PBKDF2::generate(password));
    if (password.isEmpty())
        Preferences::instance()->setUILocked(false);
    emit lockedChanged();
}

void QbtEngine::lock()
{
    if (!hasPassword())
        return;
    Preferences::instance()->setUILocked(true);
    emit lockedChanged();
}

bool QbtEngine::unlock(const QString &password)
{
    if (hasPassword() && !Utils::Password::PBKDF2::verify(Preferences::instance()->getUILockPassword(), password))
        return false;
    Preferences::instance()->setUILocked(false);
    emit lockedChanged();
    return true;
}

QVariantMap QbtEngine::otherProgram(const QString &folder) const
{
    return TakeOver::find(folder);
}

QString QbtEngine::takeOver(const QVariantMap &wanted)
{
    return TakeOver::ask(wanted) ? QString() : tr("Nothing can be written into %1").arg(m_folder);
}
