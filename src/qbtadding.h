#pragma once

#include <functional>
#include <memory>

#include <QHash>

#include "adding.h"

class AddTorrentManager;
class Adder;
class QbtList;
class QProcess;

namespace BitTorrent
{
    class Torrent;
    class TorrentInfo;
}

class Host;

/** New torrents for the session of qBittorrent's engine. */
class QbtAdding final : public Adding
{
    Q_OBJECT

public:
    explicit QbtAdding(QbtList *list) : m_list(list) {}

    /** Once the session has its torrents. */
    void begin(Host *host);
    /** Before the session goes, after everything else that may still add something. */
    void end();

    void add(const QString &source, const QVariantMap &options = {}) override;
    void look(const QString &source) override;
    QString addLooked(const QVariantMap &options) override;
    void dropLooked() override;
    QVariantMap usualOptions() const override;
    QVariantMap foldersOf(const QString &category, bool managed) const override;
    void mergeTrackers() override;
    void addInside(int id) override;
    QVariantList watched() const override;
    QString watch(const QString &path, const QVariantMap &options) override;
    void unwatch(const QString &path) override;
    void make(const QVariantMap &job) override;
    void stopMaking() override;
    int piecesOf(const QVariantMap &job) const override;

protected:
    void setNewPriority(const QList<int> &files, int priority) override;

private:
    struct Draft;
    void stopAsking(const std::shared_ptr<Draft> &draft, const std::function<void ()> &then = {});
    /** False when it has been tried often enough. */
    bool tryAgain(const QString &source);
    void tellDraft();
    void tellDraftFiles();
    void metadataCame(const BitTorrent::TorrentInfo &info);
    void makeOnce(const QVariantMap &job, int tries);

    QbtList *const m_list;
    Adder *m_adder = nullptr;
    std::shared_ptr<Draft> m_draft;
    std::shared_ptr<Draft> m_second; // of a torrent that is here already
    QHash<QString, std::pair<int, std::function<void ()>>> m_again; // by source: how often still, and what
    QProcess *m_maker = nullptr;
};
