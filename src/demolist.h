#pragma once

#include <functional>

#include <QRandomGenerator>
#include <QSet>

#include "torrentlist.h"

/** Made-up torrents. What is done with them only happens in here: no file is touched. */
class DemoList final : public TorrentList
{
    Q_OBJECT

public:
    explicit DemoList(int count);

    /** One second of life. Returns the speeds of all of them together, down and up. */
    std::pair<float, float> tick();
    void setQueueing(bool on) { m_queueing = on; }
    bool has(const QString &source) const;
    /** Under the name that is given with the options, or else that of the source. */
    void put(const QString &source, const QVariantMap &options);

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
    void askTrackers(const QStringList &) override {}
    QString trackersText() const override;
    QString setTrackersText(const QString &text) override;
    QString putCategory(const QString &name, const QVariantMap &options) override;
    QVariantMap categoryOptions(const QString &name) const override;
    void removeCategory(const QString &name) override;
    QString addTag(const QString &name) override;
    void removeTag(const QString &name) override;

protected:
    void askFor(int id, const QString &kind) override;
    QStringList categoryNames() const override { return m_categories.keys(); }
    QStringList tagNames() const override { return m_tags; }
    QString textOf(int id, const QString &what) const override;
    QString placeOf(int id, const QString &path) const override;
    QString contentOf(int id) const override;
    QList<TorrentFile> filesOf(int id) const override;
    QList<TorrentFileState> fileStatesOf(int id) const override;
    void setFilePriority(int id, const QList<int> &files, int priority) override;
    QVariantMap moreDetails(int id) const override;

private:
    Torrent invent();
    const Torrent *find(int id) const;
    void changeSelected(const std::function<void (Torrent &)> &change);
    QStringList trackerUrls(int id) const;
    bool isManaged(int id) const { return m_options.value(QStringLiteral("managed")).contains(id); }

    QRandomGenerator m_random {42}; // the same torrents every time
    QList<Torrent> m_all;
    int m_nextId = 1;
    bool m_queueing = false;
    QMap<QString, QVariantMap> m_categories {{QStringLiteral("Linux"), {}}, {QStringLiteral("Films"), {}}, {QStringLiteral("Books"), {}}, {QStringLiteral("Programs"), {}}}; // with their options
    QStringList m_tags {QStringLiteral("keep"), QStringLiteral("new")};
    QHash<QString, int> m_sources; // which torrent came from where
    // By torrent, and only what differs from the beginning.
    QHash<int, QHash<int, int>> m_priorities; // by file
    QHash<int, QHash<int, QString>> m_paths; // by file
    QHash<int, QVariantMap> m_limits; // limits, dht, pex, lsd, comment
    QHash<QString, QSet<int>> m_options;
    QHash<int, QStringList> m_trackerUrls; // an empty line between tiers
    QHash<int, QStringList> m_webSeeds;
    QSet<QString> m_banned;
};
