#pragma once

#include <functional>

#include <QRandomGenerator>
#include <QTimer>

#include "demoparts.h"
#include "engine.h"

/** An engine that only pretends, with as many torrents as asked for: for pictures, tests and measuring. */
class Demo final : public Engine
{
    Q_OBJECT

public:
    explicit Demo(int count, QObject *parent = nullptr);

    Feeds *feeds() const override { return m_feeds; }
    Finder *finder() const override { return m_finder; }
    QVariantList journal(const QString &kind) const override;
    QVariantList statistics() const override;
    QVariantMap otherProgram(const QString &) const override { return {{QStringLiteral("folder"), QStringLiteral("/home/somebody/qBittorrent")}, {QStringLiteral("torrents"), 12}, {QStringLiteral("categories"), 3}, {QStringLiteral("feeds"), 0}, {QStringLiteral("rules"), 1}, {QStringLiteral("settings"), true}}; }
    QString takeOver(const QVariantMap &wanted) override { m_takeover = wanted; return {}; }
    QVariantMap takeoverWanted() const { return m_takeover; }
    bool isLocked() const override { return m_locked; }
    bool hasPassword() const override { return !m_password.isEmpty(); }
    void setPassword(const QString &password) override { m_password = password; }
    void lock() override;
    bool unlock(const QString &password) override;
    void add(const QString &source, const QVariantMap &options = {}) override;
    void look(const QString &source) override;
    QString addLooked(const QVariantMap &options) override;
    void dropLooked() override {}
    QVariantMap usualOptions() const override;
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

public slots:
    /** One second of life. */
    void tick();

protected:
    void askFor(int id, const QString &kind) override;
    QVariantMap moreDetails(int id) const override;
    QStringList categoryNames() const override;
    QStringList tagNames() const override;
    QString textOf(int id, const QString &what) const override;
    QString contentOf(int id) const override;
    QList<TorrentFile> filesOf(int id) const override;
    QList<TorrentFileState> fileStatesOf(int id) const override;
    void setNewPriority(const QList<int> &files, int priority) override;
    void setFilePriority(int id, const QList<int> &files, int priority) override;
    QList<Setting> settingList() const override;
    QString apply(const QList<Setting> &changed, const QVariantMap &values) override;

private:
    Torrent invent();
    void put(const QString &source, bool start);
    void changeSelected(const std::function<void (Torrent &)> &change);

    QRandomGenerator m_random {42}; // the same torrents every time
    QList<Torrent> m_all;
    int m_nextId = 1;
    QHash<int, QHash<int, int>> m_priorities; // by torrent, then by file; only what is not normal
    QVariantMap m_settings;
    QMap<QString, QString> m_categories {{QStringLiteral("Linux"), {}}, {QStringLiteral("Films"), {}}, {QStringLiteral("Books"), {}}, {QStringLiteral("Programs"), {}}}; // with their folders
    QStringList m_tags {QStringLiteral("keep"), QStringLiteral("new")};
    QHash<QString, QSet<int>> m_options;
    QHash<int, QStringList> m_trackerUrls; // where they were changed; an empty line between tiers
    QStringList trackerUrls(int id) const;
    QHash<int, QStringList> m_webSeeds;
    QSet<QString> m_banned;
    QString m_looked;
    QList<int> m_newPriorities;
    bool m_paused = false;
    bool m_slow = false;
    QTimer m_timer;
    QVariantMap m_takeover;
    QString m_password;
    bool m_locked = false;
    Feeds *m_feeds = new DemoFeeds(this);
    Finder *m_finder = new DemoFinder(this);
};
