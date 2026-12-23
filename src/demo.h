#pragma once

#include <functional>

#include <QRandomGenerator>
#include <QTimer>

#include "engine.h"

/** An engine that only pretends, with as many torrents as asked for: for pictures, tests and measuring. */
class Demo final : public Engine
{
    Q_OBJECT

public:
    explicit Demo(int count, QObject *parent = nullptr);

    void add(const QString &source, bool choose = false) override;
    void startSelected() override;
    void stopSelected() override;
    void removeSelected(bool withFiles) override;
    void act(Engine::Action action) override;
    QVariantMap optionsOfSelected() const override;
    void setOption(const QString &name, bool on) override;
    void rename(const QString &name) override;
    void moveTo(const QString &folder) override;
    void setCategory(const QString &name) override;
    void setTag(const QString &name, bool on) override;
    void exportTo(const QString &folder) override;
    QString putCategory(const QString &name, const QString &folder) override;
    QString categoryFolder(const QString &name) const override;
    void removeCategory(const QString &name) override;
    QString addTag(const QString &name) override;
    void removeTag(const QString &name) override;
    bool isPaused() const override;
    void setPaused(bool paused) override;
    bool isSlow() const override;
    void setSlow(bool slow) override;
    QVariantMap settings() const override { return m_settings; }

public slots:
    /** One second of life. */
    void tick();

protected:
    QStringList categoryNames() const override;
    QStringList tagNames() const override;
    QString textOf(int id, const QString &what) const override;
    QString contentOf(int id) const override;
    QList<TorrentFile> filesOf(int id) const override;
    QList<TorrentFileState> fileStatesOf(int id) const override;
    void setFilePriority(int id, const QList<int> &files, int priority) override;
    QString apply(const QVariantMap &settings) override;

private:
    Torrent make();
    void changeSelected(const std::function<void (Torrent &)> &change);

    QRandomGenerator m_random {42}; // the same torrents every time
    QList<Torrent> m_all;
    int m_nextId = 1;
    QHash<int, QHash<int, int>> m_priorities; // by torrent, then by file; only what is not normal
    QVariantMap m_settings;
    QMap<QString, QString> m_categories {{QStringLiteral("Linux"), {}}, {QStringLiteral("Films"), {}}, {QStringLiteral("Books"), {}}, {QStringLiteral("Programs"), {}}}; // with their folders
    QStringList m_tags {QStringLiteral("keep"), QStringLiteral("new")};
    QHash<QString, QSet<int>> m_options;
    bool m_paused = false;
    bool m_slow = false;
    QTimer m_timer;
};
