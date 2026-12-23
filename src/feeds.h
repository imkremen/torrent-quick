#pragma once

#include <QObject>
#include <QRegularExpression>
#include <QtQmlIntegration>
#include <QVariant>

/** News of sites (RSS and Atom) and the rules by which torrents are taken from them. Paths of folders and feeds have "\" between their parts. */
class Feeds : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Comes with the engine")

    /** Folders and feeds in the order of a tree: path, name, depth, folder, unread, loading, wrong, url, minutes, icon. */
    Q_PROPERTY(QVariantList items READ items NOTIFY changed)
    Q_PROPERTY(int unread READ unread NOTIFY changed)

public:
    using QObject::QObject;

    virtual QVariantList items() const = 0;
    virtual int unread() const = 0;

    /** Of a feed or of all within a folder ("" is the topmost), as lines of a table; id is feed and article, for the calls below. */
    Q_INVOKABLE virtual QVariantList articles(const QString &path, bool onlyUnread) const = 0;
    /** title, date, author, text (HTML without pictures), torrent, link, pictures (how many there are). */
    Q_INVOKABLE virtual QVariantMap article(const QString &id) const = 0;
    /** Fetches the pictures of an article; pictured() brings the text with them. */
    Q_INVOKABLE virtual void askForPictures(const QString &id) { Q_UNUSED(id); }
    Q_INVOKABLE virtual void markRead(const QStringList &ids) = 0;
    Q_INVOKABLE virtual void markAllRead(const QString &path) = 0;

    // Those that return a text tell what is wrong, or nothing.
    Q_INVOKABLE virtual QString addFeed(const QString &url, const QString &folder, int minutes) = 0;
    Q_INVOKABLE virtual QString addFolder(const QString &path) = 0;
    Q_INVOKABLE virtual QString setFeed(const QString &path, const QString &url, int minutes) = 0;
    /** Also gives another name. */
    Q_INVOKABLE virtual QString move(const QString &path, const QString &to) = 0;
    Q_INVOKABLE virtual void remove(const QString &path) = 0;
    Q_INVOKABLE virtual void refresh(const QString &path) = 0;

    /** name, on, priority, contains, without, episodes, smart, regex, days, feeds (addresses), last (text), options (as for new torrents). */
    Q_INVOKABLE virtual QVariantList rules() const = 0;
    Q_INVOKABLE virtual QString setRule(const QVariantMap &rule) = 0;
    Q_INVOKABLE virtual QString renameRule(const QString &name, const QString &to) = 0;
    /** The copy is off and has not seen any episode. */
    Q_INVOKABLE virtual QString copyRule(const QString &name, const QString &to) = 0;
    Q_INVOKABLE virtual void removeRule(const QString &name) = 0;
    Q_INVOKABLE virtual void forgetEpisodes(const QString &name) = 0;
    /** The articles a rule would take: maps of feed and title. */
    Q_INVOKABLE virtual QVariantList matches(const QString &name) const = 0;
    Q_INVOKABLE virtual QString exportRules(const QString &file) const = 0;
    Q_INVOKABLE virtual QString importRules(const QString &file) = 0;

    /** What is wrong with the expressions of a rule. */
    Q_INVOKABLE static QString problemOf(const QVariantMap &rule)
    {
        if (rule.value(QStringLiteral("regex")).toBool())
        {
            for (const QString &field : {QStringLiteral("contains"), QStringLiteral("without")})
            {
                const QRegularExpression expression {rule.value(field).toString()};
                if (!expression.isValid())
                    return tr("%1: %2").arg(expression.pattern(), expression.errorString());
            }
        }
        static const QRegularExpression episodes {QStringLiteral("^(^\\d{1,4}x(\\d{1,4}(-(\\d{1,4})?)?;){1,}){1,1}"), QRegularExpression::CaseInsensitiveOption};
        const QString wanted = rule.value(QStringLiteral("episodes")).toString();
        return wanted.isEmpty() || episodes.match(wanted).hasMatch() ? QString() : tr("Episodes are written as 1x2;8-15;30-; for the season 1");
    }

signals:
    /** Folders, feeds, or how many are unread. */
    void changed();
    void articlesChanged();
    void rulesChanged();
    void pictured(const QString &id, const QString &text);
};
