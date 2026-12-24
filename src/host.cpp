#include "host.h"

#include <QtSystemDetection>
#ifdef Q_OS_WIN
#include <memory>
#include <windows.h>
#include <shellapi.h>
#endif

#include <QDateTime>
#include <QHostAddress>
#include <QProcess>
#include <QRegularExpression>

#include <algorithm>
#include <optional>
#include <utility>

#include "app/filelogger.h"
#include "base/bittorrent/infohash.h"
#include "base/bittorrent/session.h"
#include "base/bittorrent/torrent.h"
#include "base/logger.h"
#include "base/net/smtpclient.h"
#include "base/preferences.h"
#include "base/rss/rss_autodownloader.h"
#include "base/rss/rss_session.h"
#include "base/tagset.h"
#include "base/utils/misc.h"
#include "base/utils/os.h"
#include "base/utils/string.h"
#if defined(Q_OS_WIN)
#include "gui/powermanagement/inhibitorwindows.h"
using SystemInhibitor = InhibitorWindows;
#elif defined(Q_OS_MACOS)
#include "gui/powermanagement/inhibitormacos.h"
using SystemInhibitor = InhibitorMacOS;
#elif defined(QBT_USES_DBUS)
#include "gui/powermanagement/inhibitordbus.h"
using SystemInhibitor = InhibitorDBus;
#else
#include "gui/powermanagement/inhibitor.h"
using SystemInhibitor = Inhibitor;
#endif
#include "webui/webui.h"

using namespace Qt::Literals;

void Application::beginRss(IApplication *host)
{
    new RSS::Session;
    new RSS::AutoDownloader(host);
}

void Application::endRss()
{
    delete RSS::AutoDownloader::instance();
    delete RSS::Session::instance();
}

Host::Host(QObject *parent)
    : QObject(parent)
    , m_launched {QDateTime::currentSecsSinceEpoch()}
    , m_inhibitor {new SystemInhibitor}
{
    if (isFileLoggerEnabled())
        openLog();
    limitMemory();
    lowerPriority();
}

Host::~Host()
{
    end();
    delete m_logger;
}

void Host::end()
{
    m_waking.stop();
    disconnect(Preferences::instance(), nullptr, this, nullptr);
    if (std::exchange(m_awake, false))
        m_inhibitor->requestIdle();
    // The web interface asks the engine until its very end.
    delete std::exchange(m_web, nullptr);
}

void Host::begin(AddTorrentManager *adding)
{
    m_adding = adding;
    const auto *session = BitTorrent::Session::instance();
    connect(session, &BitTorrent::Session::torrentAdded, this, [this](const BitTorrent::Torrent *torrent)
    {
        if (const auto *preferences = Preferences::instance(); preferences->isAutoRunOnTorrentAddedEnabled())
            run(preferences->getAutoRunOnTorrentAddedProgram().trimmed(), torrent);
    });
    connect(session, &BitTorrent::Session::torrentFinished, this, &Host::finished);
    connect(session, &BitTorrent::Session::allTorrentsFinished, this, &Host::allFinished);

    m_waking.setInterval(30'000);
    connect(&m_waking, &QTimer::timeout, this, &Host::stayAwake);
    connect(Preferences::instance(), &Preferences::changed, this, &Host::stayAwake);
    m_waking.start();
    stayAwake();

    // Does nothing before it is turned on in the settings.
    Q_INIT_RESOURCE(webui); // its pages
    m_web = new WebUI(this);
    connect(m_web, &WebUI::error, this, &Host::webProblem);
    if (m_web->isErrored())
        QTimer::singleShot(0, this, [this] { emit webProblem(m_web->errorMessage()); });
}

QString Host::webAddress() const
{
    if (!m_web || !m_web->isEnabled() || m_web->isErrored())
        return {};
    const QHostAddress address = m_web->hostAddress();
    const bool any = address.isEqual(QHostAddress::Any, QHostAddress::ConvertUnspecifiedAddress);
    return u"%1://%2:%3"_s.arg(m_web->isHttps() ? u"https"_s : u"http"_s, any ? u"localhost"_s : address.toString(), QString::number(m_web->port()));
}

void Host::openLog()
{
    m_logger = new FileLogger(fileLoggerPath(), isFileLoggerBackup(), fileLoggerMaxSize(), isFileLoggerDeleteOld(), fileLoggerAge()
        , static_cast<FileLogger::FileLogAgeType>(fileLoggerAgeType()));
}

void Host::setFileLoggerEnabled(const bool value)
{
    if (value && !m_logger)
        openLog();
    else if (!value)
        delete std::exchange(m_logger, nullptr);
    m_log = value;
}

void Host::setFileLoggerPath(const Path &path)
{
    if (m_logger)
        m_logger->setPath(path);
    m_logPath = path;
}

void Host::setFileLoggerBackup(const bool value)
{
    if (m_logger)
        m_logger->setBackup(value);
    m_logBackup = value;
}

void Host::setFileLoggerDeleteOld(const bool value)
{
    if (value && m_logger)
        m_logger->deleteOld(fileLoggerAge(), static_cast<FileLogger::FileLogAgeType>(fileLoggerAgeType()));
    m_logDeleteOld = value;
}

void Host::setFileLoggerMaxSize(const int bytes)
{
    if (m_logger)
        m_logger->setMaxSize(bytes);
    m_logSize = bytes;
}

void Host::setMemoryWorkingSetLimit(const int size)
{
    m_memoryLimit = size;
    limitMemory();
}

void Host::limitMemory() const
{
#ifdef Q_OS_WIN
    const SIZE_T most = SIZE_T(memoryWorkingSetLimit()) * 1024 * 1024;
    if (!::SetProcessWorkingSetSizeEx(::GetCurrentProcess(), std::min<SIZE_T>(64 * 1024 * 1024, most / 2), most, QUOTA_LIMITS_HARDWS_MAX_ENABLE))
        LogMsg(tr("Could not limit the memory: error %1").arg(::GetLastError()), Log::WARNING);
#endif
}

#ifdef Q_OS_WIN
void Host::setProcessMemoryPriority(const MemoryPriority priority)
{
    m_memoryPriority = priority;
    lowerPriority();
}
#endif

void Host::lowerPriority() const
{
#ifdef Q_OS_WIN
    // The names of Windows count the other way round, from 5 as normal to 1 as very low.
    MEMORY_PRIORITY_INFORMATION information {};
    information.MemoryPriority = ULONG(5 - int(processMemoryPriority()));
    ::SetProcessInformation(::GetCurrentProcess(), ProcessMemoryPriority, &information, sizeof(information));
    // The window stays quick, whatever holds for the rest.
    information.MemoryPriority = 5;
    ::SetThreadInformation(::GetCurrentThread(), ThreadMemoryPriority, &information, sizeof(information));
#endif
}

void Host::sendTestEmail()
{
    const auto *preferences = Preferences::instance();
    Net::SMTPClient::sendMail(preferences->getMailNotificationSender(), preferences->getMailNotificationEmail(), tr("A trial"), tr("Letters about finished torrents will come like this one."), this);
}

void Host::finished(const BitTorrent::Torrent *torrent)
{
    const auto *preferences = Preferences::instance();
    if (preferences->isAutoRunOnTorrentFinishedEnabled())
        run(preferences->getAutoRunOnTorrentFinishedProgram().trimmed(), torrent);
    if (preferences->isMailNotificationEnabled())
    {
        const QString text = tr("Name: %1").arg(torrent->name()) + u'\n' + tr("Size: %1").arg(Utils::Misc::friendlyUnit(torrent->wantedSize())) + u'\n'
            + tr("Folder: %1").arg(torrent->savePath().toString()) + u'\n' + tr("Time: %1").arg(Utils::Misc::userFriendlyDuration(torrent->activeTime())) + u'\n';
        Net::SMTPClient::sendMail(preferences->getMailNotificationSender(), preferences->getMailNotificationEmail(), tr("Finished: %1").arg(torrent->name()), text, this);
    }
    if (preferences->isRecursiveDownloadEnabled())
    {
        const PathList files = torrent->filePaths();
        if (std::ranges::any_of(files, [](const Path &file) { return file.hasExtension(u".torrent"_s); }))
            emit moreInside(torrent);
    }
}

void Host::allFinished()
{
    auto *preferences = Preferences::instance();
    const QString action = preferences->suspendWhenDownloadsComplete() ? u"suspend"_s : preferences->hibernateWhenDownloadsComplete() ? u"hibernate"_s
        : preferences->shutdownWhenDownloadsComplete() ? u"shutdown"_s : preferences->rebootWhenDownloadsComplete() ? u"reboot"_s
        : preferences->shutdownqBTWhenDownloadsComplete() ? u"exit"_s : QString();
    if (!action.isEmpty())
        emit allDone(action);
}

void Host::stayAwake()
{
    const auto *preferences = Preferences::instance();
    bool busy = false;
    if (preferences->preventFromSuspendWhenDownloading() || preferences->preventFromSuspendWhenSeeding())
    {
        for (const BitTorrent::Torrent *torrent : BitTorrent::Session::instance()->torrents())
        {
            if ((preferences->preventFromSuspendWhenDownloading() && !torrent->isFinished() && !torrent->isStopped() && !torrent->isErrored() && torrent->hasMetadata())
                || (preferences->preventFromSuspendWhenSeeding() && torrent->isFinished() && !torrent->isStopped()))
            {
                busy = true;
                break;
            }
        }
    }
    if (busy != m_awake && (busy ? m_inhibitor->requestBusy() : m_inhibitor->requestIdle()))
        m_awake = busy;
}

// The names of torrents come from strangers: the command is split first and filled after, and no shell ever sees it.
void Host::run(const QString &command, const BitTorrent::Torrent *torrent) const
{
    const auto filled = [torrent](QString text)
    {
        for (qsizetype i = text.size() - 2; i >= 0; --i)
        {
            if (text[i] != u'%')
                continue;
            const auto with = [&]() -> std::optional<QString>
            {
                switch (text[i + 1].unicode())
                {
                case u'C': return QString::number(torrent->filesCount());
                case u'D': return torrent->savePath().toString();
                case u'F': return torrent->contentPath().toString();
                case u'G': return Utils::String::joinIntoString(torrent->tags(), u","_s);
                case u'I': return torrent->infoHash().v1().isValid() ? torrent->infoHash().v1().toString() : u"-"_s;
                case u'J': return torrent->infoHash().v2().isValid() ? torrent->infoHash().v2().toString() : u"-"_s;
                case u'K': return torrent->id().toString();
                case u'L': return torrent->category();
                case u'M': return torrent->comment();
                case u'N': return torrent->name();
                case u'R': return torrent->rootPath().toString();
                case u'T': return torrent->currentTracker();
                case u'Z': return QString::number(torrent->totalSize());
                default: return std::nullopt;
                }
            }();
            if (with)
                text.replace(i, 2, *with);
            --i; // so that "%%N" stays what it is
        }
        return text;
    };

    QStringList parts = Utils::String::splitCommand(command);
    QStringList given; // the same, not filled
    for (QString &part : parts)
    {
        if (part.size() > 1 && part.startsWith(u'"') && part.endsWith(u'"'))
            part = part.sliced(1, part.size() - 2);
        given.append(part);
        part = filled(part);
    }
    if (parts.isEmpty())
        return;
#ifdef Q_OS_WIN
    // Except for batch files: Windows gives them to cmd.exe, which would take parts of a name for commands.
    static const QRegularExpression batch {uR"((\.(bat|cmd)|(^|[\\/])cmd(\.exe)?)$)"_s, QRegularExpression::CaseInsensitiveOption};
    static const QRegularExpression commands {uR"(["&|<>^%!\r\n])"_s};
    if (parts.first().contains(batch) && std::ranges::any_of(given, [&](const QString &part) { return part != filled(part) && filled(part).contains(commands); }))
    {
        LogMsg(tr("Not started for \"%1\": its name or folder has characters that a batch file would take for commands").arg(torrent->name()), Log::WARNING);
        return;
    }
#endif
    QProcess process;
    process.setProgram(parts.takeFirst());
    process.setArguments(parts);
#ifdef Q_OS_WIN
    process.setCreateProcessArgumentsModifier([](QProcess::CreateProcessArguments *arguments)
    {
        const bool console = Preferences::instance()->isAutoRunConsoleEnabled();
        arguments->flags &= ~DWORD(console ? (CREATE_NO_WINDOW | DETACHED_PROCESS) : (CREATE_NEW_CONSOLE | DETACHED_PROCESS));
        arguments->flags |= console ? CREATE_NEW_CONSOLE : CREATE_NO_WINDOW;
    });
#else
    process.setUnixProcessParameters(QProcess::UnixProcessFlag::CloseFileDescriptors);
#endif
    if (process.startDetached())
        LogMsg(tr("Started for \"%1\": %2").arg(torrent->name(), filled(command)));
    else
        LogMsg(tr("Could not start for \"%1\": %2").arg(torrent->name(), filled(command)), Log::WARNING);
}
