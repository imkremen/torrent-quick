#pragma once

#include <QTimer>

#include "feeds.h"

namespace RSS { class Article; class Item; }

/** The feeds and rules of qBittorrent. */
class QbtFeeds final : public Feeds
{
    Q_OBJECT

public:
    explicit QbtFeeds(QObject *parent = nullptr);

    QVariantList items() const override;
    int unread() const override;
    QVariantList articles(const QString &path, bool onlyUnread) const override;
    QVariantMap article(const QString &id) const override;
    void askForPictures(const QString &id) override;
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
    /** Many small changes make one. */
    void note(bool articles);
    static RSS::Article *find(const QString &id);

    QTimer m_telling;
    bool m_articles = false;
};
