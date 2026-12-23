#include "desktop.h"

#include "languages.h"

#include <QCoreApplication>
#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QProcess>
#include <QSaveFile>
#include <QSettings>
#include <QStandardPaths>
#include <QUrl>

#ifdef Q_OS_WIN
#include <windows.h>
#include <shlobj.h>
#endif

using namespace Qt::Literals;

Desktop::Desktop(const QString &program, const QString &root, QObject *parent)
    : QObject(parent)
    , m_program(program.isEmpty() ? QCoreApplication::applicationFilePath() : program)
    , m_root(root)
{
}

QVariantList Desktop::lines() const
{
    QVariantList lines;
    [[maybe_unused]] const auto add = [&](const QString &key, const QString &name, const QString &kind, const QVariant &value, const QString &hint)
    {
        lines.append(QVariantMap {{u"key"_s, key}, {u"name"_s, name}, {u"kind"_s, kind}, {u"value"_s, value}, {u"hint"_s, hint}});
    };
#if defined(Q_OS_WIN) || (defined(Q_OS_UNIX) && !defined(Q_OS_MACOS))
    add(u"startsAlone"_s, tr("Start together with the computer"), u"switch"_s, startsAlone(), {});
#endif
#ifdef Q_OS_WIN
    add(u"opensTorrents"_s, tr("Offer this program for torrent files and magnet links"), u"switch"_s, opensTorrents(), tr("Windows asks which program to use when one is opened"));
    add(u"chooseDefault"_s, tr("Choose it in Windows…"), u"action"_s, {}, {});
#elif defined(Q_OS_UNIX) && !defined(Q_OS_MACOS)
    add(u"opensTorrents"_s, tr("Open torrent files and magnet links with this program"), u"switch"_s, opensTorrents(), {});
#endif
    return lines;
}

QVariantList Desktop::languages() const { return Languages::all(); }

QString Desktop::change(const QString &key, const QVariant &value)
{
    bool done = true;
    if (key == u"startsAlone")
        done = setStartsAlone(value.toBool());
    else if (key == u"opensTorrents")
        done = setOpensTorrents(value.toBool());
#ifdef Q_OS_WIN
    else if (key == u"chooseDefault")
        QDesktopServices::openUrl(QUrl(u"ms-settings:defaultapps?registeredAppUser=TorrentQuick"_s));
#endif
    return done ? QString() : tr("The system did not let this be changed");
}

#ifdef Q_OS_WIN

namespace
{
    const QString runName = u"TorrentQuick"_s;
}

bool Desktop::startsAlone() const
{
    return QSettings((m_root.isEmpty() ? u"HKEY_CURRENT_USER"_s : m_root) + uR"(\Software\Microsoft\Windows\CurrentVersion\Run)"_s, QSettings::NativeFormat).contains(runName);
}

bool Desktop::setStartsAlone(const bool on)
{
    QSettings run {(m_root.isEmpty() ? u"HKEY_CURRENT_USER"_s : m_root) + uR"(\Software\Microsoft\Windows\CurrentVersion\Run)"_s, QSettings::NativeFormat};
    if (on)
        run.setValue(runName, u"\"%1\" --hidden"_s.arg(QDir::toNativeSeparators(m_program)));
    else
        run.remove(runName);
    run.sync();
    return run.status() == QSettings::NoError;
}

bool Desktop::opensTorrents() const
{
    const QSettings own {(m_root.isEmpty() ? u"HKEY_CURRENT_USER"_s : m_root) + uR"(\Software\Classes\TorrentQuick.File\shell\open\command)"_s, QSettings::NativeFormat};
    return own.value(u"."_s).toString().contains(QDir::toNativeSeparators(m_program), Qt::CaseInsensitive);
}

bool Desktop::setOpensTorrents(const bool on)
{
    QSettings software {(m_root.isEmpty() ? u"HKEY_CURRENT_USER"_s : m_root) + uR"(\Software)"_s, QSettings::NativeFormat};
    const QString program = QDir::toNativeSeparators(m_program);
    if (on)
    {
        const QString command = u"\"%1\" \"%2\""_s.arg(program, u"%1"_s);
        const QString icon = u"\"%1\",0"_s.arg(program);
        for (const auto &[kind, name] : {std::pair {u"TorrentQuick.File"_s, u"Torrent file"_s}, std::pair {u"TorrentQuick.Magnet"_s, u"Magnet link"_s}})
        {
            const QString place = u"Classes/%1/"_s.arg(kind);
            software.setValue(place + u"."_s, name);
            software.setValue(place + u"DefaultIcon/."_s, icon);
            software.setValue(place + u"shell/open/command/."_s, command);
        }
        software.setValue(u"Classes/TorrentQuick.Magnet/URL Protocol"_s, QString());
        // Only offered: what the user has chosen stays.
        software.setValue(u"Classes/.torrent/OpenWithProgids/TorrentQuick.File"_s, QString());
        software.setValue(u"TorrentQuick/Capabilities/ApplicationName"_s, u"Torrents"_s);
        software.setValue(u"TorrentQuick/Capabilities/ApplicationDescription"_s, u"A torrent client"_s);
        software.setValue(u"TorrentQuick/Capabilities/ApplicationIcon"_s, icon);
        software.setValue(u"TorrentQuick/Capabilities/FileAssociations/.torrent"_s, u"TorrentQuick.File"_s);
        software.setValue(u"TorrentQuick/Capabilities/UrlAssociations/magnet"_s, u"TorrentQuick.Magnet"_s);
        software.setValue(u"RegisteredApplications/TorrentQuick"_s, uR"(Software\TorrentQuick\Capabilities)"_s);
    }
    else
    {
        for (const QString &key : {u"Classes/TorrentQuick.File"_s, u"Classes/TorrentQuick.Magnet"_s, u"Classes/.torrent/OpenWithProgids/TorrentQuick.File"_s, u"TorrentQuick/Capabilities"_s, u"RegisteredApplications/TorrentQuick"_s})
            software.remove(key);
    }
    software.sync();
    if (m_root.isEmpty())
        ::SHChangeNotify(SHCNE_ASSOCCHANGED, SHCNF_IDLIST, nullptr, nullptr);
    return software.status() == QSettings::NoError;
}

#elif defined(Q_OS_UNIX) && !defined(Q_OS_MACOS)

namespace
{
    const QString fileName = u"torrent-quick.desktop"_s;

    bool write(const QString &path, const QString &program, const QString &arguments)
    {
        QDir().mkpath(QFileInfo(path).path());
        // A field code needs no quotes; the path is quoted as the rules for these files say.
        QString quoted = program;
        for (const QChar sign : {u'\\', u'"', u'`', u'$'})
            quoted.replace(sign, u'\\' + QString(sign));
        quoted.replace(u'\\', u"\\\\"_s).replace(u'%', u"%%"_s);
        QSaveFile file {path};
        return file.open(QIODevice::WriteOnly) && file.write(u"[Desktop Entry]\nType=Application\nName=Torrents\nComment=A torrent client\nExec=\"%1\" %2\nIcon=torrent-quick\nTerminal=false\nCategories=Network;FileTransfer;P2P;Qt;\nMimeType=application/x-bittorrent;x-scheme-handler/magnet;\nStartupWMClass=torrent-quick\n"_s
            .arg(quoted, arguments).toUtf8()) > 0 && file.commit();
    }

    QString startPlace(const QString &root)
    {
        return (root.isEmpty() ? QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) : root) + u"/autostart/"_s + fileName;
    }

    /** What the user has chosen for a kind of file, and all else in that list. */
    QString listPlace(const QString &root)
    {
        return (root.isEmpty() ? QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) : root) + u"/mimeapps.list"_s;
    }

    const QStringList kinds {u"application/x-bittorrent"_s, u"x-scheme-handler/magnet"_s};

    QStringList linesOf(const QString &path)
    {
        QFile file {path};
        return file.open(QIODevice::ReadOnly) ? QString::fromUtf8(file.readAll()).split(u'\n') : QStringList();
    }
}

bool Desktop::startsAlone() const
{
    return QFile::exists(startPlace(m_root));
}

bool Desktop::setStartsAlone(const bool on)
{
    const QString place = startPlace(m_root);
    return on ? write(place, m_program, u"--hidden"_s) : !QFile::exists(place) || QFile::remove(place);
}

bool Desktop::opensTorrents() const
{
    bool inside = false;
    int found = 0;
    for (const QString &line : linesOf(listPlace(m_root)))
    {
        if (line.startsWith(u'['))
            inside = line.trimmed() == u"[Default Applications]";
        else if (inside && kinds.contains(line.section(u'=', 0, 0).trimmed()) && line.section(u'=', 1).section(u';', 0, 0).trimmed() == fileName)
            ++found;
    }
    return found == kinds.size();
}

bool Desktop::setOpensTorrents(const bool on)
{
    const QString applications = (m_root.isEmpty() ? QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) : m_root) + u"/applications/"_s + fileName;
    // One that came with a package is found without ours.
    const bool installed = m_root.isEmpty() && QStandardPaths::locateAll(QStandardPaths::ApplicationsLocation, fileName).size() > int(QFile::exists(applications));
    if (on && !installed && !write(applications, m_program, u"%U"_s))
        return false;

    QStringList lines = linesOf(listPlace(m_root));
    bool inside = false;
    qsizetype heading = -1;
    for (qsizetype at = 0; at < lines.size(); ++at)
    {
        if (lines.at(at).startsWith(u'['))
        {
            inside = lines.at(at).trimmed() == u"[Default Applications]";
            if (inside)
                heading = at;
        }
        else if (inside && kinds.contains(lines.at(at).section(u'=', 0, 0).trimmed()))
        {
            if (on || lines.at(at).contains(fileName))
                lines.removeAt(at--);
        }
    }
    if (on)
    {
        if (heading < 0)
        {
            while (!lines.isEmpty() && lines.last().trimmed().isEmpty())
                lines.removeLast();
            lines.append(u"[Default Applications]"_s);
            heading = lines.size() - 1;
            lines.append(QString());
        }
        for (const QString &kind : kinds)
            lines.insert(heading + 1, u"%1=%2"_s.arg(kind, fileName));
    }
    QDir().mkpath(QFileInfo(listPlace(m_root)).path());
    QSaveFile file {listPlace(m_root)};
    return file.open(QIODevice::WriteOnly) && file.write(lines.join(u'\n').toUtf8()) >= 0 && file.commit();
}

#else

bool Desktop::startsAlone() const { return false; }
bool Desktop::setStartsAlone(bool) { return true; }
bool Desktop::opensTorrents() const { return false; }
bool Desktop::setOpensTorrents(bool) { return true; }

#endif
