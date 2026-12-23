#include "engine.h"

#include <QClipboard>
#include <QCollator>
#include <cmath>
#include <QFileInfo>
#include <QTime>
#include <algorithm>
#include <QDesktopServices>
#include <QDir>
#include <QGuiApplication>
#include <QProcess>

using namespace Qt::Literals;

Engine::Engine(QObject *parent)
    : QObject(parent)
    , m_counts(TorrentModel::FilterCount, 0)
{
    connect(&m_selection, &RowSelection::changed, this, &Engine::refreshFiles);
    // Selecting many rows with the keyboard tells of every one of them.
    connect(&m_selection, &RowSelection::changed, this, [this] { if (currentId() != m_followedOf && !m_followed.isEmpty()) refreshFollowed(); });
    m_looking.setInterval(1000);
    connect(&m_looking, &QTimer::timeout, this, &Engine::refreshFollowed);
    connect(&m_files, &FileModel::asked, this, [this](const QList<int> &files, const int priority)
    {
        if (m_filesOf == 0)
            return;
        setFilePriority(m_filesOf, files, priority);
        refreshFiles();
    });
    connect(&m_newFiles, &FileModel::asked, this, &Engine::setNewPriority);
}

QString Engine::down() const { return TorrentModel::tr("%1/s").arg(TorrentModel::bytes(m_down)); }
QString Engine::up() const { return TorrentModel::tr("%1/s").arg(TorrentModel::bytes(m_up)); }

QVariantMap Engine::foldersOf(const QString &, bool) const { return {}; }
QVariantMap Engine::limitsOfSelected() const { return {}; }
QString Engine::setLimits(const QVariantMap &) { return {}; }
QString Engine::renameFile(int, const QString &) { return {}; }
QVariantList Engine::watched() const { return {}; }
QString Engine::watch(const QString &, const QVariantMap &) { return {}; }
void Engine::unwatch(const QString &) {}
void Engine::make(const QVariantMap &) {}
void Engine::stopMaking() {}
int Engine::piecesOf(const QVariantMap &) const { return 0; }

void Engine::show(const QList<Torrent> &torrents)
{
    m_model.update(torrents);
    m_counts.fill(0);
    m_down = m_up = 0;
    for (const Torrent &torrent : torrents)
    {
        for (int filter = 0; filter < TorrentModel::FilterCount; ++filter)
            m_counts[filter] += TorrentModel::passes(torrent, filter);
        m_down += torrent.down;
        m_up += torrent.up;
    }
    countGroups(torrents);
    refreshFiles();
    emit updated();
}

void Engine::setFollowed(const QString &what)
{
    if (what == m_followed)
        return;
    m_followed = what;
    refreshFiles();
    refreshFollowed();
    emit followedChanged();
}

int Engine::currentId() const
{
    const int row = m_selection.currentRow();
    return m_selection.count() > 0 && row >= 0 && row < m_model.rowCount() ? m_model.at(row).id : 0;
}

void Engine::refreshFollowed()
{
    const bool wanted = !m_followed.isEmpty() && m_followed != u"files";
    const int id = wanted ? currentId() : 0;
    if (id != m_followedOf || m_followed != m_followedBefore)
    {
        // Nothing of another torrent may stay while the answer is awaited.
        m_followedOf = id;
        m_followedBefore = m_followed;
        m_lines.clear();
        m_pieces.clear();
        m_spread.clear();
        emit linesChanged();
        emit piecesChanged();
    }
    if (id == 0)
    {
        m_looking.stop();
        return;
    }
    if (!m_looking.isActive())
        m_looking.start();
    askFor(id, m_followed);
}

QVariantMap Engine::line(const QString &id, const QStringList &cells, const QVariantList &keys, const bool fixed)
{
    return {{u"id"_s, id}, {u"cells"_s, cells}, {u"keys"_s, keys}, {u"fixed"_s, fixed}};
}

void Engine::tell(const int id, const QString &kind, const QVariantList &lines)
{
    if (id != m_followedOf || kind != m_followed || lines == m_lines)
        return;
    m_lines = lines;
    emit linesChanged();
}

void Engine::tellPieces(const int id, const QList<float> &pieces, const QList<float> &spread)
{
    if (id != m_followedOf || m_followed != u"pieces" || (pieces == m_pieces && spread == m_spread))
        return;
    m_pieces = pieces;
    m_spread = spread;
    emit piecesChanged();
}

void Engine::copyText(const QString &text) { QGuiApplication::clipboard()->setText(text); }

void Engine::readFilesAgain()
{
    m_filesStale = true;
    refreshFiles();
}

void Engine::refreshFiles()
{
    const int row = m_selection.currentRow();
    const int id = (m_followed == u"files") && m_selection.count() > 0 && row >= 0 && row < m_model.rowCount() ? m_model.at(row).id : 0;
    const QList<TorrentFileState> states = id ? fileStatesOf(id) : QList<TorrentFileState>();
    // The files of a magnet link come later than the torrent.
    if (id != m_filesOf || m_filesStale || states.size() != m_files.files())
    {
        m_filesOf = id;
        m_files.setFiles(id ? filesOf(id) : QList<TorrentFile>());
        m_filesStale = false;
    }
    m_files.setStates(states);
}

void Engine::countGroups(const QList<Torrent> &torrents)
{
    QHash<QString, int> categories;
    QHash<QString, int> tags;
    int withoutTag = 0;
    for (const Torrent &torrent : torrents)
    {
        ++categories[torrent.category];
        withoutTag += torrent.tags.isEmpty();
        for (const QString &tag : torrent.tags)
            ++tags[tag];
    }
    const QCollator order = TorrentModel::collator();
    QHash<QString, int> trackers;
    int troubles[3] {};
    int withoutTracker = 0;
    for (const Torrent &torrent : torrents)
    {
        withoutTracker += torrent.trackers.isEmpty();
        for (const QString &tracker : torrent.trackers)
            ++trackers[tracker];
        for (int bit = 0; bit < 3; ++bit)
            troubles[bit] += (torrent.trackerTrouble >> bit) & 1;
    }
    const auto list = [&](QStringList names, const QHash<QString, int> &counts, const int without)
    {
        names.removeAll(QString());
        std::ranges::sort(names, [&](const QString &a, const QString &b) { return order.compare(a, b) < 0; });
        QVariantList result {QVariantMap {{u"name"_s, QString()}, {u"count"_s, without}, {u"filter"_s, u"="_s}}};
        for (const QString &name : std::as_const(names))
            result.append(QVariantMap {{u"name"_s, name}, {u"count"_s, counts.value(name)}, {u"filter"_s, u'=' + name}});
        return result;
    };
    const QVariantList nextCategories = list(categoryNames(), categories, categories.value({}));
    const QVariantList nextTags = list(tagNames(), tags, withoutTag);
    QVariantList nextTrackers = list(trackers.keys(), trackers, withoutTracker);
    for (int bit = 2; bit >= 0; --bit)
        nextTrackers.insert(1, QVariantMap {{u"name"_s, QString()}, {u"count"_s, troubles[bit]}, {u"filter"_s, u'!' + QString::number(1 << bit)}});
    if (nextCategories == m_categories && nextTags == m_tags && nextTrackers == m_trackers)
        return;
    m_trackers = nextTrackers;
    m_categories = nextCategories;
    m_tags = nextTags;
    // A filter by something that is gone would show nothing for ever.
    const auto gone = [](const QString &filter, const QVariantList &all)
    {
        return filter.size() > 1 && std::ranges::none_of(all, [&](const QVariant &one) { return one.toMap().value(u"name"_s).toString() == QStringView(filter).sliced(1); });
    };
    if (gone(m_model.category(), m_categories))
        m_model.setCategory({});
    if (m_model.tracker().startsWith(u'=') && gone(m_model.tracker(), m_trackers))
        m_model.setTracker({});
    if (gone(m_model.tag(), m_tags))
        m_model.setTag({});
    emit groupsChanged();
}

void Engine::copy(const QString &what) const
{
    QStringList lines;
    for (const QModelIndex &index : m_selection.selectedRows())
    {
        const Torrent &torrent = m_model.at(index.row());
        lines.append(what == u"name" ? torrent.name : textOf(torrent.id, what));
    }
    QGuiApplication::clipboard()->setText(lines.join(u'\n'));
}

namespace
{
    void showInFolder(const QFileInfo &file)
    {
#if defined(Q_OS_WIN)
        if (file.exists())
        {
            // The Explorer wants its argument in a way of its own.
            QProcess explorer;
            explorer.setProgram(u"explorer.exe"_s);
            explorer.setNativeArguments(u"/select,\"%1\""_s.arg(QDir::toNativeSeparators(file.absoluteFilePath())));
            explorer.startDetached();
            return;
        }
#elif defined(Q_OS_MACOS)
        if (file.exists())
        {
            QProcess::startDetached(u"/usr/bin/open"_s, {u"-R"_s, file.absoluteFilePath()});
            return;
        }
#endif
        QDesktopServices::openUrl(QUrl::fromLocalFile(file.absolutePath()));
    }
}

void Engine::openFolder() const
{
    const int row = m_selection.currentRow();
    if (row >= 0 && row < m_model.rowCount())
        showInFolder(QFileInfo(contentOf(m_model.at(row).id)));
}

void Engine::openContent()
{
    const int row = m_selection.currentRow();
    if (row < 0 || row >= m_model.rowCount())
        return;
    const QString content = contentOf(m_model.at(row).id);
    if (!QFileInfo::exists(content))
        emit failed(tr("This is not there yet: %1").arg(QDir::toNativeSeparators(content)));
    else
        QDesktopServices::openUrl(QUrl::fromLocalFile(content));
}

QString Engine::placeOf(int, const QString &) const { return {}; }

void Engine::openFile(const int row, const bool inFolder)
{
    const QString place = m_filesOf ? placeOf(m_filesOf, m_files.pathOf(row)) : QString();
    if (place.isEmpty())
        return;
    if (inFolder)
        showInFolder(QFileInfo(place));
    else if (!QFileInfo::exists(place))
        emit failed(tr("This is not there yet: %1").arg(QDir::toNativeSeparators(place)));
    else
        QDesktopServices::openUrl(QUrl::fromLocalFile(place));
}

QVariantMap Engine::settings() const
{
    QVariantMap values;
    for (const Setting &setting : settingList())
    {
        if (setting.kind != Setting::Kind::Action && setting.kind != Setting::Kind::Secret)
            values.insert(setting.key, setting.get());
    }
    return values;
}

QVariantList Engine::settingLines() const
{
    static const QHash<Setting::Kind, QString> kinds {{Setting::Kind::Switch, u"switch"_s}, {Setting::Kind::Number, u"number"_s}, {Setting::Kind::Real, u"real"_s}, {Setting::Kind::Text, u"text"_s}
        , {Setting::Kind::Secret, u"secret"_s}, {Setting::Kind::Folder, u"folder"_s}, {Setting::Kind::File, u"file"_s}, {Setting::Kind::Lines, u"lines"_s}, {Setting::Kind::Choice, u"choice"_s}
        , {Setting::Kind::Time, u"time"_s}, {Setting::Kind::Action, u"action"_s}};
    QVariantList lines;
    for (const Setting &setting : settingList())
    {
        QVariant value = setting.kind == Setting::Kind::Secret ? QVariant(QString()) : setting.get();
        if (setting.kind == Setting::Kind::Folder || setting.kind == Setting::Kind::File)
            value = QDir::toNativeSeparators(value.toString());
        lines.append(QVariantMap {{u"key"_s, setting.key}, {u"page"_s, setting.page}, {u"group"_s, setting.group}, {u"name"_s, setting.name}, {u"hint"_s, setting.hint}, {u"kind"_s, kinds.value(setting.kind)}
            , {u"least"_s, setting.least}, {u"most"_s, setting.most}, {u"optional"_s, setting.optional}, {u"needs"_s, setting.needs}, {u"choices"_s, setting.choices}, {u"value"_s, value}});
    }
    return lines;
}

QString Engine::actSetting(const QString &key)
{
    for (const Setting &setting : settingList())
    {
        if (setting.key == key && setting.kind == Setting::Kind::Action)
            setting.set({});
    }
    return {};
}

QString Engine::change(const QVariantMap &settings)
{
    QList<Setting> changed;
    for (const Setting &setting : settingList())
    {
        const auto given = settings.constFind(setting.key);
        if (given == settings.cend())
            continue;
        const auto wrong = [&](const QString &what) { return u"%1: %2"_s.arg(setting.name, what); };
        switch (setting.kind)
        {
        case Setting::Kind::Number:
        case Setting::Kind::Real:
        {
            bool isNumber = false;
            const double value = given->toDouble(&isNumber);
            const bool isNone = setting.optional && value == -1;
            const bool sound = isNumber && std::isfinite(value) && (isNone || (value >= setting.least && value <= setting.most)) && (setting.kind == Setting::Kind::Real || value == std::floor(value));
            if (!sound)
                return wrong((setting.kind == Setting::Kind::Real ? tr("a number from %1 to %2") : tr("a whole number from %1 to %2")).arg(qint64(setting.least)).arg(qint64(setting.most)));
            break;
        }
        case Setting::Kind::Folder:
            if (const QString folder = given->toString().trimmed(); setting.key == u"folder" ? !QDir::isAbsolutePath(folder) || !QFileInfo(folder).isDir() : !folder.isEmpty() && !QDir::isAbsolutePath(folder) && folder != setting.get().toString())
                return tr("There is no such folder: %1").arg(folder);
            break;
        case Setting::Kind::File:
            if (const QString file = given->toString().trimmed(); !file.isEmpty() && !QFileInfo(file).isFile())
                return tr("There is no such file: %1").arg(file);
            break;
        case Setting::Kind::Time:
            if (!QTime::fromString(given->toString().trimmed(), u"H:mm"_s).isValid())
                return wrong(tr("a time such as 08:30"));
            break;
        case Setting::Kind::Choice:
            if (std::ranges::none_of(setting.choices, [&](const QVariant &choice) { return choice.toMap().value(u"value"_s) == *given; }))
                return wrong(tr("nothing is chosen"));
            break;
        case Setting::Kind::Secret:
            if (given->toString().isEmpty())
                continue;
            break;
        case Setting::Kind::Action:
            continue;
        default:
            break;
        }
        const QVariant now = setting.kind == Setting::Kind::Secret ? QVariant() : setting.get();
        const bool same = setting.kind == Setting::Kind::Folder || setting.kind == Setting::Kind::File
            ? QDir::fromNativeSeparators(given->toString().trimmed()) == QDir::fromNativeSeparators(now.toString())
            : setting.kind == Setting::Kind::Number || setting.kind == Setting::Kind::Real ? given->toDouble() == now.toDouble() : *given == now;
        if (!same)
            changed.append(setting);
    }
    return changed.isEmpty() ? QString() : apply(changed, settings);
}

void Engine::setReady()
{
    if (m_ready)
        return;
    m_ready = true;
    emit readyChanged();
}

QList<int> Engine::selectedIds() const
{
    QList<int> ids;
    for (const QModelIndex &index : m_selection.selectedRows())
        ids.append(m_model.at(index.row()).id);
    return ids;
}

QVariantMap Engine::moreDetails(int) const { return {}; }

QVariantMap Engine::details(const int row) const
{
    if (row < 0 || row >= m_model.rowCount())
        return {};
    using M = TorrentModel;
    const Torrent &torrent = m_model.at(row);
    const QVariantMap more = moreDetails(torrent.id);
    QVariantList fields;
    const auto add = [&](const QString &name, const QString &text) { fields.append(QStringList {name, text.isEmpty() ? u"—"_s : text}); };
    const auto column = [&](const int one) { return m_model.text(row, one); };
    const auto average = [&](const qint64 bytes) { return M::speed(torrent.timeActive > 0 ? bytes / torrent.timeActive : 0); };
    const auto with = [](const QString &text, const QString &inside) { return inside.isEmpty() ? text : u"%1 (%2)"_s.arg(text, inside); };

    for (const int one : {M::Status, M::Size, M::Progress, M::Eta, M::Down, M::Up})
        add(M::title(one), column(one));
    add(tr("Usual download"), average(torrent.downloaded));
    add(tr("Usual upload"), average(torrent.uploaded));
    add(M::title(M::Downloaded), with(column(M::Downloaded), tr("%1 now").arg(column(M::SessionDown))));
    add(M::title(M::Uploaded), with(column(M::Uploaded), tr("%1 now").arg(column(M::SessionUp))));
    for (const int one : {M::DownLimit, M::UpLimit, M::Seeds, M::Peers})
        add(M::title(one), column(one));
    add(tr("Connections"), more.value(u"connections"_s).toString());
    for (const int one : {M::Ratio, M::RatioLimit, M::Popularity, M::Availability, M::TimeActive, M::Reannounce, M::LastActivity, M::SeenComplete, M::Added, M::Finished, M::Created})
        add(M::title(one), column(one));
    add(tr("Wasted"), more.value(u"wasted"_s).toString());
    add(tr("Pieces"), more.value(u"pieces"_s).toString());
    for (const int one : {M::Private, M::Category, M::Tags})
        add(M::title(one), column(one));

    // These need the whole width, and somebody may want to copy them.
    QVariantList wide;
    const auto addWide = [&](const QString &name, const QString &text) { if (!text.isEmpty()) wide.append(QStringList {name, text}); };
    addWide(tr("Problem"), more.value(u"problem"_s).toString());
    for (const int one : {M::Folder, M::UnfinishedFolder, M::HashV1, M::HashV2})
        addWide(M::title(one), column(one));
    addWide(tr("Made with"), more.value(u"creator"_s).toString());
    addWide(tr("Comment"), more.value(u"comment"_s).toString());
    return {{u"name"_s, torrent.name}, {u"progress"_s, torrent.progress}, {u"state"_s, int(torrent.state)}, {u"fields"_s, fields}, {u"wide"_s, wide}};
}

QString Engine::madeOf() const
{
    return u"Qt %1"_s.arg(QString::fromLatin1(qVersion()));
}
