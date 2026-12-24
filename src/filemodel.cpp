#include "filemodel.h"

#include <cmath>
#include <map>
#include <memory>

#include "torrentmodel.h"

FileModel::FileModel(QObject *parent)
    : QAbstractListModel(parent)
    , m_collator(TorrentModel::collator())
{
}

int FileModel::rowCount(const QModelIndex &parent) const { return parent.isValid() ? 0 : count(); }

QHash<int, QByteArray> FileModel::roleNames() const
{
    return {{NameRole, "name"}, {DepthRole, "depth"}, {FolderRole, "folder"}, {OpenRole, "open"}, {SizeRole, "size"}, {ProgressRole, "progress"}
        , {PercentRole, "percent"}, {TickRole, "tick"}, {PriorityRole, "priority"}, {PriorityNameRole, "priorityName"}};
}

QVariant FileModel::data(const QModelIndex &index, const int role) const
{
    if (!checkIndex(index, CheckIndexOption::IndexIsValid))
        return {};
    const Node &node = m_nodes.at(m_shown.at(index.row()));
    switch (role)
    {
    case Qt::DisplayRole:
    case NameRole: return node.name;
    case DepthRole: return node.depth;
    case FolderRole: return node.file < 0;
    case OpenRole: return node.open;
    case SizeRole: return TorrentModel::bytes(node.size);
    case ProgressRole: return node.progress;
    case PercentRole: return TorrentModel::percent(node.progress);
    case TickRole: return node.tick;
    case PriorityRole: return node.priority;
    case PriorityNameRole:
        switch (node.priority)
        {
        case Skip: return tr("Skip");
        case Normal: return tr("Normal");
        case High: return tr("High");
        case Highest: return tr("Highest");
        default: return tr("Mixed");
        }
    }
    return {};
}

void FileModel::setFiles(const QList<TorrentFile> &files)
{
    struct Folder
    {
        std::map<QString, std::unique_ptr<Folder>> folders;
        QList<int> files;
    };
    Folder top;
    for (int i = 0; i < files.size(); ++i)
    {
        Folder *folder = &top;
        const QStringList parts = files.at(i).path.split(u'/', Qt::SkipEmptyParts);
        for (qsizetype part = 0; part + 1 < parts.size(); ++part)
        {
            std::unique_ptr<Folder> &next = folder->folders[parts.at(part)];
            if (!next)
                next = std::make_unique<Folder>();
            folder = next.get();
        }
        folder->files.append(i);
    }

    const auto nameOf = [&](const int file) { return files.at(file).path.section(u'/', -1); };
    beginResetModel();
    m_nodes.clear();
    m_files = files.size();
    const auto put = [&](const auto &self, Folder &folder, const int depth) -> void
    {
        QStringList names;
        for (const auto &[name, inside] : folder.folders)
            names.append(name);
        std::ranges::sort(names, [&](const QString &a, const QString &b) { return m_collator.compare(a, b) < 0; });
        for (const QString &name : std::as_const(names))
        {
            const qsizetype place = m_nodes.size();
            m_nodes.append(Node {.name = name, .depth = depth, .open = depth == 0});
            self(self, *folder.folders.at(name), depth + 1);
            m_nodes[place].under = int(m_nodes.size() - place - 1);
        }
        std::ranges::sort(folder.files, [&](const int a, const int b) { return m_collator.compare(nameOf(a), nameOf(b)) < 0; });
        for (const int file : std::as_const(folder.files))
            m_nodes.append(Node {.name = nameOf(file), .file = file, .depth = depth, .size = files.at(file).size});
    };
    put(put, top, 0);
    m_shown = visible();
    endResetModel();
    emit countChanged();
}

void FileModel::setStates(const QList<TorrentFileState> &states)
{
    if (states.size() != m_files)
        return;

    const QList<Node> before = m_nodes;
    // From the end, so that what is in a folder is known before the folder.
    for (qsizetype i = m_nodes.size() - 1; i >= 0; --i)
    {
        Node &node = m_nodes[i];
        if (node.file >= 0)
        {
            node.progress = states.at(node.file).progress;
            node.priority = states.at(node.file).priority;
            node.tick = node.priority == Skip ? 0 : 2;
            node.wanted = node.tick ? node.size : 0;
            continue;
        }
        node.size = node.wanted = 0;
        double done = 0;
        double doneOfAll = 0;
        bool first = true;
        for (qsizetype one = i + 1; one <= i + node.under; one += m_nodes.at(one).under + 1)
        {
            const Node &inside = m_nodes.at(one);
            node.size += inside.size;
            // What is skipped does not keep a folder from being complete.
            node.wanted += inside.wanted;
            done += double(inside.wanted) * inside.progress;
            doneOfAll += double(inside.size) * inside.progress;
            node.priority = first || node.priority == inside.priority ? inside.priority : int(Mixed);
            node.tick = first || node.tick == inside.tick ? inside.tick : 1;
            first = false;
        }
        node.progress = node.wanted > 0 ? done / double(node.wanted) : node.size > 0 ? doneOfAll / double(node.size) : 0;
    }

    for (int row = 0; row < m_shown.size(); ++row)
    {
        const Node &old = before.at(m_shown.at(row));
        const Node &now = m_nodes.at(m_shown.at(row));
        if (old.progress != now.progress || old.priority != now.priority || old.tick != now.tick || old.size != now.size)
            emit dataChanged(index(row), index(row), {SizeRole, ProgressRole, PercentRole, TickRole, PriorityRole, PriorityNameRole});
    }
}

QList<int> FileModel::visible() const
{
    QList<int> rows;
    for (int place = 0; place < m_nodes.size(); ++place)
    {
        rows.append(place);
        if (m_nodes.at(place).file < 0 && !m_nodes.at(place).open)
            place += m_nodes.at(place).under;
    }
    return rows;
}

bool FileModel::isFolder(const int row) const { return row >= 0 && row < count() && m_nodes.at(m_shown.at(row)).file < 0; }

bool FileModel::isOpen(const int row) const { return isFolder(row) && m_nodes.at(m_shown.at(row)).open; }

int FileModel::parentOf(const int row) const
{
    if (row < 0 || row >= count())
        return -1;
    const int depth = m_nodes.at(m_shown.at(row)).depth;
    int above = row - 1;
    while (above >= 0 && m_nodes.at(m_shown.at(above)).depth >= depth)
        --above;
    return above;
}

QString FileModel::pathOf(const int row) const
{
    if (row < 0 || row >= count())
        return {};
    int place = m_shown.at(row);
    QString path = m_nodes.at(place).name;
    for (int depth = m_nodes.at(place).depth; depth > 0; --place)
    {
        if (m_nodes.at(place).depth < depth)
        {
            path.prepend(m_nodes.at(place).name + u'/');
            depth = m_nodes.at(place).depth;
        }
    }
    return path;
}

void FileModel::fold(const int row, const bool open)
{
    if (row < 0 || row >= count())
        return;
    const int place = m_shown.at(row);
    if (m_nodes.at(place).file >= 0 || m_nodes.at(place).open == open)
        return;
    m_nodes[place].open = open;
    const QList<int> next = visible();
    const int change = int(std::abs(next.size() - m_shown.size()));
    if (change > 0 && open)
    {
        beginInsertRows({}, row + 1, row + change);
        m_shown = next;
        endInsertRows();
    }
    else if (change > 0)
    {
        beginRemoveRows({}, row + 1, row + change);
        m_shown = next;
        endRemoveRows();
    }
    emit dataChanged(index(row), index(row), {OpenRole});
    emit countChanged();
}

QList<int> FileModel::filesUnder(const int row, const bool skippedOnly) const
{
    QList<int> files;
    if (row < 0 || row >= count())
        return files;
    const int place = m_shown.at(row);
    for (int one = place; one <= place + m_nodes.at(place).under; ++one)
    {
        const Node &node = m_nodes.at(one);
        if (node.file >= 0 && (!skippedOnly || node.priority == Skip))
            files.append(node.file);
    }
    return files;
}

void FileModel::toggle(const int row)
{
    if (row < 0 || row >= count())
        return;
    // Files that have a higher priority already keep it.
    if (m_nodes.at(m_shown.at(row)).tick == 2)
        emit asked(filesUnder(row), Skip);
    else
        emit asked(filesUnder(row, true), Normal);
}

void FileModel::setPriority(const int row, const int priority)
{
    if (const QList<int> files = filesUnder(row); !files.isEmpty())
        emit asked(files, priority);
}

void FileModel::setAll(const bool wanted)
{
    QList<int> files;
    for (const Node &node : std::as_const(m_nodes))
    {
        if (node.file >= 0 && (!wanted || node.priority == Skip))
            files.append(node.file);
    }
    if (!files.isEmpty())
        emit asked(files, wanted ? Normal : Skip);
}
