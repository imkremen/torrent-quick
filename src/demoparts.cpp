#include "demoparts.h"

#include <algorithm>

#include <QTimer>

#include "torrentmodel.h"

using namespace Qt::Literals;

namespace
{
    bool isWithin(const QString &path, const QString &folder)
    {
        return folder.isEmpty() || path == folder || path.startsWith(folder + u'\\');
    }
}

DemoFeeds::DemoFeeds(QObject *parent)
    : Feeds(parent)
{
    addFolder(u"Systems"_s);
    addFeed(u"https://example.org/linux.xml"_s, u"Systems"_s, 0);
    addFeed(u"https://example.org/films.xml"_s, {}, 60);
    move(u"Systems\\https://example.org/linux.xml"_s, u"Systems\\Linux releases"_s);
    move(u"https://example.org/films.xml"_s, u"Free films"_s);
    setRule({{u"name"_s, u"Debian"_s}, {u"on"_s, true}, {u"contains"_s, u"debian"_s}, {u"feeds"_s, QStringList {u"https://example.org/linux.xml"_s}}});
    m_articles[1].read = true;
}

void DemoFeeds::sort()
{
    std::ranges::sort(m_items, {}, [](const QVariant &item) { return item.toMap().value(u"path"_s).toString(); });
}

QVariantList DemoFeeds::items() const
{
    QVariantList lines = m_items;
    for (QVariant &line : lines)
    {
        QVariantMap item = line.toMap();
        const QString path = item.value(u"path"_s).toString();
        item[u"name"_s] = path.section(u'\\', -1);
        item[u"depth"_s] = int(path.count(u'\\'));
        item[u"unread"_s] = int(std::ranges::count_if(m_articles, [&](const Article &one) { return !one.read && isWithin(one.feed, path); }));
        line = item;
    }
    return lines;
}

int DemoFeeds::unread() const
{
    return int(std::ranges::count(m_articles, false, &Article::read));
}

QVariantList DemoFeeds::articles(const QString &path, const bool onlyUnread) const
{
    QVariantList lines;
    for (const Article &one : m_articles)
    {
        if (isWithin(one.feed, path) && (!onlyUnread || !one.read))
            lines.append(QVariantMap {{u"id"_s, QString::number(one.id)}, {u"strong"_s, !one.read}, {u"fixed"_s, false}, {u"cells"_s, QStringList {one.title, u"2026-12-%1"_s.arg(one.id), one.feed.section(u'\\', -1)}}
                , {u"keys"_s, QVariantList {one.title, one.id, one.feed}}});
    }
    return lines;
}

QVariantMap DemoFeeds::article(const QString &id) const
{
    const auto one = std::ranges::find(m_articles, id.toInt(), &Article::id);
    if (one == m_articles.end())
        return {};
    return {{u"title"_s, one->title}, {u"date"_s, u"2026-12-%1"_s.arg(one->id)}, {u"author"_s, u"Somebody"_s}, {u"text"_s, u"<p>There is a <b>new</b> release: %1.</p><p>It has <i>many</i> changes. <a href=\"https://example.org/\">Read more</a></p>"_s.arg(one->title)}
        , {u"torrent"_s, u"magnet:?xt=urn:btih:%1&dn=%2"_s.arg(one->id, 40, 16, QChar(u'0')).arg(one->title)}, {u"link"_s, u"https://example.org/"_s}, {u"pictures"_s, 0}};
}

void DemoFeeds::markRead(const QStringList &ids)
{
    for (Article &one : m_articles)
        one.read = one.read || ids.contains(QString::number(one.id));
    emit changed();
    emit articlesChanged();
}

void DemoFeeds::markAllRead(const QString &path)
{
    for (Article &one : m_articles)
        one.read = one.read || isWithin(one.feed, path);
    emit changed();
    emit articlesChanged();
}

QString DemoFeeds::addFeed(const QString &url, const QString &folder, const int minutes)
{
    if (!url.startsWith(u"http"))
        return tr("This is not an address: %1").arg(url);
    const QString path = folder.isEmpty() ? url : folder + u'\\' + url;
    m_items.append(QVariantMap {{u"path"_s, path}, {u"folder"_s, false}, {u"loading"_s, false}, {u"wrong"_s, false}, {u"url"_s, url}, {u"minutes"_s, minutes}, {u"icon"_s, QString()}});
    for (const QString &name : url.contains(u"linux") ? QStringList {u"debian-14.0-amd64-netinst.iso"_s, u"ubuntu-26.10-desktop-amd64.iso"_s, u"fedora-45-workstation.iso"_s} : QStringList {u"Night of the Living Dead (1968)"_s, u"Big Buck Bunny"_s})
        m_articles.append({++m_lastArticle, path, name, false});
    sort();
    emit changed();
    emit articlesChanged();
    return {};
}

QString DemoFeeds::addFolder(const QString &path)
{
    m_items.append(QVariantMap {{u"path"_s, path}, {u"folder"_s, true}});
    sort();
    emit changed();
    return {};
}

QString DemoFeeds::setFeed(const QString &path, const QString &url, const int minutes)
{
    for (QVariant &item : m_items)
    {
        if (QVariantMap map = item.toMap(); map.value(u"path"_s) == path)
        {
            map[u"url"_s] = url;
            map[u"minutes"_s] = minutes;
            item = map;
        }
    }
    emit changed();
    return {};
}

QString DemoFeeds::move(const QString &path, const QString &to)
{
    if (path != to && std::ranges::any_of(m_items, [&](const QVariant &item) { return item.toMap().value(u"path"_s) == to; }))
        return tr("There is something of this name already");
    const auto moved = [&](const QString &one) { return isWithin(one, path) ? to + one.mid(path.size()) : one; };
    for (QVariant &item : m_items)
    {
        QVariantMap map = item.toMap();
        map[u"path"_s] = moved(map.value(u"path"_s).toString());
        item = map;
    }
    for (Article &one : m_articles)
        one.feed = moved(one.feed);
    sort();
    emit changed();
    emit articlesChanged();
    return {};
}

void DemoFeeds::remove(const QString &path)
{
    m_items.removeIf([&](const QVariant &item) { return isWithin(item.toMap().value(u"path"_s).toString(), path); });
    m_articles.removeIf([&](const Article &one) { return isWithin(one.feed, path); });
    emit changed();
    emit articlesChanged();
}

void DemoFeeds::refresh(const QString &)
{
    emit articlesChanged();
}

QVariantList DemoFeeds::rules() const
{
    QVariantList lines;
    for (const QVariantMap &rule : m_rules)
        lines.append(rule);
    return lines;
}

QString DemoFeeds::setRule(const QVariantMap &rule)
{
    if (const QString wrong = problemOf(rule); !wrong.isEmpty())
        return wrong;
    const QString name = rule.value(u"name"_s).toString();
    QVariantMap &kept = m_rules[name];
    if (kept.isEmpty())
        kept = {{u"on"_s, false}, {u"priority"_s, 0}, {u"contains"_s, QString()}, {u"without"_s, QString()}, {u"episodes"_s, QString()}, {u"smart"_s, false}, {u"regex"_s, false}, {u"days"_s, 0}, {u"feeds"_s, QStringList()}, {u"last"_s, QString()}, {u"options"_s, QVariantMap()}};
    kept.insert(rule);
    emit rulesChanged();
    return {};
}

QString DemoFeeds::renameRule(const QString &name, const QString &to)
{
    if (name == to)
        return {};
    if (const QString wrong = copyRule(name, to); !wrong.isEmpty())
        return wrong;
    m_rules[to][u"on"_s] = m_rules.take(name).value(u"on"_s);
    emit rulesChanged();
    return {};
}

QString DemoFeeds::copyRule(const QString &name, const QString &to)
{
    if (to.isEmpty() || m_rules.contains(to))
        return tr("There is a rule of this name already");
    QVariantMap copy = m_rules.value(name);
    copy[u"name"_s] = to;
    copy[u"on"_s] = false;
    m_rules.insert(to, copy);
    emit rulesChanged();
    return {};
}

void DemoFeeds::removeRule(const QString &name)
{
    m_rules.remove(name);
    emit rulesChanged();
}

void DemoFeeds::forgetEpisodes(const QString &) {}

QVariantList DemoFeeds::matches(const QString &name) const
{
    const QVariantMap rule = m_rules.value(name);
    QVariantList found;
    for (const QVariant &item : m_items)
    {
        if (!rule.value(u"feeds"_s).toStringList().contains(item.toMap().value(u"url"_s).toString()))
            continue;
        for (const Article &one : m_articles)
        {
            if (one.feed == item.toMap().value(u"path"_s) && one.title.contains(rule.value(u"contains"_s).toString(), Qt::CaseInsensitive))
                found.append(QVariantMap {{u"feed"_s, one.feed.section(u'\\', -1)}, {u"title"_s, one.title}});
        }
    }
    return found;
}

QString DemoFeeds::exportRules(const QString &) const { return {}; }
QString DemoFeeds::importRules(const QString &) { return {}; }

DemoFinder::DemoFinder(QObject *parent)
    : Finder(parent)
{
    for (const QString &name : {u"archive"_s, u"distros"_s})
        m_plugins.append(QVariantMap {{u"name"_s, name}, {u"title"_s, name == u"archive" ? u"Internet Archive"_s : u"Distributions"_s}, {u"version"_s, u"1.0"_s}, {u"url"_s, u"https://example.org/"_s + name}, {u"on"_s, true}, {u"icon"_s, QString()}});
}

QVariantList DemoFinder::searches() const
{
    QVariantList lines;
    for (const auto &[id, search] : m_searches.asKeyValueRange())
        lines.append(QVariantMap {{u"id"_s, id}, {u"pattern"_s, search.pattern}, {u"count"_s, search.count}, {u"state"_s, search.state}});
    return lines;
}

void DemoFinder::clearHistory()
{
    m_history.clear();
    emit historyChanged();
}

QVariantList DemoFinder::categoriesOf(const QStringList &) const
{
    return {QVariantMap {{u"value"_s, u"all"_s}, {u"text"_s, tr("All categories")}}, QVariantMap {{u"value"_s, u"software"_s}, {u"text"_s, tr("Software")}}};
}

int DemoFinder::start(const QString &pattern, const QString &, const QStringList &)
{
    if (pattern.isEmpty())
        return 0;
    m_history.removeAll(pattern);
    m_history.prepend(pattern);
    emit historyChanged();
    m_searches.insert(++m_last, {pattern, 0, 0});
    again(m_last);
    return m_last;
}

void DemoFinder::again(const int id)
{
    m_searches[id].state = 0;
    emit searchesChanged();
    QTimer::singleShot(50, this, [this, id]
    {
        if (!m_searches.contains(id) || m_searches[id].state != 0)
            return;
        m_searches[id].count = 40;
        m_searches[id].state = 1;
        emit searchesChanged();
        emit resultsChanged(id);
    });
}

void DemoFinder::stop(const int id)
{
    m_searches[id].state = 2;
    emit searchesChanged();
}

void DemoFinder::close(const int id)
{
    m_searches.remove(id);
    emit searchesChanged();
}

QVariantList DemoFinder::results(const int id, const QVariantMap &filter) const
{
    QVariantList lines;
    const Search search = m_searches.value(id);
    for (int at = 0; at < search.count; ++at)
    {
        const QString name = u"%1 %2.%3"_s.arg(search.pattern).arg(10 + at / 4).arg(at % 4);
        const qint64 size = (at + 1) * 97'000'000ll;
        const int seeds = at * 37 % 100;
        if (!name.contains(filter.value(u"text"_s).toString(), Qt::CaseInsensitive) || seeds < filter.value(u"leastSeeds"_s, -1).toInt())
            continue;
        const QString site = at % 3 ? u"distros"_s : u"archive"_s;
        lines.append(QVariantMap {{u"id"_s, QString::number(at)}, {u"fixed"_s, false}, {u"cells"_s, QStringList {name, TorrentModel::bytes(size), QString::number(seeds), QString::number(at * 13 % 30), site, u"https://example.org/"_s + site, u"2026-11-%1"_s.arg(at % 28 + 1)}}
            , {u"keys"_s, QVariantList {name, double(size), seeds, at * 13 % 30, site, site, at % 28}}});
    }
    return lines;
}

QVariantMap DemoFinder::result(const int id, const QString &line) const
{
    const QString name = u"%1 %2"_s.arg(m_searches.value(id).pattern, line);
    return {{u"name"_s, name}, {u"link"_s, u"magnet:?xt=urn:btih:%1&dn=%2"_s.arg(line.toInt() + 1000, 40, 16, QChar(u'0')).arg(name)}, {u"page"_s, u"https://example.org/"_s}};
}

void DemoFinder::fetch(const int id, const QStringList &lines, const bool ask)
{
    QStringList links;
    for (const QString &line : lines)
        links.append(result(id, line).value(u"link"_s).toString());
    emit found(links, ask);
}

void DemoFinder::setPlugin(const QString &name, const bool on)
{
    for (QVariant &plugin : m_plugins)
    {
        if (QVariantMap map = plugin.toMap(); map.value(u"name"_s) == name)
        {
            map[u"on"_s] = on;
            plugin = map;
        }
    }
    emit pluginsChanged();
}

void DemoFinder::install(const QStringList &sources)
{
    for (const QString &source : sources)
    {
        const QString name = source.section(u'/', -1).section(u'.', 0, 0);
        m_plugins.append(QVariantMap {{u"name"_s, name}, {u"title"_s, name}, {u"version"_s, u"1.0"_s}, {u"url"_s, source}, {u"on"_s, true}, {u"icon"_s, QString()}});
    }
    emit pluginsChanged();
}

void DemoFinder::uninstall(const QString &name)
{
    m_plugins.removeIf([&](const QVariant &plugin) { return plugin.toMap().value(u"name"_s) == name; });
    emit pluginsChanged();
}
