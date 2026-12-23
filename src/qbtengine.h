#pragma once

#include <memory>

#include <QHash>
#include <QLockFile>
#include <QTimer>

#include "engine.h"

class AddTorrentManager;

namespace BitTorrent
{
    class Torrent;
}

/** The engine of qBittorrent. It exists once in a program, as most of its parts do. */
class QbtEngine final : public Engine
{
    Q_OBJECT

public:
    /**
     * Keeps settings and unfinished torrents under a folder of its own, or in the usual places of the system
     * under the name of the program. Throws std::runtime_error when another program already uses them.
     */
    explicit QbtEngine(const QString &profile = {}, QObject *parent = nullptr);
    /** Saves the state of all torrents, which can take some seconds. */
    ~QbtEngine() override;

    void add(const QString &source) override;
    void startSelected() override;
    void stopSelected() override;
    void removeSelected(bool withFiles) override;

protected:
    QVariantList moreDetails(int id) const override;

private:
    void restored();
    void note(const BitTorrent::Torrent *torrent);
    void forget(const BitTorrent::Torrent *torrent);
    void showSoon();
    Torrent describe(const BitTorrent::Torrent *torrent, int id) const;
    QList<BitTorrent::Torrent *> selectedTorrents() const;

    std::unique_ptr<QLockFile> m_lock;
    AddTorrentManager *m_adding = nullptr;
    QHash<const BitTorrent::Torrent *, qsizetype> m_places; // in m_all
    QList<Torrent> m_all;
    QList<const BitTorrent::Torrent *> m_handles; // in the same order
    int m_nextId = 1;
    QTimer m_showing;
};
