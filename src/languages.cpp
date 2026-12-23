#include "languages.h"

#include <QCoreApplication>
#include <QDir>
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
}

QVariantList Languages::all()
{
    QVariantList list {QVariantMap {{u"value"_s, QString()}, {u"text"_s, QCoreApplication::translate("Settings", "as the system")}}};
    for (const QString &code : codes())
    {
        QString name = code == u"en" ? u"English"_s : QLocale(code).nativeLanguageName();
        name[0] = name[0].toUpper();
        list.append(QVariantMap {{u"value"_s, code}, {u"text"_s, name}});
    }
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
            const QString language = one.section(u'-', 0, 0);
            if (codes().contains(language))
            {
                wanted = language;
                break;
            }
        }
    }
    // Numbers and dates stay as the system writes them, when that speaks the same language.
    QLocale::setDefault(QLocale::system().name().section(u'_', 0, 0) == wanted ? QLocale::system() : QLocale(wanted));
    // The last one is asked first.
    if (engine.load(place + u"/qbittorrent_"_s + wanted))
        QCoreApplication::installTranslator(&engine);
    if (window.load(place + u'/' + own + wanted))
        QCoreApplication::installTranslator(&window);
}
