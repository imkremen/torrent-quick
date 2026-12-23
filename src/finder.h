#pragma once

#include <QObject>
#include <QtQmlIntegration>
#include <QVariant>

/** Looks for torrents on sites. Each site has a plugin written in Python. */
class Finder : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Comes with the engine")

    /** id, pattern, count, state: 0 at work, 1 finished, 2 stopped, 3 failed, 4 nothing found. */
    Q_PROPERTY(QVariantList searches READ searches NOTIFY searchesChanged)
    /** name, title, version, url, on, icon. */
    Q_PROPERTY(QVariantList plugins READ plugins NOTIFY pluginsChanged)
    /** Empty when plugins can run; else why they cannot. */
    Q_PROPERTY(QString missing READ missing NOTIFY pluginsChanged)
    Q_PROPERTY(QStringList history READ history NOTIFY historyChanged)

public:
    using QObject::QObject;

    virtual QVariantList searches() const = 0;
    virtual QVariantList plugins() const = 0;
    virtual QString missing() const = 0;
    virtual QStringList history() const = 0;
    Q_INVOKABLE virtual void clearHistory() = 0;
    Q_INVOKABLE virtual void lookForPython() {}

    /** Maps of value and text; plugin is one of plugins, "all" or "enabled". */
    Q_INVOKABLE virtual QVariantList categoriesOf(const QStringList &plugins) const = 0;
    /** Plugins: names, or "all" or "enabled" alone. Returns the id of the search; 0 when there is none, and failed() tells why. */
    Q_INVOKABLE virtual int start(const QString &pattern, const QString &category, const QStringList &plugins) = 0;
    /** The same once more in the same place. */
    Q_INVOKABLE virtual void again(int id) = 0;
    Q_INVOKABLE virtual void stop(int id) = 0;
    Q_INVOKABLE virtual void close(int id) = 0;
    /**
     * Lines for a table: name, size, seeds, peers, site, address of the site, date. The filter: text, everywhere (not in names alone), regex,
     * and least and most of seeds and size (in bytes; -1 is no bound).
     */
    Q_INVOKABLE virtual QVariantList results(int id, const QVariantMap &filter) const = 0;
    /** name, page, link of a result. */
    Q_INVOKABLE virtual QVariantMap result(int id, const QString &line) const = 0;
    /** Gets what can be added: found() tells a file or link for it. */
    Q_INVOKABLE virtual void fetch(int id, const QStringList &lines, bool ask) = 0;

    Q_INVOKABLE virtual void setPlugin(const QString &name, bool on) = 0;
    /** Files or addresses. */
    Q_INVOKABLE virtual void install(const QStringList &sources) = 0;
    Q_INVOKABLE virtual void uninstall(const QString &name) = 0;
    Q_INVOKABLE virtual void update() = 0;

signals:
    void searchesChanged();
    void resultsChanged(int id);
    void pluginsChanged();
    void historyChanged();
    void failed(const QString &what);
    void told(const QString &what);
    void found(const QStringList &sources, bool ask);
};
