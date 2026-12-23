#pragma once

#include <memory>
#include <stdexcept>

#include <functional>

#include <QHash>
#include <QLockFile>
#include <QTimer>

#include "engine.h"

class AddTorrentManager;

namespace BitTorrent
{
    class Torrent;
}

/** Another program has the same folder in use. */
struct AlreadyRunning : std::runtime_error
{
    explicit AlreadyRunning(const QString &folder) : std::runtime_error("already running"), folder(folder) {}

    QString folder;
};

/** The engine of qBittorrent. It exists once in a program, as most of its parts do. */
class QbtEngine final : public Engine
{
    Q_OBJECT

public:
    /**
     * Keeps settings and unfinished torrents under a folder of its own, or in the usual places of the system
     * under the name of the program. Throws AlreadyRunning when another program already uses them.
     */
    explicit QbtEngine(const QString &profile = {}, QObject *parent = nullptr);
    /** Saves the state of all torrents, which can take some seconds. */
    ~QbtEngine() override;

    /** Where the settings are. */
    QString folder() const { return m_folder; }

    void add(const QString &source, bool choose = false) override;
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
    QString putCategory(const QString &name, const QString &folder) override;
    QString categoryFolder(const QString &name) const override;
    void removeCategory(const QString &name) override;
    QString addTag(const QString &name) override;
    void removeTag(const QString &name) override;
    bool isPaused() const override;
    void setPaused(bool paused) override;
    bool isSlow() const override;
    void setSlow(bool slow) override;
    QVariantMap settings() const override;

protected:
    QVariantList moreDetails(int id) const override;
    QStringList categoryNames() const override;
    QStringList tagNames() const override;
    QString textOf(int id, const QString &what) const override;
    QString contentOf(int id) const override;
    QList<TorrentFile> filesOf(int id) const override;
    QList<TorrentFileState> fileStatesOf(int id) const override;
    void setFilePriority(int id, const QList<int> &files, int priority) override;
    QString apply(const QVariantMap &settings) override;

private:
    void restored();
    void note(const BitTorrent::Torrent *torrent);
    void forget(const BitTorrent::Torrent *torrent);
    void showSoon();
    Torrent describe(const BitTorrent::Torrent *torrent, int id) const;
    QList<BitTorrent::Torrent *> selectedTorrents() const;
    const BitTorrent::Torrent *find(int id) const;

    void changeSelected(const std::function<void (BitTorrent::Torrent *)> &change);

    QString m_folder;
    std::unique_ptr<QLockFile> m_lock;
    AddTorrentManager *m_adding = nullptr;
    QHash<const BitTorrent::Torrent *, qsizetype> m_places; // in m_all
    QList<Torrent> m_all;
    QList<const BitTorrent::Torrent *> m_handles; // in the same order
    int m_nextId = 1;
    QSet<QString> m_choosing; // sources whose files are to be chosen
    QTimer m_showing;
};
