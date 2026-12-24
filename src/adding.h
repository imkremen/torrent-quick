#pragma once

#include <QVariantMap>
#include <QtQmlIntegration>

#include "filemodel.h"

/** All the ways by which a torrent comes into the list, and the making of new ones. */
class Adding : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Comes with the engine")
    /** The files of what look() has found. */
    Q_PROPERTY(FileModel *newFiles READ newFiles CONSTANT)

public:
    explicit Adding(QObject *parent = nullptr);

    FileModel *newFiles() { return &m_newFiles; }
    /** What to tell when folder or unfinishedFolder of some options is no whole path; empty when all is well. */
    static QString wrongFolder(const QVariantMap &options);

    /** Takes the path of a torrent file, a magnet link or an address, and what is usual for all else. Problems are told by failed(). */
    Q_INVOKABLE virtual void add(const QString &source, const QVariantMap &options = {}) = 0;
    /**
     * Looks at a source without adding it. What is found is told by looked(), more than once when it comes from the network,
     * and the files by newFiles. Then either addLooked() or dropLooked() has to follow.
     */
    Q_INVOKABLE virtual void look(const QString &source) = 0;
    /**
     * Options are as in usualOptions(), and also name, category, tags, trust, sequential, firstLast, forced, downLimit, upLimit (KiB/s) and
     * limits: ratio, time and idle in minutes (-2 as usual, -1 none), mode (usual, any, all) and action (usual, stop, remove, removeWithFiles,
     * superSeeding). What is missing is as usual. Returns what is wrong; then it can be tried again.
     */
    Q_INVOKABLE virtual QString addLooked(const QVariantMap &options) = 0;
    Q_INVOKABLE virtual void dropLooked() = 0;
    /** folder, unfinished, unfinishedFolder, start, top, managed, stopAt (never, known, checked), layout (asIs, always, never: a folder of its own). */
    Q_INVOKABLE virtual QVariantMap usualOptions() const = 0;
    /** The folders that follow from a category: folder, unfinished, unfinishedFolder. */
    Q_INVOKABLE virtual QVariantMap foldersOf(const QString &category, bool managed) const = 0;
    /** After alreadyHere(): gives the trackers and web seeds of the second source to the torrent. */
    Q_INVOKABLE virtual void mergeTrackers() = 0;
    /** After moreInside(): adds the torrent files that lie in a finished torrent. */
    Q_INVOKABLE virtual void addInside(int id) = 0;

    /** Folders in which torrent files are looked for: maps of path and options. */
    Q_INVOKABLE virtual QVariantList watched() const = 0;
    /** Options as for addLooked(), and recursive. Returns what is wrong. */
    Q_INVOKABLE virtual QString watch(const QString &path, const QVariantMap &options) = 0;
    Q_INVOKABLE virtual void unwatch(const QString &path) = 0;

    /**
     * Makes a torrent of a file or folder: path, file (to write), format (0 v1, 1 v2, 2 both), pieceSize (0 as fits), private, dotfiles,
     * trackers and webSeeds (lists), comment, source, seed, forever. making() and made() tell how it goes.
     */
    Q_INVOKABLE virtual void make(const QVariantMap &job) = 0;
    Q_INVOKABLE virtual void stopMaking() = 0;
    /** 0 when that cannot be known. */
    Q_INVOKABLE virtual int piecesOf(const QVariantMap &job) const = 0;

signals:
    /** source, name, size, hash, comment, creator, date, private, known (its files are), waiting (for what); or problem. */
    void looked(const QVariantMap &about);
    void alreadyHere(const QString &name);
    void moreInside(int id, const QString &name, int count);
    void making(int percent);
    /** problem is empty when it has been made. */
    void made(const QString &file, const QString &problem);
    void failed(const QString &what);

protected:
    virtual void setNewPriority(const QList<int> &files, int priority) = 0;

private:
    FileModel m_newFiles;
};
