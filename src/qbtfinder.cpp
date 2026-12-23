#include "qbtfinder.h"

#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocale>
#include <QRegularExpression>
#include <QSaveFile>
#include <QUrl>

#include "base/preferences.h"
#include "base/profile.h"
#include "base/search/searchdownloadhandler.h"
#include "base/search/searchpluginmanager.h"
#include "base/utils/foreignapps.h"
#include "torrentmodel.h"

using namespace Qt::Literals;

namespace
{
    /** Words are looked for in any order; those in quotation marks stay together. */
    QStringList wordsOf(const QString &text)
    {
        static const QRegularExpression expression {uR"x("([^"]*)"|(\S+))x"_s};
        QStringList words;
        for (const QRegularExpressionMatch &match : expression.globalMatch(text))
        {
            if (const QString word = match.captured(1) + match.captured(2); !word.isEmpty())
                words.append(word);
        }
        return words;
    }
}

QbtFinder::QbtFinder(QObject *parent)
    : Finder(parent)
{
    // The plugins are asked by a program written in Python, which comes with the engine.
    auto *manager = SearchPluginManager::instance();
    connect(manager, &SearchPluginManager::pluginEnabled, this, &Finder::pluginsChanged);
    connect(manager, &SearchPluginManager::pluginUninstalled, this, &Finder::pluginsChanged);
    connect(manager, &SearchPluginManager::pluginInstalled, this, [this](const QString &name) { emit pluginsChanged(); emit told(tr("Plugin installed: %1").arg(name)); });
    connect(manager, &SearchPluginManager::pluginUpdated, this, [this](const QString &name) { emit pluginsChanged(); emit told(tr("Plugin renewed: %1").arg(name)); });
    connect(manager, &SearchPluginManager::pluginInstallationFailed, this, [this](const QString &name, const QString &why) { emit failed(tr("The plugin %1 could not be installed: %2").arg(name, why)); });
    connect(manager, &SearchPluginManager::pluginUpdateFailed, this, [this](const QString &name, const QString &why) { emit failed(tr("The plugin %1 could not be renewed: %2").arg(name, why)); });
    connect(manager, &SearchPluginManager::checkForUpdatesFailed, this, [this](const QString &why) { emit failed(tr("Could not look for newer plugins: %1").arg(why)); });
    connect(manager, &SearchPluginManager::checkForUpdatesFinished, this, [this](const QHash<QString, SearchPluginVersion> &newer)
    {
        if (newer.isEmpty())
            emit told(tr("All plugins are up to date"));
        for (const QString &name : newer.keys())
            SearchPluginManager::instance()->updatePlugin(name);
    });
    if (QFile file {place(u"History.txt"_s).data()}; file.open(QIODevice::ReadOnly))
        m_history = QString::fromUtf8(file.read(1024 * 1024)).split(u'\n', Qt::SkipEmptyParts).mid(0, Preferences::instance()->searchHistoryLength());
    bringBack();
    lookForPython();
}

QbtFinder::~QbtFinder()
{
    keep();
}

Path QbtFinder::place(const QString &file)
{
    const Path folder = specialFolderLocation(SpecialFolder::Data) / Path(u"SearchUI"_s);
    QDir().mkpath(folder.data());
    return folder / Path(file);
}

void QbtFinder::lookForPython()
{
    const auto python = Utils::ForeignApps::pythonInfo();
    const auto wanted = Utils::ForeignApps::PythonInfo::MINIMUM_SUPPORTED_VERSION;
    m_missing = !python.isValid() ? tr("Search needs Python %1 or newer, and there is none on this computer.").arg(wanted.toString())
        : !python.isSupportedVersion() ? tr("Search needs Python %1 or newer; here is %2.").arg(wanted.toString(), python.version.toString()) : QString();
    emit pluginsChanged();
}

QVariantList QbtFinder::searches() const
{
    QVariantList lines;
    for (const auto &[id, search] : m_searches)
        lines.append(QVariantMap {{u"id"_s, id}, {u"pattern"_s, search.pattern}, {u"count"_s, search.results.size()}, {u"state"_s, int(search.state)}});
    return lines;
}

QVariantList QbtFinder::plugins() const
{
    const auto *manager = SearchPluginManager::instance();
    QStringList names = manager->allPlugins();
    names.sort(Qt::CaseInsensitive);
    QVariantList lines;
    for (const QString &name : names)
    {
        const SearchPluginInfo *plugin = manager->pluginInfo(name);
        lines.append(QVariantMap {{u"name"_s, name}, {u"title"_s, plugin->fullName}, {u"version"_s, plugin->version.toString()}, {u"url"_s, plugin->url}, {u"on"_s, plugin->enabled}
            , {u"icon"_s, plugin->iconPath.isEmpty() ? QString() : QUrl::fromLocalFile(plugin->iconPath.data()).toString()}});
    }
    return lines;
}

void QbtFinder::clearHistory()
{
    m_history.clear();
    QFile::remove(place(u"History.txt"_s).data());
    emit historyChanged();
}

QVariantList QbtFinder::categoriesOf(const QStringList &plugins) const
{
    const auto *manager = SearchPluginManager::instance();
    QStringList names;
    for (const QString &plugin : plugins)
        names += manager->getPluginCategories(plugin);
    names.removeDuplicates();
    names.removeAll(u"all"_s);
    QVariantList lines {QVariantMap {{u"value"_s, u"all"_s}, {u"text"_s, SearchPluginManager::categoryFullName(u"all"_s)}}};
    QMap<QString, QString> byTitle;
    for (const QString &name : names)
        byTitle.insert(SearchPluginManager::categoryFullName(name), name);
    for (const auto &[title, name] : byTitle.asKeyValueRange())
        lines.append(QVariantMap {{u"value"_s, name}, {u"text"_s, title}});
    return lines;
}

int QbtFinder::start(const QString &pattern, const QString &category, const QStringList &plugins)
{
    const QString wanted = pattern.simplified();
    const auto *manager = SearchPluginManager::instance();
    const QStringList used = plugins == QStringList {u"all"_s} ? manager->allPlugins() : plugins == QStringList {u"enabled"_s} ? manager->enabledPlugins() : plugins;
    if (m_missing.isEmpty() && !wanted.isEmpty() && used.isEmpty())
        emit failed(tr("No plugin is on. Add one first."));
    if (!m_missing.isEmpty())
        emit failed(m_missing);
    if (!m_missing.isEmpty() || wanted.isEmpty() || used.isEmpty())
        return 0;

    m_history.removeAll(wanted);
    m_history.prepend(wanted);
    m_history = m_history.mid(0, Preferences::instance()->searchHistoryLength());
    if (QSaveFile file {place(u"History.txt"_s).data()}; file.open(QIODevice::WriteOnly))
    {
        file.write(m_history.join(u'\n').toUtf8());
        file.commit();
    }
    emit historyChanged();

    const int id = ++m_last;
    m_searches[id] = {wanted, category, used, AtWork, {}, {}};
    begin(id);
    return id;
}

void QbtFinder::begin(const int id)
{
    Search &search = m_searches.at(id);
    search.state = AtWork;
    search.results.clear();
    SearchHandler *handler = SearchPluginManager::instance()->startSearch(search.pattern, search.category, search.plugins);
    handler->setParent(this);
    search.handler = handler;
    const auto mine = [this, id, handler]() -> Search *
    {
        const auto found = m_searches.find(id);
        return found != m_searches.end() && found->second.handler == handler ? &found->second : nullptr;
    };
    connect(handler, &SearchHandler::newSearchResults, this, [this, id, mine](const QList<SearchResult> &results)
    {
        if (Search *search = mine())
        {
            search->results += results;
            emit searchesChanged();
            emit resultsChanged(id);
        }
    });
    connect(handler, &SearchHandler::searchFinished, this, [this, handler, mine](const bool stopped)
    {
        if (Search *search = mine())
            end(*search, stopped ? Stopped : search->results.isEmpty() ? Empty : Finished);
        handler->deleteLater();
    });
    connect(handler, &SearchHandler::searchFailed, this, [this, handler, mine](const QString &why)
    {
        if (Search *search = mine())
        {
            end(*search, Failed);
            emit failed(tr("The search has failed: %1").arg(why));
        }
        handler->deleteLater();
    });
    emit searchesChanged();
    emit resultsChanged(id);
}

void QbtFinder::end(Search &search, const State state)
{
    search.state = state;
    search.handler = nullptr;
    emit searchesChanged();
}

void QbtFinder::again(const int id)
{
    if (const auto found = m_searches.find(id); found != m_searches.end())
    {
        stop(id);
        if (found->second.plugins.isEmpty()) // from an earlier start
            found->second.plugins = SearchPluginManager::instance()->enabledPlugins();
        if (!m_missing.isEmpty() || found->second.plugins.isEmpty())
            emit failed(m_missing.isEmpty() ? tr("No plugin is on. Add one first.") : m_missing);
        else
            begin(id);
    }
}

void QbtFinder::stop(const int id)
{
    const auto found = m_searches.find(id);
    if (found == m_searches.end() || !found->second.handler)
        return;
    SearchHandler *handler = found->second.handler;
    end(found->second, Stopped);
    handler->cancelSearch();
}

void QbtFinder::close(const int id)
{
    stop(id);
    m_searches.erase(id);
    emit searchesChanged();
}

QVariantList QbtFinder::results(const int id, const QVariantMap &filter) const
{
    QVariantList lines;
    const auto found = m_searches.find(id);
    if (found == m_searches.end())
        return lines;
    const Search &search = found->second;
    const auto words = [](const QString &text) { return wordsOf(text); };
    // Sites also answer with what has other names; those are shown only when asked for.
    const QStringList pattern = filter.value(u"everywhere"_s).toBool() ? QStringList() : words(search.pattern);
    const bool isExpression = filter.value(u"regex"_s).toBool();
    const QString text = filter.value(u"text"_s).toString();
    const QRegularExpression expression {isExpression ? text : QString(), QRegularExpression::CaseInsensitiveOption};
    const QStringList wanted = isExpression ? QStringList() : words(text);
    const auto within = [&](const qint64 value, const QString &least, const QString &most)
    {
        const double low = filter.value(least, -1).toDouble(), high = filter.value(most, -1).toDouble();
        return (low < 0 || double(value) >= low) && (high < 0 || double(value) <= high);
    };
    const auto number = [](const qint64 value) { return value < 0 ? QString() : QLocale().toString(value); };
    for (qsizetype at = 0; at < search.results.size(); ++at)
    {
        const SearchResult &result = search.results.at(at);
        const auto has = [&](const QString &word) { return result.fileName.contains(word, Qt::CaseInsensitive); };
        if (!std::ranges::all_of(pattern, has) || !std::ranges::all_of(wanted, has) || (isExpression && !expression.match(result.fileName).hasMatch())
            || !within(result.nbSeeders, u"leastSeeds"_s, u"mostSeeds"_s) || !within(result.fileSize, u"leastSize"_s, u"mostSize"_s))
            continue;
        const QDateTime date = result.pubDate.toLocalTime();
        lines.append(QVariantMap {{u"id"_s, QString::number(at)}, {u"fixed"_s, false}
            , {u"cells"_s, QStringList {result.fileName, result.fileSize < 0 ? QString() : TorrentModel::bytes(result.fileSize), number(result.nbSeeders), number(result.nbLeechers), result.engineName, result.siteUrl
                , date.isValid() ? QLocale().toString(date.date(), QLocale::ShortFormat) : QString()}}
            , {u"keys"_s, QVariantList {result.fileName, double(result.fileSize), double(result.nbSeeders), double(result.nbLeechers), result.engineName, result.siteUrl, date.isValid() ? double(date.toSecsSinceEpoch()) : 0.0}}});
    }
    return lines;
}

QVariantMap QbtFinder::result(const int id, const QString &line) const
{
    const auto found = m_searches.find(id);
    if (found == m_searches.end())
        return {};
    const SearchResult result = found->second.results.value(line.toInt());
    const QUrl page {result.descrLink};
    return {{u"name"_s, result.fileName}, {u"link"_s, result.fileUrl}, {u"page"_s, page.scheme() == u"http" || page.scheme() == u"https" ? result.descrLink : QString()}};
}

void QbtFinder::fetch(const int id, const QStringList &lines, const bool ask)
{
    const auto search = m_searches.find(id);
    if (search == m_searches.end())
        return;
    QStringList ready;
    for (const QString &line : lines)
    {
        const SearchResult result = search->second.results.value(line.toInt());
        if (result.fileUrl.isEmpty())
            continue;
        if (result.fileUrl.startsWith(u"magnet:", Qt::CaseInsensitive))
        {
            ready.append(result.fileUrl);
            continue;
        }
        // Some sites want a visitor to be logged in, so the plugin gets the file.
        SearchDownloadHandler *handler = SearchPluginManager::instance()->downloadTorrent(result.engineName, result.fileUrl);
        connect(handler, &SearchDownloadHandler::downloadFinished, this, [this, handler, ask, name = result.fileName](const QString &path, const QString &why)
        {
            if (path.isEmpty())
                emit failed(tr("Could not get %1: %2").arg(name, why));
            else
                emit found(QStringList {path}, ask);
            handler->deleteLater();
        });
    }
    if (!ready.isEmpty())
        emit found(ready, ask);
}

void QbtFinder::setPlugin(const QString &name, const bool on)
{
    SearchPluginManager::instance()->enablePlugin(name, on);
}

void QbtFinder::install(const QStringList &sources)
{
    for (const QString &source : sources)
    {
        if (const QString wanted = source.trimmed(); !wanted.isEmpty())
            SearchPluginManager::instance()->installPlugin(wanted);
    }
}

void QbtFinder::uninstall(const QString &name)
{
    SearchPluginManager::instance()->uninstallPlugin(name);
}

void QbtFinder::update()
{
    SearchPluginManager::instance()->checkForUpdates();
}

void QbtFinder::keep() const
{
    const auto *preferences = Preferences::instance();
    const QString file = place(u"Searches.json"_s).data();
    if (!preferences->storeSearchJobs())
    {
        QFile::remove(file);
        return;
    }
    QJsonArray searches;
    for (const auto &[id, search] : m_searches)
    {
        QJsonArray results;
        for (const SearchResult &one : preferences->storeSearchJobResults() ? search.results : QList<SearchResult>())
            results.append(QJsonArray {one.fileName, one.fileUrl, double(one.fileSize), double(one.nbSeeders), double(one.nbLeechers), one.engineName, one.siteUrl, one.descrLink, double(one.pubDate.isValid() ? one.pubDate.toSecsSinceEpoch() : 0)});
        searches.append(QJsonObject {{u"pattern"_s, search.pattern}, {u"category"_s, search.category}, {u"plugins"_s, QJsonArray::fromStringList(search.plugins)}, {u"results"_s, results}});
    }
    if (QSaveFile out {file}; out.open(QIODevice::WriteOnly))
    {
        out.write(QJsonDocument(searches).toJson(QJsonDocument::Compact));
        out.commit();
    }
}

void QbtFinder::bringBack()
{
    QFile file {place(u"Searches.json"_s).data()};
    if (!Preferences::instance()->storeSearchJobs() || !file.open(QIODevice::ReadOnly) || file.size() > 50 * 1024 * 1024)
        return;
    for (const QJsonValue &value : QJsonDocument::fromJson(file.readAll()).array())
    {
        const QJsonObject stored = value.toObject();
        Search search {stored[u"pattern"].toString(), stored[u"category"].toString(u"all"_s), {}, Finished, {}, {}};
        if (search.pattern.isEmpty())
            continue;
        for (const QJsonValue &plugin : stored[u"plugins"].toArray())
            search.plugins.append(plugin.toString());
        for (const QJsonValue &one : stored[u"results"].toArray())
        {
            const QJsonArray parts = one.toArray();
            const qint64 date = parts[8].toInteger();
            search.results.append({parts[0].toString(), parts[1].toString(), parts[2].toInteger(), parts[3].toInteger(), parts[4].toInteger(), parts[5].toString(), parts[6].toString(), parts[7].toString()
                , date > 0 ? QDateTime::fromSecsSinceEpoch(date) : QDateTime()});
        }
        m_searches[++m_last] = search;
    }
}
