#include "demoadding.h"

#include <QFileInfo>

#include "demolist.h"

using namespace Qt::Literals;

void DemoAdding::add(const QString &source, const QVariantMap &options)
{
    const QString trimmed = source.trimmed();
    if (trimmed.isEmpty())
        return;
    if (trimmed.startsWith(u"wrong"))
        emit failed(tr("Could not add %1: %2").arg(trimmed, u"pretended"_s));
    else if (m_list->has(trimmed))
        emit failed(tr("%1 is already in the list").arg(trimmed));
    else
        m_list->put(trimmed, options);
}

void DemoAdding::look(const QString &source)
{
    dropLooked();
    if (source.startsWith(u"wrong"))
    {
        emit looked({{u"source"_s, source}, {u"problem"_s, tr("Could not add %1: %2").arg(source, u"pretended"_s)}});
        return;
    }
    if (m_list->has(source))
    {
        emit failed(tr("%1 is already in the list").arg(source));
        emit looked({{u"source"_s, source}, {u"problem"_s, QString()}});
        return;
    }
    m_looked = source;
    m_priorities = {FileModel::Normal, FileModel::Normal, FileModel::Normal, FileModel::Skip};
    newFiles()->setFiles({{u"Film/Film.mkv"_s, 4'000'000'000}, {u"Film/Subtitles/English.srt"_s, 90'000}, {u"Film/Subtitles/Ukrainian.srt"_s, 95'000}, {u"Film/Sample.mkv"_s, 30'000'000}});
    setNewPriority({}, FileModel::Normal);
    emit looked({{u"source"_s, source}, {u"name"_s, source}, {u"known"_s, true}, {u"private"_s, false}, {u"size"_s, TorrentModel::bytes(4'030'185'000)}, {u"hash"_s, u"0123456789abcdef0123456789abcdef01234567"_s}
        , {u"date"_s, u"23.12.2026"_s}, {u"creator"_s, QString()}, {u"comment"_s, u"Made up"_s}});
}

void DemoAdding::setNewPriority(const QList<int> &files, const int priority)
{
    if (m_looked.isEmpty())
        return;
    QList<TorrentFileState> states;
    for (const int file : files)
        m_priorities[file] = priority;
    for (const int one : std::as_const(m_priorities))
        states.append({0, one});
    newFiles()->setStates(states);
}

QString DemoAdding::addLooked(const QVariantMap &options)
{
    if (m_looked.isEmpty())
        return tr("Nothing is known of this torrent yet");
    if (const QString wrong = wrongFolder(options); !wrong.isEmpty())
        return wrong;
    if (std::ranges::all_of(m_priorities, [](const int priority) { return priority == FileModel::Skip; }))
        return tr("No file is chosen");
    const QString source = m_looked;
    dropLooked();
    m_list->put(source, options);
    return {};
}

void DemoAdding::dropLooked()
{
    if (m_looked.isEmpty())
        return;
    m_looked.clear();
    newFiles()->setFiles({});
}

QVariantMap DemoAdding::usualOptions() const
{
    return {{u"folder"_s, m_folder}, {u"unfinished"_s, false}, {u"unfinishedFolder"_s, m_folder + u"/temp"_s}, {u"start"_s, true}, {u"top"_s, false}, {u"managed"_s, false}, {u"stopAt"_s, u"never"_s}, {u"layout"_s, u"asIs"_s}};
}

QVariantMap DemoAdding::foldersOf(const QString &category, const bool managed) const
{
    const QString own = m_list->categoryOptions(category).value(u"folder"_s).toString();
    const QString folder = !managed || category.isEmpty() ? m_folder : own.isEmpty() ? m_folder + u'/' + category : own;
    return {{u"folder"_s, folder}, {u"unfinished"_s, false}, {u"unfinishedFolder"_s, QString()}};
}

QVariantList DemoAdding::watched() const
{
    QVariantList result;
    for (const auto &[path, options] : m_watched.asKeyValueRange())
        result.append(QVariantMap {{u"path"_s, path}, {u"options"_s, options}});
    return result;
}

QString DemoAdding::watch(const QString &path, const QVariantMap &options)
{
    if (!QFileInfo(path).isDir())
        return tr("There is no such folder: %1").arg(path);
    if (const QString wrong = wrongFolder(options); !wrong.isEmpty())
        return wrong;
    m_watched.insert(path, options);
    return {};
}

void DemoAdding::make(const QVariantMap &job)
{
    // Told later, as the real one does.
    const bool there = QFileInfo::exists(job.value(u"path"_s).toString());
    QMetaObject::invokeMethod(this, [this, there] { emit made({}, there ? tr("Nothing is written here, as all torrents are made up") : tr("The torrent could not be made")); }, Qt::QueuedConnection);
}

int DemoAdding::piecesOf(const QVariantMap &job) const { return QFileInfo::exists(job.value(u"path"_s).toString()) ? 900 : 0; }
