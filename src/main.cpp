#include <functional>
#include <memory>

#include <QApplication>
#include <QCommandLineParser>
#include <QDir>
#include <QElapsedTimer>
#include <QFileInfo>
#include <QFileOpenEvent>
#include <QIcon>
#include <QMessageBox>
#include <QProcess>
#include <QQmlApplicationEngine>
#include <QQuickItem>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QSessionManager>
#include <QSocketNotifier>
#include <QStyleHints>
#include <QSystemTrayIcon>
#include <QThread>

#ifdef Q_OS_WIN
#include <windows.h>
#endif
#ifdef Q_OS_UNIX
#include <csignal>
#include <sys/socket.h>
#include <unistd.h>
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
    /** macOS gives files and links to a running program this way, also the ones it was started with, and tells it to end. */
    class Opened final : public QObject
    {
    public:
        std::function<void (const QString &)> take;
        std::function<void ()> ending;

    private:
        bool eventFilter(QObject *object, QEvent *event) override
        {
            // From the Dock, or when the user logs out: a window that only hides would hold that up.
            if (event->type() == QEvent::Quit)
                ending();
            if (event->type() != QEvent::FileOpen)
                return QObject::eventFilter(object, event);
            const auto *open = static_cast<QFileOpenEvent *>(event);
            take(open->file().isEmpty() ? open->url().toString() : open->file());
            return true;
        }
    };

#ifdef Q_OS_UNIX
    int wakeUp[2] = {-1, -1};

    /** Systems tell programs to end by a signal, for example when they are switched off. Little is allowed in here. */
    void onSignal(int)
    {
        const char one = 1;
        [[maybe_unused]] const auto written = write(wakeUp[1], &one, 1);
    }

    void onSignals(QObject *parent, const std::function<void ()> &does)
    {
        if (socketpair(AF_UNIX, SOCK_STREAM, 0, wakeUp) != 0)
            return;
        QObject::connect(new QSocketNotifier(wakeUp[0], QSocketNotifier::Read, parent), &QSocketNotifier::activated, parent, [does](const QSocketDescriptor socket)
        {
            char one = 0;
            if (read(int(socket), &one, 1) == 1)
                does();
        });
        for (const int number : {SIGTERM, SIGINT, SIGHUP})
            std::signal(number, onSignal);
    }
#endif

    /** What the program says before there is a window. */
    struct Start
    {
        Q_DECLARE_TR_FUNCTIONS(Start)
    };

#ifdef WITH_ENGINE
    /** The engine on its folder; nothing when another start has it or it cannot be had, which has been told then. */
    std::unique_ptr<QbtEngine> startEngine(const QString &profile, const QString &configuration, const QStringList &sources, const QVariantMap &how, int &result)
    {
        result = 1;
        QElapsedTimer waited;
        waited.start();
        while (true)
        {
            QString problem;
            try
            {
                return std::make_unique<QbtEngine>(profile, configuration);
            }
            catch (const AlreadyRunning &error)
            {
                if (Handover::give(error.folder, sources, how))
                {
                    result = 0;
                    return {};
                }
                // After a crash there, or when a portable folder has moved.
                if (!error.computer.isEmpty())
                {
                    if (QMessageBox::question(nullptr, Start::tr("Torrents"), Start::tr("These settings were last in use on the computer “%1”, and the program did not end there as it should. Use them here now? It must not run there at the same time.\n\n%2")
                        .arg(error.computer, QDir::toNativeSeparators(error.folder))) == QMessageBox::Yes && QFile::remove(QbtEngine::lockOf(error.folder)))
                        continue;
                    return {};
                }
                // The one before may still be writing its last; then it is our turn.
                if (waited.elapsed() < 60'000)
                {
                    QThread::msleep(500);
                    continue;
                }
                problem = Start::tr("The program is already running with these settings, but does not answer.");
            }
            catch (const std::exception &error)
            {
                problem = QString::fromUtf8(error.what());
            }
            qCritical("Cannot start: %s", qUtf8Printable(problem));
            QMessageBox::critical(nullptr, Start::tr("Torrents"), Start::tr("The program cannot start.") + u"\n\n"_s + problem);
            return {};
        }
    }
#endif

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
        run("order by a column", 24, [&](const int i) { demo.list()->torrents()->orderBy(i / 2); });
        run("search", 12, [&](const int i) { demo.list()->torrents()->setSearch(i % 2 ? QString() : u"ubuntu 2"_s); });
        run("select all, then one", 12, [&](const int i) { i % 2 ? demo.list()->selection()->click(3, false, false) : demo.list()->selection()->all(); });
    }
}

/** What can be told on the command line. */
static void describe(QCommandLineParser &options)
{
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
}

#ifdef WITH_ENGINE
/** As with qBittorrent: a folder "profile" beside the program makes it portable. */
static QString profileOf(const QCommandLineParser &options)
{
    const QString beside = QCoreApplication::applicationDirPath() + u"/profile"_s;
    const QString given = options.value(u"profile"_s);
    return given.isEmpty() && QFileInfo(beside).isDir() ? beside : given;
}
#endif

/** Qt takes the size of everything from the environment only, before there is an application. */
static void setScale([[maybe_unused]] int argc, [[maybe_unused]] char *argv[])
{
#ifdef WITH_ENGINE
    if (qEnvironmentVariableIsSet("QT_SCALE_FACTOR"))
        return;
    const QCoreApplication early {argc, argv}; // to read the command line and to know the folders
    QCommandLineParser options;
    describe(options);
    if (!options.parse(QCoreApplication::arguments()) || options.isSet(u"demo"_s))
        return;
    const QString file = QbtEngine::folderOf(profileOf(options), options.value(u"configuration"_s)) + u"/window.ini"_s;
    if (!QFileInfo::exists(file))
        return;
    const int percent = Memory(file).value(u"scale"_s, 100).toInt();
    if (percent != 100 && percent >= 50 && percent <= 300)
        qputenv("QT_SCALE_FACTOR", QByteArray::number(percent / 100.0));
#endif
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
    QCoreApplication::setApplicationName(u"torrent-quick"_s);
    const bool scaledByOthers = qEnvironmentVariableIsSet("QT_SCALE_FACTOR");
    setScale(argc, argv);
    QApplication app {argc, argv}; // for the icon in the tray; the window needs no widgets
    if (!scaledByOthers)
        qunsetenv("QT_SCALE_FACTOR"); // the programs that are started from here have their own size
    QGuiApplication::setApplicationVersion(QStringLiteral(TORRENT_QUICK_VERSION));
    // The controls are drawn by our own files, over the plainest style there is.
    QQuickStyle::setStyle(u"Basic"_s);

    QCommandLineParser options;
    describe(options);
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
    QList<std::pair<QStringList, QVariantMap>> given; // that nobody has taken yet
    if (!sources.isEmpty())
        given.append({sources, how});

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
        int result = 0;
        auto real = startEngine(profileOf(options), options.value(u"configuration"_s), sources, how, result);
        if (!real)
            return result;
        handover = std::make_unique<Handover>(real->folder());
        memory = std::make_unique<Memory>(real->folder() + u"/window.ini"_s);
        torrents = std::move(real);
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
        for (const auto &[what, options] : std::exchange(given, {}))
            QMetaObject::invokeMethod(window, "takeWith", Q_ARG(QVariant, what), Q_ARG(QVariant, options));
    };
    Opened opened;
    opened.take = [&](const QString &source)
    {
        given.append({{source}, {}});
        if (torrents->ready())
            addGiven();
    };
    opened.ending = [&]
    {
        if (!window->property("leaving").toBool())
            QMetaObject::invokeMethod(window, "remember");
        window->setProperty("leaving", true);
    };
    app.installEventFilter(&opened);
    if (torrents->ready())
        addGiven();
    else
        QObject::connect(torrents.get(), &Engine::readyChanged, window, addGiven);
    if (handover)
    {
        QObject::connect(handover.get(), &Handover::taken, window, [&](const QStringList &sources, const QVariantMap &how)
        {
            // Not yet ready means: still loading, and then these are added with the first ones.
            if (!sources.isEmpty())
                given.append({sources, how});
            if (torrents->ready())
                addGiven();
            if (tray)
                tray->bringWindow();
        });
    }
#ifdef Q_OS_UNIX
    if (!picture)
        onSignals(window, [window] { QMetaObject::invokeMethod(window, "quit"); });
#endif
#ifdef Q_OS_WIN
    // Windows ends the program as soon as this is answered, so all has to be written in here. Nothing of the window may
    // look at the engine after that, hence the end without any further steps.
    QObject::connect(&app, &QGuiApplication::commitDataRequest, window, [&](QSessionManager &)
    {
        opened.ending();
        const auto handle = reinterpret_cast<HWND>(window->winId());
        ShutdownBlockReasonCreate(handle, qUtf16Printable(Start::tr("Saving the torrents…")));
        torrents->end();
        memory.reset();
        ShutdownBlockReasonDestroy(handle);
        TerminateProcess(GetCurrentProcess(), 0);
    });
#endif
    if (options.isSet(u"measure"_s))
    {
        QTimer::singleShot(500, window, [&] { measure(window, static_cast<Demo &>(*torrents)); QCoreApplication::quit(); });
    }
    else if (const QString file = options.value(u"shot"_s); !file.isEmpty())
    {
        torrents->list()->selection()->click(2, false, false);
        torrents->list()->selection()->click(4, false, true);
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
