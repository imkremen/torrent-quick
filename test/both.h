#pragma once

#include <algorithm>

#include <QClipboard>
#include <QDir>
#include <QGuiApplication>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QUuid>
#include <QtTest>

#include "engine.h"

/**
 * The rules of Engine and its parts that the window relies on. Both the real engine and Demo are held to them, by the tests of each: so
 * what works in the tests of the window works with real torrents too.
 *
 * Every part begins with an engine without torrents and leaves none behind. A failed check returns, so ask QTest::currentTestFailed().
 */
namespace Both
{
    using namespace Qt::Literals;

    /** Something to add: two that are sound, and one that is not. */
    struct Sources
    {
        QString one;
        QString two;
        QString wrong;
    };

    inline int rowOf(const TorrentList &list, const QString &name)
    {
        TorrentModel &model = *const_cast<TorrentList &>(list).torrents();
        for (int row = 0; row < model.rowCount(); ++row)
        {
            if (model.at(row).name == name)
                return row;
        }
        return -1;
    }

    inline void select(TorrentList &list, const QString &name)
    {
        QTRY_VERIFY(rowOf(list, name) >= 0);
        list.selection()->click(rowOf(list, name), false, false);
    }

    inline void removeAll(TorrentList &list)
    {
        list.selection()->all();
        list.removeSelected(false);
        QTRY_COMPARE(list.torrents()->rowCount(), 0);
        QTRY_COMPARE(list.counts().at(TorrentModel::All), 0);
    }

    inline void addBoth(Engine &engine, const Sources &sources)
    {
        TorrentList &list = *engine.list();
        for (const auto &[source, name] : {std::pair {sources.one, u"first"_s}, std::pair {sources.two, u"second"_s}})
        {
            QSignalSpy looked {engine.adding(), &Adding::looked};
            engine.adding()->look(source);
            QTRY_VERIFY(!looked.isEmpty());
            QCOMPARE(engine.adding()->addLooked({{u"name"_s, name}, {u"start"_s, false}}), QString());
            QTRY_VERIFY(rowOf(list, name) >= 0);
        }
        QTRY_COMPARE(list.torrents()->rowCount(), 2);
    }

    /** How torrents come into the list. */
    inline void adding(Engine &engine, const Sources &sources)
    {
        TorrentList &list = *engine.list();
        Adding &adding = *engine.adding();
        QSignalSpy failed {&engine, &Engine::failed};
        QSignalSpy looked {&adding, &Adding::looked};
        QSignalSpy added {&list, &TorrentList::added};
        QCOMPARE(list.torrents()->rowCount(), 0);

        // What is usual is told in words, and whole.
        const QVariantMap usual = adding.usualOptions();
        for (const auto *name : {"folder", "unfinished", "unfinishedFolder", "start", "top", "managed", "stopAt", "layout"})
            QVERIFY2(usual.contains(QLatin1StringView(name)), name);
        QCOMPARE(usual.size(), 8);
        QCOMPARE(usual.value(u"folder"_s), engine.settings().value(u"folder"_s));
        QCOMPARE(usual.value(u"stopAt"_s), u"never"_s);
        QCOMPARE(usual.value(u"layout"_s), u"asIs"_s);

        // Nothing to add
        adding.add(u"  "_s);
        QCOMPARE(failed.count(), 0);
        adding.add(sources.wrong);
        QTRY_COMPARE(failed.count(), 1);
        QVERIFY(!adding.addLooked({}).isEmpty());
        adding.look(sources.wrong);
        QTRY_COMPARE(looked.count(), 1);
        QCOMPARE(looked.last().first().toMap().value(u"source"_s), sources.wrong);
        QVERIFY(!looked.last().first().toMap().value(u"problem"_s).toString().isEmpty());
        QVERIFY(!adding.addLooked({}).isEmpty());
        QCOMPARE(list.torrents()->rowCount(), 0);

        // Looked at and left
        looked.clear();
        adding.look(sources.one);
        QTRY_COMPARE(looked.count(), 1);
        const QVariantMap about = looked.last().first().toMap();
        for (const auto *name : {"source", "name", "size", "hash", "comment", "creator", "date", "private", "known"})
            QVERIFY2(about.contains(QLatin1StringView(name)), name);
        QVERIFY(!about.contains(u"problem"_s) && about.value(u"known"_s).toBool());
        QVERIFY(adding.newFiles()->count() > 0);
        adding.dropLooked();
        QCOMPARE(adding.newFiles()->count(), 0);
        QVERIFY(!adding.addLooked({}).isEmpty());
        QCOMPARE(list.torrents()->rowCount(), 0);

        // What is wrong can be mended, and nothing is lost by it
        adding.look(sources.one);
        QTRY_COMPARE(looked.count(), 2);
        const int files = adding.newFiles()->count();
        QVERIFY(!adding.addLooked({{u"folder"_s, u"not/absolute"_s}}).isEmpty());
        adding.newFiles()->setAll(false);
        QVERIFY(!adding.addLooked({}).isEmpty());
        QCOMPARE(adding.newFiles()->count(), files);
        adding.newFiles()->setAll(true);
        QCOMPARE(list.putCategory(u"Together"_s, {}), QString());
        const QVariantMap limits {{u"ratio"_s, 3.5}, {u"time"_s, -1}, {u"mode"_s, u"all"_s}, {u"action"_s, u"removeWithFiles"_s}};
        QCOMPARE(adding.addLooked({{u"name"_s, u" chosen name "_s}, {u"category"_s, u"Together"_s}, {u"tags"_s, QStringList {u"both"_s}}, {u"start"_s, false}, {u"sequential"_s, true}, {u"downLimit"_s, 70}, {u"limits"_s, limits}}), QString());
        QCOMPARE(adding.newFiles()->count(), 0);
        QTRY_COMPARE(added.count(), 1);
        QTRY_COMPARE(list.torrents()->rowCount(), 1);
        QTRY_COMPARE(list.torrents()->at(0).state, Torrent::State::Stopped);
        const Torrent torrent = list.torrents()->at(0);
        QCOMPARE(torrent.name, u"chosen name"_s);
        QCOMPARE(torrent.category, u"Together"_s);
        QCOMPARE(torrent.tags, QStringList {u"both"_s});
        QCOMPARE(torrent.downLimit, 70 * 1024);
        QVERIFY(std::ranges::any_of(list.tags(), [](const QVariant &one) { return one.toMap().value(u"name"_s) == u"both"_s; }));
        list.selection()->all();
        QCOMPARE(list.optionsOfSelected().value(u"sequential"_s).toInt(), 2);
        const QVariantMap kept = list.limitsOfSelected().value(u"limits"_s).toMap();
        QCOMPARE(kept.value(u"ratio"_s).toDouble(), 3.5);
        QCOMPARE(kept.value(u"time"_s).toInt(), -1);
        QCOMPARE(kept.value(u"idle"_s).toInt(), -2);
        QCOMPARE(kept.value(u"mode"_s), u"all"_s);
        QCOMPARE(kept.value(u"action"_s), u"removeWithFiles"_s);

        // Once is enough
        failed.clear();
        adding.add(sources.one);
        QTRY_COMPARE(failed.count(), 1);
        looked.clear();
        adding.look(sources.one);
        QTRY_COMPARE(looked.count(), 1);
        QVERIFY(looked.last().first().toMap().contains(u"problem"_s));
        QTRY_COMPARE(failed.count(), 2);
        QCOMPARE(list.torrents()->rowCount(), 1);

        list.removeCategory(u"Together"_s);
        QTRY_COMPARE(list.torrents()->at(0).category, QString());
        list.removeTag(u"both"_s);
        QTRY_VERIFY(list.torrents()->at(0).tags.isEmpty());
        removeAll(list);
    }

    /** What can be done with selected torrents. */
    inline void selected(Engine &engine, const Sources &sources)
    {
        TorrentList &list = *engine.list();
        const auto torrent = [&](const QString &name) { return list.torrents()->at(std::max(0, rowOf(list, name))); };
        const auto option = [&](const QString &name) { return list.optionsOfSelected().value(name).toInt(); };
        QVERIFY(list.limitsOfSelected().isEmpty());
        addBoth(engine, sources);
        if (QTest::currentTestFailed())
            return;

        // None, some, all
        for (const QString &name : {u"sequential"_s, u"firstLast"_s})
        {
            select(list, u"first"_s);
            QCOMPARE(option(name), 0);
            list.setOption(name, true);
            QTRY_COMPARE(option(name), 2);
            list.selection()->all();
            QCOMPARE(option(name), 1);
            list.setOption(name, false);
            QTRY_COMPARE(option(name), 0);
        }

        // Names
        select(list, u"second"_s);
        list.rename(u"  "_s);
        QCOMPARE(torrent(u"second"_s).name, u"second"_s);
        list.rename(u" third "_s);
        QTRY_VERIFY(rowOf(list, u"third"_s) >= 0);
        QVERIFY(rowOf(list, u"second"_s) < 0);

        // Categories
        for (const QString &wrong : {u""_s, u"wrong//name"_s, u"/wrong"_s, u"wrong/"_s, u"wro\\ng"_s})
            QVERIFY2(!list.putCategory(wrong, {}).isEmpty(), qPrintable(wrong));
        QVERIFY(!list.putCategory(u"One"_s, {{u"folder"_s, u"not/absolute"_s}}).isEmpty());
        const QVariantMap limits {{u"ratio"_s, 7}, {u"idle"_s, 90}, {u"mode"_s, u"any"_s}, {u"action"_s, u"superSeeding"_s}};
        QCOMPARE(list.putCategory(u"One"_s, {{u"folder"_s, QDir::homePath()}, {u"unfinished"_s, true}, {u"unfinishedFolder"_s, QDir::tempPath()}, {u"limits"_s, limits}}), QString());
        const QVariantMap category = list.categoryOptions(u"One"_s);
        QCOMPARE(QDir(category.value(u"folder"_s).toString()), QDir::home());
        QCOMPARE(category.value(u"unfinished"_s), true);
        QCOMPARE(QDir(category.value(u"unfinishedFolder"_s).toString()), QDir::temp());
        for (const auto &[name, value] : limits.asKeyValueRange())
            QCOMPARE(category.value(u"limits"_s).toMap().value(name).toString(), value.toString());
        QCOMPARE(category.value(u"limits"_s).toMap().value(u"time"_s).toInt(), -2);
        QCOMPARE(QDir(engine.adding()->foldersOf(u"One"_s, true).value(u"folder"_s).toString()), QDir::home());
        QCOMPARE(engine.adding()->foldersOf(u"One"_s, false).value(u"folder"_s), engine.settings().value(u"folder"_s));
        QTRY_VERIFY(std::ranges::any_of(list.categories(), [](const QVariant &one) { return one.toMap().value(u"name"_s) == u"One"_s; }));
        list.setCategory(u"There is none"_s);
        QCOMPARE(torrent(u"third"_s).category, QString());
        list.setCategory(u"One"_s);
        QTRY_COMPARE(torrent(u"third"_s).category, u"One"_s);
        QCOMPARE(list.optionsOfSelected().value(u"category"_s), u"One"_s);
        list.selection()->all();
        QVERIFY(!list.optionsOfSelected().contains(u"category"_s));
        list.torrents()->setCategory(u"=One"_s);
        QCOMPARE(list.torrents()->rowCount(), 1);
        list.removeCategory(u"One"_s); // and with it the filter, or nothing would be seen for ever
        QTRY_COMPARE(list.torrents()->rowCount(), 2);
        QCOMPARE(torrent(u"third"_s).category, QString());

        // Tags
        for (const QString &wrong : {u""_s, u" "_s, u"a,b"_s})
            QVERIFY2(!list.addTag(wrong).isEmpty(), qPrintable(wrong));
        QCOMPARE(list.addTag(u" word "_s), QString());
        select(list, u"first"_s);
        list.setTag(u"word"_s, true);
        QTRY_COMPARE(torrent(u"first"_s).tags, QStringList {u"word"_s});
        list.selection()->all();
        QCOMPARE(list.optionsOfSelected().value(u"tags"_s).toMap().value(u"word"_s).toInt(), 1);
        list.setTag(u"word"_s, true);
        QTRY_COMPARE(list.optionsOfSelected().value(u"tags"_s).toMap().value(u"word"_s).toInt(), 2);
        list.setTag(u"word"_s, false);
        QTRY_COMPARE(list.optionsOfSelected().value(u"tags"_s).toMap().value(u"word"_s).toInt(), 0);
        list.setTag(u"unheard of"_s, true); // makes it
        QTRY_COMPARE(torrent(u"first"_s).tags, QStringList {u"unheard of"_s});
        for (const QString &name : {u"word"_s, u"unheard of"_s})
            list.removeTag(name);
        QTRY_VERIFY(torrent(u"first"_s).tags.isEmpty());
        QTRY_VERIFY(!list.optionsOfSelected().value(u"tags"_s).toMap().contains(u"word"_s));

        // Limits, of which those are missing that differ
        const auto of = [&](const QString &name) { return list.limitsOfSelected().value(name); };
        QVERIFY(!list.setLimits({{u"folder"_s, u"not/absolute"_s}, {u"upLimit"_s, 5}}).isEmpty());
        QCOMPARE(of(u"upLimit"_s).toInt(), 0);
        select(list, u"first"_s);
        for (const auto *name : {"folder", "unfinishedFolder", "managed", "downLimit", "upLimit", "limits", "dht", "pex", "lsd", "comment", "private"})
            QVERIFY2(list.limitsOfSelected().contains(QLatin1StringView(name)), name);
        QCOMPARE(list.limitsOfSelected().size(), 11);
        QCOMPARE(list.setLimits({{u"upLimit"_s, 30}, {u"downLimit"_s, 40}, {u"dht"_s, false}, {u"comment"_s, u"a word"_s}, {u"limits"_s, QVariantMap {{u"ratio"_s, 2}, {u"action"_s, u"stop"_s}}}}), QString());
        QTRY_COMPARE(of(u"upLimit"_s).toInt(), 30);
        QTRY_COMPARE(torrent(u"first"_s).upLimit, 30 * 1024);
        QCOMPARE(of(u"downLimit"_s).toInt(), 40);
        QTRY_COMPARE(of(u"dht"_s), false);
        QCOMPARE(of(u"pex"_s), true);
        QCOMPARE(of(u"comment"_s), u"a word"_s);
        QCOMPARE(of(u"limits"_s).toMap().value(u"action"_s), u"stop"_s);
        list.selection()->all();
        for (const auto *name : {"upLimit", "downLimit", "dht", "comment", "limits"})
            QVERIFY2(!list.limitsOfSelected().contains(QLatin1StringView(name)), name);
        QCOMPARE(of(u"pex"_s), true);

        // Moving, and what cannot be
        QSignalSpy failed {&engine, &Engine::failed};
        QTemporaryDir place;
        list.moveTo(place.filePath(u"nowhere"_s));
        QCOMPARE(failed.count(), 1);
        select(list, u"first"_s);
        list.moveTo(place.path());
        QTRY_COMPARE(QDir(torrent(u"first"_s).folder), QDir(place.path()));
        QCOMPARE(list.optionsOfSelected().value(u"managed"_s).toInt(), 0);
        QCOMPARE(failed.count(), 1);

        // Texts for the clipboard, and the page of details
        list.copy(u"name"_s);
        QCOMPARE(QGuiApplication::clipboard()->text(), u"first"_s);
        list.copy(u"hash"_s);
        QCOMPARE(QGuiApplication::clipboard()->text().size(), 40);
        const QString hash = QGuiApplication::clipboard()->text();
        list.copy(u"magnet"_s);
        QVERIFY(QGuiApplication::clipboard()->text().startsWith(u"magnet:?xt=urn:btih:"_s + hash));
        const QVariantMap details = list.details(rowOf(list, u"first"_s));
        QCOMPARE(details.value(u"name"_s), u"first"_s);
        QVERIFY(details.value(u"fields"_s).toList().size() > 20 && details.value(u"wide"_s).toList().size() > 2);
        QVERIFY(list.details(-1).isEmpty() && list.details(99).isEmpty());
        removeAll(list);
    }

    /** What is told of the current torrent, and changed there. */
    inline void current(Engine &engine, const Sources &sources)
    {
        TorrentList &list = *engine.list();
        // With nothing selected nothing happens.
        list.setFollowed(u"trackers"_s);
        QCOMPARE(list.lines().size(), 0);
        QCOMPARE(list.trackersText(), QString());
        QCOMPARE(list.setTrackersText({}), QString());
        list.removeLines(u"trackers"_s, {u"nothing"_s});
        list.rename(u"nothing"_s);
        QCOMPARE(list.renameFile(0, u"nothing"_s), QString());
        addBoth(engine, sources);
        select(list, u"first"_s);
        if (QTest::currentTestFailed())
            return;

        // Trackers: first DHT, PeX and LSD, which stay
        const auto own = [&]
        {
            QStringList ids;
            for (const QVariant &one : list.lines())
            {
                if (!one.toMap().value(u"fixed"_s).toBool())
                    ids.append(one.toMap().value(u"id"_s).toString());
            }
            return ids;
        };
        const QString http = u"http://127.0.0.1:9/announce"_s;
        const QString udp = u"udp://127.0.0.1:9/announce"_s;
        QCOMPARE(list.setTrackersText({}), QString());
        QTRY_COMPARE(list.lines().size(), 3);
        QCOMPARE(own().size(), 0);
        for (const QString &wrong : {u"nonsense"_s, u"ftp://127.0.0.1/x"_s, QString(udp + u"\nnonsense"_s)})
        {
            QVERIFY(!list.addLines(u"trackers"_s, wrong).isEmpty());
            QVERIFY(!list.setTrackersText(wrong).isEmpty());
        }
        QTest::qWait(50);
        QCOMPARE(own().size(), 0); // not even the good one
        QCOMPARE(list.setTrackersText(http + u"\n\n"_s + udp), QString());
        QTRY_COMPARE(own(), (QStringList {http, udp}));
        QCOMPARE(list.trackersText().trimmed(), http + u"\n\n"_s + udp);
        QCOMPARE(list.addLines(u"trackers"_s, udp), QString()); // is there
        QTest::qWait(50);
        QCOMPARE(own().size(), 2);
        for (const QVariant &one : list.lines())
        {
            const QVariantMap line = one.toMap();
            QCOMPARE(line.value(u"cells"_s).toStringList().size(), line.value(u"keys"_s).toList().size());
            if (!line.value(u"fixed"_s).toBool())
                QCOMPARE(line.value(u"cells"_s).toStringList().size(), 10);
        }
        list.askTrackers({http});
        list.removeLines(u"trackers"_s, {http});
        QTRY_COMPARE(own(), QStringList {udp});

        list.setFollowed(u"webSeeds"_s);
        QCOMPARE(list.lines().size(), 0); // not those of before
        QVERIFY(!list.addLines(u"webSeeds"_s, u"udp://127.0.0.1:9/"_s).isEmpty());
        QCOMPARE(list.addLines(u"webSeeds"_s, u"http://127.0.0.1:9/files/"_s), QString());
        QTRY_COMPARE(own(), QStringList {u"http://127.0.0.1:9/files/"_s});
        list.removeLines(u"webSeeds"_s, own());
        QTRY_COMPARE(own().size(), 0);

        list.setFollowed(u"peers"_s);
        for (const QString &wrong : {u"127.0.0.1"_s, u"127.0.0.1:0"_s, u"127.0.0.1:x"_s, u"127.0.0.1:70000"_s})
            QVERIFY2(!list.addLines(u"peers"_s, wrong).isEmpty(), qPrintable(wrong));
        QCOMPARE(list.addLines(u"peers"_s, u"127.0.0.1:9"_s), QString());

        list.setFollowed(u"pieces"_s);
        QTRY_VERIFY(!list.pieces().isEmpty());
        QCOMPARE(list.lines().size(), 0);
        QVERIFY(std::ranges::all_of(list.pieces(), [](const float one) { return one == 1 || one == 0 || one == -1; }));

        // Files
        list.setFollowed(u"files"_s);
        QTRY_VERIFY(list.files()->count() > 0);
        QVERIFY(list.pieces().isEmpty() || list.followed() == u"files"_s);
        for (const QString &wrong : {u"a/b"_s, u"a\\b"_s, u""_s})
            QVERIFY2(!list.renameFile(0, wrong).isEmpty(), qPrintable(wrong));
        QCOMPARE(list.renameFile(0, u"other.bin"_s), QString());
        QTRY_COMPARE(list.files()->pathOf(0), u"other.bin"_s);
        const auto priority = [&] { return list.files()->index(0).data(FileModel::PriorityRole).toInt(); };
        for (const int wanted : {FileModel::Highest, FileModel::High, FileModel::Skip, FileModel::Normal})
        {
            list.files()->setPriority(0, wanted);
            QTRY_COMPARE(priority(), wanted);
        }
        list.setFollowed({});
        removeAll(list);
    }

    /** What concerns the whole engine. */
    inline void session(Engine &engine)
    {
        QVERIFY(engine.ready() && engine.feeds() && engine.finder());
        QSignalSpy mode {&engine, &Engine::modeChanged};
        QVERIFY(!engine.isPaused() && !engine.isSlow());
        engine.setPaused(true);
        QTRY_VERIFY(engine.isPaused() && mode.count() == 1);
        engine.setSlow(true);
        QTRY_VERIFY(engine.isSlow() && mode.count() == 2);
        engine.setPaused(false);
        engine.setSlow(false);
        QTRY_VERIFY(!engine.isPaused() && !engine.isSlow() && mode.count() == 4);

        // The lock needs a password, and goes with it.
        const QString word = QUuid::createUuid().toString(QUuid::Id128); // thrown away
        QSignalSpy locked {&engine, &Engine::lockedChanged};
        engine.lock();
        QVERIFY(!engine.isLocked() && !engine.hasPassword());
        engine.setPassword(word);
        QVERIFY(engine.hasPassword() && !engine.isLocked());
        engine.lock();
        QVERIFY(engine.isLocked());
        QVERIFY(!engine.unlock({}) && !engine.unlock(u"wrong"_s) && engine.isLocked());
        QVERIFY(engine.unlock(word) && !engine.isLocked());
        engine.lock();
        locked.clear();
        engine.setPassword({});
        QVERIFY(!engine.hasPassword() && !engine.isLocked());
        QVERIFY(!locked.isEmpty());

        // Settings: all or nothing
        const QVariantMap before = engine.settings();
        const QVariantList lines = engine.settingLines();
        QVERIFY(!lines.isEmpty());
        for (const QVariant &one : lines)
        {
            const QVariantMap line = one.toMap();
            QVERIFY(!line.value(u"key"_s).toString().isEmpty() && !line.value(u"page"_s).toString().isEmpty() && !line.value(u"name"_s).toString().isEmpty());
            if (const QString needs = line.value(u"needs"_s).toString(); !needs.isEmpty())
                QVERIFY2(before.contains(needs), qPrintable(needs));
        }
        QCOMPARE(engine.change(before), QString());
        QVERIFY(!engine.change({{u"downloadLimit"_s, 77}, {u"port"_s, 99999}}).isEmpty());
        QVERIFY(!engine.change({{u"downloadLimit"_s, 77}, {u"folder"_s, u"/there/is/no/such/folder"_s}}).isEmpty());
        QCOMPARE(engine.settings(), before);
        QCOMPARE(engine.change({{u"downloadLimit"_s, 77}, {u"unknown"_s, 1}}), QString());
        QCOMPARE(engine.settings().value(u"downloadLimit"_s).toInt(), 77);
        QTemporaryDir folder;
        QCOMPARE(engine.change({{u"folder"_s, folder.path()}, {u"queueing"_s, true}}), QString());
        QCOMPARE(QDir(engine.adding()->usualOptions().value(u"folder"_s).toString()), QDir(folder.path()));
        QCOMPARE(engine.list()->optionsOfSelected().value(u"queueing"_s), true);
        QCOMPARE(engine.change(before), QString());
        QCOMPARE(engine.settings(), before);

        // Lines and sums to read
        for (const QVariant &one : engine.journal(u"messages"_s))
        {
            const QVariantMap line = one.toMap();
            QCOMPARE(line.value(u"cells"_s).toStringList().size(), 3);
            QCOMPARE(line.value(u"keys"_s).toList().size(), 3);
            QVERIFY(line.value(u"level"_s).toInt() >= 0 && line.value(u"level"_s).toInt() <= 3);
        }
        const QVariantList sums = engine.statistics();
        QVERIFY(!sums.isEmpty() && !sums.first().toMap().contains(u"value"_s)); // begins with a heading
        QVERIFY(engine.connection().contains(u"state"_s) && engine.connection().contains(u"nodes"_s));
        QVERIFY(engine.madeOf().contains(u"Qt "_s));

        // Folders that are watched
        Adding &adding = *engine.adding();
        QCOMPARE(adding.watched().size(), 0);
        QVERIFY(!adding.watch(folder.filePath(u"nowhere"_s), {}).isEmpty());
        QVERIFY(!adding.watch(folder.path(), {{u"folder"_s, u"not/absolute"_s}}).isEmpty());
        QCOMPARE(adding.watched().size(), 0);
        const QVariantMap wanted {{u"start"_s, false}, {u"tags"_s, QStringList {u"seen"_s}}, {u"recursive"_s, true}, {u"stopAt"_s, u"checked"_s}, {u"layout"_s, u"never"_s}};
        QCOMPARE(adding.watch(folder.path(), wanted), QString());
        QCOMPARE(adding.watched().size(), 1);
        const QVariantMap options = adding.watched().first().toMap().value(u"options"_s).toMap();
        for (const auto &[name, value] : wanted.asKeyValueRange())
            QCOMPARE(options.value(name), value);
        QVERIFY(!options.contains(u"managed"_s) && !options.contains(u"unfinished"_s)); // what was not said is as usual
        adding.unwatch(adding.watched().first().toMap().value(u"path"_s).toString());
        QCOMPARE(adding.watched().size(), 0);

        // A torrent of nothing
        QSignalSpy made {&adding, &Adding::made};
        const QVariantMap job {{u"path"_s, folder.filePath(u"nothing"_s)}, {u"file"_s, folder.filePath(u"nothing.torrent"_s)}};
        QCOMPARE(adding.piecesOf(job), 0);
        adding.make(job);
        QTRY_COMPARE_WITH_TIMEOUT(made.count(), 1, 20'000);
        QVERIFY(made.first().at(0).toString().isEmpty() && !made.first().at(1).toString().isEmpty());
        adding.stopMaking();
    }
}
