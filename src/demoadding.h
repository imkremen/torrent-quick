#pragma once

#include <QDir>

#include "adding.h"

class DemoList;

/** Takes any source for a torrent, but for those that begin with "wrong". Nothing is read, watched or written. */
class DemoAdding final : public Adding
{
    Q_OBJECT

public:
    explicit DemoAdding(DemoList *list) : m_list(list) {}

    void setFolder(const QString &folder) { m_folder = folder; }

    void add(const QString &source, const QVariantMap &options = {}) override;
    void look(const QString &source) override;
    QString addLooked(const QVariantMap &options) override;
    void dropLooked() override;
    QVariantMap usualOptions() const override;
    QVariantMap foldersOf(const QString &category, bool managed) const override;
    void mergeTrackers() override {}
    void addInside(int) override {}
    QVariantList watched() const override;
    QString watch(const QString &path, const QVariantMap &options) override;
    void unwatch(const QString &path) override { m_watched.remove(path); }
    void make(const QVariantMap &job) override;
    void stopMaking() override {}
    int piecesOf(const QVariantMap &job) const override;

protected:
    void setNewPriority(const QList<int> &files, int priority) override;

private:
    DemoList *const m_list;
    QString m_folder = QDir::homePath();
    QString m_looked; // empty when there is nothing
    QList<int> m_priorities;
    QMap<QString, QVariantMap> m_watched; // options by path
};
