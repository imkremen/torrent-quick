#include <memory>

#include <QCommandLineParser>
#include <QElapsedTimer>
#include <QGuiApplication>
#include <QIcon>
#include <QQmlApplicationEngine>
#include <QQuickItem>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QStyleHints>

#ifdef Q_OS_WIN
#include <windows.h>
#endif

#include "backdrop.h"
#include "demo.h"
#ifdef WITH_ENGINE
#include "qbtengine.h"
#endif

using namespace Qt::Literals;

namespace
{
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

int main(int argc, char *argv[])
{
    Backdrop::prepare();
    QGuiApplication app {argc, argv};
    QGuiApplication::setApplicationName(u"torrent-quick"_s);
    // The controls are drawn by our own files, over the plainest style there is.
    QQuickStyle::setStyle(u"Basic"_s);

    QCommandLineParser options;
    options.setApplicationDescription(u"A torrent client in Qt Quick."_s);
    options.addHelpOption();
    options.addOptions({
        {u"demo"_s, u"Show so many made-up torrents, without any engine."_s, u"number"_s},
        {u"profile"_s, u"Keep settings and torrents in this folder."_s, u"folder"_s},
        {u"look"_s, u"fluent, mac or plain, in place of the one of the system."_s, u"name"_s},
        {u"scheme"_s, u"dark or light, in place of the one of the system."_s, u"name"_s},
        {u"shot"_s, u"Save a picture of the window and quit."_s, u"file"_s},
        {u"measure"_s, u"Measure the speed of the list and quit."_s}});
    options.addPositionalArgument(u"torrents"_s, u"Torrent files, magnet links or addresses to add."_s, u"[torrents...]"_s);
    options.process(app);

    if (const QString scheme = options.value(u"scheme"_s); !scheme.isEmpty())
        app.styleHints()->setColorScheme(scheme == u"dark" ? Qt::ColorScheme::Dark : Qt::ColorScheme::Light);

    std::unique_ptr<Engine> torrents;
#ifdef WITH_ENGINE
    const bool pretend = options.isSet(u"demo"_s) || options.isSet(u"measure"_s);
#else
    const bool pretend = true;
#endif
    if (pretend)
    {
        torrents = std::make_unique<Demo>(options.isSet(u"demo"_s) ? options.value(u"demo"_s).toInt() : 3000);
    }
#ifdef WITH_ENGINE
    else
    {
        try
        {
            torrents = std::make_unique<QbtEngine>(options.value(u"profile"_s));
        }
        catch (const std::exception &error)
        {
            qCritical("Cannot start: %s", error.what());
#ifdef Q_OS_WIN
            // There is no console to read it in.
            MessageBoxW(nullptr, L"The program is already running with these settings.", L"Torrents", MB_ICONINFORMATION);
#endif
            return 1;
        }
    }
#endif
    const auto addGiven = [&]
    {
        for (const QString &source : options.positionalArguments())
            torrents->add(source);
    };
    if (torrents->ready())
        addGiven();
    else
        QObject::connect(torrents.get(), &Engine::readyChanged, &app, addGiven);

    QGuiApplication::setWindowIcon(QIcon(u":/app/torrent-quick.svg"_s));
    const bool picture = options.isSet(u"measure"_s) || options.isSet(u"shot"_s);
    if (!picture)
        Backdrop::prepareWindows();

    QQmlApplicationEngine engine; // after the torrents, so that the window goes first at the end
    engine.setInitialProperties({{u"engine"_s, QVariant::fromValue(torrents.get())}, {u"look"_s, options.value(u"look"_s)}, {u"scheme"_s, options.value(u"scheme"_s)}});
    QObject::connect(&engine, &QQmlApplicationEngine::objectCreationFailed, &app, [] { QCoreApplication::exit(1); }, Qt::QueuedConnection);
    engine.loadFromModule("TorrentQuick", "Main");
    if (engine.rootObjects().isEmpty())
        return 1;

    auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
    if (!picture)
        window->setProperty("backdrop", Backdrop::put(window));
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
    return app.exec();
}
