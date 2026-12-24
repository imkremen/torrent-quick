#pragma once

#include <QAbstractListModel>
#include <QCollator>
#include <QtQmlIntegration>

/** One file of a torrent, as an engine tells it. */
struct TorrentFile
{
    QString path; // with slashes between folders
    qint64 size = 0;
};

struct TorrentFileState
{
    double progress = 0;
    int priority = 1;
};

/** The files of one torrent as a tree, told as a list of the lines that are not folded away. */
class FileModel : public QAbstractListModel
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Comes with the engine")
    Q_PROPERTY(int count READ count NOTIFY countChanged)

public:
    enum Priority { Mixed = -1, Skip = 0, Normal = 1, High = 6, Highest = 7 };
    Q_ENUM(Priority)
    enum Role { NameRole = Qt::UserRole + 1, DepthRole, FolderRole, OpenRole, SizeRole, ProgressRole, PercentRole, TickRole, PriorityRole, PriorityNameRole };

    explicit FileModel(QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;
    int count() const { return int(m_shown.size()); }

    void setFiles(const QList<TorrentFile> &files);
    qsizetype files() const { return m_files; }
    /** In the order of the files; must be as many. */
    void setStates(const QList<TorrentFileState> &states);

    /** With slashes between folders. */
    Q_INVOKABLE QString pathOf(int row) const;
    Q_INVOKABLE bool isFolder(int row) const;
    Q_INVOKABLE bool isOpen(int row) const;
    /** The row of the folder it lies in, or -1. */
    Q_INVOKABLE int parentOf(int row) const;
    Q_INVOKABLE void fold(int row, bool open);
    /** Wants all under a row, or none of it when all was wanted. */
    Q_INVOKABLE void toggle(int row);
    Q_INVOKABLE void setAll(bool wanted);
    Q_INVOKABLE void setPriority(int row, int priority);

signals:
    void countChanged();
    /** Somebody wants these files to have this priority. */
    void asked(const QList<int> &files, int priority);

private:
    struct Node
    {
        QString name;
        int file = -1; // none for a folder
        int depth = 0;
        int under = 0; // how many nodes follow that lie inside this one
        bool open = false;
        qint64 size = 0;
        qint64 wanted = 0; // the size without what is skipped
        double progress = 0;
        int priority = Normal;
        int tick = 2; // 0 none, 1 some, 2 all
    };

    QList<int> visible() const;
    QList<int> filesUnder(int row, bool skippedOnly = false) const;

    QList<Node> m_nodes; // every folder is followed by what is in it
    QList<int> m_shown; // places in m_nodes
    qsizetype m_files = 0;
    QCollator m_collator;
};
