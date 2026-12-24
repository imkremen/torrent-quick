#pragma once

#include <memory>
#include <stdexcept>

#include <QLockFile>
#include <QTimer>

#include "engine.h"

class Host;
class QbtAdding;
class QbtList;

/** Another program has the same folder in use. */
struct AlreadyRunning : std::runtime_error
{
    AlreadyRunning(const QString &folder, const QString &computer) : std::runtime_error("already running"), folder(folder), computer(computer) {}

    QString folder;
    /** The name of another computer, on which it ran or still runs: from here nobody can know. Empty for this one. */
    QString computer;
};

/** The engine of qBittorrent. It exists once in a program, as most of its parts do. */
class QbtEngine final : public Engine
{
    Q_OBJECT

public:
    /**
     * Keeps settings and unfinished torrents under a folder of its own, or in the usual places of the system
     * under the name of the program. Throws AlreadyRunning when another program already uses them,
     * and other std::runtime_error when they cannot be used at all.
     */
    explicit QbtEngine(const QString &profile = {}, const QString &configuration = {}, QObject *parent = nullptr);
    ~QbtEngine() override;

    /** What keeps others from the same folder. */
    static QString lockOf(const QString &folder) { return folder + QStringLiteral("/lock"); }

    /** Where the settings are. */
    QString folder() const { return m_folder; }
    /** The same before there is an engine. */
    static QString folderOf(const QString &profile, const QString &configuration);

    Feeds *feeds() const override { return m_feeds; }
    Finder *finder() const override { return m_finder; }
    QVariantList journal(const QString &kind) const override;
    QVariantList statistics() const override;
    QString madeOf() const override;
    QVariantMap connection() const override;
    void finishWith(const QString &action) override;
    void end() override;
    QVariantMap otherProgram(const QString &folder) const override;
    QString takeOver(const QVariantMap &wanted) override;
    bool isLocked() const override;
    bool hasPassword() const override;
    void setPassword(const QString &password) override;
    void lock() override;
    bool unlock(const QString &password) override;
    QString freeSpace() const override;
    QString ownAddress() const override;
    bool isPaused() const override;
    void setPaused(bool paused) override;
    bool isSlow() const override;
    void setSlow(bool slow) override;

protected:
    QList<Setting> settingList() const override;
    QString apply(const QList<Setting> &changed, const QVariantMap &values) override;

private:
    QbtEngine(QbtList *torrents, const QString &profile, const QString &configuration, QObject *parent);
    void restored();

    // The parts that Engine keeps, as what they really are.
    QbtList *const m_torrents;
    QbtAdding *const m_fresh;
    QString m_folder;
    std::unique_ptr<QLockFile> m_lock;
    QString m_switchOff; // shutdown or reboot, once all is written
    Host *m_host = nullptr;
    QTimer m_writing;
    Feeds *m_feeds = nullptr;
    Finder *m_finder = nullptr;
    QTimer m_measuring;
};
