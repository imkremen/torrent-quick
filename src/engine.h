#pragma once

#include <QObject>
#include <QVariantMap>

#include "adding.h"
#include "feeds.h"
#include "finder.h"
#include "setting.h"
#include "speed.h"
#include "torrentlist.h"

/**
 * What the window needs of an engine. The real one and the one that pretends both offer this, and test/both.h holds them to the same rules.
 * Here is what concerns all of it; the torrents are in list, and how new ones come is in adding.
 */
class Engine : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Made at the start")
    Q_PROPERTY(TorrentList *list READ list CONSTANT)
    Q_PROPERTY(Adding *adding READ adding CONSTANT)
    /** Both are there once the engine is ready. */
    Q_PROPERTY(Feeds *feeds READ feeds NOTIFY readyChanged)
    Q_PROPERTY(Finder *finder READ finder NOTIFY readyChanged)
    Q_PROPERTY(SpeedLog *speeds READ speeds CONSTANT)
    /** False while the torrents of the last time are being loaded. */
    Q_PROPERTY(bool ready READ ready NOTIFY readyChanged)
    /** Everything rests, whatever single torrents are set to. */
    Q_PROPERTY(bool paused READ isPaused WRITE setPaused NOTIFY modeChanged)
    /** The second pair of speed limits is in force. */
    Q_PROPERTY(bool slow READ isSlow WRITE setSlow NOTIFY modeChanged)
    Q_PROPERTY(bool locked READ isLocked NOTIFY lockedChanged)

public:
    /** Takes both parts; they go together with the engine. */
    Engine(TorrentList *list, Adding *adding, QObject *parent = nullptr);

    TorrentList *list() const { return m_list; }
    Adding *adding() const { return m_adding; }
    virtual Feeds *feeds() const = 0;
    virtual Finder *finder() const = 0;
    SpeedLog *speeds() { return &m_speeds; }
    bool ready() const { return m_ready; }

    virtual bool isPaused() const = 0;
    virtual void setPaused(bool paused) = 0;
    virtual bool isSlow() const = 0;
    virtual void setSlow(bool slow) = 0;

    /** The present values by key; the keys are those of settingLines(). */
    Q_INVOKABLE QVariantMap settings() const;
    /** What can be set, in order: page, group, key, name, hint, kind, least, most, optional, needs, choices, value. */
    Q_INVOKABLE QVariantList settingLines() const;
    /** Presses a button among the settings. */
    Q_INVOKABLE QString actSetting(const QString &key);
    /** Sets those that are given. Returns what is wrong; then nothing has been changed. Empty when all is well. */
    Q_INVOKABLE QString change(const QVariantMap &settings);

    /** Lines for a table: "messages" (with level from 0 usual to 3 error) or "peers" that were kept out. */
    Q_INVOKABLE virtual QVariantList journal(const QString &kind) const = 0;
    /** Maps of name and value; a heading has no value. */
    Q_INVOKABLE virtual QVariantList statistics() const = 0;
    /** The versions of what this program stands on. */
    Q_INVOKABLE virtual QString madeOf() const = 0;
    /** state: 0 not connected, 1 others cannot connect to here, 2 they can; nodes: of the DHT, -1 when it is off. */
    Q_INVOKABLE virtual QVariantMap connection() const = 0;
    /** For the foot of the window: free room on the disk, the own address. Empty when not known. */
    Q_INVOKABLE virtual QString freeSpace() const = 0;
    Q_INVOKABLE virtual QString ownAddress() const = 0;
    Q_INVOKABLE static void copyText(const QString &text);

    // The password only keeps others from the window; the files stay open to everybody who can read them.
    virtual bool isLocked() const = 0;
    Q_INVOKABLE virtual bool hasPassword() const = 0;
    /** An empty one takes it away, and the lock with it. */
    Q_INVOKABLE virtual void setPassword(const QString &password) = 0;
    /** Does nothing without a password. */
    Q_INVOKABLE virtual void lock() = 0;
    Q_INVOKABLE virtual bool unlock(const QString &password) = 0;

    /** Another program whose torrents can be brought here: see TakeOver::find(). */
    Q_INVOKABLE virtual QVariantMap otherProgram(const QString &folder) const = 0;
    /** Happens at the next start. Returns what is wrong. */
    Q_INVOKABLE virtual QString takeOver(const QVariantMap &wanted) = 0;

    /** Does what allDone() has asked for. The computer is only switched off after end(), so the program has to end then. */
    Q_INVOKABLE virtual void finishWith(const QString &action) = 0;
    /** Writes everything and closes, which can take some seconds. Nothing may be asked of the engine afterwards. */
    virtual void end() = 0;

signals:
    void readyChanged();
    /** Of any part of the engine. */
    void failed(const QString &what);
    void modeChanged();
    void journalChanged();
    void lockedChanged();
    /** exit, suspend, hibernate, shutdown or reboot is wanted, as everything is finished. */
    void allDone(const QString &action);

protected:
    void setReady();
    virtual QList<Setting> settingList() const = 0;
    /** The values have been looked at already, but for what only the engine can know. */
    virtual QString apply(const QList<Setting> &changed, const QVariantMap &values) = 0;

private:
    TorrentList *const m_list;
    Adding *const m_adding;
    SpeedLog m_speeds;
    bool m_ready = false;
};
