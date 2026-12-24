#pragma once

#include <functional>

#include <QHash>
#include <QTimer>

#include "torrentlist.h"

namespace BitTorrent
{
    class Torrent;
}

/** The torrents of the session of qBittorrent's engine. */
class QbtList final : public TorrentList
{
    Q_OBJECT

public:
    using TorrentList::TorrentList;

    /** Once the session is there. */
    void begin();
    /** Shows what has come so far, at once. */
    void showNow() { show(m_all); }
    void showSoon();
    /** Before the session goes. */
    void end();
    const BitTorrent::Torrent *find(int id) const;
    int idOf(const BitTorrent::Torrent *torrent);

    void startSelected() override;
    void stopSelected() override;
    void removeSelected(bool withFiles) override;
    void act(TorrentList::Action action) override;
    QVariantMap optionsOfSelected() const override;
    void setOption(const QString &name, bool on) override;
    QVariantMap limitsOfSelected() const override;
    QString setLimits(const QVariantMap &limits) override;
    void moveTo(const QString &folder) override;
    void setCategory(const QString &name) override;
    void setTag(const QString &name, bool on) override;
    void exportTo(const QString &folder) override;
    QString addLines(const QString &kind, const QString &text) override;
    void rename(const QString &name) override;
    QString renameFile(int row, const QString &name) override;
    void removeLines(const QString &kind, const QStringList &ids) override;
    void askTrackers(const QStringList &ids) override;
    QString trackersText() const override;
    QString setTrackersText(const QString &text) override;
    QString putCategory(const QString &name, const QVariantMap &options) override;
    QVariantMap categoryOptions(const QString &name) const override;
    void removeCategory(const QString &name) override;
    QString addTag(const QString &name) override;
    void removeTag(const QString &name) override;

protected:
    void askFor(int id, const QString &kind) override;
    QStringList categoryNames() const override;
    QStringList tagNames() const override;
    QString textOf(int id, const QString &what) const override;
    QString placeOf(int id, const QString &path) const override;
    QString contentOf(int id) const override;
    QList<TorrentFile> filesOf(int id) const override;
    QList<TorrentFileState> fileStatesOf(int id) const override;
    void setFilePriority(int id, const QList<int> &files, int priority) override;
    QVariantMap moreDetails(int id) const override;

private:
    void note(const BitTorrent::Torrent *torrent);
    void forget(const BitTorrent::Torrent *torrent);
    void noteTrackers(const BitTorrent::Torrent *torrent);
    static void lookAtTrackers(const BitTorrent::Torrent *torrent, Torrent &result);
    Torrent describe(const BitTorrent::Torrent *torrent, const Torrent &before) const;
    QVariantList trackerLines(const BitTorrent::Torrent *torrent) const;
    BitTorrent::Torrent *current() const;
    QList<BitTorrent::Torrent *> selectedTorrents() const;
    void changeSelected(const std::function<void (BitTorrent::Torrent *)> &change);

    QHash<const BitTorrent::Torrent *, qsizetype> m_places; // in m_all
    QList<Torrent> m_all;
    QList<const BitTorrent::Torrent *> m_handles; // in the same order
    int m_nextId = 1;
    QTimer m_showing;
};
