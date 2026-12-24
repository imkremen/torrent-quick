#include "qbtfeeds.h"

#include <functional>
#include <memory>

#include <QCollator>
#include <QFile>
#include <QLocale>
#include <QTextDocument>
#include <QUrl>

#include "adding.h"
#include "base/net/downloadmanager.h"
#include "base/path.h"
#include "base/preferences.h"
#include "base/rss/rss_article.h"
#include "base/rss/rss_autodownloader.h"
#include "base/rss/rss_autodownloadrule.h"
#include "base/rss/rss_feed.h"
#include "base/rss/rss_folder.h"
#include "base/rss/rss_session.h"
#include "options.h"

using namespace Qt::Literals;
using std::chrono::duration_cast;

namespace
{
    QString idOf(const RSS::Article *article)
    {
        return article->feed()->uid().toString(QUuid::WithoutBraces) + u' ' + article->guid();
    }

    const QRegularExpression &pictures()
    {
        static const QRegularExpression expression {uR"x(<img\b[^>]*?\bsrc\s*=\s*(?|"([^"]*)"|'([^']*)'|([^\s>"']+))[^>]*>)x"_s, QRegularExpression::CaseInsensitiveOption};
        return expression;
    }

    /** Some feeds write plain text, some BBCode; what could load something from elsewhere goes. */
    QString cleaned(QString text)
    {
        if (!Qt::mightBeRichText(text))
        {
            text = text.toHtmlEscaped();
            static const std::pair<QRegularExpression, QString> codes[] = {
                {QRegularExpression(uR"(\[img\](.+?)\[/img\])"_s, QRegularExpression::CaseInsensitiveOption), uR"(<img src="\1">)"_s}
                , {QRegularExpression(uR"(\[url=([^"\]]+?)\](.+?)\[/url\])"_s, QRegularExpression::CaseInsensitiveOption), uR"(<a href="\1">\2</a>)"_s}
                , {QRegularExpression(uR"(\[url\]([^"]+?)\[/url\])"_s, QRegularExpression::CaseInsensitiveOption), uR"(<a href="\1">\1</a>)"_s}
                , {QRegularExpression(uR"(\[b\](.+?)\[/b\])"_s, QRegularExpression::CaseInsensitiveOption), u"<b>\\1</b>"_s}
                , {QRegularExpression(uR"(\[i\](.+?)\[/i\])"_s, QRegularExpression::CaseInsensitiveOption), u"<i>\\1</i>"_s}
                , {QRegularExpression(uR"(\[u\](.+?)\[/u\])"_s, QRegularExpression::CaseInsensitiveOption), u"<u>\\1</u>"_s}
                , {QRegularExpression(uR"(\[s\](.+?)\[/s\])"_s, QRegularExpression::CaseInsensitiveOption), u"<s>\\1</s>"_s}
                , {QRegularExpression(uR"(\[/?(color|size)[^\]]*\])"_s, QRegularExpression::CaseInsensitiveOption), QString()}};
            for (const auto &[code, html] : codes)
                text.replace(code, html);
            text.replace(u'\n', u"<br>"_s);
        }
        static const QRegularExpression loaders {uR"(<(style|script|link|object|iframe|embed)\b.*?(</\1>|>)|\b(background|style)\s*=\s*("[^"]*"|'[^']*'|[^\s>]+))"_s
            , QRegularExpression::CaseInsensitiveOption | QRegularExpression::DotMatchesEverythingOption};
        return text.remove(loaders);
    }

    QString errorOf(const auto &result)
    {
        return result ? QString() : result.error();
    }
}

QbtFeeds::QbtFeeds(QObject *parent)
    : Feeds(parent)
{
    m_telling.setSingleShot(true);
    m_telling.setInterval(200);
    connect(&m_telling, &QTimer::timeout, this, [this]
    {
        emit changed();
        if (std::exchange(m_articles, false))
            emit articlesChanged();
    });

    const auto *session = RSS::Session::instance();
    connect(session, &RSS::Session::itemAdded, this, [this] { note(true); });
    connect(session, &RSS::Session::itemPathChanged, this, [this] { note(false); });
    connect(session, &RSS::Session::itemAboutToBeRemoved, this, [this] { note(true); });
    connect(session, &RSS::Session::feedIconLoaded, this, [this] { note(false); });
    connect(session, &RSS::Session::feedStateChanged, this, [this] { note(false); });
    connect(session, &RSS::Session::feedURLChanged, this, [this] { note(false); });
    const auto *root = session->rootFolder();
    connect(root, &RSS::Item::unreadCountChanged, this, [this] { note(false); });
    connect(root, &RSS::Item::newArticle, this, [this] { note(true); });
    connect(root, &RSS::Item::articleRead, this, [this] { note(true); });
    connect(root, &RSS::Item::articleAboutToBeRemoved, this, [this] { note(true); });

    const auto *rules = RSS::AutoDownloader::instance();
    connect(rules, &RSS::AutoDownloader::ruleAdded, this, &Feeds::rulesChanged);
    connect(rules, &RSS::AutoDownloader::ruleChanged, this, &Feeds::rulesChanged);
    connect(rules, &RSS::AutoDownloader::ruleRenamed, this, &Feeds::rulesChanged);
    connect(rules, &RSS::AutoDownloader::ruleAboutToBeRemoved, this, &Feeds::rulesChanged, Qt::QueuedConnection);
}

void QbtFeeds::note(const bool articles)
{
    m_articles = m_articles || articles;
    if (!m_telling.isActive())
        m_telling.start();
}

QVariantList QbtFeeds::items() const
{
    QCollator order;
    order.setNumericMode(true);
    QVariantList lines;
    const std::function<void (const RSS::Folder *, int)> list = [&](const RSS::Folder *folder, const int depth)
    {
        QList<RSS::Item *> items = folder->items();
        std::ranges::sort(items, [&](const RSS::Item *a, const RSS::Item *b)
        {
            const bool folderA = qobject_cast<const RSS::Folder *>(a), folderB = qobject_cast<const RSS::Folder *>(b);
            return folderA != folderB ? folderA : order.compare(a->name(), b->name()) < 0;
        });
        for (const RSS::Item *item : items)
        {
            const auto *feed = qobject_cast<const RSS::Feed *>(item);
            QVariantMap line {{u"path"_s, item->path()}, {u"name"_s, item->name()}, {u"depth"_s, depth}, {u"folder"_s, !feed}, {u"unread"_s, item->unreadCount()}};
            if (feed)
            {
                line.insert({{u"loading"_s, feed->isLoading()}, {u"wrong"_s, feed->hasError()}, {u"url"_s, feed->url()}
                    , {u"minutes"_s, int(duration_cast<std::chrono::minutes>(feed->refreshInterval()).count())}
                    , {u"icon"_s, feed->iconPath().exists() ? QUrl::fromLocalFile(feed->iconPath().data()).toString() : QString()}});
            }
            lines.append(line);
            if (!feed)
                list(static_cast<const RSS::Folder *>(item), depth + 1);
        }
    };
    list(RSS::Session::instance()->rootFolder(), 0);
    return lines;
}

int QbtFeeds::unread() const
{
    return RSS::Session::instance()->rootFolder()->unreadCount();
}

QVariantList QbtFeeds::articles(const QString &path, const bool onlyUnread) const
{
    QVariantList lines;
    const RSS::Item *item = path.isEmpty() ? RSS::Session::instance()->rootFolder() : RSS::Session::instance()->itemByPath(path);
    if (!item)
        return lines;
    for (const RSS::Article *article : item->articles())
    {
        if (onlyUnread && article->isRead())
            continue;
        const QDateTime date = article->date().toLocalTime();
        lines.append(QVariantMap {{u"id"_s, idOf(article)}, {u"strong"_s, !article->isRead()}, {u"fixed"_s, false}
            , {u"cells"_s, QStringList {article->title(), QLocale().toString(date, QLocale::ShortFormat), article->feed()->name()}}
            , {u"keys"_s, QVariantList {article->title(), double(date.toSecsSinceEpoch()), article->feed()->name()}}});
    }
    return lines;
}

RSS::Article *QbtFeeds::find(const QString &id)
{
    const QString uid = id.section(u' ', 0, 0);
    for (const RSS::Feed *feed : RSS::Session::instance()->feeds())
    {
        if (feed->uid().toString(QUuid::WithoutBraces) == uid)
            return feed->articleByGUID(id.section(u' ', 1));
    }
    return nullptr;
}

QVariantMap QbtFeeds::article(const QString &id) const
{
    const RSS::Article *article = find(id);
    if (!article)
        return {};
    QString text = cleaned(article->description());
    const qsizetype count = text.count(pictures());
    text.remove(QRegularExpression(u"<img\\b[^>]*>"_s, QRegularExpression::CaseInsensitiveOption));
    // What comes from a site may point to anything; only addresses of the web are given on.
    const QString link = article->link();
    const bool isWeb = link.startsWith(u"http://", Qt::CaseInsensitive) || link.startsWith(u"https://", Qt::CaseInsensitive);
    return {{u"title"_s, article->title()}, {u"date"_s, QLocale().toString(article->date().toLocalTime(), QLocale::ShortFormat)}, {u"author"_s, article->author()}, {u"text"_s, text}
        , {u"torrent"_s, RSS::Article::isSupportedTorrentURL(article->torrentUrl()) ? article->torrentUrl() : QString()}, {u"link"_s, isWeb ? link : QString()}, {u"pictures"_s, count}};
}

void QbtFeeds::askForPictures(const QString &id)
{
    const RSS::Article *article = find(id);
    if (!article)
        return;
    struct Work
    {
        QString text;
        QHash<QString, QString> files;
        int open = 0;
    };
    const auto work = std::make_shared<Work>();
    work->text = cleaned(article->description());
    const QUrl base {article->link()};
    const auto finish = [this, id, work]
    {
        QString text;
        qsizetype from = 0;
        for (const QRegularExpressionMatch &match : pictures().globalMatch(work->text))
        {
            text += QStringView(work->text).mid(from, match.capturedStart() - from);
            from = match.capturedEnd();
            if (const QString file = work->files.value(match.captured(1)); !file.isEmpty())
                text += u"<img src=\"%1\">"_s.arg(QUrl::fromLocalFile(file).toString(QUrl::FullyEncoded));
        }
        emit pictured(id, text + QStringView(work->text).mid(from));
    };
    for (const QRegularExpressionMatch &match : pictures().globalMatch(work->text))
    {
        const QString source = match.captured(1);
        const QUrl url = base.resolved(QUrl(source.contains(u"&amp;") ? QString(source).replace(u"&amp;"_s, u"&"_s) : source));
        if (work->files.contains(source) || (url.scheme() != u"http" && url.scheme() != u"https"))
            continue;
        work->files.insert(source, {});
        ++work->open;
        // The download manager goes through the proxy, which a window would not.
        const auto request = Net::DownloadRequest(url.toString()).saveToFile(true).limit(5 * 1024 * 1024);
        Net::DownloadManager::instance()->download(request, Preferences::instance()->useProxyForRSS(), this, [work, source, finish](const Net::DownloadResult &result)
        {
            if (result.status == Net::DownloadStatus::Success)
                work->files[source] = result.filePath.data();
            if (--work->open == 0)
                finish();
        });
    }
    if (work->open == 0)
        finish();
}

void QbtFeeds::markRead(const QStringList &ids)
{
    for (const QString &id : ids)
    {
        if (RSS::Article *article = find(id))
            article->markAsRead();
    }
}

void QbtFeeds::markAllRead(const QString &path)
{
    if (RSS::Item *item = path.isEmpty() ? RSS::Session::instance()->rootFolder() : RSS::Session::instance()->itemByPath(path))
        item->markAsRead();
}

QString QbtFeeds::addFeed(const QString &url, const QString &folder, const int minutes)
{
    const QString address = url.trimmed();
    return errorOf(RSS::Session::instance()->addFeed(address, RSS::Item::joinPath(folder, address), std::chrono::minutes(minutes)));
}

QString QbtFeeds::addFolder(const QString &path)
{
    return errorOf(RSS::Session::instance()->addFolder(path));
}

QString QbtFeeds::setFeed(const QString &path, const QString &url, const int minutes)
{
    auto *feed = qobject_cast<RSS::Feed *>(RSS::Session::instance()->itemByPath(path));
    if (!feed)
        return tr("There is no such feed any more");
    if (url.trimmed() != feed->url())
    {
        if (const QString problem = errorOf(RSS::Session::instance()->setFeedURL(feed, url.trimmed())); !problem.isEmpty())
            return problem;
    }
    feed->setRefreshInterval(std::chrono::minutes(minutes));
    note(false);
    return {};
}

QString QbtFeeds::move(const QString &path, const QString &to)
{
    return path == to ? QString() : errorOf(RSS::Session::instance()->moveItem(path, to));
}

void QbtFeeds::remove(const QString &path)
{
    std::ignore = RSS::Session::instance()->removeItem(path);
}

void QbtFeeds::refresh(const QString &path)
{
    if (RSS::Item *item = path.isEmpty() ? RSS::Session::instance()->rootFolder() : RSS::Session::instance()->itemByPath(path))
        item->refresh();
}

QVariantList QbtFeeds::rules() const
{
    QVariantList lines;
    for (const RSS::AutoDownloadRule &rule : RSS::AutoDownloader::instance()->rules())
    {
        lines.append(QVariantMap {{u"name"_s, rule.name()}, {u"on"_s, rule.isEnabled()}, {u"priority"_s, rule.priority()}, {u"contains"_s, rule.mustContain()}, {u"without"_s, rule.mustNotContain()}
            , {u"episodes"_s, rule.episodeFilter()}, {u"smart"_s, rule.useSmartFilter()}, {u"regex"_s, rule.useRegex()}, {u"days"_s, rule.ignoreDays()}, {u"feeds"_s, rule.feedURLs()}
            , {u"last"_s, rule.lastMatch().isValid() ? QLocale().toString(rule.lastMatch().toLocalTime(), QLocale::ShortFormat) : QString()}, {u"options"_s, optionsOf(rule.addTorrentParams())}});
    }
    return lines;
}

QString QbtFeeds::setRule(const QVariantMap &wanted)
{
    const QString name = wanted.value(u"name"_s).toString().trimmed();
    if (name.isEmpty())
        return tr("A rule needs a name");
    if (const QString wrong = Feeds::problemOf(wanted); !wrong.isEmpty())
        return wrong;
    const QVariantMap options = wanted.value(u"options"_s).toMap();
    if (const QString wrong = Adding::wrongFolder(options); !wrong.isEmpty())
        return wrong;
    auto *rules = RSS::AutoDownloader::instance();
    // What is not given stays; so does what the window does not know, as the episodes seen.
    RSS::AutoDownloadRule rule = rules->hasRule(name) ? rules->ruleByName(name) : RSS::AutoDownloadRule(name);
    const auto given = [&](const QString &key, const auto &set) { if (wanted.contains(key)) set(wanted.value(key)); };
    given(u"on"_s, [&](const QVariant &value) { rule.setEnabled(value.toBool()); });
    given(u"priority"_s, [&](const QVariant &value) { rule.setPriority(value.toInt()); });
    given(u"contains"_s, [&](const QVariant &value) { rule.setMustContain(value.toString()); });
    given(u"without"_s, [&](const QVariant &value) { rule.setMustNotContain(value.toString()); });
    given(u"episodes"_s, [&](const QVariant &value) { rule.setEpisodeFilter(value.toString()); });
    given(u"smart"_s, [&](const QVariant &value) { rule.setUseSmartFilter(value.toBool()); });
    given(u"regex"_s, [&](const QVariant &value) { rule.setUseRegex(value.toBool()); });
    given(u"days"_s, [&](const QVariant &value) { rule.setIgnoreDays(value.toInt()); });
    given(u"feeds"_s, [&](const QVariant &value) { rule.setFeedURLs(value.toStringList()); });
    given(u"options"_s, [&](const QVariant &value) { rule.setAddTorrentParams(paramsOf(value.toMap())); });
    rules->setRule(rule);
    return {};
}

QString QbtFeeds::renameRule(const QString &name, const QString &to)
{
    const QString wanted = to.trimmed();
    if (name == wanted)
        return {};
    if (wanted.isEmpty())
        return tr("A rule needs a name");
    return RSS::AutoDownloader::instance()->renameRule(name, wanted) ? QString() : tr("There is a rule of this name already");
}

QString QbtFeeds::copyRule(const QString &name, const QString &to)
{
    const QString wanted = to.trimmed();
    if (wanted.isEmpty())
        return tr("A rule needs a name");
    return RSS::AutoDownloader::instance()->cloneRule(name, wanted) ? QString() : tr("There is a rule of this name already");
}

void QbtFeeds::removeRule(const QString &name)
{
    RSS::AutoDownloader::instance()->removeRule(name);
}

void QbtFeeds::forgetEpisodes(const QString &name)
{
    auto *rules = RSS::AutoDownloader::instance();
    if (!rules->hasRule(name))
        return;
    RSS::AutoDownloadRule rule = rules->ruleByName(name);
    rule.setPreviouslyMatchedEpisodes({});
    rules->setRule(rule);
}

QVariantList QbtFeeds::matches(const QString &name) const
{
    QVariantList found;
    const auto *rules = RSS::AutoDownloader::instance();
    if (!rules->hasRule(name))
        return found;
    const RSS::AutoDownloadRule rule = rules->ruleByName(name);
    for (const QString &url : rule.feedURLs())
    {
        const RSS::Feed *feed = RSS::Session::instance()->feedByURL(url);
        if (!feed)
            continue;
        for (const RSS::Article *article : feed->articles())
        {
            if (rule.matches(article->data()))
                found.append(QVariantMap {{u"feed"_s, feed->name()}, {u"title"_s, article->title()}});
        }
    }
    return found;
}

QString QbtFeeds::exportRules(const QString &file) const
{
    const auto format = file.endsWith(u".rssrules", Qt::CaseInsensitive) ? RSS::AutoDownloader::RulesFileFormat::Legacy : RSS::AutoDownloader::RulesFileFormat::JSON;
    const QByteArray data = RSS::AutoDownloader::instance()->exportRules(format);
    QFile out {file};
    return out.open(QIODevice::WriteOnly) && out.write(data) == data.size() ? QString() : out.errorString();
}

QString QbtFeeds::importRules(const QString &file)
{
    QFile in {file};
    if (!in.open(QIODevice::ReadOnly))
        return in.errorString();
    if (in.size() > 50 * 1024 * 1024)
        return tr("These are not rules");
    const auto format = file.endsWith(u".rssrules", Qt::CaseInsensitive) ? RSS::AutoDownloader::RulesFileFormat::Legacy : RSS::AutoDownloader::RulesFileFormat::JSON;
    try
    {
        RSS::AutoDownloader::instance()->importRules(in.readAll(), format);
    }
    catch (const RSS::ParsingError &error)
    {
        return error.message();
    }
    return {};
}
