#include <functional>
#include <memory>

#include <QApplication>
#include <QCommandLineParser>
#include <QElapsedTimer>
#include <QFileInfo>
#include <QFileOpenEvent>
#include <QIcon>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QQmlApplicationEngine>
#include <QQuickItem>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QStyleHints>
#include <QSystemTrayIcon>

#ifdef Q_OS_WIN
#include <windows.h>
#endif

#include "backdrop.h"
#include "demo.h"
#include "desktop.h"
#include "handover.h"
#include "languages.h"
#include "memory.h"
#include "tray.h"
#ifdef WITH_ENGINE
#include "maker.h"
#include "qbtengine.h"
#endif

using namespace Qt::Literals;

namespace
{
    /** macOS gives files and links to a running program this way, also the ones it was started with. */
    class Opened final : public QObject
    {
    public:
        std::function<void (const QString &)> take;

    private:
        bool eventFilter(QObject *object, QEvent *event) override
        {
            if (event->type() != QEvent::FileOpen)
                return QObject::eventFilter(object, event);
            const auto *open = static_cast<QFileOpenEvent *>(event);
            take(open->file().isEmpty() ? open->url().toString() : open->file());
            return true;
        }
    };

    /** Scrolls, orders and updates, and says how long the slowest and the usual step took. */
    void measure(QQuickWindow *window, Demo &demo)
    {
        auto *table = window->findChild<QQuickItem *>(u"table"_s);
        const auto report = [](const char *what, QList<double> times)
        {
            std::ranges::sort(times);
            qInfo("%-28s usual %6.1f ms   95%% %6.1f ms   slowest %6.1f ms", what, times.at(times.size() / 2), times.at(times.size() * 95 / 100), times.last());
        };
        const auto run = [&](const char *what, const int times, const auto &step)
        {
            QList<double> all;
            for (int i = 0; i < times; ++i)
            {
                QElapsedTimer timer;
                timer.start();
                step(i);
                QCoreApplication::processEvents();
                window->grabWindow();
                all.append(double(timer.nsecsElapsed()) / 1e6);
            }
            report(what, all);
        };
        const double reach = table->property("contentHeight").toDouble() - table->height();
        run("nothing (drawing alone)", 60, [](int) {});
        run("scroll by three rows", 200, [&](const int i) { table->setProperty("contentY", std::min(reach, i * 84.0)); });
        run("jump anywhere", 100, [&](const int i) { table->setProperty("contentY", reach * ((i * 37) % 100) / 100); });
        run("update of one second", 40, [&](int) { demo.tick(); });
        run("order by a column", 24, [&](const int i) { demo.torrents()->orderBy(i / 2); });
        run("search", 12, [&](const int i) { demo.torrents()->setSearch(i % 2 ? QString() : u"ubuntu 2"_s); });
        run("select all, then one", 12, [&](const int i) { i % 2 ? demo.selection()->click(3, false, false) : demo.selection()->all(); });
    }
}

/** Everything is closed and written when it returns. again: what to start then. */
static int run(int argc, char *argv[], QStringList &again)
{
#ifdef WITH_ENGINE
    // This very program, started by itself.
    if (argc == 3 && QString::fromLocal8Bit(argv[1]) == Maker::option)
    {
        QCoreApplication app {argc, argv};
        Maker::run(app.arguments().at(2));
    }
#endif
    Backdrop::prepare();
    QApplication app {argc, argv}; // for the icon in the tray; the window needs no widgets
    QGuiApplication::setApplicationName(u"torrent-quick"_s);
    QGuiApplication::setApplicationVersion(QStringLiteral(TORRENT_QUICK_VERSION));
    // The controls are drawn by our own files, over the plainest style there is.
    QQuickStyle::setStyle(u"Basic"_s);

    QCommandLineParser options;
    options.setApplicationDescription(u"A torrent client in Qt Quick."_s);
    options.addHelpOption();
    options.addVersionOption();
    options.addOptions({
        {u"demo"_s, u"Show so many made-up torrents, without any engine."_s, u"number"_s},
        {u"profile"_s, u"Keep settings and torrents in this folder."_s, u"folder"_s},
        {u"look"_s, u"fluent, mac or plain, in place of the one of the system."_s, u"name"_s},
        {u"language"_s, u"en, uk or another one, in place of the one of the settings."_s, u"code"_s},
        {u"scheme"_s, u"dark or light, in place of the one of the system."_s, u"name"_s},
        {u"configuration"_s, u"Keep settings under another name, beside those of other starts."_s, u"name"_s},
        {u"hidden"_s, u"Start with only the icon beside the clock."_s},
        {u"save-path"_s, u"Folder for the torrents that are given."_s, u"folder"_s},
        {u"category"_s, u"Their category."_s, u"name"_s},
        {u"add-stopped"_s, u"Whether they wait for a start by hand."_s, u"true|false"_s},
        {u"skip-hash-check"_s, u"Their files are complete already."_s},
        {u"sequential"_s, u"Download in the order of the file."_s},
        {u"first-and-last"_s, u"Download beginning and end of files first."_s},
        {u"skip-dialog"_s, u"Whether to add them without asking."_s, u"true|false"_s},
        {u"shot"_s, u"Save a picture of the window and quit."_s, u"file"_s},
        {u"measure"_s, u"Measure the speed of the list and quit."_s}});
    options.addPositionalArgument(u"torrents"_s, u"Torrent files, magnet links or addresses to add."_s, u"[torrents...]"_s);
    options.process(app);


    // Another program, already running, may have another folder as its current one.
    QStringList sources = options.positionalArguments();
    for (QString &source : sources)
    {
        if (QFileInfo::exists(source))
            source = QFileInfo(source).absoluteFilePath();
    }

    QVariantMap how;
    if (options.isSet(u"save-path"_s))
        how.insert(u"folder"_s, QFileInfo(options.value(u"save-path"_s)).absoluteFilePath());
    if (options.isSet(u"category"_s))
        how.insert(u"category"_s, options.value(u"category"_s));
    if (options.isSet(u"add-stopped"_s))
        how.insert(u"start"_s, options.value(u"add-stopped"_s) != u"true");
    for (const auto &[option, name] : {std::pair {u"skip-hash-check"_s, u"trust"_s}, std::pair {u"sequential"_s, u"sequential"_s}, std::pair {u"first-and-last"_s, u"firstLast"_s}})
    {
        if (options.isSet(option))
            how.insert(name, true);
    }
    if (options.isSet(u"skip-dialog"_s))
        how.insert(u"ask"_s, options.value(u"skip-dialog"_s) != u"true");
    if (!sources.isEmpty() && !how.isEmpty())
        sources.append(u"@options:"_s + QString::fromUtf8(QJsonDocument(QJsonObject::fromVariantMap(how)).toJson(QJsonDocument::Compact)));

    Languages::use(options.value(u"language"_s)); // for what is told before the settings are known
    std::unique_ptr<Engine> torrents;
    std::unique_ptr<Handover> handover;
    auto memory = std::make_unique<Memory>();
#ifdef WITH_ENGINE
    const bool pretend = options.isSet(u"demo"_s) || options.isSet(u"measure"_s);
#else
    const bool pretend = true;
#endif
    if (pretend)
    {
        memory->setValue(u"closeToTray"_s, false); // nothing goes on in there
        torrents = std::make_unique<Demo>(options.isSet(u"demo"_s) ? options.value(u"demo"_s).toInt() : 3000);
    }
#ifdef WITH_ENGINE
    else
    {
        // As with qBittorrent: a folder "profile" beside the program makes it portable.
        QString profile = options.value(u"profile"_s);
        if (const QString beside = QCoreApplication::applicationDirPath() + u"/profile"_s; profile.isEmpty() && QFileInfo(beside).isDir())
            profile = beside;
        try
        {
            auto real = std::make_unique<QbtEngine>(profile, options.value(u"configuration"_s));
            handover = std::make_unique<Handover>(real->folder());
            memory = std::make_unique<Memory>(real->folder() + u"/window.ini"_s);
            torrents = std::move(real);
        }
        catch (const AlreadyRunning &error)
        {
            if (Handover::give(error.folder, sources))
                return 0;
            qCritical("Cannot start: %s", error.what());
#ifdef Q_OS_WIN
            // There is no console to read it in.
            MessageBoxW(nullptr, L"The program is already running with these settings, but does not answer.", L"Torrents", MB_ICONINFORMATION);
#endif
            return 1;
        }
    }
#endif
    Languages::use(options.isSet(u"language"_s) ? options.value(u"language"_s) : memory->value(u"language"_s, {}).toString());
    QGuiApplication::setWindowIcon(QIcon(u":/app/torrent-quick.svg"_s));
    const bool picture = options.isSet(u"measure"_s) || options.isSet(u"shot"_s);
    if (!picture)
        Backdrop::prepareWindows();

    Desktop desktop;
    QQmlApplicationEngine engine; // after the torrents, so that the window goes first at the end
    engine.setInitialProperties({{u"engine"_s, QVariant::fromValue(torrents.get())}, {u"memory"_s, QVariant::fromValue(memory.get())}, {u"look"_s, options.value(u"look"_s)}, {u"scheme"_s, options.value(u"scheme"_s)}
        , {u"desktop"_s, QVariant::fromValue(&desktop)}, {u"hidden"_s, options.isSet(u"hidden"_s)}
        , {u"trayThere"_s, !picture && QSystemTrayIcon::isSystemTrayAvailable()}});
    QObject::connect(&engine, &QQmlApplicationEngine::objectCreationFailed, &app, [] { QCoreApplication::exit(1); }, Qt::QueuedConnection);
    engine.loadFromModule("TorrentQuick", "Main");
    if (engine.rootObjects().isEmpty())
        return 1;

    auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
    std::unique_ptr<Tray> tray;
    if (!picture)
    {
        window->setProperty("backdrop", Backdrop::put(window));
        tray = std::make_unique<Tray>(window, torrents.get(), memory.get());
        QGuiApplication::setQuitOnLastWindowClosed(false); // the window tells itself when it is the end
    }
    // The window asks how they are to be added, or adds them at once, as it is set.
    const auto addGiven = [&]
    {
        if (!sources.isEmpty())
            QMetaObject::invokeMethod(window, "take", Q_ARG(QVariant, std::exchange(sources, {})));
    };
    Opened opened;
    opened.take = [&](const QString &source)
    {
        sources.append(source);
        if (torrents->ready())
            addGiven();
    };
    app.installEventFilter(&opened);
    if (torrents->ready())
        addGiven();
    else
        QObject::connect(torrents.get(), &Engine::readyChanged, window, addGiven);
    if (handover)
    {
        QObject::connect(handover.get(), &Handover::taken, window, [&](const QStringList &given)
        {
            // Not yet ready means: still loading, and then these are added with the first ones.
            sources.append(given);
            if (torrents->ready())
                addGiven();
            if (tray)
                tray->bringWindow();
        });
    }
    if (options.isSet(u"measure"_s))
    {
        QTimer::singleShot(500, window, [&] { measure(window, static_cast<Demo &>(*torrents)); QCoreApplication::quit(); });
    }
    else if (const QString file = options.value(u"shot"_s); !file.isEmpty())
    {
        torrents->selection()->click(2, false, false);
        torrents->selection()->click(4, false, true);
        QTimer::singleShot(700, window, [=] { QCoreApplication::exit(window->grabWindow().save(file) ? 0 : 1); });
    }
    const int result = app.exec();
    if (desktop.again())
    {
        again = app.arguments();
        const QStringList given = options.positionalArguments();
        again.removeIf([&](const QString &one) { return given.contains(one); });
        again[0] = QCoreApplication::applicationFilePath();
    }
    return result;
}

int main(int argc, char *argv[])
{
    QStringList again;
    const int result = run(argc, argv, again);
    if (!again.isEmpty())
        QProcess::startDetached(again.takeFirst(), again);
    return result;
}
