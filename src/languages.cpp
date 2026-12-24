#include "languages.h"

#include <algorithm>

#include <QDir>
#include <QGuiApplication>
#include <QHash>
#include <QLocale>
#include <QTranslator>

using namespace Qt::Literals;

namespace
{
    const QString place = u":/i18n"_s;
    const QString own = u"torrent-quick_"_s;

    QStringList codes()
    {
        QStringList codes {u"en"_s};
        for (const QString &file : QDir(place).entryList({own + u"*.qm"_s}, QDir::Files, QDir::Name))
            codes.append(file.sliced(own.size()).chopped(3));
        return codes;
    }

    /** The files are called as those of the engine, which is not always how Qt calls a language. */
    QLocale localeOf(const QString &code)
    {
        if (code == u"ltg") // unknown to Qt, and written as Latvian
            return QLocale(QLocale::Latvian);
        if (code == u"ar") // Qt takes the one of Egypt, with digits that no field here could read back
            return QLocale(QLocale::Arabic, QLocale::UnitedArabEmirates);
        const qsizetype script = code.indexOf(u'@');
        return (script < 0) ? QLocale(code) : QLocale(code.first(script) + u"_Latn"_s);
    }

    QString nameOf(const QString &code)
    {
        static const QHash<QString, QString> names // where Qt has none, or the same for two
        {
            {u"en"_s, u"English"_s}, {u"ltg"_s, u"Latgalīšu"_s},
            {u"pt_BR"_s, u"Português (Brasil)"_s}, {u"pt_PT"_s, u"Português (Portugal)"_s},
            {u"sr"_s, u"Српски"_s}, {u"sr@latin"_s, u"Srpski"_s},
            {u"zh_CN"_s, u"简体中文"_s}, {u"zh_HK"_s, u"繁體中文（香港）"_s}, {u"zh_TW"_s, u"繁體中文（台灣）"_s}
        };
        QString name = names.value(code, localeOf(code).nativeLanguageName());
        if (name.isEmpty())
            return code;
        name[0] = name[0].toUpper();
        return name;
    }

    /** The one that is nearest to what the system wants: Portuguese of Brazil is better than none for one of Angola. */
    QString nearest(const QString &wanted)
    {
        const QLocale locale {wanted};
        QString best;
        int most = 0;
        for (const QString &code : codes())
        {
            const QLocale one = localeOf(code);
            if (one.language() != locale.language() || code == u"ltg")
                continue;
            const int worth = 1 + (one.script() == locale.script() ? 2 : 0) + (one.territory() == locale.territory() ? 1 : 0);
            if (worth > most)
            {
                most = worth;
                best = code;
            }
        }
        return best;
    }
}

QVariantList Languages::all()
{
    QVariantList list {QVariantMap {{u"value"_s, QString()}, {u"text"_s, QCoreApplication::translate("Settings", "as the system")}}};
    QStringList sorted = codes();
    std::ranges::sort(sorted, [](const QString &a, const QString &b) { return nameOf(a).localeAwareCompare(nameOf(b)) < 0; });
    for (const QString &code : std::as_const(sorted))
        list.append(QVariantMap {{u"value"_s, code}, {u"text"_s, nameOf(code)}});
    return list;
}

void Languages::use(const QString &code)
{
    static QTranslator window, engine;
    QCoreApplication::removeTranslator(&window);
    QCoreApplication::removeTranslator(&engine);
    QString wanted = code;
    if (!codes().contains(wanted))
    {
        wanted = u"en"_s;
        const QStringList liked = QLocale::system().uiLanguages();
        for (const QString &one : liked)
        {
            if (const QString found = nearest(one); !found.isEmpty())
            {
                wanted = found;
                break;
            }
        }
    }
    // Numbers and dates stay as the system writes them, when that speaks the same language.
    const QLocale locale = localeOf(wanted);
    const QLocale system = QLocale::system();
    QLocale::setDefault(system.language() == locale.language() && system.zeroDigit() == u"0" ? system : locale);
    QGuiApplication::setLayoutDirection(locale.textDirection());
    // The last one is asked first.
    if (engine.load(place + u"/qbittorrent_"_s + wanted))
        QCoreApplication::installTranslator(&engine);
    if (window.load(place + u'/' + own + wanted))
        QCoreApplication::installTranslator(&window);
}
