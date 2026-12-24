#pragma once

#include <memory>
#include <stdexcept>

#include <functional>

#include <QHash>
#include <QLockFile>
#include <QTimer>

#include "engine.h"

class Adder;
class Host;
class QProcess;

namespace BitTorrent
{
    class Torrent;
    class TorrentInfo;
}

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

    void add(const QString &source, const QVariantMap &options = {}) override;
    void look(const QString &source) override;
    QString addLooked(const QVariantMap &options) override;
    void dropLooked() override;
    QVariantMap usualOptions() const override;
    QVariantMap foldersOf(const QString &category, bool managed) const override;
    QVariantMap limitsOfSelected() const override;
    QString setLimits(const QVariantMap &limits) override;
    QString renameFile(int row, const QString &name) override;
    QVariantList watched() const override;
    QString watch(const QString &path, const QVariantMap &options) override;
    void unwatch(const QString &path) override;
    void make(const QVariantMap &job) override;
    void stopMaking() override;
    int piecesOf(const QVariantMap &job) const override;
    Feeds *feeds() const override { return m_feeds; }
    Finder *finder() const override { return m_finder; }
    QVariantList journal(const QString &kind) const override;
    QVariantList statistics() const override;
    QString madeOf() const override;
    QVariantMap connection() const override;
    void finishWith(const QString &action) override;
    void end() override;
    void mergeTrackers() override;
    void addInside(int id) override;
    QVariantMap otherProgram(const QString &folder) const override;
    QString takeOver(const QVariantMap &wanted) override;
    bool isLocked() const override;
    bool hasPassword() const override;
    void setPassword(const QString &password) override;
    void lock() override;
    bool unlock(const QString &password) override;
    QString freeSpace() const override;
    QString ownAddress() const override;
    void startSelected() override;
    void stopSelected() override;
    void removeSelected(bool withFiles) override;
    void act(Engine::Action action) override;
    QVariantMap optionsOfSelected() const override;
    void setOption(const QString &name, bool on) override;
    void rename(const QString &name) override;
    void moveTo(const QString &folder) override;
    void setCategory(const QString &name) override;
    void setTag(const QString &name, bool on) override;
    void exportTo(const QString &folder) override;
    QString putCategory(const QString &name, const QVariantMap &options) override;
    QVariantMap categoryOptions(const QString &name) const override;
    void removeCategory(const QString &name) override;
    QString addTag(const QString &name) override;
    void removeTag(const QString &name) override;
    QString addLines(const QString &kind, const QString &text) override;
    void removeLines(const QString &kind, const QStringList &ids) override;
    void askTrackers(const QStringList &ids) override;
    QString trackersText() const override;
    QString setTrackersText(const QString &text) override;
    bool isPaused() const override;
    void setPaused(bool paused) override;
    bool isSlow() const override;
    void setSlow(bool slow) override;

protected:
    QVariantMap moreDetails(int id) const override;
    void askFor(int id, const QString &kind) override;
    QStringList categoryNames() const override;
    QStringList tagNames() const override;
    QString textOf(int id, const QString &what) const override;
    QString contentOf(int id) const override;
    QString placeOf(int id, const QString &path) const override;
    QList<TorrentFile> filesOf(int id) const override;
    QList<TorrentFileState> fileStatesOf(int id) const override;
    void setNewPriority(const QList<int> &files, int priority) override;
    void setFilePriority(int id, const QList<int> &files, int priority) override;
    QList<Setting> settingList() const override;
    QString apply(const QList<Setting> &changed, const QVariantMap &values) override;

private:
    struct Draft;
    void restored();
    void note(const BitTorrent::Torrent *torrent);
    void forget(const BitTorrent::Torrent *torrent);
    void showSoon();
    void noteTrackers(const BitTorrent::Torrent *torrent);
    static void lookAtTrackers(const BitTorrent::Torrent *torrent, Torrent &result);
    Torrent describe(const BitTorrent::Torrent *torrent, const Torrent &before) const;
    QVariantList trackerLines(const BitTorrent::Torrent *torrent) const;
    BitTorrent::Torrent *current() const;
    QList<BitTorrent::Torrent *> selectedTorrents() const;
    const BitTorrent::Torrent *find(int id) const;

    void stopAsking(const std::shared_ptr<Draft> &draft, const std::function<void ()> &then = {});
    /** False when it has been tried often enough. */
    bool tryAgain(const QString &source);
    void tellDraft();
    void tellDraftFiles();
    void metadataCame(const BitTorrent::TorrentInfo &info);
    void makeOnce(const QVariantMap &job, int tries);
    void changeSelected(const std::function<void (BitTorrent::Torrent *)> &change);

    QString m_folder;
    std::unique_ptr<QLockFile> m_lock;
    QString m_switchOff; // shutdown or reboot, once all is written
    Adder *m_adding = nullptr;
    Host *m_host = nullptr;
    QTimer m_writing;
    Feeds *m_feeds = nullptr;
    std::shared_ptr<Draft> m_second; // of a torrent that is here already
    Finder *m_finder = nullptr;
    QHash<const BitTorrent::Torrent *, qsizetype> m_places; // in m_all
    QList<Torrent> m_all;
    QList<const BitTorrent::Torrent *> m_handles; // in the same order
    int m_nextId = 1;
    std::shared_ptr<Draft> m_draft;
    QHash<QString, std::pair<int, std::function<void ()>>> m_again; // by source: how often still, and what
    QProcess *m_maker = nullptr;
    QTimer m_showing;
    QTimer m_measuring;
};
