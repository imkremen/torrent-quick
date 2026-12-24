#include "qbtengine.h"

#include <QCoreApplication>
#include <QDir>
#include <QStandardPaths>
#include <QSysInfo>

#include <utility>

#include "base/bittorrent/session.h"
#include "base/bittorrent/sessionstatus.h"
#include "base/exceptions.h"
#include "base/logger.h"
#include "base/net/downloadmanager.h"
#include "base/net/geoipmanager.h"
#include "base/net/portforwarder.h"
#include "base/net/reverseresolution.h"
#include "base/net/proxyconfigurationmanager.h"
#include "base/path.h"
#include "base/preferences.h"
#include "base/profile.h"
#include "base/rss/rss_autodownloader.h"
#include "base/rss/rss_session.h"
#include "base/search/searchpluginmanager.h"
#include "base/settingsstorage.h"
#include "base/types.h"
#include "base/utils/os.h"
#include "host.h"
#include "qbtadding.h"
#include "qbtfeeds.h"
#include "qbtfinder.h"
#include "qbtlist.h"
#include "takeover.h"
#include "threads.h"

using namespace Qt::Literals;

namespace
{
    /** The engine ends the whole program without a word to the user when it cannot make its folders, so that is tried before. */
    void makeFolders(const QString &profile, const QString &configuration)
    {
        QStringList folders;
        if (!profile.isEmpty())
        {
            const QString own = profile + u'/' + QCoreApplication::applicationName() + (configuration.isEmpty() ? QString() : u'_' + configuration);
            folders = {own + u"/cache"_s, own + u"/config"_s, own + u"/data"_s};
        }
        else if (configuration.isEmpty())
        {
            folders = {QStandardPaths::writableLocation(QStandardPaths::CacheLocation), QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation)};
        }
        for (const QString &folder : std::as_const(folders))
        {
            if (!QDir().mkpath(folder))
                throw std::runtime_error(QbtEngine::tr("Cannot write into the folder %1").arg(QDir::toNativeSeparators(folder)).toStdString());
        }
    }
}

QString QbtEngine::folderOf(const QString &profile, const QString &configuration)
{
    // In the way of qBittorrent's Profile, which stays as it was first asked for.
    const QString more = configuration.isEmpty() ? QString() : u'_' + configuration;
    if (!profile.isEmpty())
        return profile + u'/' + QCoreApplication::applicationName() + more + u"/config"_s;
#ifdef Q_OS_WIN
    return QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + more;
#else
    return QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation) + more;
#endif
}

QbtEngine::QbtEngine(const QString &profile, const QString &configuration, QObject *parent)
    : QbtEngine(new QbtList, profile, configuration, parent)
{
}

QbtEngine::QbtEngine(QbtList *torrents, const QString &profile, const QString &configuration, QObject *parent)
    : Engine(torrents, new QbtAdding(torrents), parent)
    , m_torrents(torrents)
    , m_fresh(static_cast<QbtAdding *>(adding()))
{
    waitForThreadsOfLibtorrent();
    makeFolders(profile, configuration);
    // The order is the one of qBittorrent's own Application.
    qRegisterMetaType<Log::Msg>("Log::Msg");
    qRegisterMetaType<Log::Peer>("Log::Peer");
    Logger::initInstance();
    Profile::initInstance(Path(profile), configuration, false);

    // Two engines on the same files would spoil them.
    const QString folder = Profile::instance()->location(SpecialFolder::Config).data();
    m_folder = folder;
    QDir().mkpath(folder);
    m_lock = std::make_unique<QLockFile>(lockOf(folder));
    m_lock->setStaleLockTime(0);
    if (!m_lock->tryLock(100))
    {
        const bool taken = m_lock->error() == QLockFile::LockFailedError;
        qint64 process = 0;
        QString computer;
        QString program;
        if (m_lock->getLockInfo(&process, &computer, &program) && computer == QSysInfo::machineHostName())
            computer.clear();
        m_lock.reset();
        Profile::freeInstance();
        Logger::freeInstance();
        if (taken)
            throw AlreadyRunning(folder, computer);
        throw std::runtime_error(tr("Cannot write into the folder %1").arg(QDir::toNativeSeparators(folder)).toStdString());
    }

    SettingsStorage::initInstance();
    Preferences::initInstance();
    // The kind of settings this engine writes, as qBittorrent itself numbers it: MIGRATION_VERSION in its app/upgrade.cpp.
    // A later engine can tell by it what has to be brought up to date.
    if (const QString key = u"Meta/MigrationVersion"_s; !SettingsStorage::instance()->hasKey(key))
        SettingsStorage::instance()->storeValue(key, 12);
    // Without a window of its own the engine would think of a server: a web interface for everybody, and a queue.
    for (const QString &key : {u"BitTorrent/Session/QueueingSystemEnabled"_s, u"WebUI/Enabled"_s})
    {
        if (!SettingsStorage::instance()->hasKey(key))
            SettingsStorage::instance()->storeValue(key, false);
    }
    Net::ProxyConfigurationManager::initInstance();
    Net::DownloadManager::initInstance();
    connect(&m_writing, &QTimer::timeout, this, &Engine::journalChanged);
    m_writing.setSingleShot(true);
    m_writing.setInterval(500);
    const auto written = [this] { if (!m_writing.isActive()) m_writing.start(); };
    connect(Logger::instance(), &Logger::newLogMessage, this, written);
    connect(Logger::instance(), &Logger::newLogPeer, this, written);
    m_host = new Host; // before the session, whose first words belong into the log
    if (const QString wrong = TakeOver::carryOut(); !wrong.isEmpty())
        QTimer::singleShot(0, this, [this, wrong] { emit failed(tr("Not everything was taken over from qBittorrent: %1").arg(wrong)); });
    try
    {
        BitTorrent::Session::initInstance();
    }
    catch (const Exception &problem) // which is not one of the standard library
    {
        throw std::runtime_error(problem.message().toStdString());
    }

    const auto *session = BitTorrent::Session::instance();
    m_torrents->begin();
    connect(session, &BitTorrent::Session::paused, this, &QbtEngine::modeChanged);
    connect(session, &BitTorrent::Session::resumed, this, &QbtEngine::modeChanged);
    connect(session, &BitTorrent::Session::speedLimitModeChanged, this, &QbtEngine::modeChanged);
    m_measuring.setInterval(1000);
    connect(&m_measuring, &QTimer::timeout, this, [this, session]
    {
        const BitTorrent::SessionStatus &now = session->status();
        speeds()->add({float(now.downloadRate), float(now.uploadRate), float(now.payloadDownloadRate), float(now.payloadUploadRate)
            , float(now.ipOverheadDownloadRate), float(now.ipOverheadUploadRate), float(now.dhtDownloadRate), float(now.dhtUploadRate)
            , float(now.trackerDownloadRate), float(now.trackerUploadRate)});
    });
    m_measuring.start();

    if (session->isRestored())
        restored();
    else
        connect(session, &BitTorrent::Session::restored, this, &QbtEngine::restored);
}

QbtEngine::~QbtEngine()
{
    end();
}

void QbtEngine::end()
{
    if (!m_lock)
        return;
    m_measuring.stop();
    m_writing.stop();
    if (auto *session = BitTorrent::Session::instance())
    {
        session->disconnect(this);
        m_torrents->end();
    }
    m_fresh->stopMaking();
    m_host->end();
    delete std::exchange(m_finder, nullptr);
    delete std::exchange(m_feeds, nullptr);
    SearchPluginManager::freeInstance();
    Application::endRss();
    m_fresh->end();
    BitTorrent::Session::freeInstance();
    Net::ReverseResolution::freeInstance();
    Net::GeoIPManager::freeInstance();
    Net::DownloadManager::freeInstance();
    Net::ProxyConfigurationManager::freeInstance();
    delete std::exchange(m_host, nullptr); // it keeps settings and writes the log until here
    Preferences::freeInstance();
    SettingsStorage::freeInstance();
    Logger::freeInstance();
    Profile::freeInstance();
    m_lock.reset();
    if (!m_switchOff.isEmpty())
        Utils::OS::shutdownComputer(m_switchOff == u"reboot" ? ShutdownDialogAction::Reboot : ShutdownDialogAction::Shutdown);
}

void QbtEngine::restored()
{
    Net::GeoIPManager::initInstance();
    Net::ReverseResolution::initInstance();
    m_fresh->begin(m_host);
    connect(m_host, &Host::allDone, this, &Engine::allDone);
    connect(m_host, &Host::webProblem, this, [this](const QString &why) { emit failed(tr("The web interface does not work: %1").arg(why)); });
    Application::beginRss(m_host);
    Q_INIT_RESOURCE(searchengine); // the program that runs the plugins
    m_feeds = new QbtFeeds(this);
    m_finder = new QbtFinder(this);
    m_torrents->showNow();
    setReady();
}

bool QbtEngine::isPaused() const { return BitTorrent::Session::instance()->isPaused(); }

void QbtEngine::setPaused(const bool paused)
{
    paused ? BitTorrent::Session::instance()->pause() : BitTorrent::Session::instance()->resume();
}

bool QbtEngine::isSlow() const { return BitTorrent::Session::instance()->isAltGlobalSpeedLimitEnabled(); }

void QbtEngine::setSlow(const bool slow) { BitTorrent::Session::instance()->setAltGlobalSpeedLimitEnabled(slow); }

QString QbtEngine::freeSpace() const
{
    const qint64 free = BitTorrent::Session::instance()->freeDiskSpace();
    return free < 0 ? QString() : TorrentModel::bytes(free);
}

QString QbtEngine::ownAddress() const
{
    const auto *session = BitTorrent::Session::instance();
    QStringList addresses {session->lastExternalIPv4Address(), session->lastExternalIPv6Address()};
    addresses.removeAll(QString());
    return addresses.join(u", "_s);
}
