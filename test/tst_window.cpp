#include <future>

#include <QAbstractItemModelTester>
#include <QAccessible>
#include <QDirIterator>
#include <QQmlApplicationEngine>
#include <QQmlProperty>
#include <QQuickItem>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QRegularExpression>
#include <QSignalSpy>
#include <QXmlStreamReader>
#include <QtTest>

#include "both.h"
#include "demo.h"
#include "desktop.h"
#include "handover.h"
#include "languages.h"
#include "memory.h"

using namespace Qt::Literals;

/** Uses the real window as a person would, with mouse and keyboard. */
class TestWindow final : public QObject
{
    Q_OBJECT

    std::unique_ptr<Demo> m_demo;
    std::unique_ptr<Memory> m_memory;
    QTemporaryDir m_place;
    // Never where the real ones of the user are.
#ifdef Q_OS_WIN
    const QString m_root = u"HKEY_CURRENT_USER\\Software\\TorrentQuickTest%1"_s.arg(QCoreApplication::applicationPid());
#else
    const QString m_root = m_place.path();
#endif
    Desktop m_desktop {u"/some where/torrent-quick"_s, m_root};
    std::unique_ptr<QQmlApplicationEngine> m_engine;
    QQuickWindow *m_window = nullptr;
    QQuickItem *m_table = nullptr;
    QQuickItem *m_header = nullptr;
    QString m_look = u"fluent"_s;
    QString m_scheme = u"dark"_s;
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
        for (const QModelIndex &index : m_demo->list()->selection()->selectedRows())
            rows.append(index.row());
        std::ranges::sort(rows);
        return rows;
    }
    QString name(const int row) const { return m_demo->list()->torrents()->at(row).name; }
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

    void openWindow()
    {
        m_engine = std::make_unique<QQmlApplicationEngine>();
        m_engine->setInitialProperties({{u"engine"_s, QVariant::fromValue<Engine *>(m_demo.get())}, {u"memory"_s, QVariant::fromValue(m_memory.get())}, {u"desktop"_s, QVariant::fromValue(&m_desktop)}, {u"look"_s, m_look}, {u"scheme"_s, m_scheme}});
        m_engine->loadFromModule("TorrentQuick", "Main");
        QVERIFY(!m_engine->rootObjects().isEmpty());
        m_window = qobject_cast<QQuickWindow *>(m_engine->rootObjects().first());
        m_table = m_window->findChild<QQuickItem *>(u"table"_s);
        m_header = m_window->findChild<QQuickItem *>(u"header"_s);
        QVERIFY(m_table && m_header);
        QVERIFY(QTest::qWaitForWindowActive(m_window));
    }
    /** Looks through everything on the screen, also what repeaters and loaders have made. */
    template <typename T = QObject>
    T *find(const QString &name) const
    {
        QList<QQuickItem *> open {m_window->contentItem()};
        while (!open.isEmpty())
        {
            QQuickItem *item = open.takeFirst();
            if (item->objectName() == name)
            {
                if (T *found = qobject_cast<T *>(item))
                    return found;
            }
            if (T *found = item->findChild<T *>(name))
                return found;
            open.append(item->childItems());
        }
        return m_window->findChild<T *>(name);
    }
    /** Clicks an entry of an open menu as it stands on the screen. */
    void choose(const QString &menu, const QString &text)
    {
        QObject *popup = find(menu);
        QVERIFY2(popup, qPrintable(menu));
        QTRY_VERIFY(popup->property("opened").toBool());
        const auto entry = [&]() -> QQuickItem *
        {
            for (int i = 0; i < popup->property("count").toInt(); ++i)
            {
                QQuickItem *item = nullptr;
                QMetaObject::invokeMethod(popup, "itemAt", Q_RETURN_ARG(QQuickItem *, item), Q_ARG(int, i));
                if (item && item->property("text").toString() == text)
                    return item;
            }
            return nullptr;
        };
        // A slow computer lays the entries out after the menu is there.
        QPoint at;
        for (int same = 0, tries = 0; same < 2 && tries < 100; ++tries)
        {
            QTest::qWait(30);
            QQuickItem *item = entry();
            const QPoint now = item ? item->mapToScene(QPointF(40, item->height() / 2)).toPoint() : QPoint();
            same = item && now == at ? same + 1 : 0;
            at = now;
        }
        if (QQuickItem *item = entry())
        {
            const bool more = item->property("subMenu").value<QObject *>();
            QTest::mouseClick(m_window, Qt::LeftButton, {}, at);
            if (more)
                return;
            if (!QTest::qWaitFor([&] { return !popup->property("visible").toBool(); }))
            {
                shot(u"menu-stays"_s);
                const QQuickItem *grabber = m_window->mouseGrabberItem();
                QFAIL(qPrintable(u"%1 at %2,%3 did not take the click; enabled %4, hovered %5, down %6, grabbed by %7"_s.arg(text).arg(at.x()).arg(at.y())
                    .arg(item->isEnabled()).arg(item->property("hovered").toBool()).arg(item->property("down").toBool())
                    .arg(grabber ? QString::fromLatin1(grabber->metaObject()->className()) : u"nobody"_s)));
            }
            return;
        }
        QFAIL(qPrintable(text + u" is not in the menu"_s));
    }
    QQuickItem *filter(const QString &text) const
    {
        QQuickItem *list = m_window->findChild<QQuickItem *>(u"filters"_s);
        for (int i = 0; i < list->property("count").toInt(); ++i)
        {
            QQuickItem *item = nullptr;
            QMetaObject::invokeMethod(list, "positionViewAtIndex", Q_ARG(int, i), Q_ARG(int, 4)); // only what is seen exists
            QMetaObject::invokeMethod(list, "itemAtIndex", Q_RETURN_ARG(QQuickItem *, item), Q_ARG(int, i));
            if (item && item->property("text").toString() == text)
                return item;
        }
        return nullptr;
    }
    void press(QQuickItem *item, const Qt::MouseButton button = Qt::LeftButton)
    {
        QTest::mouseClick(m_window, button, {}, item->mapToScene(QPointF(50, item->height() / 2)).toPoint());
    }

    void openPage(const QString &page)
    {
        auto *tab = find<QQuickItem>(page + u"Tab"_s);
        QTRY_VERIFY(tab && tab->isVisible());
        QTest::qWait(30);
        QTest::mouseClick(m_window, Qt::LeftButton, {}, tab->mapToScene(QPointF(15, 13)).toPoint());
        QTRY_COMPARE(find(u"details"_s)->property("page").toString(), page);
    }
    /** The list or page inside of something that scrolls. */
    static QQuickItem *scrollerIn(QQuickItem *item)
    {
        QList<QQuickItem *> open {item};
        while (!open.isEmpty())
        {
            QQuickItem *one = open.takeFirst();
            if (one->inherits("QQuickFlickable"))
                return one;
            open.append(one->childItems());
        }
        return nullptr;
    }
    static QVariantList madeUpLines(const int count)
    {
        QVariantList lines;
        for (int i = 0; i < count; ++i)
            lines.append(QVariantMap {{u"id"_s, u"id%1"_s.arg(i)}, {u"cells"_s, QStringList(12, u"line %1"_s.arg(i))}, {u"keys"_s, QVariantList(12, i)}, {u"fixed"_s, false}});
        return lines;
    }

    static constexpr int Look_row = 30; // of the look the tests run with

    static Both::Sources pretended() { return {u"one"_s, u"two"_s, u"wrong"_s}; }

private slots:
    void initTestCase()
    {
        QQuickStyle::setStyle(u"Basic"_s);
        Languages::use(u"en"_s); // whatever the computer speaks
    }

    void init()
    {
        QTest::failOnWarning(QRegularExpression(u"qrc:/"_s)); // what is wrong in the window itself
        m_demo = std::make_unique<Demo>(500);
        m_memory = std::make_unique<Memory>();
        openWindow();
        QTRY_VERIFY(m_table->property("rows").toInt() == 500);
    }

    void cleanup()
    {
        m_engine.reset();
        m_demo.reset();
    }

    void modelsKeepTheRules()
    {
        QAbstractItemModelTester tester {m_demo->list()->torrents(), QAbstractItemModelTester::FailureReportingMode::QtTest};
        m_demo->list()->torrents()->orderBy(TorrentModel::Down);
        for (int i = 0; i < 5; ++i)
            m_demo->tick();
        m_demo->adding()->add({});
        m_demo->list()->torrents()->setFilter(TorrentModel::Seeding);
        m_demo->list()->selection()->all();
        m_demo->list()->removeSelected(false);
        QCOMPARE(m_demo->list()->torrents()->rowCount(), 0);
        m_demo->list()->torrents()->setFilter(TorrentModel::All);
        QVERIFY(m_demo->list()->torrents()->rowCount() > 0);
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
        const int id = m_demo->list()->torrents()->at(6).id;
        QTest::mouseClick(m_window, Qt::LeftButton, {}, title(100)); // by name
        QCOMPARE(m_demo->list()->torrents()->orderColumn(), int(TorrentModel::Name));
        QCOMPARE(selected().size(), 1);
        const int row = selected().constFirst();
        QCOMPARE(name(row), chosen);
        QCOMPARE(m_demo->list()->torrents()->at(row).id, id);
    }

    void titlesOrder()
    {
        const auto *view = m_demo->list()->torrents();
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
        QCOMPARE(m_demo->list()->torrents()->orderColumn(), int(TorrentModel::Added)); // and did not order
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
        QCOMPARE(m_demo->list()->torrents()->orderColumn(), int(TorrentModel::Added));
    }

    /** Qt gives no name of a field for passwords, and before 6.12 no description either. */
    static bool saidOtherwise(QAccessibleInterface *one)
    {
        const QObject *object = one->object();
        if (!object || object->property("echoMode").toInt() != 2) // TextInput.Password
            return false;
        return QT_VERSION < QT_VERSION_CHECK(6, 12, 0) || !one->text(QAccessible::Description).isEmpty();
    }

    void columnsCanBeHidden()
    {
        QObject *table = m_window->findChild<QObject *>(u"torrents"_s);
        QMetaObject::invokeMethod(table, "setHidden", Q_ARG(int, 4), Q_ARG(bool, true));
        QTRY_VERIFY(columnWidth(4) <= 0);
        QMetaObject::invokeMethod(table, "setHidden", Q_ARG(int, 4), Q_ARG(bool, false));
        QTRY_COMPARE(columnWidth(4), 84);
    }

    void searchAndFilters()
    {
        QTest::keyClick(m_window, Qt::Key_F, Qt::ControlModifier);
        for (const char letter : "ubuntu 1")
        {
            if (letter)
                QTest::keyClick(m_window, letter);
        }
        const auto *view = m_demo->list()->torrents();
        QVERIFY(view->rowCount() > 0 && view->rowCount() < 500);
        for (int row = 0; row < view->rowCount(); ++row)
            QVERIFY(name(row).contains(u"ubuntu") && name(row).contains(u'1'));
        QTest::keyClick(m_window, Qt::Key_Escape);
        QCOMPARE(view->rowCount(), 500);

        auto *filters = m_window->findChild<QQuickItem *>(u"filters"_s);
        QTest::mouseClick(m_window, Qt::LeftButton, {}, filters->mapToScene(QPointF(60, 5 * 34 + 16)).toPoint());
        QCOMPARE(view->filter(), int(TorrentModel::Stopped));
        QCOMPARE(view->rowCount(), m_demo->list()->counts().at(TorrentModel::Stopped));
    }

    void stopStartRemove()
    {
        m_demo->list()->torrents()->setFilter(TorrentModel::Stopped);
        const int stopped = m_demo->list()->torrents()->rowCount();
        click(0);
        m_demo->list()->startSelected();
        QCOMPARE(m_demo->list()->torrents()->rowCount(), stopped - 1);

        m_demo->list()->torrents()->setFilter(TorrentModel::All);
        click(0);
        click(2, Qt::ShiftModifier);
        QTest::keyClick(m_window, Qt::Key_Delete);
        QObject *sure = m_window->findChild<QObject *>(u"sure"_s);
        QTRY_VERIFY(sure->property("opened").toBool());
        QVERIFY(!m_window->findChild<QObject *>(u"withFiles"_s)->property("checked").toBool());
        QTest::keyClick(m_window, Qt::Key_Escape);
        QTRY_VERIFY(!sure->property("visible").toBool());
        QCOMPARE(m_demo->list()->torrents()->rowCount(), 500);
        QTest::keyClick(m_window, Qt::Key_Delete);
        QTRY_VERIFY(sure->property("opened").toBool());
        shot(u"remove"_s);
        QMetaObject::invokeMethod(sure, "accept_");
        QCOMPARE(m_demo->list()->torrents()->rowCount(), 497);
    }

    void linksAreAdded()
    {
        m_memory->setValue(u"askOptions"_s, false);
        QTest::keyClick(m_window, Qt::Key_O, Qt::ControlModifier | Qt::ShiftModifier);
        QObject *adding = m_window->findChild<QObject *>(u"adding"_s);
        QTRY_VERIFY(adding->property("opened").toBool());
        QTest::keyClick(m_window, Qt::Key_Return); // nothing typed yet
        QVERIFY(adding->property("opened").toBool());
        m_window->findChild<QObject *>(u"source"_s)->setProperty("text", u"magnet:one\nmagnet:two\n"_s);
        shot(u"add"_s);
        QTest::keyClick(m_window, Qt::Key_Return);
        QTRY_VERIFY(!adding->property("visible").toBool());
        QTRY_VERIFY(m_demo->list()->torrents()->rowCount() >= 502);
    }

    void everyChangeIsTold()
    {
        TorrentModel &model = *m_demo->list()->torrents();
        for (const int order : {int(TorrentModel::Name), int(TorrentModel::Down)})
        {
            model.orderBy(order);
            // The second time with columns that stand elsewhere.
            if (order == TorrentModel::Down)
                model.setColumnOrder({3, 11, 0, 5, 4, 1, 2, 10, 9, 8, 7, 6});
            const auto cells = [&]
            {
                QStringList all;
                for (int row = 0; row < model.rowCount(); ++row)
                    for (int place = 0; place < model.columnCount(); ++place)
                    {
                        const QModelIndex index = model.index(row, place);
                        const int column = index.data(TorrentModel::ColumnRole).toInt();
                        all.append(index.data().toString() + u' ' + (column == TorrentModel::Name || column == TorrentModel::Status
                            ? QString::number(index.data(TorrentModel::StateRole).toInt()) : QString()));
                    }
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
            m_demo->list()->selection()->click(3, false, false);
            m_demo->list()->selection()->click(9, false, true);
            m_demo->list()->stopSelected();
            QCOMPARE(known, cells());
            m_demo->tick();
            QCOMPARE(known, cells());
            m_demo->list()->startSelected();
            QCOMPARE(known, cells());
        }
    }

    void manyChangesAreShownToo()
    {
        Demo many {12'000};
        QSignalSpy cells {many.list()->torrents(), &QAbstractItemModel::dataChanged};
        QSignalSpy whole {many.list()->torrents(), &QAbstractItemModel::layoutChanged};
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
        m_demo->list()->torrents()->orderBy(TorrentModel::Name);
        int row = 0;
        while (m_demo->list()->torrents()->at(row).id % 3)
            ++row;
        m_demo->list()->selection()->click(row, false, false);
        auto *tab = find<QQuickItem>(u"filesTab"_s);
        QTRY_VERIFY(tab->isVisible());
        QTest::qWait(50);
        QTest::mouseClick(m_window, Qt::LeftButton, {}, tab->mapToScene(QPointF(10, 10)).toPoint());
        auto *list = find<QQuickItem>(u"files"_s);
        QTRY_COMPARE(m_demo->list()->followed(), u"files"_s);
        QTRY_COMPARE(list->property("count").toInt(), 5);
        QTest::qWait(300);
        shot(u"files"_s);
        const auto tick = [&](const int line) { return m_demo->list()->files()->index(line).data(FileModel::TickRole).toInt(); };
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

        m_demo->list()->selection()->clearSelection();
        QTRY_VERIFY(m_demo->list()->followed().isEmpty());
    }

    void allColumnsCanBeShown()
    {
        QObject *table = find<QObject>(u"torrents"_s);
        QCOMPARE(table->property("usualWidths").toList().size(), int(TorrentModel::ColumnCount));
        QCOMPARE(m_demo->list()->torrents()->hiddenColumns().size(), 1 + TorrentModel::ColumnCount - TorrentModel::Queue);
        for (int column = 1; column < TorrentModel::ColumnCount; ++column)
        {
            QVERIFY(!TorrentModel::title(column).isEmpty());
            QMetaObject::invokeMethod(table, "setHidden", Q_ARG(int, column), Q_ARG(bool, column < TorrentModel::Queue));
        }
        QVERIFY(m_demo->list()->torrents()->hiddenColumns().size() == TorrentModel::Queue - 1);
        shot(u"columns"_s);
        for (int column = 0; column < TorrentModel::ColumnCount; ++column)
        {
            m_demo->list()->torrents()->orderBy(column);
            m_demo->tick();
        }
        // What an older version kept has fewer columns; the new ones come as they usually are.
        const QVariantMap old {{u"widths"_s, QVariantList(12, 99)}, {u"hidden"_s, QVariantList(12, false)}, {u"order"_s, QVariantList {1, 0, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11}}, {u"by"_s, 1}, {u"descending"_s, true}};
        QMetaObject::invokeMethod(table, "setLayout", Q_ARG(QVariant, old));
        QCOMPARE(m_demo->list()->torrents()->columnOrder().first(), 1);
        QCOMPARE(m_demo->list()->torrents()->columnOrder().size(), int(TorrentModel::ColumnCount));
        QTRY_COMPARE(columnWidth(0), 99);
        QCOMPARE(m_demo->list()->torrents()->hiddenColumns().size(), TorrentModel::ColumnCount - TorrentModel::Queue);
    }

    void trackersPeersAndWebSeeds()
    {
        m_demo->list()->selection()->click(0, false, false);
        const auto open = [&](const QString &tab)
        {
            auto *item = find<QQuickItem>(tab);
            QTRY_VERIFY(item && item->isVisible());
            QTest::qWait(50);
            QTest::mouseClick(m_window, Qt::LeftButton, {}, item->mapToScene(QPointF(10, 10)).toPoint());
        };
        const auto table = [&] { return find<QQuickItem>(u"lines"_s); };
        const auto rows = [&] { return m_demo->list()->lines().size(); };
        const auto line = [&](const int row) { return table()->mapToScene(QPointF(60, rowHeight * (row + 1) + 15)).toPoint(); };
        const auto enter = [&](const QString &text)
        {
            QObject *dialog = find<QObject>(u"addLines"_s);
            QTRY_VERIFY(dialog->property("opened").toBool());
            find<QObject>(u"newLines"_s)->setProperty("text", text);
            QMetaObject::invokeMethod(dialog, "accept_");
        };

        QTRY_VERIFY(!m_demo->list()->pieces().isEmpty());
        shot(u"about"_s);
        open(u"trackersTab"_s);
        QTRY_COMPARE(m_demo->list()->followed(), u"trackers"_s);
        QTRY_VERIFY(rows() > 3);
        const auto before = rows();
        QTest::qWait(250);
        QTest::mouseClick(m_window, Qt::RightButton, {}, line(3));
        shot(u"trackers"_s);
        choose(u"linesMenu"_s, u"Add trackers…"_s);
        enter(u"nonsense"_s);
        QObject *dialog = find<QObject>(u"addLines"_s);
        QVERIFY(dialog->property("opened").toBool() && !dialog->property("problem").toString().isEmpty());
        enter(u"udp://another.example.com:80/announce"_s);
        QTRY_COMPARE(rows(), before + 1);
        QTRY_VERIFY(!dialog->property("visible").toBool());
        // The first of the trackers; the lines above it cannot be removed.
        QTest::mouseClick(m_window, Qt::LeftButton, {}, line(0));
        QTest::keyClick(m_window, Qt::Key_Delete);
        QVERIFY(!find<QObject>(u"removeLines"_s)->property("visible").toBool());
        QTest::mouseClick(m_window, Qt::LeftButton, {}, line(3));
        QTest::keyClick(m_window, Qt::Key_Delete);
        QObject *sure = find<QObject>(u"removeLines"_s);
        QTRY_VERIFY(sure->property("opened").toBool());
        QMetaObject::invokeMethod(sure, "accept_");
        QTRY_COMPARE(rows(), before);
        QTRY_VERIFY(!sure->property("visible").toBool());

        open(u"peersTab"_s);
        QTRY_COMPARE(rows(), 40);
        QTest::qWait(250);
        QTest::mouseClick(m_window, Qt::LeftButton, {}, table()->mapToScene(QPointF(60, 15)).toPoint()); // the other way round
        QTRY_VERIFY(table()->property("descending").toBool());
        shot(u"peers"_s);
        QTest::mouseClick(m_window, Qt::LeftButton, {}, line(1));
        QCOMPARE(table()->property("chosen").toList().size(), 1);
        QTest::keyClick(m_window, Qt::Key_Delete);
        QTRY_VERIFY(find<QObject>(u"removeLines"_s)->property("opened").toBool());
        QMetaObject::invokeMethod(find<QObject>(u"removeLines"_s), "accept_");
        QTRY_COMPARE(rows(), 39);
        QTest::qWait(250);

        open(u"webSeedsTab"_s);
        QTRY_COMPARE(rows(), 0);
        QTest::qWait(250);
        QTest::mouseClick(m_window, Qt::LeftButton, {}, find<QQuickItem>(u"addLine"_s)->mapToScene(QPointF(15, 15)).toPoint());
        enter(u"https://example.org/files/"_s);
        QTRY_COMPARE(rows(), 1);
        QTest::qWait(250);

        open(u"speedTab"_s);
        for (int second = 0; second < 280; ++second)
            m_demo->speeds()->add({float(second * 9000), float(second % 40 * 30000), float(second * 8000), 0, 0, 0, 0, 0, 0, 0}, QDateTime::currentSecsSinceEpoch() + second + 1);
        QTRY_VERIFY(find<QObject>(u"speedGraph"_s));
        QVERIFY(m_demo->list()->followed().isEmpty());
        shot(u"speed"_s);
        QCOMPARE(SpeedGraph::roundSpeed(1500), 2048.0);
        QCOMPARE(SpeedGraph::roundSpeed(900 * 1024.0), 1000 * 1024.0);
        QCOMPARE(SpeedGraph::roundSpeed(3.1 * 1024 * 1024), 5 * 1024 * 1024.0);
    }

    void detailsKeepTheirHeight()
    {
        m_demo->list()->selection()->click(0, false, false);
        auto *details = find<QQuickItem>(u"details"_s);
        QTRY_VERIFY(details->isVisible() && details->height() > 0);
        const auto drag = [&](const int by)
        {
            const QPoint from = details->mapToScene(QPointF(200, -2)).toPoint();
            QTest::mouseMove(m_window, from);
            QTest::qWait(30);
            QTest::mousePress(m_window, Qt::LeftButton, {}, from);
            for (int y = 0; std::abs(y) <= std::abs(by); y += by / 10)
                QTest::mouseMove(m_window, from + QPoint(0, y));
            QTest::mouseRelease(m_window, Qt::LeftButton, {}, from + QPoint(0, by));
        };
        const auto sameOnAllPages = [&](const qreal height)
        {
            for (const QString &page : {u"files"_s, u"about"_s, u"speed"_s, u"trackers"_s, u"about"_s})
            {
                QTest::mouseClick(m_window, Qt::LeftButton, {}, find<QQuickItem>(page + u"Tab"_s)->mapToScene(QPointF(15, 13)).toPoint());
                QTRY_COMPARE(details->property("page").toString(), page);
                QTest::qWait(50);
                QCOMPARE(details->height(), height);
            }
        };
        const qreal before = details->height();
        sameOnAllPages(before);
        drag(-100);
        QTRY_COMPARE(details->height(), before + 100);
        sameOnAllPages(before + 100);
        drag(50);
        QTRY_COMPARE(details->height(), before + 50);
        sameOnAllPages(before + 50);

        // Away and back, and at the next start
        m_demo->list()->selection()->click(0, true, false);
        QTRY_VERIFY(!details->isVisible());
        m_demo->list()->selection()->click(1, false, false);
        QTRY_COMPARE(details->height(), before + 50);
        QMetaObject::invokeMethod(m_window, "remember");
        QCOMPARE(m_memory->value(u"details"_s).toMap().value(u"height"_s).toInt(), int(before + 50));
        m_memory->setValue(u"details"_s, QVariantMap {{u"page"_s, u"files"_s}, {u"height"_s, 333}});
        QMetaObject::invokeMethod(m_window, "restore");
        QTRY_COMPARE(details->height(), 333);
        QCOMPARE(details->property("page").toString(), u"files"_s);
    }

    void viewsKeepTheirSearches()
    {
        find(u"search"_s)->setProperty("text", u"ubuntu"_s);
        const int found = m_demo->list()->torrents()->rowCount();
        QVERIFY(found > 0 && found < 500);
        QMetaObject::invokeMethod(find(u"viewFeeds"_s), "click");
        QTRY_COMPARE(find(u"search"_s)->property("text").toString(), QString());
        find(u"search"_s)->setProperty("text", u"debian"_s);
        for (const auto *view : {"viewSearch", "viewTorrents", "viewSearch", "viewFeeds", "viewTorrents"})
        {
            QMetaObject::invokeMethod(find(QString::fromLatin1(view)), "click");
            QTest::qWait(20);
        }
        QCOMPARE(find(u"search"_s)->property("text").toString(), u"ubuntu"_s);
        QCOMPARE(m_demo->list()->torrents()->rowCount(), found);
        QMetaObject::invokeMethod(find(u"viewFeeds"_s), "click");
        QTRY_COMPARE(find(u"search"_s)->property("text").toString(), u"debian"_s);
    }

    void settingsKeepWhatIsTypedOnOtherPages()
    {
        QObject *settings = m_window->findChild<QObject *>(u"settings"_s);
        QMetaObject::invokeMethod(settings, "open");
        QTRY_VERIFY(settings->property("opened").toBool());
        const auto pageOf = [&](const QString &key)
        {
            for (const QVariant &one : settings->property("all").toList())
            {
                if (one.toMap().value(u"key"_s) == key)
                    return int(settings->property("pages").toStringList().indexOf(one.toMap().value(u"page"_s).toString()));
            }
            return -1;
        };
        const auto away = [&](const QString &key)
        {
            const int page = pageOf(key);
            QVERIFY(page >= 0);
            settings->setProperty("page", page == 0 ? 1 : 0);
            QTRY_VERIFY(!find(key));
            settings->setProperty("page", page);
            QTRY_VERIFY(find(key));
            QTest::qWait(30);
        };
        for (const auto &[key, text] : {std::pair {u"port"_s, u"7000"_s}, std::pair {u"trackers"_s, u"udp://example.org:80/announce"_s}, std::pair {u"ratio"_s, u"1.5"_s}, std::pair {u"downloadLimit"_s, u"77"_s}})
        {
            settings->setProperty("page", pageOf(key));
            QTRY_VERIFY(find(key));
            find(key)->setProperty("text", text);
            QTest::qWait(20);
            away(key);
            QVERIFY2(find(key)->property("text").toString().replace(u',', u'.') == text, qPrintable(key + u": " + find(key)->property("text").toString()));
        }
        // While it is typed nobody may correct it.
        settings->setProperty("page", pageOf(u"ratio"_s));
        QTRY_VERIFY(find(u"ratio"_s));
        for (const QString &typed : {u"2"_s, u"2."_s, u"2.0"_s, u"2.05"_s})
        {
            find(u"ratio"_s)->setProperty("text", typed);
            QCOMPARE(find(u"ratio"_s)->property("text").toString(), typed);
        }
        QMetaObject::invokeMethod(settings, "accept_");
        QTRY_VERIFY(!settings->property("visible").toBool());
        QCOMPARE(m_demo->settings().value(u"port"_s).toInt(), 7000);
        QCOMPARE(m_demo->settings().value(u"downloadLimit"_s).toInt(), 77);
        QCOMPARE(m_demo->settings().value(u"ratio"_s).toDouble(), 2.05);
        QCOMPARE(m_demo->settings().value(u"trackers"_s).toString(), u"udp://example.org:80/announce"_s);
    }

    void aClickBesideDoesNotThrowWorkAway()
    {
        for (const QString &name : {u"settings"_s, u"makeWindow"_s, u"limitsWindow"_s, u"categoryDialog"_s, u"adding"_s})
        {
            QObject *dialog = m_window->findChild<QObject *>(name);
            QMetaObject::invokeMethod(dialog, "open");
            QTRY_VERIFY(dialog->property("opened").toBool());
            QTest::mouseClick(m_window, Qt::LeftButton, {}, QPoint(4, m_window->height() / 2));
            QTest::qWait(300);
            QVERIFY2(dialog->property("opened").toBool(), qPrintable(name));
            QTest::keyClick(m_window, Qt::Key_Escape);
            QTRY_VERIFY(!dialog->property("visible").toBool());
        }
        // Where nothing can be lost it is the quickest way out.
        QObject *log = m_window->findChild<QObject *>(u"journal"_s);
        QMetaObject::invokeMethod(log, "open");
        QTRY_VERIFY(log->property("opened").toBool());
        QTest::mouseClick(m_window, Qt::LeftButton, {}, QPoint(4, m_window->height() / 2));
        QTRY_VERIFY(!log->property("visible").toBool());
    }

    void rulesAreKeptHoweverTheirWindowCloses()
    {
        QMetaObject::invokeMethod(find(u"feedsView"_s), "askForRules");
        QObject *rules = m_window->findChild<QObject *>(u"rulesWindow"_s);
        QTRY_VERIFY(rules->property("opened").toBool());
        QTest::qWait(50);
        auto *start = find(u"rulesWindow"_s)->findChild<QObject *>(u"newStart"_s);
        QVERIFY(start);
        start->setProperty("value", false);
        QTest::keyClick(m_window, Qt::Key_Escape);
        QTRY_VERIFY(!rules->property("visible").toBool());
        QCOMPARE(m_demo->feeds()->rules().first().toMap().value(u"options"_s).toMap().value(u"start"_s), false);
    }

    void questionsWaitForEachOther()
    {
        QObject *question = m_window->findChild<QObject *>(u"question"_s);
        emit m_demo->adding()->moreInside(1, u"One"_s, 2);
        QTRY_VERIFY(question->property("opened").toBool());
        emit m_demo->adding()->moreInside(2, u"Two"_s, 2);
        QTest::qWait(30);
        QVERIFY(question->property("title").toString().contains(u"One"));
        QMetaObject::invokeMethod(question, "close");
        QTRY_VERIFY(question->property("opened").toBool() && question->property("title").toString().contains(u"Two"));
        QMetaObject::invokeMethod(question, "close");
        QTRY_VERIFY(!question->property("visible").toBool());
        QTest::qWait(250);
        QVERIFY(!question->property("visible").toBool());
    }

    void pagesOfDetailsKeepWhatIsSetThere()
    {
        int row = 0;
        while (m_demo->list()->torrents()->at(row).id % 3)
            ++row;
        m_demo->list()->selection()->click(row, false, false);
        openPage(u"speed"_s);
        QObject *speed = nullptr;
        QTRY_VERIFY(speed = find(u"speedPage"_s));
        speed->setProperty("period", 3600 * 3);
        speed->setProperty("shown", QVariantList {1, 4});
        openPage(u"files"_s);
        auto *files = find<QQuickItem>(u"files"_s);
        QTRY_COMPARE(files->property("count").toInt(), 5);
        m_demo->list()->files()->fold(1, true);
        QTRY_COMPARE(files->property("count").toInt(), 9);
        files->setProperty("contentY", 60);
        files->setProperty("currentIndex", 3);
        openPage(u"peers"_s);
        QObject *lines = nullptr;
        QTRY_VERIFY(lines = find(u"lines"_s));
        lines->setProperty("by", 6);
        lines->setProperty("descending", true);
        openPage(u"trackers"_s);
        QCOMPARE(find(u"lines"_s)->property("by").toInt(), 0);
        openPage(u"webSeeds"_s);
        QCOMPARE(find(u"lines"_s)->property("by").toInt(), 0);
        openPage(u"peers"_s);
        QCOMPARE(find(u"lines"_s)->property("by").toInt(), 6);
        openPage(u"files"_s);
        QTRY_COMPARE(find(u"files"_s)->property("count").toInt(), 9);
        QCOMPARE(find(u"files"_s)->property("contentY").toInt(), 60);
        QCOMPARE(find(u"files"_s)->property("currentIndex").toInt(), 3);
        openPage(u"speed"_s);
        QTRY_COMPARE(find(u"speedPage"_s)->property("period").toInt(), 3600 * 3);
        QCOMPARE(find(u"speedPage"_s)->property("shown").toList().size(), 2);
        openPage(u"peers"_s);
        QCOMPARE(find(u"lines"_s)->property("by").toInt(), 6);
        QVERIFY(find(u"lines"_s)->property("descending").toBool());

        // And at the next start
        QMetaObject::invokeMethod(m_window, "remember");
        m_engine.reset();
        m_demo = std::make_unique<Demo>(500);
        openWindow();
        m_demo->list()->selection()->click(0, false, false);
        openPage(u"about"_s);
        openPage(u"speed"_s);
        QTRY_COMPARE(find(u"speedPage"_s)->property("period").toInt(), 3600 * 3);
    }

    void movingListsStayWhereTheyAre()
    {
        m_demo->list()->selection()->click(0, false, false);
        openPage(u"peers"_s);
        auto *table = find<QQuickItem>(u"lines"_s);
        QTRY_VERIFY(table);
        QTRY_COMPARE(table->property("lines").toList().size(), 40);
        table->setProperty("lines", madeUpLines(200));
        QQuickItem *list = scrollerIn(table);
        QVERIFY(list);
        QTRY_VERIFY(list->property("contentHeight").toReal() > 5000);
        list->setProperty("contentX", 120);
        list->setProperty("contentY", 1500);
        for (const int count : {201, 230, 199, 150})
        {
            table->setProperty("lines", madeUpLines(count));
            QTest::qWait(30);
            QCOMPARE(list->property("contentY").toInt(), 1500);
            QCOMPARE(list->property("contentX").toInt(), 120);
        }

        // The filters at the side get new lines with every category.
        auto *side = find<QQuickItem>(u"filters"_s);
        QTRY_VERIFY(side->property("contentHeight").toReal() > side->height() + 100);
        side->setProperty("contentY", 90);
        for (const QString &name : {u"One"_s, u"Two"_s})
        {
            m_demo->list()->putCategory(name, {});
            QTest::qWait(30);
            QCOMPARE(side->property("contentY").toInt(), 90);
        }
    }

    void detailsStayStillWhileTheyChange()
    {
        m_demo->list()->selection()->click(0, false, false);
        QQuickItem *text = nullptr;
        QTRY_VERIFY(text = find<QQuickItem>(u"detail"_s));
        QMetaObject::invokeMethod(text, "selectAll");
        const QString chosen = text->property("selectedText").toString();
        QVERIFY(!chosen.isEmpty());
        auto *page = find<QQuickItem>(u"aboutPage"_s);
        QVERIFY(page);
        m_window->resize(700, 420); // so that there is something to scroll
        QTRY_VERIFY(page->property("contentHeight").toReal() > page->height() + 40);
        QTest::qWait(100);
        page->setProperty("contentY", 40);
        QTest::qWait(30);
        for (int i = 0; i < 3; ++i)
        {
            m_demo->tick();
            QTest::qWait(30);
        }
        QCOMPARE(find<QQuickItem>(u"detail"_s), text);
        QCOMPARE(text->property("selectedText").toString(), chosen);
        QCOMPARE(page->property("contentY").toInt(), 40);
    }

    void theChosenRowStaysInSight()
    {
        QVERIFY(!find<QQuickItem>(u"details"_s)->isVisible());
        const int last = int(m_table->height() / rowHeight) - 1;
        click(last);
        QTRY_VERIFY(find<QQuickItem>(u"details"_s)->isVisible());
        const auto seen = [&] { const qreal y = last * rowHeight - m_table->property("contentY").toReal(); return y >= 0 && y + rowHeight <= m_table->height() + 1; };
        QTRY_VERIFY(seen());
        QCOMPARE(selected(), QList<int> {last});
        // But not under a double click, which would meet another one.
        m_demo->list()->selection()->clearSelection();
        QTRY_VERIFY(!find<QQuickItem>(u"details"_s)->isVisible());
        m_table->setProperty("contentY", 0);
        QTest::qWait(50);
        const QPoint at = cell(last);
        QSignalSpy twice {find(u"torrents"_s), SIGNAL(doubleClicked())};
        QTest::mouseClick(m_window, Qt::LeftButton, {}, at);
        QTest::qWait(60);
        QCOMPARE(m_table->property("contentY").toInt(), 0);
        QTRY_VERIFY(seen());
    }

    void aTallPanelFitsASmallWindow()
    {
        m_demo->list()->selection()->click(0, false, false);
        m_memory->setValue(u"details"_s, QVariantMap {{u"page"_s, u"files"_s}, {u"height"_s, 600}});
        QMetaObject::invokeMethod(m_window, "restore");
        auto *details = find<QQuickItem>(u"details"_s);
        for (const QSize size : {QSize(640, 400), QSize(1100, 700), QSize(900, 500)})
        {
            m_window->resize(size);
            QTest::qWait(100);
            const QRectF place = details->mapRectToScene(QRectF(0, 0, details->width(), details->height()));
            QVERIFY2(place.bottom() <= size.height() - 29, qPrintable(u"%1 of %2"_s.arg(place.bottom()).arg(size.height())));
            QVERIFY(find<QQuickItem>(u"torrents"_s)->height() >= 119);
        }
        // Small for a while is not small for ever.
        m_window->resize(1100, 900);
        QTRY_VERIFY(details->height() > 550);
    }

    void keysReachEverything_data()
    {
        QTest::addColumn<QString>("look");
        QTest::addColumn<QSize>("size");
        QTest::newRow("fluent") << u"fluent"_s << QSize(1100, 700);
        QTest::newRow("mac") << u"mac"_s << QSize(1100, 700);
        QTest::newRow("plain-small") << u"plain"_s << QSize(640, 400);
    }

    /** Goes through every page and window with the Tab key alone. */
    void keysReachEverything()
    {
        QFETCH(const QString, look);
        QFETCH(const QSize, size);
        m_look = look;
        const auto back = qScopeGuard([this] { m_look = u"fluent"_s; });
        m_engine.reset();
        openWindow();
        m_window->resize(size);
        m_demo->list()->selection()->click(2, false, false);
        QTest::qWait(100);
        QStringList wrong;
        const auto inSight = [](QQuickItem *item)
        {
            QRectF place = item->mapRectToScene(QRectF(0, 0, item->width(), item->height()));
            for (QQuickItem *over = item->parentItem(); over; over = over->parentItem())
            {
                if (over->clip())
                    place &= over->mapRectToScene(QRectF(0, 0, over->width(), over->height()));
            }
            return place;
        };
        const auto called = [](QQuickItem *item)
        {
            QString name = u"%1 \"%2\" %3"_s.arg(QString::fromLatin1(item->metaObject()->className()).section(u'_', 0, 0), item->property("text").toString().left(40), item->objectName());
            for (QQuickItem *over = item->parentItem(); over; over = over->parentItem())
            {
                if (!over->objectName().isEmpty())
                    return name + u" in " + over->objectName();
            }
            return name;
        };
        const auto walk = [&](const QString &where, QQuickItem *layer)
        {
            QSet<QQuickItem *> met;
            QTest::qWait(30);
            QImage before = m_window->grabWindow();
            QPointer<QQuickItem> last = m_window->activeFocusItem();
            QPointF lastPlace = last ? last->mapToScene(QPointF()) : QPointF();
            for (int step = 0; step < 120; ++step)
            {
                QTest::keyClick(m_window, Qt::Key_Tab);
                QTest::qWait(10);
                QQuickItem *item = m_window->activeFocusItem();
                const QImage after = m_window->grabWindow();
                if (!item || item == m_window->contentItem())
                {
                    wrong.append(where + u": the focus is lost"_s);
                    return;
                }
                if (met.contains(item))
                    break;
                met.insert(item);
                if (layer != m_window->contentItem() && !layer->isAncestorOf(item))
                {
                    wrong.append(where + u": the focus goes out to "_s + called(item));
                    return;
                }
                const QRectF seen = inSight(item);
                if (seen.height() < std::min(20.0, item->height()) || seen.width() < std::min(16.0, item->width()))
                    wrong.append(u"%1: %2 has the focus out of sight"_s.arg(where, called(item)));
                else if (item == last)
                    ; // the only one
                else if (last && last->mapToScene(QPointF()) != lastPlace)
                    ; // all has moved: a line may look like the one that was here before
                else if (const QRect around = seen.toAlignedRect().adjusted(-4, -4, 4, 4); before.copy(around) == after.copy(around))
                    wrong.append(u"%1: %2 does not show the focus"_s.arg(where, called(item)));
                before = after;
                last = item;
                lastPlace = item->mapToScene(QPointF());
            }
            QList<QQuickItem *> open {layer};
            while (!open.isEmpty())
            {
                QQuickItem *item = open.takeFirst();
                if (!item->isVisible() || !item->isEnabled() || item->opacity() == 0)
                    continue;
                open.append(item->childItems());
                const bool control = item->inherits("QQuickAbstractButton") || item->inherits("QQuickTextInput") || (item->inherits("QQuickTextEdit") && !item->property("readOnly").toBool());
                if (!control || met.contains(item) || item->width() <= 0)
                    continue;
                bool inList = false; // whose own keys do it
                for (QQuickItem *over = item->parentItem(); over && !inList; over = over->parentItem())
                    inList = over->inherits("QQuickItemView") && std::ranges::any_of(met, [&](QQuickItem *one) { return one == over || over->isAncestorOf(one); });
                // One of several tabs, or a title in a row that has the focus as a whole
                const bool inGroup = std::ranges::any_of(met, [&](QQuickItem *one) { return one->isAncestorOf(item) || (item->property("isTab").toBool() && one->property("isTab").toBool() && one->parentItem() == item->parentItem()); });
                if (!((inList || inGroup) && item->property("focusPolicy").toInt() == Qt::NoFocus))
                    wrong.append(u"%1: the Tab key never comes to %2"_s.arg(where, called(item)));
            }
        };

        QObject *details = find<QObject>(u"details"_s);
        for (const QString &page : {u"about"_s, u"trackers"_s, u"peers"_s, u"webSeeds"_s, u"speed"_s, u"files"_s})
        {
            details->setProperty("page", page);
            QTest::qWait(60);
            m_table->forceActiveFocus();
            walk(page, m_window->contentItem());
        }
        for (const QString &name : {u"settings"_s, u"journal"_s, u"takingOver"_s, u"finishing"_s, u"password"_s, u"adding"_s, u"makeWindow"_s, u"watchWindow"_s, u"limitsWindow"_s, u"categoryDialog"_s, u"rulesWindow"_s, u"keysWindow"_s, u"statistics"_s, u"program"_s, u"sure"_s, u"addWindow"_s, u"feedDialog"_s, u"pluginsWindow"_s, u"installPlugin"_s})
        {
            QObject *dialog = m_window->findChild<QObject *>(name);
            QVERIFY2(dialog, qPrintable(name));
            find<QQuickItem>(u"filesTab"_s)->forceActiveFocus(Qt::TabFocusReason);
            if (name == u"finishing")
                QMetaObject::invokeMethod(dialog, "ask", Q_ARG(QString, u"hibernate"_s));
            else
                QMetaObject::invokeMethod(dialog, "open");
            QTRY_VERIFY(dialog->property("opened").toBool());
            auto *body = qobject_cast<QQuickItem *>(dialog->property("contentItem").value<QObject *>());
            QQuickItem *start = m_window->activeFocusItem();
            if (!start || !body->parentItem()->isAncestorOf(start))
                wrong.append(name + u": the focus stays outside when it opens"_s);
            const int pages = name == u"settings" ? int(dialog->property("pages").toList().size()) : 1;
            for (int page = 0; page < pages; ++page)
            {
                if (pages > 1)
                    dialog->setProperty("page", page);
                walk(name + (pages > 1 ? QString::number(page) : QString()), body);
            }
            QTest::keyClick(m_window, Qt::Key_Escape);
            if (!QTest::qWaitFor([&] { return !dialog->property("visible").toBool(); }, 1500))
            {
                wrong.append(name + u": Escape does not close it"_s);
                QMetaObject::invokeMethod(dialog, "close");
                QTRY_VERIFY(!dialog->property("visible").toBool());
            }
            if (!find<QQuickItem>(u"filesTab"_s)->hasActiveFocus())
                wrong.append(name + u": the focus does not go back to where it was"_s);
        }
        for (const QString &view : {u"viewFeeds"_s, u"viewSearch"_s})
        {
            QMetaObject::invokeMethod(find(view), "click");
            if (view == u"viewFeeds")
            {
                QObject *articles = find(u"articles"_s);
                QTRY_VERIFY(!articles->property("lines").toList().isEmpty());
                articles->setProperty("chosen", QStringList {articles->property("lines").toList().at(2).toMap().value(u"id"_s).toString()});
            }
            else
            {
                m_demo->finder()->start(u"debian"_s, u"all"_s, {u"all"_s});
            }
            QTest::qWait(400);
            walk(view, m_window->contentItem());
        }
        wrong.removeDuplicates();
        for (const QString &one : std::as_const(wrong)) // all of them, however many
            qInfo("%s", qPrintable(one));
        QVERIFY2(wrong.isEmpty(), qPrintable(u'\n' + wrong.join(u'\n')));
    }

    void keysDoWhatTheMouseDoes()
    {
        const auto key = [&](const Qt::Key one, const Qt::KeyboardModifiers modifiers = {}) { QTest::keyClick(m_window, one, modifiers); QTest::qWait(10); };
        const auto menuBy = [&](const QString &name, const bool f10 = false)
        {
            QObject *menu = m_window->findChild<QObject *>(name);
            QVERIFY2(menu, qPrintable(name));
            f10 ? key(Qt::Key_F10, Qt::ShiftModifier) : key(Qt::Key_Menu);
            QVERIFY2(QTest::qWaitFor([&] { return menu->property("opened").toBool(); }, 1500), qPrintable(name + u" does not open"_s));
            const int count = menu->property("count").toInt();
            QSet<int> met;
            for (int i = 0; i <= count; ++i)
            {
                const int at = menu->property("currentIndex").toInt();
                QQuickItem *item = nullptr;
                QMetaObject::invokeMethod(menu, "itemAt", Q_RETURN_ARG(QQuickItem *, item), Q_ARG(int, at));
                QVERIFY2(item && item->isVisible() && item->height() > 0, qPrintable(name + u": nothing to be seen is chosen at %1"_s.arg(at)));
                met.insert(at);
                key(Qt::Key_Down);
            }
            QVERIFY2(met.size() > 1, qPrintable(name));
            key(Qt::Key_Escape);
            QTRY_VERIFY(!menu->property("visible").toBool());
        };

        // Rows
        find<QQuickItem>(u"torrents"_s)->forceActiveFocus();
        key(Qt::Key_Home);
        QCOMPARE(selected(), QList<int> {0});
        key(Qt::Key_Down, Qt::ControlModifier);
        key(Qt::Key_Down, Qt::ControlModifier);
        QCOMPARE(selected(), QList<int> {0});
        key(Qt::Key_Space, Qt::ControlModifier);
        QCOMPARE(selected(), (QList<int> {0, 2}));
        key(Qt::Key_Down, Qt::ShiftModifier);
        QCOMPARE(selected(), (QList<int> {2, 3}));
        menuBy(u"torrentMenu"_s);
        menuBy(u"torrentMenu"_s, true);
        QCOMPARE(selected(), (QList<int> {2, 3}));
        shot(u"keys-table"_s);

        // Titles
        m_header->forceActiveFocus(Qt::TabFocusReason);
        key(Qt::Key_Home);
        key(Qt::Key_Right);
        const int before = m_demo->list()->torrents()->orderColumn();
        key(Qt::Key_Return);
        QCOMPARE(m_demo->list()->torrents()->orderColumn(), int(TorrentModel::Size));
        QVERIFY(before != TorrentModel::Size || m_demo->list()->torrents()->orderColumn() == TorrentModel::Size);
        const bool descending = m_demo->list()->torrents()->descending();
        key(Qt::Key_Space);
        QCOMPARE(m_demo->list()->torrents()->descending(), !descending);
        const int wide = columnWidth(1);
        key(Qt::Key_Right, Qt::ShiftModifier);
        QTRY_COMPARE(columnWidth(1), wide + 16);
        key(Qt::Key_Right, Qt::ControlModifier);
        QCOMPARE(m_demo->list()->torrents()->columnOrder().at(2), int(TorrentModel::Size));
        key(Qt::Key_Left, Qt::ControlModifier);
        QCOMPARE(m_demo->list()->torrents()->columnOrder().at(1), int(TorrentModel::Size));
        shot(u"keys-titles"_s);
        menuBy(u"columns"_s);
        QVERIFY(m_header->hasActiveFocus());

        // Tabs and pages
        m_demo->list()->selection()->clearSelection();
        int row = 0;
        while (m_demo->list()->torrents()->at(row).id % 3)
            ++row;
        m_demo->list()->selection()->click(row, false, false);
        QTRY_VERIFY(find<QQuickItem>(u"aboutTab"_s)->isVisible());
        find<QQuickItem>(u"aboutTab"_s)->forceActiveFocus(Qt::TabFocusReason);
        key(Qt::Key_Right);
        QCOMPARE(find(u"details"_s)->property("page").toString(), u"trackers"_s);
        key(Qt::Key_End);
        QCOMPARE(find(u"details"_s)->property("page").toString(), u"files"_s);
        key(Qt::Key_Right);
        QCOMPARE(find(u"details"_s)->property("page").toString(), u"about"_s);
        QVERIFY(find<QQuickItem>(u"aboutTab"_s)->hasActiveFocus());
        key(Qt::Key_Left);
        shot(u"keys-files"_s);

        // The tree of files
        auto *files = find<QQuickItem>(u"files"_s);
        QTRY_COMPARE(files->property("count").toInt(), 5);
        key(Qt::Key_Tab);
        QTRY_VERIFY(files->hasActiveFocus());
        key(Qt::Key_Home);
        key(Qt::Key_Down);
        key(Qt::Key_Right);
        QTRY_COMPARE(files->property("count").toInt(), 9);
        key(Qt::Key_Right);
        QCOMPARE(files->property("currentIndex").toInt(), 2);
        key(Qt::Key_Left);
        QCOMPARE(files->property("currentIndex").toInt(), 1);
        key(Qt::Key_Left);
        QTRY_COMPARE(files->property("count").toInt(), 5);
        key(Qt::Key_End);
        QCOMPARE(files->property("currentIndex").toInt(), 4);
        menuBy(u"fileMenu"_s);
        QVERIFY(files->hasActiveFocus());

        // Between the parts
        auto *handle = find<QQuickItem>(u"detailsHandle"_s);
        auto *details = find<QQuickItem>(u"details"_s);
        const qreal tall = details->height();
        handle->forceActiveFocus(Qt::TabFocusReason);
        key(Qt::Key_Up);
        QTRY_COMPARE(details->height(), tall + 24);
        for (int i = 0; i < 60; ++i)
            QTest::keyClick(m_window, Qt::Key_Down);
        QTRY_COMPARE(details->height(), 80.0);
        for (int i = 0; i < 60; ++i)
            QTest::keyClick(m_window, Qt::Key_Up);
        QTRY_VERIFY(std::abs(find<QQuickItem>(u"torrents"_s)->height() - 120) <= 1);
        // The keys pressed in vain are not counted: one the other way is seen at once.
        const qreal highest = details->height();
        key(Qt::Key_Down);
        QTRY_COMPARE(details->height(), highest - 24);

        // Groups at the side: a heading makes a new one, a category has its menu.
        auto *side = find<QQuickItem>(u"filters"_s);
        side->forceActiveFocus(Qt::TabFocusReason);
        const auto kind = [&] { return side->property("lines").toList().at(side->property("currentIndex").toInt()).toMap().value(u"kind"_s).toString(); };
        for (int i = 0; i < 30 && kind() != u"heading"; ++i)
            key(Qt::Key_Down);
        QCOMPARE(kind(), u"heading"_s);
        key(Qt::Key_Return);
        QObject *making = m_window->findChild<QObject *>(u"categoryDialog"_s);
        QTRY_VERIFY(making->property("opened").toBool());
        key(Qt::Key_Escape);
        QTRY_VERIFY(!making->property("visible").toBool());
        QVERIFY(side->hasActiveFocus());
        key(Qt::Key_Down);
        key(Qt::Key_Down);
        QCOMPARE(kind(), u"category"_s);
        menuBy(u"groupMenu"_s);

        // Views
        find<QQuickItem>(u"viewTorrents"_s)->forceActiveFocus(Qt::TabFocusReason);
        key(Qt::Key_Right);
        QCOMPARE(m_window->property("view").toString(), u"feeds"_s);
        auto *feeds = find<QQuickItem>(u"feedList"_s);
        feeds->forceActiveFocus(Qt::TabFocusReason);
        key(Qt::Key_End);
        const int all = feeds->property("count").toInt();
        key(Qt::Key_Left); // to the folder it is in
        QCOMPARE(find(u"feedsView"_s)->property("path").toString(), u"Systems"_s);
        key(Qt::Key_Left);
        QTRY_COMPARE(feeds->property("count").toInt(), all - 1);
        key(Qt::Key_Right);
        QTRY_COMPARE(feeds->property("count").toInt(), all);
        menuBy(u"feedMenu"_s);
        QObject *articles = find(u"articles"_s);
        key(Qt::Key_Home);
        QTRY_COMPARE(articles->property("lines").toList().size(), 5);
        scrollerIn(find<QQuickItem>(u"articles"_s))->forceActiveFocus(Qt::TabFocusReason);
        key(Qt::Key_Down);
        QCOMPARE(articles->property("chosen").toList().size(), 1);
        menuBy(u"articleMenu"_s);
        find<QQuickItem>(u"viewFeeds"_s)->forceActiveFocus(Qt::TabFocusReason);
        key(Qt::Key_Right);
        QCOMPARE(m_window->property("view").toString(), u"search"_s);
        QVERIFY(find<QQuickItem>(u"viewSearch"_s)->hasActiveFocus());
        key(Qt::Key_1, Qt::AltModifier);
        QCOMPARE(m_window->property("view").toString(), u"torrents"_s);

        // A message goes with Escape, and the list of keys comes with F1.
        emit m_demo->failed(u"wrong"_s);
        QTRY_VERIFY(find<QQuickItem>(u"problem"_s)->isVisible());
        key(Qt::Key_Escape);
        QTRY_VERIFY(!find<QQuickItem>(u"problem"_s)->isVisible());
        key(Qt::Key_F1);
        QObject *keys = m_window->findChild<QObject *>(u"keysWindow"_s);
        QTRY_VERIFY(keys->property("opened").toBool());
        shot(u"keys-window"_s);
        key(Qt::Key_Escape);
        QTRY_VERIFY(!keys->property("visible").toBool());

        // Enter in a line does what the main button does, but looking for a setting does not save them.
        key(Qt::Key_Comma, Qt::ControlModifier);
        QObject *settings = m_window->findChild<QObject *>(u"settings"_s);
        QTRY_VERIFY(settings->property("opened").toBool());
        find<QQuickItem>(u"settingSearch"_s)->forceActiveFocus();
        find(u"settingSearch"_s)->setProperty("text", u"port"_s);
        key(Qt::Key_Return);
        QVERIFY(settings->property("opened").toBool());
        QTRY_VERIFY(find(u"port"_s));
        find<QQuickItem>(u"port"_s)->forceActiveFocus();
        find(u"port"_s)->setProperty("text", u"7100"_s);
        key(Qt::Key_Return);
        QTRY_VERIFY(!settings->property("visible").toBool());
        QCOMPARE(m_demo->settings().value(u"port"_s).toInt(), 7100);
    }

    void speedsAndLimitsCanBeInBits()
    {
        const auto back = qScopeGuard([&] { m_demo->list()->torrents()->setBits(false); });
        QCOMPARE(TorrentModel::rate(1024 * 1024), u"1.0 MiB/s"_s);
        m_memory->setValue(u"bits"_s, true);
        QTRY_VERIFY(TorrentModel::bits());
        QCOMPARE(TorrentModel::rate(0), u"0.0 kbit/s"_s);
        QCOMPARE(TorrentModel::rate(125'000), u"1.0 Mbit/s"_s);
        QCOMPARE(TorrentModel::rate(125'000'000), u"1.0 Gbit/s"_s);
        QCOMPARE(TorrentModel::bytes(1024 * 1024), u"1.0 MiB"_s);
        QCOMPARE(SpeedGraph::roundSpeed(1'100'000), 1'250'000.0); // 10 Mbit/s
        QVERIFY(m_demo->list()->down().endsWith(u"bit/s"_s));

        // A limit is typed in kbit and kept in KiB; one that nobody touches stays as it is.
        m_demo->list()->selection()->click(0, false, false);
        QObject *window = m_window->findChild<QObject *>(u"limitsWindow"_s);
        const auto put = [&](const QString &text)
        {
            QMetaObject::invokeMethod(window, "open");
            QTRY_VERIFY(window->property("opened").toBool());
            if (!text.isEmpty())
                find(u"torrentDown"_s)->setProperty("text", text);
            shot(u"bits-limits"_s);
            find<QQuickItem>(u"torrentDown"_s)->forceActiveFocus();
            QTest::keyClick(m_window, Qt::Key_Return);
            QTRY_VERIFY(!window->property("visible").toBool());
        };
        put(u"8000"_s);
        QCOMPARE(m_demo->list()->limitsOfSelected().value(u"downLimit"_s).toInt(), 977);
        put({});
        QCOMPARE(find(u"torrentDown"_s)->property("text").toString(), u"8000"_s);
        QCOMPARE(m_demo->list()->limitsOfSelected().value(u"downLimit"_s).toInt(), 977);
        shot(u"bits"_s);
        m_memory->setValue(u"bits"_s, false);
        QTRY_VERIFY(!TorrentModel::bits());
    }

    void sizesAreSummedUp()
    {
        auto *torrents = m_demo->list()->torrents();
        qint64 whole = torrents->at(0).size + torrents->at(2).size;
        m_demo->list()->selection()->click(0, false, false);
        m_demo->list()->selection()->click(2, true, false);
        const QString size = m_demo->list()->sizeOf(true);
        QVERIFY2(size.endsWith(TorrentModel::bytes(whole)), qPrintable(size));
        QTRY_VERIFY(find(u"statusText"_s)->property("text").toString().contains(u"2 ("_s + size));
        m_demo->list()->selection()->clearSelection();
        QTRY_VERIFY(find(u"statusText"_s)->property("text").toString().contains(u"500 ("_s + m_demo->list()->sizeOf(false)));
    }

    void severalGroupsAtOnce()
    {
        auto *torrents = m_demo->list()->torrents();
        auto *side = find<QQuickItem>(u"filters"_s);
        const auto lineOf = [&](const QString &kind, const int at)
        {
            const QVariantList lines = side->property("lines").toList();
            for (int i = 0; i < lines.size(); ++i)
            {
                if (lines.at(i).toMap().value(u"kind"_s) == kind && lines.at(i).toMap().value(u"at"_s).toInt() == at)
                    return i;
            }
            return -1;
        };
        const auto click = [&](const QString &kind, const int at, const Qt::KeyboardModifiers modifiers = {})
        {
            const int line = lineOf(kind, at);
            QMetaObject::invokeMethod(side, "positionViewAtIndex", Q_ARG(int, line), Q_ARG(int, 4));
            QQuickItem *item = nullptr;
            QMetaObject::invokeMethod(side, "itemAtIndex", Q_RETURN_ARG(QQuickItem *, item), Q_ARG(int, line));
            QVERIFY(item);
            QTest::mouseClick(m_window, Qt::LeftButton, modifiers, item->mapToScene(QPointF(60, item->height() / 2)).toPoint());
        };
        const auto countOf = [&](const QVariantList &groups, const int at) { return groups.at(at).toMap().value(u"count"_s).toInt(); };
        const QVariantList categories = m_demo->list()->categories();
        click(u"category"_s, 1);
        QCOMPARE(torrents->shown(), countOf(categories, 1));
        click(u"category"_s, 3, Qt::ControlModifier);
        QCOMPARE(torrents->shown(), countOf(categories, 1) + countOf(categories, 3));
        shot(u"several-groups"_s);
        click(u"category"_s, 1, Qt::ControlModifier);
        QCOMPARE(torrents->shown(), countOf(categories, 3));
        click(u"category"_s, 3, Qt::ShiftModifier); // from the last one that was clicked
        QCOMPARE(torrents->shown(), countOf(categories, 1) + countOf(categories, 2) + countOf(categories, 3));
        click(u"category"_s, 2);
        QCOMPARE(torrents->shown(), countOf(categories, 2));
        click(u"category"_s, 2);
        QCOMPARE(torrents->shown(), 500);

        // By keys, and one that is gone leaves the other.
        side->forceActiveFocus(Qt::TabFocusReason);
        QTest::keyClick(m_window, Qt::Key_Space);
        QTest::keyClick(m_window, Qt::Key_Down);
        QTest::keyClick(m_window, Qt::Key_Space, Qt::ControlModifier);
        QCOMPARE(torrents->category().count(u'\n'), 1);
        const int left = countOf(m_demo->list()->categories(), 3);
        m_demo->list()->removeCategory(categories.at(2).toMap().value(u"name"_s).toString());
        QTRY_COMPARE(torrents->shown(), left);
    }

    void torrentsAreCarriedToGroups()
    {
        auto *list = m_demo->list();
        auto *side = find<QQuickItem>(u"filters"_s);
        const auto placeOf = [&](const QString &kind, const int at)
        {
            const QVariantList lines = side->property("lines").toList();
            for (int i = 0; i < lines.size(); ++i)
            {
                if (lines.at(i).toMap().value(u"kind"_s) != kind || lines.at(i).toMap().value(u"at"_s).toInt() != at)
                    continue;
                QMetaObject::invokeMethod(side, "positionViewAtIndex", Q_ARG(int, i), Q_ARG(int, 1));
                QQuickItem *item = nullptr;
                QMetaObject::invokeMethod(side, "itemAtIndex", Q_RETURN_ARG(QQuickItem *, item), Q_ARG(int, i));
                if (item)
                    return item->mapToScene(QPointF(60, item->height() / 2)).toPoint();
            }
            return QPoint();
        };
        auto *table = find<QQuickItem>(u"table"_s);
        const auto rowPlace = [&](const int row) { return table->mapToScene(QPointF(120, 15 + row * 30)).toPoint(); };
        const auto carry = [&](const QPoint from, const QPoint to, const bool drop = true)
        {
            QTest::mousePress(m_window, Qt::LeftButton, {}, from);
            for (int i = 1; i <= 8; ++i)
                QTest::mouseMove(m_window, from + (to - from) * i / 8);
            if (drop)
                QTest::mouseRelease(m_window, Qt::LeftButton, {}, to);
        };
        const auto names = [&](const int id) { const auto *torrents = list->torrents(); return torrents->at(torrents->rowOf(id)); };

        // Three selected ones to a category.
        list->selection()->click(1, false, false);
        list->selection()->click(3, false, true);
        const QList<int> ids {list->torrents()->at(1).id, list->torrents()->at(2).id, list->torrents()->at(3).id};
        const QString category = list->categories().at(2).toMap().value(u"name"_s).toString();
        const QPoint goal = placeOf(u"category"_s, 2);
        carry(rowPlace(2), goal, false);
        QTest::qWait(30);
        shot(u"carried"_s);
        QCOMPARE(side->property("over").toInt() >= 0, true);
        QTest::mouseRelease(m_window, Qt::LeftButton, {}, goal);
        for (const int id : ids)
            QTRY_COMPARE(names(id).category, category);
        QCOMPARE(list->selection()->count(), 3);

        // One that was not selected before, to a tag.
        const int single = list->torrents()->at(6).id;
        const QString tag = list->tags().at(2).toMap().value(u"name"_s).toString();
        carry(rowPlace(6), placeOf(u"tag"_s, 2));
        QTRY_VERIFY(names(single).tags.contains(tag));
        QCOMPARE(list->selection()->count(), 1);

        // Beside a group, or given up, nothing happens.
        const QString before = names(single).category;
        carry(rowPlace(6), rowPlace(1) + QPoint(300, 0));
        QCOMPARE(list->selection()->count(), 1);
        carry(rowPlace(6), placeOf(u"category"_s, 1), false);
        QTest::keyClick(m_window, Qt::Key_Escape);
        QTest::mouseRelease(m_window, Qt::LeftButton, {}, placeOf(u"category"_s, 1));
        QTest::qWait(50);
        QCOMPARE(names(single).category, before);

        // A click on one of several leaves only that one; up and down still selects.
        list->selection()->click(1, false, false);
        list->selection()->click(3, false, true);
        QTest::mouseClick(m_window, Qt::LeftButton, {}, rowPlace(2));
        QCOMPARE(selected(), QList<int> {2});
        carry(rowPlace(5), rowPlace(7));
        QCOMPARE(selected(), (QList<int> {5, 6, 7}));
    }

    void speedsOfADayAreKept()
    {
        SpeedLog log;
        for (int second = 0; second < 90'000; ++second)
            log.add({float(second % 60)}, 1'000'000'020 + second);
        QCOMPARE(log.samples(300).size(), SpeedLog::fineSeconds + 1);
        QVERIFY(std::abs(log.samples(86400).size() - 1440) <= 2);
        QCOMPARE(log.samples(86400).last().speeds[0], 29.5f);
    }

    void filtersByTracker()
    {
        const int all = m_demo->list()->torrents()->rowCount();
        QQuickItem *host = nullptr;
        QTRY_VERIFY(host = filter(u"open.example.net"_s));
        shot(u"filters"_s);
        press(host);
        const int some = m_demo->list()->torrents()->rowCount();
        QVERIFY(some > 0 && some < all);
        for (int row = 0; row < some; ++row)
            QVERIFY(m_demo->list()->torrents()->at(row).trackers.contains(u"open.example.net"_s));
        press(filter(u"No tracker"_s));
        QVERIFY(m_demo->list()->torrents()->rowCount() > 0 && m_demo->list()->torrents()->at(0).trackers.isEmpty());
        press(filter(u"With an error"_s));
        QVERIFY(m_demo->list()->torrents()->rowCount() > 0 && m_demo->list()->torrents()->at(0).trackerTrouble == Torrent::TrackerError);
        press(filter(u"With an error"_s));
        QCOMPARE(m_demo->list()->torrents()->rowCount(), all);
    }

    void newOnesAreShownFirst()
    {
        const auto rows = m_demo->list()->torrents()->rowCount();
        QTest::keyClick(m_window, Qt::Key_O, Qt::ControlModifier | Qt::ShiftModifier);
        QObject *adding = find(u"adding"_s);
        QTRY_VERIFY(adding->property("opened").toBool());
        find(u"source"_s)->setProperty("text", u"magnet:one\nwrong\nmagnet:two\nmagnet:three"_s);
        shot(u"add-choose"_s);
        QTest::keyClick(m_window, Qt::Key_Return);
        QObject *window = find(u"addWindow"_s);
        QTRY_VERIFY(window->property("opened").toBool());
        QCOMPARE(m_demo->adding()->newFiles()->count(), 4);
        QCOMPARE(find(u"newName"_s)->property("text"), u"magnet:one"_s);
        shot(u"add-window"_s);
        find(u"newName"_s)->setProperty("text", u"another name"_s);
        find(u"newCategory"_s)->setProperty("value", u"Films"_s);
        find(u"newStart"_s)->setProperty("value", false);
        QMetaObject::invokeMethod(window, "accept_");
        QTRY_COMPARE(m_demo->list()->torrents()->rowCount(), rows + 1);
        // The wrong one is told of and passed over.
        QTRY_COMPARE(find(u"newName"_s)->property("text"), u"magnet:two"_s);
        QCOMPARE(find(u"problem"_s)->property("texts").toList().size(), 1);
        QVERIFY(window->property("opened").toBool());
        auto *all = find<QQuickItem>(u"addAll"_s);
        QTRY_VERIFY(all->isVisible());
        QMetaObject::invokeMethod(all, "clicked");
        QTRY_COMPARE(m_demo->list()->torrents()->rowCount(), rows + 3);
        QTRY_VERIFY(!window->property("visible").toBool());
        QStringList names;
        for (int row = 0; row < m_demo->list()->torrents()->rowCount(); ++row)
        {
            const Torrent &torrent = m_demo->list()->torrents()->at(row);
            if (torrent.name == u"another name")
                QVERIFY(torrent.category == u"Films" && torrent.state == Torrent::State::Stopped);
            if (torrent.name.startsWith(u"magnet:"))
                names.append(torrent.name);
        }
        std::ranges::sort(names);
        QCOMPARE(names, QStringList({u"magnet:three"_s, u"magnet:two"_s}));

        // Without asking.
        m_memory->setValue(u"askOptions"_s, false);
        QMetaObject::invokeMethod(m_window, "take", Q_ARG(QVariant, QStringList {u"magnet:four"_s}));
        QTRY_COMPARE(m_demo->list()->torrents()->rowCount(), rows + 4);
        QVERIFY(!window->property("visible").toBool());
    }

    void otherWindowsOpen()
    {
        m_demo->list()->selection()->click(0, false, false);
        QTRY_VERIFY(find<QQuickItem>(u"details"_s)->isVisible());
        for (const auto *name : {"limitsWindow", "categoryDialog", "makeWindow", "watchWindow"})
        {
            QObject *window = find(QString::fromLatin1(name));
            QVERIFY2(window, name);
            QMetaObject::invokeMethod(window, "open");
            QTRY_VERIFY(window->property("opened").toBool());
            shot(QString::fromLatin1(name));
            QTest::keyClick(m_window, Qt::Key_Escape);
            QTRY_VERIFY(!window->property("visible").toBool());
        }
    }

    void settingsAreLookedAtBeforeTheyAreTaken()
    {
        const QVariantMap before = m_demo->settings();
        QTest::keyClick(m_window, Qt::Key_Comma, Qt::ControlModifier);
        QObject *settings = m_window->findChild<QObject *>(u"settings"_s);
        QTRY_VERIFY(settings->property("opened").toBool());
        QObject *search = find(u"settingSearch"_s);
        QTest::qWait(150);
        shot(u"settings"_s);
        search->setProperty("text", u"connections port"_s);
        QTRY_VERIFY(find(u"port"_s) && !find(u"downloadLimit"_s));
        for (const QString &wrong : {u"0"_s, u"70000"_s, u"many"_s, u"80.5"_s, QString()})
        {
            find(u"port"_s)->setProperty("text", wrong);
            QMetaObject::invokeMethod(settings, "accept_");
            QVERIFY(settings->property("opened").toBool());
            QVERIFY(!settings->property("problem").toString().isEmpty());
            QCOMPARE(m_demo->settings(), before);
        }
        shot(u"settings-wrong"_s);
        find(u"port"_s)->setProperty("text", u"7000"_s);
        // What is not on the screen any more is still remembered.
        search->setProperty("text", u"limits download"_s);
        QTRY_VERIFY(find(u"downloadLimit"_s));
        find(u"downloadLimit"_s)->setProperty("text", u"512"_s);
        search->setProperty("text", u"queue"_s);
        QTRY_VERIFY(find(u"active"_s));
        QVERIFY(!find<QQuickItem>(u"active"_s)->isEnabled());
        QMetaObject::invokeMethod(find(u"queueing"_s), "click");
        QTRY_VERIFY(find<QQuickItem>(u"active"_s)->isEnabled());
        find(u"ratio"_s)->setProperty("text", u"1,5"_s);
        search->setProperty("text", u"tell of new"_s);
        QTRY_VERIFY(find(u"window.notifyAdded"_s));
        QMetaObject::invokeMethod(find(u"window.notifyAdded"_s), "click");
        QMetaObject::invokeMethod(settings, "accept_");
        QTRY_VERIFY(!settings->property("visible").toBool());
        QVariantMap wanted = before;
        wanted[u"port"_s] = 7000;
        wanted[u"downloadLimit"_s] = 512;
        wanted[u"queueing"_s] = true;
        wanted[u"ratio"_s] = 1.5;
        QCOMPARE(m_demo->settings(), wanted);
        QVERIFY(m_memory->value(u"notifyAdded"_s).toBool());
    }

    void feedsAreReadAndRuled()
    {
        QMetaObject::invokeMethod(find(u"viewFeeds"_s), "click");
        QObject *articles = find(u"articles"_s);
        QTRY_COMPARE(articles->property("lines").toList().size(), 5);
        QTest::qWait(100);
        const int unread = m_demo->feeds()->unread();
        const QString id = articles->property("lines").toList().at(2).toMap().value(u"id"_s).toString();
        articles->setProperty("chosen", QStringList {id});
        QTRY_VERIFY(find(u"articleText"_s)->property("text").toString().contains(u"release"));
        QCOMPARE(m_demo->feeds()->unread(), unread - 1);
        shot(u"feeds"_s);
        // The box above looks through the titles here.
        find(u"search"_s)->setProperty("text", u"debian"_s);
        QTRY_COMPARE(articles->property("lines").toList().size(), 1);
        QCOMPARE(m_demo->list()->torrents()->search(), QString());
        find(u"search"_s)->setProperty("text", QString());

        // A new feed goes into the folder that is chosen.
        find(u"feedsView"_s)->setProperty("path", u"Systems"_s);
        QMetaObject::invokeMethod(m_window->findChild<QObject *>(u"feedDialog"_s), "open");
        QObject *dialog = m_window->findChild<QObject *>(u"feedDialog"_s);
        QTRY_VERIFY(dialog->property("opened").toBool());
        find(u"feedAddress"_s)->setProperty("text", u"nothing"_s);
        QMetaObject::invokeMethod(dialog, "accept_");
        QVERIFY(!dialog->property("problem").toString().isEmpty());
        find(u"feedAddress"_s)->setProperty("text", u"https://example.org/more.xml"_s);
        QMetaObject::invokeMethod(dialog, "accept_");
        QTRY_VERIFY(!dialog->property("visible").toBool());
        QVERIFY(std::ranges::any_of(m_demo->feeds()->items(), [](const QVariant &one) { return one.toMap().value(u"path"_s) == u"Systems\\https://example.org/more.xml"_s; }));

        QMetaObject::invokeMethod(find(u"feedsView"_s), "askForRules");
        QObject *rules = m_window->findChild<QObject *>(u"rulesWindow"_s);
        QTRY_VERIFY(rules->property("opened").toBool());
        QTRY_COMPARE(rules->property("matches").toList().size(), 1);
        shot(u"rules"_s);
        QMetaObject::invokeMethod(find(u"ruleContains"_s), "insert", Q_ARG(int, 0), Q_ARG(QString, u"("_s));
        find(u"ruleFeedFree films"_s);
        QMetaObject::invokeMethod(find(u"ruleFeedFree films"_s), "click");
        QTRY_COMPARE(m_demo->feeds()->rules().first().toMap().value(u"feeds"_s).toStringList().size(), 2);
        QCOMPARE(m_demo->feeds()->rules().first().toMap().value(u"contains"_s).toString(), u"(debian"_s);
        QMetaObject::invokeMethod(rules, "accept_");
        QTRY_VERIFY(!rules->property("visible").toBool());

        // The torrent of an article is added like any other.
        articles->setProperty("chosen", QStringList {id});
        QTRY_VERIFY(find(u"takeArticle"_s));
        QMetaObject::invokeMethod(find(u"takeArticle"_s), "click");
        QObject *adding = m_window->findChild<QObject *>(u"addWindow"_s);
        QTRY_VERIFY(adding->property("opened").toBool());
        QMetaObject::invokeMethod(adding, "close");
        QTRY_VERIFY(!adding->property("visible").toBool());
        QMetaObject::invokeMethod(find(u"viewTorrents"_s), "click");
    }

    void sitesAreSearched()
    {
        QMetaObject::invokeMethod(find(u"viewSearch"_s), "click");
        QTRY_VERIFY(find(u"findWords"_s)->property("activeFocus").toBool());
        find(u"findWords"_s)->setProperty("text", u"debian"_s);
        QTest::keyClick(m_window, Qt::Key_Return);
        QObject *found = find(u"found"_s);
        QTRY_COMPARE(found->property("lines").toList().size(), 40);
        QTest::qWait(100);
        shot(u"search"_s);
        find(u"leastSeeds"_s)->setProperty("text", u"50"_s);
        QTRY_VERIFY(found->property("lines").toList().size() < 40);
        find(u"leastSeeds"_s)->setProperty("text", QString());
        QTRY_COMPARE(found->property("lines").toList().size(), 40);
        const QString id = found->property("lines").toList().first().toMap().value(u"id"_s).toString();
        const int before = m_demo->list()->torrents()->rowCount();
        m_demo->finder()->fetch(m_demo->finder()->searches().first().toMap().value(u"id"_s).toInt(), {id}, false);
        QTRY_COMPARE(m_demo->list()->torrents()->rowCount(), before + 1);

        QMetaObject::invokeMethod(find(u"pluginsButton"_s), "click");
        QObject *plugins = m_window->findChild<QObject *>(u"pluginsWindow"_s);
        QTRY_VERIFY(plugins->property("opened").toBool());
        QMetaObject::invokeMethod(find(u"pluginarchive"_s), "click");
        QCOMPARE(m_demo->finder()->plugins().first().toMap().value(u"on"_s).toBool(), false);
        shot(u"plugins"_s);
        QMetaObject::invokeMethod(plugins, "close");
        QTRY_VERIFY(!plugins->property("visible").toBool());
        // Closing one shows the last that is left.
        const int first = m_demo->finder()->searches().first().toMap().value(u"id"_s).toInt();
        find(u"findWords"_s)->setProperty("text", u"another"_s);
        QMetaObject::invokeMethod(find(u"findGo"_s), "click");
        QTRY_COMPARE(m_demo->finder()->searches().size(), 2);
        const int second = m_demo->finder()->searches().last().toMap().value(u"id"_s).toInt();
        QTRY_COMPARE(find(u"findView"_s)->property("current").toInt(), second);
        m_demo->finder()->close(second);
        QTRY_COMPARE(find(u"findView"_s)->property("current").toInt(), first);
        QTRY_COMPARE(found->property("lines").toList().size(), 40);
        m_demo->finder()->close(first);
        QTRY_VERIFY(!found->property("visible").toBool());
        QMetaObject::invokeMethod(find(u"viewTorrents"_s), "click");
    }

    void theLogIsRead()
    {
        QObject *journal = m_window->findChild<QObject *>(u"journal"_s);
        QMetaObject::invokeMethod(journal, "open");
        QTRY_VERIFY(journal->property("opened").toBool());
        QObject *lines = find(u"journalLines"_s);
        QTRY_COMPARE(lines->property("lines").toList().size(), 30);
        QTest::qWait(100);
        shot(u"log"_s);
        journal->setProperty("shownLevels", QVariantList {3});
        QTRY_COMPARE(lines->property("lines").toList().size(), 3);
        journal->setProperty("shownLevels", QVariantList {0, 1, 2, 3});
        find(u"journalSearch"_s)->setProperty("text", u"number 12"_s);
        QTRY_COMPARE(lines->property("lines").toList().size(), 1);
        find(u"journalSearch"_s)->setProperty("text", QString());
        journal->setProperty("kind", u"peers"_s);
        QTRY_COMPARE(lines->property("columns").toList().size(), 3);
        QCOMPARE(lines->property("lines").toList().first().toMap().value(u"cells"_s).toStringList().at(1), u"192.0.2.0"_s);
        QTest::keyClick(m_window, Qt::Key_Escape);
        QTRY_VERIFY(!journal->property("visible").toBool());

        for (const QString &name : {u"statistics"_s, u"program"_s})
        {
            QObject *dialog = m_window->findChild<QObject *>(name);
            QMetaObject::invokeMethod(dialog, "open");
            QTRY_VERIFY(dialog->property("opened").toBool());
            QTest::qWait(100);
            shot(name);
            QMetaObject::invokeMethod(dialog, "close");
            QTRY_VERIFY(!dialog->property("visible").toBool());
        }
    }

    /** Torrents and pages are named by strangers. */
    void namesAreShownAsTheyAre()
    {
        QDirIterator files {u":/qt/qml/TorrentQuick/qml"_s, {u"*.qml"_s}};
        int seen = 0;
        while (files.hasNext())
        {
            QFile file {files.next()};
            QVERIFY(file.open(QFile::ReadOnly));
            const QString text = QString::fromUtf8(file.readAll());
            static const QRegularExpression start {uR"((?<![\w.])Text\s*\{)"_s};
            for (const QRegularExpressionMatch &match : start.globalMatch(text))
            {
                // Without it Qt looks whether the text could be HTML, and would even load pictures for it.
                qsizetype end = match.capturedEnd();
                for (int depth = 1; depth > 0; ++end)
                    depth += text.at(end) == u'{' ? 1 : text.at(end) == u'}' ? -1 : 0;
                const int line = int(text.first(match.capturedStart()).count(u'\n')) + 1;
                QVERIFY2(QStringView(text).sliced(match.capturedEnd(), end - match.capturedEnd()).contains(u"textFormat:"), qPrintable(u"%1:%2"_s.arg(file.fileName()).arg(line)));
                ++seen;
            }
        }
        QVERIFY(seen > 50);
    }

    /** What is pasted must not be able to say how torrents are added. */
    void pastedTextSetsNoOptions()
    {
        QObject *adding = m_window->findChild<QObject *>(u"addWindow"_s);
        const QString trick = u"@options:{\"ask\":false,\"folder\":\"C:/elsewhere\"}"_s;
        QMetaObject::invokeMethod(m_window, "take", Q_ARG(QVariant, (QStringList {u"magnet:?xt=urn:btih:tricky"_s, trick})));
        QTRY_VERIFY(adding->property("opened").toBool());
        QMetaObject::invokeMethod(adding, "close");
        QTRY_VERIFY(!adding->property("visible").toBool());
        // While the command line can.
        const int before = m_demo->list()->torrents()->rowCount();
        QMetaObject::invokeMethod(m_window, "takeWith", Q_ARG(QVariant, QStringList {u"magnet:?xt=urn:btih:wanted"_s}), Q_ARG(QVariant, (QVariantMap {{u"ask"_s, false}})));
        QTRY_COMPARE(m_demo->list()->torrents()->rowCount(), before + 1);
        QVERIFY(!adding->property("visible").toBool());
    }

    void theWindowIsLocked()
    {
        // Without a password there is nothing to lock with, so it is asked for first.
        QMetaObject::invokeMethod(m_window, "lockNow");
        QObject *password = m_window->findChild<QObject *>(u"password"_s);
        QTRY_VERIFY(password->property("opened").toBool());
        QTRY_VERIFY(find(u"newPassword"_s)->property("activeFocus").toBool());
        const QString word = QUuid::createUuid().toString();
        find(u"newPassword"_s)->setProperty("text", word);
        QVERIFY(!password->property("ready").toBool());
        find(u"newPasswordAgain"_s)->setProperty("text", word);
        QVERIFY(password->property("ready").toBool());
        shot(u"password"_s);
        QMetaObject::invokeMethod(password, "accept_");
        QTRY_VERIFY(!password->property("visible").toBool());
        QVERIFY(m_demo->hasPassword() && !m_demo->isLocked());

        QMetaObject::invokeMethod(m_window, "lockNow");
        QObject *lock = m_window->findChild<QObject *>(u"lock"_s);
        QTRY_VERIFY(lock->property("opened").toBool());
        shot(u"locked"_s);
        const int before = m_demo->list()->torrents()->rowCount();
        // Neither keys nor other starts get past it.
        QTest::keyClick(m_window, Qt::Key_Escape);
        QTest::keyClick(m_window, Qt::Key_A, Qt::ControlModifier);
        QTest::keyClick(m_window, Qt::Key_Delete);
        QTest::keyClick(m_window, Qt::Key_O, Qt::ControlModifier | Qt::ShiftModifier);
        QMetaObject::invokeMethod(m_window, "take", Q_ARG(QVariant, QStringList {u"magnet:?xt=urn:btih:later"_s}));
        QTest::qWait(100);
        QVERIFY(lock->property("opened").toBool() && m_demo->isLocked());
        QCOMPARE(m_demo->list()->torrents()->rowCount(), before);
        QVERIFY(!m_demo->list()->selection()->hasSelection());
        QVERIFY(!m_window->findChild<QObject *>(u"addWindow"_s)->property("visible").toBool());

        QObject *field = find(u"lockWord"_s);
        field->setProperty("text", u"wrong"_s);
        QTest::keyClick(m_window, Qt::Key_Return);
        QVERIFY(m_demo->isLocked());
        QTRY_COMPARE(field->property("text").toString(), QString());
        field->setProperty("text", word);
        QTest::keyClick(m_window, Qt::Key_Return);
        QTRY_VERIFY(!lock->property("visible").toBool());
        QVERIFY(!m_demo->isLocked());
        // What came meanwhile is asked for now.
        QTRY_VERIFY(m_window->findChild<QObject *>(u"addWindow"_s)->property("opened").toBool());
        QTest::keyClick(m_window, Qt::Key_Escape);
        QTRY_VERIFY(!m_window->findChild<QObject *>(u"addWindow"_s)->property("visible").toBool());
    }

    void theEndOfAllDownloadsCanBeStopped()
    {
        QObject *finishing = m_window->findChild<QObject *>(u"finishing"_s);
        QSignalSpy agreed {finishing, SIGNAL(agreed(QString))};
        emit m_demo->allDone(u"suspend"_s);
        QTRY_VERIFY(finishing->property("opened").toBool());
        QTRY_VERIFY_WITH_TIMEOUT(finishing->property("left").toInt() < 15, 3000);
        shot(u"finishing"_s);
        QTest::keyClick(m_window, Qt::Key_Escape);
        QTRY_VERIFY(!finishing->property("visible").toBool());
        QTest::qWait(1200);
        QCOMPARE(agreed.size(), 0);
        emit m_demo->allDone(u"suspend"_s);
        QTRY_VERIFY(finishing->property("opened").toBool());
        finishing->setProperty("left", 1);
        QTRY_COMPARE_WITH_TIMEOUT(agreed.size(), 1, 3000);
        QCOMPARE(agreed.first().first().toString(), u"suspend"_s);
        QTRY_VERIFY(!finishing->property("visible").toBool());

        QObject *question = m_window->findChild<QObject *>(u"question"_s);
        emit m_demo->adding()->alreadyHere(u"One"_s);
        QTRY_VERIFY(question->property("opened").toBool());
        QMetaObject::invokeMethod(question, "close");
        QTRY_VERIFY(!question->property("visible").toBool());
        emit m_demo->adding()->moreInside(1, u"One"_s, 2);
        QTRY_VERIFY(question->property("opened").toBool());
        QMetaObject::invokeMethod(question, "close");
        QTRY_VERIFY(!question->property("visible").toBool());
    }

    void theDesktopIsToldOfTheProgram()
    {
#ifdef Q_OS_MACOS
        QSKIP("There the package itself says it");
#endif
        const auto value = [&](const QString &key)
        {
            for (const QVariant &line : m_desktop.lines())
            {
                if (line.toMap().value(u"key"_s) == key)
                    return line.toMap().value(u"value"_s).toBool();
            }
            return false;
        };
#ifndef Q_OS_WIN
        // What stands there of other programs has to stay.
        QFile list {m_root + u"/mimeapps.list"_s};
        QVERIFY(list.open(QIODevice::WriteOnly) && list.write("[Added Associations]\ntext/plain=a.desktop;\n\n[Default Applications]\ntext/plain=b.desktop\nx-scheme-handler/magnet=c.desktop\n") > 0);
        list.close();
#endif
        for (const QString &key : {u"startsAlone"_s, u"opensTorrents"_s})
        {
            QVERIFY(!value(key));
            QCOMPARE(m_desktop.change(key, true), QString());
            QVERIFY(value(key));
        }
#ifdef Q_OS_WIN
        QCOMPARE(QSettings(m_root + uR"(\Software\Classes\TorrentQuick.Magnet\shell\open\command)"_s, QSettings::NativeFormat).value(u"."_s).toString(), uR"x("\some where\torrent-quick" "%1")x"_s);
        QCOMPARE(QSettings(m_root + uR"(\Software\RegisteredApplications)"_s, QSettings::NativeFormat).value(u"TorrentQuick"_s).toString(), uR"(Software\TorrentQuick\Capabilities)"_s);
#else
        QVERIFY(list.open(QIODevice::ReadOnly));
        const QByteArray text = list.readAll();
        QVERIFY(text.contains("text/plain=a.desktop;") && text.contains("text/plain=b.desktop") && !text.contains("c.desktop") && text.contains("x-scheme-handler/magnet=torrent-quick.desktop"));
        QFile start {m_root + u"/autostart/torrent-quick.desktop"_s};
        QVERIFY(start.open(QIODevice::ReadOnly));
        QVERIFY(start.readAll().contains("Exec=\"/some where/torrent-quick\" --hidden\n"));
#endif
        for (const QString &key : {u"startsAlone"_s, u"opensTorrents"_s})
        {
            QCOMPARE(m_desktop.change(key, false), QString());
            QVERIFY(!value(key));
        }
#ifdef Q_OS_WIN
        QSettings(m_root, QSettings::NativeFormat).remove(QString());
#endif
    }

    void qBittorrentIsTakenOver()
    {
        QObject *dialog = m_window->findChild<QObject *>(u"takingOver"_s);
        QMetaObject::invokeMethod(find(u"more"_s), "click");
        choose(u"moreMenu"_s, u"Take over from qBittorrent…"_s);
        QTRY_VERIFY(dialog->property("opened").toBool());
        QTest::qWait(100);
        shot(u"takeover"_s);
        QVERIFY(find(u"takeTorrents"_s)->property("checked").toBool() && !find(u"takeStart"_s)->property("checked").toBool());
        // Not accepted, as this would end the program.
        QMetaObject::invokeMethod(dialog, "close");
        QTRY_VERIFY(!dialog->property("visible").toBool());
        QVERIFY(m_demo->takeoverWanted().isEmpty());
    }

    void languagesAreComplete()
    {
        const QStringList files = QDir(QStringLiteral(SOURCE_FOLDER "/i18n")).entryList({u"torrent-quick_*.ts"_s});
        QVERIFY(!files.isEmpty());
        for (const QString &name : files)
        {
            QFile file {QStringLiteral(SOURCE_FOLDER "/i18n/") + name};
            QVERIFY(file.open(QIODevice::ReadOnly));
            QXmlStreamReader words {&file};
            QString source;
            int count = 0;
            while (words.readNextStartElement() || !words.atEnd())
            {
                if (words.name() == u"source")
                    source = words.readElementText();
                else if (words.name() == u"translation" && words.isStartElement())
                {
                    const QString where = name + u": "_s + source;
                    QVERIFY2(!words.attributes().hasAttribute(u"type"_s), qPrintable(where));
                    const QString translation = words.readElementText();
                    QVERIFY2(!translation.trimmed().isEmpty(), qPrintable(where));
                    for (int i = 1; i < 5; ++i)
                        QVERIFY2(source.contains(u'%' + QString::number(i)) == translation.contains(u'%' + QString::number(i)), qPrintable(where));
                    ++count;
                }
            }
            QVERIFY2(count > 1000, qPrintable(name));
        }
        // Each has a name of its own to be chosen by.
        QSet<QString> names;
        const QVariantList all = Languages::all();
        for (const QVariant &one : all)
            names.insert(one.toMap().value(u"text"_s).toString());
        QCOMPARE(names.size(), files.size() + 2); // and English, and the one of the system
        QVERIFY(names.contains(u"Українська"_s));
    }

    void everythingSpeaksUkrainian()
    {
        cleanup();
        Languages::use(u"uk"_s);
        const auto back = qScopeGuard([] { Languages::use(u"en"_s); });
        init();
        QCOMPARE(m_window->findChild<QObject *>(u"settings"_s)->property("title").toString(), u"Налаштування"_s);
        m_demo->list()->selection()->click(2, false, false);
        QTest::qWait(300);
        shot(u"uk-main"_s);
        for (const QString &name : {u"settings"_s, u"journal"_s, u"takingOver"_s, u"finishing"_s, u"password"_s, u"adding"_s, u"makeWindow"_s, u"watchWindow"_s, u"limitsWindow"_s})
        {
            QObject *dialog = m_window->findChild<QObject *>(name);
            QVERIFY2(dialog, qPrintable(name));
            QMetaObject::invokeMethod(dialog, "open");
            QTRY_VERIFY(dialog->property("opened").toBool());
            QTest::qWait(150);
            shot(u"uk-"_s + name);
            QMetaObject::invokeMethod(dialog, "close");
            QTRY_VERIFY(!dialog->property("visible").toBool());
        }
        for (const QString &view : {u"viewFeeds"_s, u"viewSearch"_s})
        {
            QMetaObject::invokeMethod(find(view), "click");
            QTest::qWait(200);
            shot(u"uk-"_s + view);
        }
    }

    /** What a screen reader could not name. */
    void everythingFits_data()
    {
        QTest::addColumn<QString>("look");
        QTest::addColumn<QString>("scheme");
        QTest::addColumn<QString>("language");
        QTest::addColumn<QSize>("size");
        // All the others take long: named here when their words have changed, as "fr,ja".
        const QByteArrayList languages = qEnvironmentVariable("TORRENT_QUICK_LANGUAGES", u"en,uk"_s).toLatin1().split(',');
        for (const auto *look : {"fluent", "mac", "plain"})
        {
            for (const auto *scheme : {"dark", "light"})
            {
                // The colours change nothing of the places; both are for looking at by eye.
                if (scheme == "light"_L1 && !qEnvironmentVariableIsSet("TORRENT_QUICK_SHOTS"))
                    continue;
                for (const QByteArray &language : languages)
                {
                    for (const QSize size : {QSize(1100, 700), QSize(640, 400)})
                        QTest::addRow("%s-%s-%s-%d", look, scheme, language.constData(), size.width()) << QString::fromLatin1(look) << QString::fromLatin1(scheme) << QString::fromLatin1(language) << size;
                }
            }
        }
    }
    /** Every window in every look and language, also as small as it gets: no words cut off, nothing beside the window, nothing too pale to read. */
    void everythingFits()
    {
        QFETCH(QString, look);
        QFETCH(QString, scheme);
        QFETCH(QString, language);
        QFETCH(QSize, size);
        cleanup();
        m_look = look;
        m_scheme = scheme;
        Languages::use(language);
        const auto back = qScopeGuard([this] { m_look = u"fluent"_s; m_scheme = u"dark"_s; Languages::use(u"en"_s); });
        init();
        m_window->resize(size);
        for (const QString &fact : {u"ownAddress"_s, u"freeSpace"_s})
            m_memory->setValue(fact, true);
        m_demo->setPaused(true);
        m_demo->list()->selection()->click(2, false, false);
        QTest::qWait(150);

        QStringList wrong;
        const auto check = [&](const QString &where)
        {
            const QString folder = qEnvironmentVariable("TORRENT_QUICK_SHOTS");
            if (!folder.isEmpty())
                m_window->grabWindow().save(folder + u"/%1-%2-%3-%4-%5.png"_s.arg(where, look, scheme, language).arg(size.width()));
            QList<QQuickItem *> open {m_window->contentItem()};
            QList<std::pair<QRectF, QQuickItem *>> ticks; // with the popup they stand in
            QList<std::tuple<QRectF, QQuickItem *, QString>> texts;
            const auto layerOf = [](QQuickItem *item)
            {
                while (item && !item->inherits("QQuickPopupItem"))
                    item = item->parentItem();
                return item;
            };
            const auto nothingTouches = qScopeGuard([&]
            {
                for (const auto &[one, layer] : std::as_const(ticks))
                {
                    if (std::ranges::any_of(ticks, [&](const auto &other) { return other.second == layer && other.first != one && other.first.intersects(one.adjusted(-3, -3, 3, 3)); }))
                    {
                        wrong.append(u"%1: the tick at %2,%3 touches another"_s.arg(where).arg(one.x()).arg(one.y()));
                        break;
                    }
                }
                for (qsizetype i = 0; i < texts.size(); ++i)
                {
                    for (qsizetype j = i + 1; j < texts.size(); ++j)
                    {
                        const auto &[one, layer, text] = texts.at(i);
                        const auto &[other, otherLayer, otherText] = texts.at(j);
                        const QRectF both = one & other;
                        if (layer == otherLayer && both.width() > 2 && both.height() > 4)
                            wrong.append(u"%1: \"%2\" and \"%3\" lie over each other"_s.arg(where, text.left(40), otherText.left(40)));
                    }
                }
            });
            while (!open.isEmpty())
            {
                QQuickItem *item = open.takeFirst();
                if (!item->isVisible() || item->opacity() < 0.05)
                    continue;
                open.append(item->childItems());
                if (QByteArrayView(item->metaObject()->className()).startsWith("Tick_"))
                    ticks.append({item->mapRectToScene(QRectF(0, 0, item->width(), item->height())), layerOf(item)});
                if (item->inherits("QQuickAbstractButton") || item->inherits("QQuickTextField"))
                {
                    // It is in the way of nobody and can be reached: whole inside of all that cuts, unless that scrolls.
                    const QRectF place = item->mapRectToScene(QRectF(0, 0, item->width(), item->height()));
                    QRectF room {0, 0, qreal(size.width()), qreal(size.height())};
                    bool scrolls = false;
                    bool title = false; // of a table that can be moved sideways
                    for (QQuickItem *over = item->parentItem(); over; over = over->parentItem())
                    {
                        title = title || QByteArrayView(over->metaObject()->className()).startsWith("InfoTable");
                        if (over->inherits("QQuickFlickable") && over->property("contentHeight").toReal() > over->height() + 1)
                            scrolls = true;
                        if (over->clip() || over->inherits("QQuickPopupItem"))
                            room &= over->mapRectToScene(QRectF(0, 0, over->width(), over->height()));
                    }
                    if (!title && (place.left() < room.left() - 1 || place.right() > room.right() + 1 || (!scrolls && (place.top() < room.top() - 1 || place.bottom() > room.bottom() + 1))))
                        wrong.append(u"%1: the button or field \"%2\" is cut: %3 to %4 in %5 to %6"_s.arg(where, item->property("text").toString() + item->objectName()).arg(place.left()).arg(place.right()).arg(room.left()).arg(room.right()));
                }
                const QString text = item->inherits("QQuickText") ? item->property("text").toString() : QString();
                if (!text.trimmed().isEmpty() && item->width() < 30 && item->implicitWidth() > item->width() + 2)
                    wrong.append(u"%1: \"%2\" has no room"_s.arg(where, text.left(70)));
                if (text.trimmed().isEmpty() || item->width() <= 0)
                    continue;
                {
                    // The ink itself, as far as it can be seen
                    const qreal ink = std::min(item->property("contentWidth").toReal(), item->width());
                    const qreal high = std::min(item->property("contentHeight").toReal(), item->height());
                    const int across = item->property("effectiveHorizontalAlignment").toInt();
                    const int down = item->property("verticalAlignment").toInt();
                    const qreal left = across == Qt::AlignRight ? item->width() - ink : across == Qt::AlignHCenter ? (item->width() - ink) / 2 : 0;
                    const qreal top = down == Qt::AlignBottom ? item->height() - high : down == Qt::AlignVCenter ? (item->height() - high) / 2 : 0;
                    QRectF place = item->mapRectToScene(QRectF(left, top, ink, high));
                    for (QQuickItem *over = item->parentItem(); over; over = over->parentItem())
                    {
                        if (over->clip())
                            place &= over->mapRectToScene(QRectF(0, 0, over->width(), over->height()));
                    }
                    if (!place.isEmpty())
                        texts.append({place, layerOf(item), text});
                }
                // What scrolls may be cut by its edge, and lists shorten long names; but words of the program have to be read whole.
                QRectF seen = item->mapRectToScene(QRectF(0, 0, item->width(), item->height()));
                bool scrolls = false;
                bool listed = false;
                bool entry = false; // of a menu, which is a list too
                for (QQuickItem *over = item->parentItem(); over; over = over->parentItem())
                {
                    scrolls = scrolls || over->inherits("QQuickFlickable") || over->clip();
                    listed = listed || over->inherits("QQuickListView") || over->inherits("QQuickTableView");
                    entry = entry || over->inherits("QQuickMenuItem");
                }
                listed = listed && !entry;
                const auto say = [&](const QString &what) { wrong.append(u"%1: \"%2\" %3"_s.arg(where, text.left(70), what)); };
                listed = listed || text.contains(name(2)); // names of torrents are as long as they are
                if (!listed && item->property("truncated").toBool())
                    say(u"is cut to %1"_s.arg(item->width()));
                if (!listed && !item->property("truncated").toBool() && item->property("contentWidth").toReal() > item->width() + 1.5)
                    say(u"is %1 wide in %2"_s.arg(item->property("contentWidth").toReal()).arg(item->width()));
                if (!scrolls && !QRectF(-1, -1, size.width() + 2, size.height() + 2).contains(seen))
                    say(u"lies outside: %1,%2 %3x%4"_s.arg(seen.x()).arg(seen.y()).arg(seen.width()).arg(seen.height()));
            }
        };
        check(u"main"_s);
        for (const QString &page : {u"trackers"_s, u"peers"_s, u"webSeeds"_s, u"speed"_s, u"files"_s, u"about"_s})
        {
            find<QObject>(u"details"_s)->setProperty("page", page);
            QTest::qWait(100);
            check(page);
        }
        for (const QString &one : {u"viewFeeds"_s, u"viewSearch"_s})
            QVERIFY(find(one));
        for (const QString &name : {u"settings"_s, u"journal"_s, u"takingOver"_s, u"finishing"_s, u"password"_s, u"adding"_s, u"makeWindow"_s, u"watchWindow"_s, u"limitsWindow"_s, u"categoryDialog"_s, u"rulesWindow"_s, u"keysWindow"_s, u"statistics"_s, u"program"_s, u"sure"_s, u"addWindow"_s, u"feedDialog"_s})
        {
            QObject *dialog = m_window->findChild<QObject *>(name);
            QVERIFY2(dialog, qPrintable(name));
            if (name == u"finishing")
                QMetaObject::invokeMethod(dialog, "ask", Q_ARG(QString, u"hibernate"_s));
            else
                QMetaObject::invokeMethod(dialog, "open");
            QTRY_VERIFY(dialog->property("opened").toBool());
            QTest::qWait(60);
            const auto *body = qobject_cast<QQuickItem *>(dialog->property("contentItem").value<QObject *>());
            QTRY_VERIFY(body->height() > 0); // a slow machine takes its time to put things in their places
            const QRectF place = body->mapRectToScene(QRectF(0, 0, body->width(), body->height()));
            if (!QRectF(0, 0, size.width(), size.height()).contains(place))
                wrong.append(u"%1 is larger than the window: %2,%3 %4x%5"_s.arg(name).arg(place.x()).arg(place.y()).arg(place.width()).arg(place.height()));
            if (name == u"settings")
            {
                const int pages = dialog->property("pages").toList().size();
                for (int page = 0; page < pages; ++page)
                {
                    dialog->setProperty("page", page);
                    QTest::qWait(60);
                    check(u"settings%1"_s.arg(page));
                }
            }
            check(name);
            QMetaObject::invokeMethod(dialog, "close");
            QTRY_VERIFY(!dialog->property("visible").toBool());
        }
        for (const QString &name : {u"moreMenu"_s, u"torrentMenu"_s, u"groupMenu"_s, u"articleMenu"_s, u"feedMenu"_s, u"foundMenu"_s})
        {
            QObject *menu = m_window->findChild<QObject *>(name);
            QVERIFY2(menu, qPrintable(name));
            QMetaObject::invokeMethod(menu, "open");
            QTest::qWait(60);
            check(name);
            QMetaObject::invokeMethod(menu, "close");
            QTRY_VERIFY(!menu->property("visible").toBool());
        }
        for (const QString &view : {u"viewFeeds"_s, u"viewSearch"_s})
        {
            QMetaObject::invokeMethod(find(view), "click");
            QTest::qWait(100);
            check(view);
            // With something in it
            if (view == u"viewFeeds")
            {
                QObject *articles = find(u"articles"_s);
                articles->setProperty("chosen", QStringList {articles->property("lines").toList().at(2).toMap().value(u"id"_s).toString()});
            }
            else
            {
                m_demo->finder()->start(u"debian"_s, u"all"_s, {u"all"_s});
                m_demo->finder()->start(u"a much longer search for something else"_s, u"all"_s, {u"all"_s});
            }
            QTest::qWait(400);
            check(view + u"-full"_s);
        }
        wrong.removeDuplicates();
        QVERIFY2(wrong.isEmpty(), qPrintable(u'\n' + wrong.join(u'\n')));
    }

    void everythingHasAName()
    {
        QStringList nameless;
        const auto look = [&](const QString &where)
        {
            QList<QAccessibleInterface *> open {QAccessible::queryAccessibleInterface(m_window)};
            QSet<QAccessibleInterface *> seen;
            while (!open.isEmpty())
            {
                QAccessibleInterface *one = open.takeLast();
                if (!one || seen.contains(one))
                    continue;
                seen.insert(one);
                for (int i = 0; i < one->childCount(); ++i)
                    open.append(one->child(i));
                const QAccessible::State state = one->state();
                const bool used = QList {QAccessible::Button, QAccessible::CheckBox, QAccessible::EditableText, QAccessible::ComboBox, QAccessible::SpinBox, QAccessible::PageTab, QAccessible::RadioButton, QAccessible::MenuItem, QAccessible::Link}.contains(one->role());
                if (used && !state.invisible && one->text(QAccessible::Name).trimmed().isEmpty() && !saidOtherwise(one))
                    nameless.append(where + u": "_s + QString::fromLatin1(one->object() ? one->object()->metaObject()->className() : "?") + u" "_s + (one->object() ? one->object()->objectName() : QString())
                        + u" in "_s + (one->object() && one->object()->parent() ? QString::fromLatin1(one->object()->parent()->metaObject()->className()) : QString()) + u" named "_s + (one->object() ? QQmlProperty(one->object(), u"Accessible.name"_s, qmlContext(one->object())).read().toString() : QString()) + (state.passwordEdit ? u" password"_s : QString()));
            }
            QVERIFY2(seen.size() > 30, qPrintable(where + u": %1"_s.arg(seen.size())));
        };
        QAccessible::setActive(true); // as when a screen reader runs; only then buttons tell their text
        const auto off = qScopeGuard([] { QAccessible::setActive(false); });
        m_demo->list()->selection()->click(0, false, false);
        QTest::qWait(200);
        look(u"main"_s);
        for (const QString &name : {u"settings"_s, u"journal"_s, u"takingOver"_s, u"password"_s, u"adding"_s, u"makeWindow"_s, u"watchWindow"_s, u"limitsWindow"_s, u"categoryDialog"_s, u"rulesWindow"_s})
        {
            QObject *dialog = m_window->findChild<QObject *>(name);
            QMetaObject::invokeMethod(dialog, "open");
            QTRY_VERIFY(dialog->property("opened").toBool());
            QTest::qWait(100);
            look(name);
            QMetaObject::invokeMethod(dialog, "close");
            QTRY_VERIFY(!dialog->property("visible").toBool());
        }
        for (const QString &view : {u"viewFeeds"_s, u"viewSearch"_s})
        {
            QMetaObject::invokeMethod(find(view), "click");
            QTest::qWait(150);
            look(view);
        }
        nameless.removeDuplicates();
        QVERIFY2(nameless.isEmpty(), qPrintable(nameless.join(u'\n')));
    }

    void fromRightToLeft()
    {
        cleanup();
        Languages::use(u"ar"_s);
        const auto back = qScopeGuard([] { Languages::use(u"en"_s); });
        init();
        m_window->resize(1100, 700);
        TorrentModel *torrents = m_demo->list()->torrents();
        QObject *table = m_window->findChild<QObject *>(u"torrents"_s);
        const auto rest = [this] { return m_table->property("contentWidth").toReal() - m_table->width() - m_table->property("contentX").toReal(); };
        const auto fromRight = [this](const int x) { return title(int(m_header->width()) - x); };
        const auto drag = [this](const QPoint from, const int by)
        {
            QTest::mousePress(m_window, Qt::LeftButton, {}, from);
            for (int step = 1; step <= 10; ++step)
            {
                QTest::mouseMove(m_window, from + QPoint(by * step / 10, 0));
                QTest::qWait(10);
            }
            QTest::mouseRelease(m_window, Qt::LeftButton, {}, from + QPoint(by, 0));
        };
        const int last = int(torrents->columnOrder().size()) - 1;
        QCOMPARE(torrents->columnOrder().last(), 0); // the names
        QTRY_VERIFY(std::abs(rest()) < 1);
        const int names = columnWidth(last);
        QCOMPARE(names, 300);
        QTest::mouseClick(m_window, Qt::LeftButton, {}, fromRight(names + 40));
        QTRY_COMPARE(torrents->orderColumn(), 1);

        // The edge between two titles belongs to the one at its right, and that grows to the left.
        drag(fromRight(names - 3), -50);
        QTRY_COMPARE(columnWidth(last), names + 50);
        QTRY_VERIFY(std::abs(rest()) < 1);
        QCOMPARE(torrents->orderColumn(), 1);
        shot(u"right-to-left"_s);

        // The sizes come before the names, and are kept so whichever way the window goes.
        drag(fromRight(names + 50 + 40), 200);
        QTRY_COMPARE(torrents->columnOrder().last(), 1);
        QCOMPARE(torrents->orderColumn(), 1);
        QVariant kept;
        QMetaObject::invokeMethod(table, "layout", Q_RETURN_ARG(QVariant, kept));
        const QVariantList order = (kept.typeId() == qMetaTypeId<QJSValue>() ? kept.value<QJSValue>().toVariant() : kept).toMap()[u"order"_s].toList();
        QCOMPARE(order.value(0).toInt(), 1);
        QCOMPARE(order.value(1).toInt(), 0);
        QMetaObject::invokeMethod(table, "setLayout", Q_ARG(QVariant, kept));
        QCOMPARE(torrents->columnOrder().last(), 1);

        // The arrow to the left goes on in the line.
        m_header->forceActiveFocus(Qt::TabFocusReason);
        QTest::keyClick(m_window, Qt::Key_Home);
        QTRY_COMPARE(m_header->property("at").toInt(), last);
        QTest::keyClick(m_window, Qt::Key_Left);
        QCOMPARE(m_header->property("at").toInt(), last - 1);
        QTest::keyClick(m_window, Qt::Key_End);
        QVERIFY(m_header->property("at").toInt() < last - 5);
        QTRY_VERIFY(rest() > 10);
        QTest::keyClick(m_window, Qt::Key_Home);
        QCOMPARE(m_header->property("at").toInt(), last);
        QTRY_VERIFY(std::abs(rest()) < 1);

        // With room for more columns than there are, they still begin at the right.
        for (int column = 2; column < 12; ++column)
            QMetaObject::invokeMethod(table, "setHidden", Q_ARG(int, column), Q_ARG(bool, true));
        QTRY_VERIFY(m_table->property("contentX").toReal() < -10);
        QTRY_VERIFY(std::abs(rest()) < 1);
        shot(u"right-to-left-few"_s);
        QTest::mouseClick(m_window, Qt::LeftButton, {}, fromRight(200));
        QTRY_COMPARE(torrents->orderColumn(), 0);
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

    void theMenuOfATorrent()
    {
        click(2);
        click(4, Qt::ShiftModifier);
        click(3, {}, Qt::RightButton);
        shot(u"torrent-menu"_s);
        choose(u"torrentMenu"_s, u"Category"_s);
        choose(u"categoryMenu"_s, u"Films"_s);
        for (const int row : {2, 3, 4})
            QTRY_COMPARE(m_demo->list()->torrents()->at(row).category, u"Films"_s);

        // One of three has the tag: the first click gives it to all, the second takes it from all.
        m_demo->list()->selection()->click(2, false, false);
        m_demo->list()->setTag(u"new"_s, true);
        m_demo->list()->selection()->click(4, false, true);
        QCOMPARE(m_demo->list()->optionsOfSelected()[u"tags"_s].toMap()[u"new"_s].toInt(), 1);
        for (const bool on : {true, false})
        {
            QTest::qWait(250);
            click(3, {}, Qt::RightButton);
            choose(u"torrentMenu"_s, u"Tags"_s);
            if (on)
                shot(u"tag-menu"_s);
            choose(u"tagMenu"_s, u"new"_s);
            for (const int row : {2, 3, 4})
                QTRY_COMPARE(m_demo->list()->torrents()->at(row).tags.contains(u"new"_s), on);
        }
    }

    void renaming()
    {
        click(3);
        QTest::keyClick(m_window, Qt::Key_F2);
        QObject *dialog = m_window->findChild<QObject *>(u"naming"_s);
        QTRY_VERIFY(dialog->property("opened").toBool());
        QCOMPARE(dialog->findChild<QObject *>(u"name"_s)->property("text").toString(), name(3));
        for (const char key : {'n', 'e', 'w'})
            QTest::keyClick(m_window, key);
        QTest::keyClick(m_window, Qt::Key_Return);
        QTRY_COMPARE(name(3), u"new"_s);
        QTRY_VERIFY(!dialog->property("visible").toBool());
    }

    void categoriesAndTagsFilterTheList()
    {
        TorrentModel &list = *m_demo->list()->torrents();
        QTRY_VERIFY(filter(u"Films"_s));
        shot(u"groups"_s);
        const int films = filter(u"Films"_s)->property("number").toInt();
        QVERIFY(films > 0 && films < 500);
        press(filter(u"Films"_s));
        QTRY_COMPARE(list.rowCount(), films);
        for (int row = 0; row < list.rowCount(); ++row)
            QCOMPARE(list.at(row).category, u"Films"_s);
        press(filter(u"keep"_s));
        QTRY_VERIFY(list.rowCount() < films && list.rowCount() > 0);
        for (int row = 0; row < list.rowCount(); ++row)
            QVERIFY(list.at(row).category == u"Films" && list.at(row).tags.contains(u"keep"_s));
        press(filter(u"keep"_s));
        QTRY_COMPARE(list.rowCount(), films);

        // With the category goes the filter by it.
        press(filter(u"Films"_s), Qt::RightButton);
        choose(u"groupMenu"_s, u"Remove"_s);
        QObject *question = m_window->findChild<QObject *>(u"question"_s);
        QTRY_VERIFY(question->property("opened").toBool());
        QVERIFY(list.rowCount() < 500);
        QMetaObject::invokeMethod(question, "accept_");
        QTRY_COMPARE(list.rowCount(), 500);
        QTRY_VERIFY(!filter(u"Films"_s));

        press(filter(u"No category"_s));
        QTRY_VERIFY(list.rowCount() >= films && list.rowCount() < 500);
        QTest::qWait(250);
        press(filter(u"Books"_s), Qt::RightButton);
        choose(u"groupMenu"_s, u"New category…"_s);
        QObject *dialog = find(u"categoryDialog"_s);
        QTRY_VERIFY(dialog->property("opened").toBool());
        shot(u"new-category"_s);
        QTest::keyClick(m_window, 'z');
        QTest::keyClick(m_window, Qt::Key_Return);
        QTRY_VERIFY(filter(u"z"_s));
    }

    void columnsWorkInAnEmptyList()
    {
        m_demo->list()->torrents()->setSearch(u"nothing is called so"_s);
        QTRY_COMPARE(m_table->property("rows").toInt(), 0);
        QMetaObject::invokeMethod(m_window->findChild<QObject *>(u"torrents"_s), "setHidden", Q_ARG(int, 1), Q_ARG(bool, true));
        shot(u"empty"_s);
        m_demo->list()->torrents()->setSearch({});
        QTRY_VERIFY(columnWidth(0) > 0);
        QVERIFY(columnWidth(1) <= 0);
    }

    void torrentsAreAddedAfterColumnsMoved()
    {
        QMetaObject::invokeMethod(m_window->findChild<QObject *>(u"torrents"_s), "moveColumn", Q_ARG(int, 3), Q_ARG(int, 1));
        QTRY_COMPARE(columnWidth(1), 110);
        // What stands in the cells, not only what the model says.
        const auto cellsAreRight = [this]
        {
            const TorrentModel &model = *m_demo->list()->torrents();
            int seen = 0;
            for (int row = 0; row < 10; ++row)
                for (int place = 0; place < 8; ++place)
                {
                    QQuickItem *cell = nullptr;
                    QMetaObject::invokeMethod(m_table, "itemAtCell", Q_RETURN_ARG(QQuickItem *, cell), Q_ARG(QPoint, QPoint(place, row)));
                    if (!cell)
                        continue;
                    ++seen;
                    if (cell->property("display").toString() != model.index(row, place).data().toString())
                    {
                        return false;
                    }
                }
            return seen >= 60;
        };
        QVERIFY(cellsAreRight());
        m_demo->adding()->add(u"magnet:?one"_s);
        QTRY_COMPARE(m_table->property("rows").toInt(), 501);
        QTRY_VERIFY(cellsAreRight());
        shot(u"moved"_s);
        m_table->setProperty("contentY", 100'000.0);
        QTest::qWait(100);
        m_demo->list()->selection()->all();
        m_demo->list()->removeSelected(false);
        QTRY_COMPARE(m_table->property("rows").toInt(), 0);
        m_demo->adding()->add(u"magnet:?two"_s);
        QTRY_COMPARE(m_table->property("rows").toInt(), 1);
        QTRY_COMPARE(columnWidth(1), 110);
    }

    void theLayoutComesBack()
    {
        QObject *torrents = m_window->findChild<QObject *>(u"torrents"_s);
        QMetaObject::invokeMethod(torrents, "moveColumn", Q_ARG(int, 3), Q_ARG(int, 1));
        QMetaObject::invokeMethod(torrents, "setHidden", Q_ARG(int, 2), Q_ARG(bool, true));
        QMetaObject::invokeMethod(torrents, "setHidden", Q_ARG(int, 9), Q_ARG(bool, false));
        m_table->setProperty("contentX", 0);
        m_demo->list()->torrents()->orderBy(TorrentModel::Size);
        m_demo->list()->torrents()->orderBy(TorrentModel::Size);
        const bool descending = m_demo->list()->torrents()->descending();
        m_window->resize(1000, 600);
        QTRY_COMPARE(m_window->contentItem()->width(), 1000);
        const auto widths = [this]
        {
            QList<int> all;
            for (int place = 0; place < 12; ++place)
                all.append(columnWidth(place));
            return all;
        };
        QTest::qWait(100);
        const QList<int> before = widths();
        const QList<int> order = m_demo->list()->torrents()->columnOrder();

        // Hidden beside the clock, not closed.
        m_window->setProperty("canHide", true);
        m_window->close();
        QVERIFY(!m_window->isVisible());
        m_engine.reset();
        m_demo = std::make_unique<Demo>(500);
        openWindow();
        QCOMPARE(m_window->size(), QSize(1000, 600));
        torrents = m_window->findChild<QObject *>(u"torrents"_s);
        QCOMPARE(m_demo->list()->torrents()->columnOrder(), order);
        QTRY_COMPARE(widths(), before);
        // And later changes still find their columns.
        QMetaObject::invokeMethod(torrents, "setHidden", Q_ARG(int, 2), Q_ARG(bool, false));
        QMetaObject::invokeMethod(torrents, "setHidden", Q_ARG(int, 1), Q_ARG(bool, true));
        QTRY_COMPARE(columnWidth(3), 130);
        QTRY_VERIFY(columnWidth(2) <= 0);
        QCOMPARE(columnWidth(1), 110);
        QCOMPARE(m_demo->list()->torrents()->orderColumn(), int(TorrentModel::Size));
        QCOMPARE(m_demo->list()->torrents()->descending(), descending);
        shot(u"layout"_s);
    }

    void memoryLastsInAFile()
    {
        QTemporaryDir folder;
        const QString file = folder.filePath(u"window.ini"_s);
        const QVariantMap place {{u"x"_s, 5}, {u"maximized"_s, true}, {u"list"_s, QVariantList {1, 2.5}}};
        {
            Memory memory {file};
            QCOMPARE(memory.value(u"off"_s, true), true);
            memory.setValue(u"off"_s, false);
            memory.setValue(u"place"_s, place);
        }
        const Memory memory {file};
        QCOMPARE(memory.value(u"off"_s, true).toBool(), false);
        QCOMPARE(QJsonValue::fromVariant(memory.value(u"place"_s)), QJsonValue::fromVariant(place));
    }

    void anotherStartHandsOver()
    {
        QTemporaryDir folder;
        const QStringList sources {u"magnet:?xt=one"_s, u"C:/з пробілом і \"лапками\".torrent"_s};
        QVERIFY(!Handover::give(folder.path(), sources)); // nobody there
        Handover running {folder.path()};
        QSignalSpy taken {&running, &Handover::taken};
        for (const QStringList &one : {sources, QStringList()})
        {
            const QVariantMap options {{u"category"_s, u"Кіно"_s}, {u"ask"_s, false}};
            auto given = std::async(std::launch::async, [&] { return Handover::give(folder.path(), one, options); });
            QTRY_COMPARE(taken.count(), 1);
            QCOMPARE(taken.first().at(1).toMap(), options);
            QCOMPARE(taken.takeFirst().first().toStringList(), one);
            QVERIFY(given.get());
        }
        QTemporaryDir other;
        QVERIFY(!Handover::give(other.path(), sources));
    }

    // The rules that the real engine keeps too: see both.h
    void bothAdd() { Demo demo {0}; Both::adding(demo, pretended()); }
    void bothChangeTheSelected() { Demo demo {0}; Both::selected(demo, pretended()); }
    void bothTellOfTheCurrent() { Demo demo {0}; Both::current(demo, pretended()); }
    void bothKeepTheSession() { Demo demo {0}; Both::session(demo); }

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
