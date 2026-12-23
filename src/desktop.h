#pragma once

#include <QObject>
#include <QtQmlIntegration>
#include <QVariant>

/** What the program asks of the desktop: to be started with it, and to open torrent files and magnet links. Only for this user, so no administrator is needed. */
class Desktop : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Made at the start")

public:
    /** program: the file to start. root: where to write in place of the usual places, for tests. */
    explicit Desktop(const QString &program = {}, const QString &root = {}, QObject *parent = nullptr);

    /** Lines as those of Engine::settingLines(), without page and group; empty where the system has no such thing. */
    Q_INVOKABLE QVariantList lines() const;
    Q_INVOKABLE QVariantList languages() const;
    /** After the end the program starts once more. */
    Q_INVOKABLE void startAgain() { m_again = true; }
    bool again() const { return m_again; }
    /** Returns what is wrong. */
    Q_INVOKABLE QString change(const QString &key, const QVariant &value);

private:
    bool startsAlone() const;
    bool opensTorrents() const;
    bool setStartsAlone(bool on);
    bool setOpensTorrents(bool on);

    QString m_program;
    QString m_root;
    bool m_again = false;
};
