#include <QAbstractItemModelTester>
#include <QQmlApplicationEngine>
#include <QQuickItem>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QSignalSpy>
#include <QtTest>

#include "demo.h"

using namespace Qt::Literals;

/** Uses the real window as a person would, with mouse and keyboard. */
class TestWindow final : public QObject
{
    Q_OBJECT

    std::unique_ptr<Demo> m_demo;
    std::unique_ptr<QQmlApplicationEngine> m_engine;
    QQuickWindow *m_window = nullptr;
    QQuickItem *m_table = nullptr;
    QQuickItem *m_header = nullptr;
    static constexpr int rowHeight = 30;

    QPoint cell(const int row, const int x = 60) const
    {
        return m_table->mapToScene(QPointF(x, row * rowHeight + rowHeight / 2 - m_table->property("contentY").toReal())).toPoint();
    }
    QPoint title(const int x) const { return m_header->mapToScene(QPointF(x, 16)).toPoint(); }
    void click(const int row, const Qt::KeyboardModifiers modifiers = {}, const Qt::MouseButton button = Qt::LeftButton)
    {
        QTest::mouseClick(m_window, button, modifiers, cell(row));
    }
    QList<int> selected() const
    {
        QList<int> rows;
        for (const QModelIndex &index : m_demo->selection()->selectedRows())
            rows.append(index.row());
        std::ranges::sort(rows);
        return rows;
    }
    QString name(const int row) const { return m_demo->torrents()->index(row, 0).data().toString(); }
    /** Saves a picture into the folder of TORRENT_QUICK_SHOTS, to look at by eye. */
    void shot(const QString &name) const
    {
        if (const QString folder = qEnvironmentVariable("TORRENT_QUICK_SHOTS"); !folder.isEmpty())
        {
            QTest::qWait(200);
            QVERIFY(m_window->grabWindow().save(folder + u'/' + name + u".png"_s));
        }
    }
    int columnWidth(const int column) const
    {
        qreal width = 0;
        QMetaObject::invokeMethod(m_table, "columnWidth", Q_RETURN_ARG(qreal, width), Q_ARG(int, column));
        return int(width);
    }

    static constexpr int Look_row = 30; // of the look the tests run with

private slots:
    void initTestCase()
    {
        QQuickStyle::setStyle(u"Basic"_s);
        QTest::failOnWarning();
    }

    void init()
    {
        m_demo = std::make_unique<Demo>(500);
        m_engine = std::make_unique<QQmlApplicationEngine>();
        m_engine->setInitialProperties({{u"engine"_s, QVariant::fromValue<Engine *>(m_demo.get())}, {u"look"_s, u"fluent"_s}, {u"scheme"_s, u"dark"_s}});
        m_engine->loadFromModule("TorrentQuick", "Main");
        QVERIFY(!m_engine->rootObjects().isEmpty());
        m_window = qobject_cast<QQuickWindow *>(m_engine->rootObjects().first());
        m_table = m_window->findChild<QQuickItem *>(u"table"_s);
        m_header = m_window->findChild<QQuickItem *>(u"header"_s);
        QVERIFY(m_table && m_header);
        QVERIFY(QTest::qWaitForWindowActive(m_window));
        QTRY_VERIFY(m_table->property("rows").toInt() == 500);
    }

    void cleanup()
    {
        m_engine.reset();
        m_demo.reset();
    }

    void modelsKeepTheRules()
    {
        QAbstractItemModelTester tester {m_demo->torrents(), QAbstractItemModelTester::FailureReportingMode::QtTest};
        m_demo->torrents()->orderBy(TorrentModel::Down);
        for (int i = 0; i < 5; ++i)
            m_demo->tick();
        m_demo->add({});
        m_demo->torrents()->setFilter(TorrentModel::Seeding);
        m_demo->selection()->all();
        m_demo->removeSelected(false);
        QCOMPARE(m_demo->torrents()->rowCount(), 0);
        m_demo->torrents()->setFilter(TorrentModel::All);
        QVERIFY(m_demo->torrents()->rowCount() > 0);
    }

    void clicksSelectRows()
    {
        click(2);
        QCOMPARE(selected(), QList<int>({2}));
        click(5, Qt::ShiftModifier);
        QCOMPARE(selected(), QList<int>({2, 3, 4, 5}));
        click(3, Qt::ControlModifier);
        QCOMPARE(selected(), QList<int>({2, 4, 5}));
        click(7);
        QCOMPARE(selected(), QList<int>({7}));
    }

    void rightButtonKeepsTheSelection()
    {
        click(2);
        click(4, Qt::ShiftModifier);
        click(3, {}, Qt::RightButton);
        QCOMPARE(selected(), QList<int>({2, 3, 4}));
        QTest::keyClick(m_window, Qt::Key_Escape);
        QTRY_VERIFY(m_table->parentItem()->parentItem()->hasActiveFocus() || m_window->activeFocusItem());
        QTest::qWait(250);
        click(8, {}, Qt::RightButton);
        QCOMPARE(selected(), QList<int>({8}));
    }

    void keysMoveTheSelection()
    {
        click(1);
        QTest::keyClick(m_window, Qt::Key_Down);
        QCOMPARE(selected(), QList<int>({2}));
        QTest::keyClick(m_window, Qt::Key_Down, Qt::ShiftModifier);
        QCOMPARE(selected(), QList<int>({2, 3}));
        QTest::keyClick(m_window, Qt::Key_End);
        QCOMPARE(selected(), QList<int>({499}));
        QTRY_VERIFY(m_table->property("contentY").toReal() > 13000);
        QTest::keyClick(m_window, Qt::Key_Home);
        QCOMPARE(selected(), QList<int>({0}));
        QTRY_COMPARE(m_table->property("contentY").toReal(), 0.0);
        QTest::keyClick(m_window, Qt::Key_A, Qt::ControlModifier);
        QCOMPARE(selected().size(), 500);
    }

    void selectionStaysWithItsTorrent()
    {
        click(6);
        const QString chosen = name(6);
        const int id = m_demo->torrents()->at(6).id;
        QTest::mouseClick(m_window, Qt::LeftButton, {}, title(100)); // by name
        QCOMPARE(m_demo->torrents()->orderColumn(), int(TorrentModel::Name));
        QCOMPARE(selected().size(), 1);
        const int row = selected().constFirst();
        QCOMPARE(name(row), chosen);
        QCOMPARE(m_demo->torrents()->at(row).id, id);
    }

    void titlesOrder()
    {
        const auto *view = m_demo->torrents();
        QTest::mouseClick(m_window, Qt::LeftButton, {}, title(340)); // size
        QCOMPARE(view->orderColumn(), int(TorrentModel::Size));
        const auto size = [&](const int row) { return view->at(row).size; };
        for (int row = 1; row < view->rowCount(); ++row)
            QVERIFY(size(row - 1) >= size(row));
        QTest::mouseClick(m_window, Qt::LeftButton, {}, title(340));
        for (int row = 1; row < view->rowCount(); ++row)
            QVERIFY(size(row - 1) <= size(row));
    }

    void columnsCanBeResized()
    {
        QCOMPARE(columnWidth(0), 300);
        const QPoint edge = title(297);
        QTest::mouseMove(m_window, edge - QPoint(20, 0));
        QTest::qWait(30);
        QTest::mouseMove(m_window, edge);
        QTest::qWait(30);
        QTest::mousePress(m_window, Qt::LeftButton, {}, edge);
        for (int x = 0; x <= 80; x += 8)
            QTest::mouseMove(m_window, edge + QPoint(x, 0));
        QTest::mouseRelease(m_window, Qt::LeftButton, {}, edge + QPoint(80, 0));
        QTRY_COMPARE(columnWidth(0), 380);
        QCOMPARE(m_demo->torrents()->orderColumn(), int(TorrentModel::Added)); // and did not order
    }

    void columnsCanBeMoved()
    {
        // Where the column of sizes stands.
        const auto place = [&]
        {
            int place = -1;
            QMetaObject::invokeMethod(m_window->findChild<QObject *>(u"torrents"_s), "placeOf", Q_RETURN_ARG(int, place), Q_ARG(int, int(TorrentModel::Size)));
            return place;
        };
        QCOMPARE(place(), 1);
        const QPoint from = title(340);
        QTest::mouseMove(m_window, from);
        QTest::qWait(30);
        QTest::mousePress(m_window, Qt::LeftButton, {}, from);
        for (int x = 0; x <= 170; x += 10)
        {
            QTest::mouseMove(m_window, from + QPoint(x, 0));
            QTest::qWait(5);
        }
        QTest::mouseRelease(m_window, Qt::LeftButton, {}, from + QPoint(170, 0));
        QTRY_COMPARE(place(), 2);
        QTRY_COMPARE(columnWidth(1), 130); // the width went along
        QCOMPARE(columnWidth(2), 86);
        QCOMPARE(m_demo->torrents()->orderColumn(), int(TorrentModel::Added));
    }

    void columnsCanBeHidden()
    {
        QObject *table = m_window->findChild<QObject *>(u"torrents"_s);
        QMetaObject::invokeMethod(table, "setHidden", Q_ARG(int, 4), Q_ARG(bool, true));
        QTRY_VERIFY(columnWidth(4) <= 0);
        QMetaObject::invokeMethod(table, "setHidden", Q_ARG(int, 4), Q_ARG(bool, false));
        QTRY_COMPARE(columnWidth(4), 64);
    }

    void searchAndFilters()
    {
        QTest::keyClick(m_window, Qt::Key_F, Qt::ControlModifier);
        for (const char letter : "ubuntu 1")
        {
            if (letter)
                QTest::keyClick(m_window, letter);
        }
        const auto *view = m_demo->torrents();
        QVERIFY(view->rowCount() > 0 && view->rowCount() < 500);
        for (int row = 0; row < view->rowCount(); ++row)
            QVERIFY(name(row).contains(u"ubuntu") && name(row).contains(u'1'));
        QTest::keyClick(m_window, Qt::Key_Escape);
        QCOMPARE(view->rowCount(), 500);

        auto *filters = m_window->findChild<QQuickItem *>(u"filters"_s);
        QTest::mouseClick(m_window, Qt::LeftButton, {}, filters->mapToScene(QPointF(60, 5 * 34 + 16)).toPoint());
        QCOMPARE(view->filter(), int(TorrentModel::Stopped));
        QCOMPARE(view->rowCount(), m_demo->counts().at(TorrentModel::Stopped));
    }

    void stopStartRemove()
    {
        m_demo->torrents()->setFilter(TorrentModel::Stopped);
        const int stopped = m_demo->torrents()->rowCount();
        click(0);
        m_demo->startSelected();
        QCOMPARE(m_demo->torrents()->rowCount(), stopped - 1);

        m_demo->torrents()->setFilter(TorrentModel::All);
        click(0);
        click(2, Qt::ShiftModifier);
        QTest::keyClick(m_window, Qt::Key_Delete);
        QObject *sure = m_window->findChild<QObject *>(u"sure"_s);
        QTRY_VERIFY(sure->property("opened").toBool());
        QVERIFY(!m_window->findChild<QObject *>(u"withFiles"_s)->property("checked").toBool());
        QTest::keyClick(m_window, Qt::Key_Escape);
        QTRY_VERIFY(!sure->property("visible").toBool());
        QCOMPARE(m_demo->torrents()->rowCount(), 500);
        QTest::keyClick(m_window, Qt::Key_Delete);
        QTRY_VERIFY(sure->property("opened").toBool());
        shot(u"remove"_s);
        QMetaObject::invokeMethod(sure, "accept_");
        QCOMPARE(m_demo->torrents()->rowCount(), 497);
    }

    void linksAreAdded()
    {
        QTest::keyClick(m_window, Qt::Key_O, Qt::ControlModifier);
        QObject *adding = m_window->findChild<QObject *>(u"adding"_s);
        QTRY_VERIFY(adding->property("opened").toBool());
        QTest::keyClick(m_window, Qt::Key_Return); // nothing typed yet
        QVERIFY(adding->property("opened").toBool());
        m_window->findChild<QObject *>(u"source"_s)->setProperty("text", u"magnet:one\nmagnet:two\n"_s);
        shot(u"add"_s);
        QTest::keyClick(m_window, Qt::Key_Return);
        QTRY_VERIFY(!adding->property("visible").toBool());
        QTRY_VERIFY(m_demo->torrents()->rowCount() >= 502);
    }

    void everyChangeIsTold()
    {
        TorrentModel &model = *m_demo->torrents();
        for (const int order : {int(TorrentModel::Name), int(TorrentModel::Down)})
        {
            model.orderBy(order);
            const auto cells = [&]
            {
                QStringList all;
                for (int row = 0; row < model.rowCount(); ++row)
                    for (int column = 0; column < model.columnCount(); ++column)
                        all.append(model.index(row, column).data().toString() + u' ' + (column == TorrentModel::Name || column == TorrentModel::Status
                            ? QString::number(model.index(row, column).data(TorrentModel::StateRole).toInt()) : QString()));
                return all;
            };
            QStringList known = cells();
            // A view that believes only what it is told.
            const auto reread = [&](const int top, const int left, const int bottom, const int right)
            {
                const QStringList now = cells();
                for (int row = top; row <= bottom; ++row)
                    for (int column = left; column <= right; ++column)
                        known[row * model.columnCount() + column] = now.at(row * model.columnCount() + column);
            };
            QObject view;
            connect(&model, &QAbstractItemModel::layoutChanged, &view, [&] { known = cells(); });
            connect(&model, &QAbstractItemModel::dataChanged, &view, [&](const QModelIndex &from, const QModelIndex &to)
            {
                reread(from.row(), from.column(), to.row(), to.column());
            });
            m_demo->selection()->click(3, false, false);
            m_demo->selection()->click(9, false, true);
            m_demo->stopSelected();
            QCOMPARE(known, cells());
            m_demo->tick();
            QCOMPARE(known, cells());
            m_demo->startSelected();
            QCOMPARE(known, cells());
        }
    }

    void manyChangesAreShownToo()
    {
        Demo many {12'000};
        QSignalSpy cells {many.torrents(), &QAbstractItemModel::dataChanged};
        QSignalSpy whole {many.torrents(), &QAbstractItemModel::layoutChanged};
        many.tick();
        QCOMPARE(whole.count(), 1);
        QCOMPARE(cells.count(), 0);
    }

    void filesMakeATree()
    {
        FileModel files;
        QAbstractItemModelTester tester {&files, QAbstractItemModelTester::FailureReportingMode::QtTest};
        files.setFiles({{u"top/b/2.bin"_s, 30}, {u"top/b/10.bin"_s, 10}, {u"top/a.txt"_s, 60}, {u"top/b/c/x"_s, 100}});
        files.setStates({{1, 1}, {0, 1}, {0.5, 6}, {0, 0}});
        const auto names = [&]
        {
            QStringList all;
            for (int row = 0; row < files.count(); ++row)
                all.append(files.index(row).data().toString());
            return all;
        };
        const auto of = [&](const int row, const int role) { return files.index(row).data(role); };
        QCOMPARE(names(), (QStringList {u"top"_s, u"b"_s, u"a.txt"_s}));
        QCOMPARE(of(0, FileModel::TickRole), 1);
        QCOMPARE(of(0, FileModel::PriorityRole), int(FileModel::Mixed));
        QCOMPARE(of(0, FileModel::ProgressRole), 0.6); // 60 of the 100 that are wanted
        files.setStates({{1, 0}, {0, 0}, {0.5, 6}, {0, 0}});
        QCOMPARE(of(1, FileModel::ProgressRole), 30.0 / 140); // nothing is wanted: then all of it counts
        files.setStates({{1, 1}, {0, 1}, {0.5, 6}, {0, 0}});
        files.fold(1, true);
        QCOMPARE(names(), (QStringList {u"top"_s, u"b"_s, u"c"_s, u"2.bin"_s, u"10.bin"_s, u"a.txt"_s}));

        QSignalSpy asked {&files, &FileModel::asked};
        files.toggle(0); // some are wanted: the others become so too, and a.txt keeps its priority
        QCOMPARE(asked.takeFirst(), (QVariantList {QVariant::fromValue(QList<int> {3}), int(FileModel::Normal)}));
        files.setStates({{1, 1}, {0, 1}, {0.5, 6}, {0, 1}});
        QCOMPARE(of(0, FileModel::TickRole), 2);
        files.toggle(1);
        QCOMPARE(asked.takeFirst(), (QVariantList {QVariant::fromValue(QList<int> {3, 0, 1}), int(FileModel::Skip)}));
        files.fold(0, false);
        QCOMPARE(files.count(), 1);
        files.fold(0, true);
        QCOMPARE(files.count(), 6);
        files.setFiles({});
        QCOMPARE(files.count(), 0);
    }

    void filesAreChosenByMouseAndKeys()
    {
        m_demo->torrents()->orderBy(TorrentModel::Name);
        int row = 0;
        while (m_demo->torrents()->at(row).id % 3)
            ++row;
        m_demo->selection()->click(row, false, false);
        auto *tab = m_window->findChild<QQuickItem *>(u"filesTab"_s);
        QTRY_VERIFY(tab->isVisible());
        QTest::qWait(50);
        QTest::mouseClick(m_window, Qt::LeftButton, {}, tab->mapToScene(QPointF(10, 10)).toPoint());
        auto *list = m_window->findChild<QQuickItem *>(u"files"_s);
        QTRY_VERIFY(m_demo->followFiles());
        QTRY_COMPARE(list->property("count").toInt(), 5);
        QTest::qWait(300);
        shot(u"files"_s);
        const auto tick = [&](const int line) { return m_demo->files()->index(line).data(FileModel::TickRole).toInt(); };
        const auto at = [&](const int line, const int x) { return list->mapToScene(QPointF(x, Look_row * line + 15)).toPoint(); };
        // The box of the second line, a folder one step in.
        QTest::mouseClick(m_window, Qt::LeftButton, {}, at(1, 12 + 18 + 20 + 9));
        QTRY_COMPARE(tick(1), 0);
        QCOMPARE(tick(0), 1);
        // Its arrow.
        QTest::mouseClick(m_window, Qt::LeftButton, {}, at(1, 12 + 18 + 9));
        QTRY_COMPARE(list->property("count").toInt(), 9);
        shot(u"files-some"_s);
        QTest::mouseClick(m_window, Qt::LeftButton, {}, at(1, 200));
        QTest::keyClick(m_window, Qt::Key_Space);
        QTRY_COMPARE(tick(0), 2);
        QTest::keyClick(m_window, Qt::Key_Left);
        QTRY_COMPARE(list->property("count").toInt(), 5);

        m_demo->selection()->clearSelection();
        QTRY_VERIFY(!m_demo->followFiles());
    }

    void newOnesWaitWhenAsked()
    {
        QTest::keyClick(m_window, Qt::Key_O, Qt::ControlModifier);
        QObject *adding = m_window->findChild<QObject *>(u"adding"_s);
        QTRY_VERIFY(adding->property("opened").toBool());
        m_window->findChild<QObject *>(u"source"_s)->setProperty("text", u"magnet:one"_s);
        m_window->findChild<QObject *>(u"choosing"_s)->setProperty("checked", true);
        shot(u"add-choose"_s);
        QTest::keyClick(m_window, Qt::Key_Return);
        QTRY_VERIFY(m_demo->followFiles());
        QCOMPARE(m_demo->torrents()->at(m_demo->selection()->currentRow()).name, u"magnet:one"_s);
        QCOMPARE(m_demo->torrents()->at(m_demo->selection()->currentRow()).state, Torrent::State::Stopped);
    }

    void settingsAreLookedAtBeforeTheyAreTaken()
    {
        const QVariantMap before = m_demo->settings();
        QTest::keyClick(m_window, Qt::Key_Comma, Qt::ControlModifier);
        QObject *settings = m_window->findChild<QObject *>(u"settings"_s);
        QTRY_VERIFY(settings->property("opened").toBool());
        QTest::qWait(150);
        shot(u"settings"_s);
        QObject *port = m_window->findChild<QObject *>(u"port"_s);
        QObject *limit = m_window->findChild<QObject *>(u"downloadLimit"_s);
        for (const QString &wrong : {u"0"_s, u"70000"_s, u"many"_s, u"80.5"_s, QString()})
        {
            port->setProperty("text", wrong);
            QMetaObject::invokeMethod(settings, "accept_");
            QVERIFY(settings->property("opened").toBool());
            QVERIFY(!settings->property("problem").toString().isEmpty());
            QCOMPARE(m_demo->settings(), before);
        }
        shot(u"settings-wrong"_s);
        port->setProperty("text", u"7000"_s);
        limit->setProperty("text", u"512"_s);
        QMetaObject::invokeMethod(settings, "accept_");
        QTRY_VERIFY(!settings->property("visible").toBool());
        QVariantMap wanted = before;
        wanted[u"port"_s] = 7000;
        wanted[u"downloadLimit"_s] = 512;
        for (const auto &[name, value] : wanted.asKeyValueRange())
        {
            if (name == u"folder")
                QCOMPARE(QDir::cleanPath(QDir::fromNativeSeparators(m_demo->settings().value(name).toString())), QDir::cleanPath(value.toString()));
            else
                QCOMPARE(m_demo->settings().value(name).toDouble(), value.toDouble());
        }
    }

    void columnsAreHiddenByTheirMenu()
    {
        const QPoint title = m_header->mapToScene(QPointF(350, 15)).toPoint();
        QTRY_COMPARE(columnWidth(1), 86);
        QTest::mouseClick(m_window, Qt::RightButton, {}, title);
        QObject *menu = m_window->findChild<QObject *>(u"columns"_s);
        QTRY_VERIFY(menu->property("opened").toBool());
        shot(u"menu"_s);
        QTest::keyClick(m_window, Qt::Key_Down);
        QTest::keyClick(m_window, Qt::Key_Return);
        QTRY_VERIFY(!menu->property("visible").toBool());
        QTRY_VERIFY(columnWidth(1) <= 0);
    }

    void problemsAreShown()
    {
        auto *problem = m_window->findChild<QQuickItem *>(u"problem"_s);
        QVERIFY(!problem->isVisible());
        emit m_demo->failed(u"first"_s);
        emit m_demo->failed(u"second"_s);
        QVERIFY(problem->isVisible());
        shot(u"problem"_s);
        for (int i = 0; i < 2; ++i)
        {
            QTest::qWait(20);
            QTest::mouseClick(m_window, Qt::LeftButton, {}, problem->mapToScene(QPointF(20, 10)).toPoint());
        }
        QTRY_VERIFY(!problem->isVisible());
    }

    void scrollingStaysAtUpdates()
    {
        m_table->setProperty("contentY", 3000.0);
        for (int i = 0; i < 5; ++i)
        {
            m_demo->tick();
            QTest::qWait(20);
        }
        QCOMPARE(m_table->property("contentY").toReal(), 3000.0);
    }
};

QTEST_MAIN(TestWindow)
#include "tst_window.moc"
