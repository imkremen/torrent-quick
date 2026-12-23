#pragma once

#include <memory>

#include <QObject>
#include <QTimer>

#include "base/interfaces/iapplication.h"
#include "base/path.h"
#include "base/settingvalue.h"

namespace BitTorrent
{
    class Torrent;
}

class FileLogger;
class Inhibitor;

/** The engine lets only a class of this name make its RSS parts, which then find themselves by instance(). */
class Application
{
public:
    static void beginRss(IApplication *host);
    static void endRss();
};

/**
 * What qBittorrent keeps in its Application class and not in its engine: the log in a file, programs and letters for
 * finished torrents, limits of the process, keeping the computer awake, and the web interface.
 */
class Host final : public QObject, public IApplication
{
    Q_OBJECT

public:
    explicit Host(QObject *parent = nullptr);
    ~Host() override;

    /** Once the session has its torrents. */
    void begin(AddTorrentManager *adding);
    /** Before the session goes. */
    void end();
    QString webAddress() const;

    QString instanceName() const override { return m_instanceName.get({}); }
    void setInstanceName(const QString &name) override { m_instanceName = name; }
    bool loadTranslation(const QString &) override { return true; }
    qint64 launchTimeSecsSinceEpoch() const override { return m_launched; }

    bool isFileLoggerEnabled() const override { return m_log.get(true); }
    void setFileLoggerEnabled(bool value) override;
    Path fileLoggerPath() const override { return m_logPath.get(Path(QStringLiteral("logs"))); }
    void setFileLoggerPath(const Path &path) override;
    bool isFileLoggerBackup() const override { return m_logBackup.get(true); }
    void setFileLoggerBackup(bool value) override;
    bool isFileLoggerDeleteOld() const override { return m_logDeleteOld.get(true); }
    void setFileLoggerDeleteOld(bool value) override;
    int fileLoggerMaxSize() const override { return m_logSize.get(65 * 1024); }
    void setFileLoggerMaxSize(int bytes) override;
    int fileLoggerAge() const override { return m_logAge.get(1); }
    void setFileLoggerAge(int value) override { m_logAge = value; }
    int fileLoggerAgeType() const override { return m_logAgeType.get(1); }
    void setFileLoggerAgeType(int value) override { m_logAgeType = value; }

    int memoryWorkingSetLimit() const override { return m_memoryLimit.get(512); }
    void setMemoryWorkingSetLimit(int size) override;
#ifdef Q_OS_WIN
    MemoryPriority processMemoryPriority() const override { return m_memoryPriority.get(MemoryPriority::BelowNormal); }
    void setProcessMemoryPriority(MemoryPriority priority) override;
#endif
    void sendTestEmail() override;
    AddTorrentManager *addTorrentManager() const override { return m_adding; }
    WebUI *webUI() const override { return m_web; }

signals:
    /** Everything has been downloaded, and something is to be done now: exit, suspend, hibernate, shutdown or reboot. */
    void allDone(const QString &action);
    /** A finished torrent holds torrent files. */
    void moreInside(const BitTorrent::Torrent *torrent);
    void webProblem(const QString &why);

private:
    void openLog();
    void limitMemory() const;
    void lowerPriority() const;
    void finished(const BitTorrent::Torrent *torrent);
    void allFinished();
    void run(const QString &command, const BitTorrent::Torrent *torrent) const;
    void stayAwake();

    qint64 m_launched = 0;
    AddTorrentManager *m_adding = nullptr;
    WebUI *m_web = nullptr;
    FileLogger *m_logger = nullptr;
    std::unique_ptr<Inhibitor> m_inhibitor;
    bool m_awake = false;
    QTimer m_waking;

    // Under the names qBittorrent uses.
    SettingValue<QString> m_instanceName {QStringLiteral("Application/InstanceName")};
    SettingValue<bool> m_log {QStringLiteral("Application/FileLogger/Enabled")};
    SettingValue<Path> m_logPath {QStringLiteral("Application/FileLogger/Path")};
    SettingValue<bool> m_logBackup {QStringLiteral("Application/FileLogger/Backup")};
    SettingValue<bool> m_logDeleteOld {QStringLiteral("Application/FileLogger/DeleteOld")};
    SettingValue<int> m_logSize {QStringLiteral("Application/FileLogger/MaxSizeBytes")};
    SettingValue<int> m_logAge {QStringLiteral("Application/FileLogger/Age")};
    SettingValue<int> m_logAgeType {QStringLiteral("Application/FileLogger/AgeType")};
    SettingValue<int> m_memoryLimit {QStringLiteral("Application/MemoryWorkingSetLimit")};
#ifdef Q_OS_WIN
    SettingValue<MemoryPriority> m_memoryPriority {QStringLiteral("Application/ProcessMemoryPriority")};
#endif
};
