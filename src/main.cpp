#include <QCommandLineParser>
#include <QElapsedTimer>
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQuickItem>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QStyleHints>

#include "demo.h"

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
    QGuiApplication app {argc, argv};
    QGuiApplication::setApplicationName(u"torrent-quick"_s);
    // The controls are drawn by our own files, over the plainest style there is.
    QQuickStyle::setStyle(u"Basic"_s);

    QCommandLineParser options;
    options.setApplicationDescription(u"A trial of a torrent list in Qt Quick, with made-up torrents."_s);
    options.addHelpOption();
    options.addOptions({
        {u"count"_s, u"How many torrents to make up."_s, u"number"_s, u"3000"_s},
        {u"look"_s, u"fluent, mac or plain, in place of the one of the system."_s, u"name"_s},
        {u"scheme"_s, u"dark or light, in place of the one of the system."_s, u"name"_s},
        {u"shot"_s, u"Save a picture of the window and quit."_s, u"file"_s},
        {u"measure"_s, u"Measure the speed of the list and quit."_s}});
    options.process(app);

    if (const QString scheme = options.value(u"scheme"_s); !scheme.isEmpty())
        app.styleHints()->setColorScheme(scheme == u"dark" ? Qt::ColorScheme::Dark : Qt::ColorScheme::Light);

    Demo demo {options.value(u"count"_s).toInt()};
    QQmlApplicationEngine engine;
    engine.setInitialProperties({{u"engine"_s, QVariant::fromValue(&demo)}, {u"look"_s, options.value(u"look"_s)}, {u"scheme"_s, options.value(u"scheme"_s)}});
    QObject::connect(&engine, &QQmlApplicationEngine::objectCreationFailed, &app, [] { QCoreApplication::exit(1); }, Qt::QueuedConnection);
    engine.loadFromModule("TorrentQuick", "Main");
    if (engine.rootObjects().isEmpty())
        return 1;

    auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
    if (options.isSet(u"measure"_s))
    {
        QTimer::singleShot(500, window, [&] { measure(window, demo); QCoreApplication::quit(); });
    }
    else if (const QString file = options.value(u"shot"_s); !file.isEmpty())
    {
        demo.selection()->click(2, false, false);
        demo.selection()->click(4, false, true);
        QTimer::singleShot(700, window, [=] { QCoreApplication::exit(window->grabWindow().save(file) ? 0 : 1); });
    }
    return app.exec();
}
