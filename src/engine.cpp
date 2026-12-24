#include "engine.h"

#include <algorithm>
#include <cmath>

#include <QClipboard>
#include <QDir>
#include <QFileInfo>
#include <QGuiApplication>
#include <QTime>

using namespace Qt::Literals;

Engine::Engine(TorrentList *list, Adding *adding, QObject *parent)
    : QObject(parent)
    , m_list(list)
    , m_adding(adding)
{
    list->setParent(this);
    adding->setParent(this);
    connect(list, &TorrentList::failed, this, &Engine::failed);
    connect(adding, &Adding::failed, this, &Engine::failed);
}

void Engine::copyText(const QString &text) { QGuiApplication::clipboard()->setText(text); }

QVariantMap Engine::settings() const
{
    QVariantMap values;
    for (const Setting &setting : settingList())
    {
        if (setting.kind != Setting::Kind::Action && setting.kind != Setting::Kind::Secret)
            values.insert(setting.key, setting.get());
    }
    return values;
}

QVariantList Engine::settingLines() const
{
    static const QHash<Setting::Kind, QString> kinds {{Setting::Kind::Switch, u"switch"_s}, {Setting::Kind::Number, u"number"_s}, {Setting::Kind::Real, u"real"_s}, {Setting::Kind::Text, u"text"_s}
        , {Setting::Kind::Secret, u"secret"_s}, {Setting::Kind::Folder, u"folder"_s}, {Setting::Kind::File, u"file"_s}, {Setting::Kind::Lines, u"lines"_s}, {Setting::Kind::Choice, u"choice"_s}
        , {Setting::Kind::Time, u"time"_s}, {Setting::Kind::Action, u"action"_s}};
    QVariantList lines;
    for (const Setting &setting : settingList())
    {
        QVariant value = setting.kind == Setting::Kind::Secret ? QVariant(QString()) : setting.get();
        if (setting.kind == Setting::Kind::Folder || setting.kind == Setting::Kind::File)
            value = QDir::toNativeSeparators(value.toString());
        lines.append(QVariantMap {{u"key"_s, setting.key}, {u"page"_s, setting.page}, {u"group"_s, setting.group}, {u"name"_s, setting.name}, {u"hint"_s, setting.hint}, {u"kind"_s, kinds.value(setting.kind)}
            , {u"least"_s, setting.least}, {u"most"_s, setting.most}, {u"optional"_s, setting.optional}, {u"needs"_s, setting.needs}, {u"choices"_s, setting.choices}, {u"value"_s, value}});
    }
    return lines;
}

QString Engine::actSetting(const QString &key)
{
    for (const Setting &setting : settingList())
    {
        if (setting.key == key && setting.kind == Setting::Kind::Action)
            setting.set({});
    }
    return {};
}

QString Engine::change(const QVariantMap &settings)
{
    QList<Setting> changed;
    for (const Setting &setting : settingList())
    {
        const auto given = settings.constFind(setting.key);
        if (given == settings.cend())
            continue;
        const auto wrong = [&](const QString &what) { return u"%1: %2"_s.arg(setting.name, what); };
        switch (setting.kind)
        {
        case Setting::Kind::Number:
        case Setting::Kind::Real:
        {
            bool isNumber = false;
            const double value = given->toDouble(&isNumber);
            const bool isNone = setting.optional && value == -1;
            const bool sound = isNumber && std::isfinite(value) && (isNone || (value >= setting.least && value <= setting.most)) && (setting.kind == Setting::Kind::Real || value == std::floor(value));
            if (!sound)
                return wrong((setting.kind == Setting::Kind::Real ? tr("a number from %1 to %2") : tr("a whole number from %1 to %2")).arg(qint64(setting.least)).arg(qint64(setting.most)));
            break;
        }
        case Setting::Kind::Folder:
            if (const QString folder = given->toString().trimmed(); setting.key == u"folder" ? !QDir::isAbsolutePath(folder) || !QFileInfo(folder).isDir() : !folder.isEmpty() && !QDir::isAbsolutePath(folder) && folder != setting.get().toString())
                return tr("There is no such folder: %1").arg(folder);
            break;
        case Setting::Kind::File:
            if (const QString file = given->toString().trimmed(); !file.isEmpty() && !QFileInfo(file).isFile())
                return tr("There is no such file: %1").arg(file);
            break;
        case Setting::Kind::Time:
            if (!QTime::fromString(given->toString().trimmed(), u"H:mm"_s).isValid())
                return wrong(tr("a time such as 08:30"));
            break;
        case Setting::Kind::Choice:
            if (std::ranges::none_of(setting.choices, [&](const QVariant &choice) { return choice.toMap().value(u"value"_s) == *given; }))
                return wrong(tr("nothing is chosen"));
            break;
        case Setting::Kind::Secret:
            if (given->toString().isEmpty())
                continue;
            break;
        case Setting::Kind::Action:
            continue;
        default:
            break;
        }
        const QVariant now = setting.kind == Setting::Kind::Secret ? QVariant() : setting.get();
        const bool same = setting.kind == Setting::Kind::Folder || setting.kind == Setting::Kind::File
            ? QDir::fromNativeSeparators(given->toString().trimmed()) == QDir::fromNativeSeparators(now.toString())
            : setting.kind == Setting::Kind::Number || setting.kind == Setting::Kind::Real ? given->toDouble() == now.toDouble() : *given == now;
        if (!same)
            changed.append(setting);
    }
    return changed.isEmpty() ? QString() : apply(changed, settings);
}

void Engine::setReady()
{
    if (m_ready)
        return;
    m_ready = true;
    emit readyChanged();
}
