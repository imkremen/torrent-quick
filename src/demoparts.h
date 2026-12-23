#pragma once

#include "feeds.h"
#include "finder.h"

/** Made-up feeds and rules. */
class DemoFeeds final : public Feeds
{
    Q_OBJECT

public:
    explicit DemoFeeds(QObject *parent = nullptr);

    QVariantList items() const override;
    int unread() const override;
    QVariantList articles(const QString &path, bool onlyUnread) const override;
    QVariantMap article(const QString &id) const override;
    void markRead(const QStringList &ids) override;
    void markAllRead(const QString &path) override;
    QString addFeed(const QString &url, const QString &folder, int minutes) override;
    QString addFolder(const QString &path) override;
    QString setFeed(const QString &path, const QString &url, int minutes) override;
    QString move(const QString &path, const QString &to) override;
    void remove(const QString &path) override;
    void refresh(const QString &path) override;
    QVariantList rules() const override;
    QString setRule(const QVariantMap &rule) override;
    QString renameRule(const QString &name, const QString &to) override;
    QString copyRule(const QString &name, const QString &to) override;
    void removeRule(const QString &name) override;
    void forgetEpisodes(const QString &name) override;
    QVariantList matches(const QString &name) const override;
    QString exportRules(const QString &file) const override;
    QString importRules(const QString &file) override;

private:
    struct Article { int id; QString feed; QString title; bool read; };

    void sort();

    QVariantList m_items;
    QList<Article> m_articles;
    QMap<QString, QVariantMap> m_rules;
    int m_lastArticle = 0;
};

/** Finds something for every word. */
class DemoFinder final : public Finder
{
    Q_OBJECT

public:
    explicit DemoFinder(QObject *parent = nullptr);

    QVariantList searches() const override;
    QVariantList plugins() const override { return m_plugins; }
    QString missing() const override { return {}; }
    QStringList history() const override { return m_history; }
    void clearHistory() override;
    QVariantList categoriesOf(const QStringList &plugins) const override;
    int start(const QString &pattern, const QString &category, const QStringList &plugins) override;
    void again(int id) override;
    void stop(int id) override;
    void close(int id) override;
    QVariantList results(int id, const QVariantMap &filter) const override;
    QVariantMap result(int id, const QString &line) const override;
    void fetch(int id, const QStringList &lines, bool ask) override;
    void setPlugin(const QString &name, bool on) override;
    void install(const QStringList &sources) override;
    void uninstall(const QString &name) override;
    void update() override { emit told(tr("All plugins are up to date")); }

private:
    struct Search { QString pattern; int count; int state; };

    QMap<int, Search> m_searches;
    QVariantList m_plugins;
    QStringList m_history;
    int m_last = 0;
};
