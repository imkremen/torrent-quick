#pragma once

#include <map>

#include <QPointer>
#include <QTimer>

#include "base/path.h"
#include "base/search/searchhandler.h"
#include "finder.h"

/** The search of qBittorrent and its plugins. */
class QbtFinder final : public Finder
{
    Q_OBJECT

public:
    explicit QbtFinder(QObject *parent = nullptr);
    ~QbtFinder() override;

    QVariantList searches() const override;
    QVariantList plugins() const override;
    QString missing() const override { return m_missing; }
    QStringList history() const override { return m_history; }
    void clearHistory() override;
    void lookForPython() override;
    QVariantList categoriesOf(const QStringList &plugins) const override;
    int start(const QString &pattern, const QString &category, const QStringList &plugins) override;
    void again(int id) override;
    void stop(int id) override;
    void close(int id) override;
    QVariantList results(int id, const QVariantMap &filter) const override;
    QVariantMap result(int id, const QString &line) const override;
    void fetch(int id, const QStringList &lines, bool ask) override;
    void setPlugin(const QString &name, bool on) override;
    void install(const QStringList &sources) override;
    void uninstall(const QString &name) override;
    void update() override;

private:
    enum State { AtWork, Finished, Stopped, Failed, Empty };

    struct Search
    {
        QString pattern;
        QString category;
        QStringList plugins;
        State state = Finished;
        QList<SearchResult> results;
        QPointer<SearchHandler> handler;
    };

    void begin(int id);
    void end(Search &search, State state);
    void keep() const;
    void bringBack();
    static Path place(const QString &file);

    std::map<int, Search> m_searches;
    int m_last = 0;
    QString m_missing;
    QStringList m_history;
};
