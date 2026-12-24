#pragma once

#include "demoadding.h"
#include "demolist.h"
#include "demoparts.h"
#include "engine.h"

/** An engine that only pretends, with as many torrents as asked for: for pictures, tests and measuring. */
class Demo final : public Engine
{
    Q_OBJECT

public:
    explicit Demo(int count, QObject *parent = nullptr);

    QVariantMap takeoverWanted() const { return m_takeover; }

    Feeds *feeds() const override { return m_feeds; }
    Finder *finder() const override { return m_finder; }
    bool isPaused() const override { return m_paused; }
    void setPaused(bool paused) override;
    bool isSlow() const override { return m_slow; }
    void setSlow(bool slow) override;
    QVariantList journal(const QString &kind) const override;
    QVariantList statistics() const override;
    QString madeOf() const override { return QStringLiteral("Qt %1").arg(QString::fromLatin1(qVersion())); }
    QVariantMap connection() const override { return {{QStringLiteral("state"), 2}, {QStringLiteral("nodes"), -1}, {QStringLiteral("peers"), 137}}; }
    QString freeSpace() const override { return QStringLiteral("123 GiB"); }
    QString ownAddress() const override { return QStringLiteral("192.0.2.7"); }
    bool isLocked() const override { return m_locked; }
    bool hasPassword() const override { return !m_password.isEmpty(); }
    void setPassword(const QString &password) override;
    void lock() override;
    bool unlock(const QString &password) override;
    QVariantMap otherProgram(const QString &folder) const override;
    QString takeOver(const QVariantMap &wanted) override;
    void finishWith(const QString &) override {}
    void end() override { m_timer.stop(); }

public slots:
    /** One second of life. */
    void tick();

protected:
    QList<Setting> settingList() const override;
    QString apply(const QList<Setting> &changed, const QVariantMap &values) override;

private:
    Demo(DemoList *torrents, QObject *parent);

    // The parts that Engine keeps, as what they really are.
    DemoList *const m_torrents;
    DemoAdding *const m_fresh;
    QVariantMap m_settings;
    bool m_paused = false;
    bool m_slow = false;
    QTimer m_timer;
    QVariantMap m_takeover;
    QString m_password;
    bool m_locked = false;
    Feeds *m_feeds = new DemoFeeds(this);
    Finder *m_finder = new DemoFinder(this);
};
