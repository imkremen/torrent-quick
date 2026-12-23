#include <fstream>

#include <QProcess>
#include <QSettings>
#include <QSignalSpy>
#include <QTcpServer>
#include <QTemporaryDir>
#include <QtTest>

#include <libtorrent/create_torrent.hpp>
#include <libtorrent/magnet_uri.hpp>
#include <libtorrent/session.hpp>
#include <libtorrent/torrent_info.hpp>

#include "base/bittorrent/session.h"
#include "qbtengine.h"

using namespace Qt::Literals;

namespace
{
    const QByteArray content = []
    {
        QByteArray bytes;
        for (qint64 i = 0; i < 300'000; ++i)
            bytes += QByteArray::number(i * 7919);
        return bytes;
    }();

    void hashPieces(lt::create_torrent &torrent, const std::string &folder)
    {
        lt::set_piece_hashes(torrent, folder);
#ifdef Q_OS_WIN
        // libtorrent 2.1.3 leaves threads behind that still use what it has freed; let them end before memory is used again.
        QTest::qSleep(1500);
#endif
    }

    void write(const QString &path, const QByteArray &data)
    {
        QFile file {path};
        QVERIFY(file.open(QIODevice::WriteOnly) && file.write(data) == data.size());
    }
}

/**
 * Downloads for real, from a second client in the same process that speaks plain libtorrent.
 * All of it stays inside this computer: only 127.0.0.1 is listened to, and nothing is asked of trackers or DHT.
 */
class TestEngine final : public QObject
{
    Q_OBJECT

    QTemporaryDir m_dir;
    std::unique_ptr<lt::session> m_seeder;
    QString m_magnet;
    QString m_pack;
    QString m_profile;
    QString m_downloads;

    std::unique_ptr<QbtEngine> start()
    {
        auto engine = std::make_unique<QbtEngine>(m_profile);
        if (!engine->ready())
            QSignalSpy(engine.get(), &Engine::readyChanged).wait(10'000);
        return engine;
    }
    static Torrent::State state(QbtEngine &engine, const int row = 0) { return engine.torrents()->at(row).state; }

private slots:
    void initTestCase()
    {
        QCoreApplication::setApplicationName(u"torrent-quick-test"_s);
        QVERIFY(m_dir.isValid());
        m_profile = m_dir.filePath(u"profile"_s);
        m_downloads = m_dir.filePath(u"downloads"_s);
        const QString seeds = m_dir.filePath(u"seeds"_s);
        QVERIFY(QDir().mkpath(seeds) && QDir().mkpath(m_downloads));
        write(seeds + u"/sample.bin"_s, content);

        int port = 0;
        {
            QTcpServer finder;
            QVERIFY(finder.listen(QHostAddress::LocalHost));
            port = finder.serverPort();
        }
        lt::file_storage files;
        lt::add_files(files, QString(seeds + u"/sample.bin"_s).toStdString());
        lt::create_torrent torrent {files};
        hashPieces(torrent, seeds.toStdString());
        std::vector<char> packed;
        lt::bencode(std::back_inserter(packed), torrent.generate());
        write(m_dir.filePath(u"sample.torrent"_s), QByteArray(packed.data(), qsizetype(packed.size())));

        lt::settings_pack pack;
        pack.set_str(lt::settings_pack::listen_interfaces, "127.0.0.1:" + std::to_string(port));
        for (const int one : {lt::settings_pack::enable_dht, lt::settings_pack::enable_lsd, lt::settings_pack::enable_upnp, lt::settings_pack::enable_natpmp})
            pack.set_bool(one, false);
        m_seeder = std::make_unique<lt::session>(pack);
        lt::add_torrent_params params;
        params.ti = std::make_shared<lt::torrent_info>(packed.data(), int(packed.size()));
        params.save_path = seeds.toStdString();
        m_seeder->add_torrent(params);

        // Two files, one of them in a folder; the pieces are small, so that files hardly share any.
        QVERIFY(QDir().mkpath(seeds + u"/pack/more"_s));
        write(seeds + u"/pack/wanted.bin"_s, content);
        write(seeds + u"/pack/more/skipped.bin"_s, content.right(content.size() / 2));
        lt::file_storage two;
        lt::add_files(two, QString(seeds + u"/pack"_s).toStdString());
        lt::create_torrent pack2 {two, 16 * 1024};
        hashPieces(pack2, seeds.toStdString());
        packed.clear();
        lt::bencode(std::back_inserter(packed), pack2.generate());
        lt::add_torrent_params params2;
        params2.ti = std::make_shared<lt::torrent_info>(packed.data(), int(packed.size()));
        params2.save_path = seeds.toStdString();
        m_seeder->add_torrent(params2);
        m_pack = QString::fromStdString(lt::make_magnet_uri(*params2.ti)) + u"&x.pe=127.0.0.1:%1"_s.arg(port);

        m_magnet = QString::fromStdString(lt::make_magnet_uri(*params.ti)) + u"&x.pe=127.0.0.1:%1"_s.arg(port);

        const QString config = m_profile + u"/torrent-quick-test/config"_s;
        QVERIFY(QDir().mkpath(config));
#if defined(Q_OS_WIN) || defined(Q_OS_MACOS)
        const QString ending = u".ini"_s;
#else
        const QString ending = u".conf"_s;
#endif
        QSettings settings {config + u"/qBittorrent"_s + ending, QSettings::IniFormat};
        const QString session = u"BitTorrent/Session/"_s;
        settings.setValue(session + u"InterfaceAddress"_s, u"127.0.0.1"_s);
        settings.setValue(session + u"DefaultSavePath"_s, m_downloads);
        for (const auto *off : {"DHTEnabled", "PeXEnabled", "LSDEnabled"})
            settings.setValue(session + QLatin1StringView(off), false);
        settings.setValue(u"Network/PortForwardingEnabled"_s, false);
    }

    void wrongLinksAreTold()
    {
        const auto engine = start();
        QVERIFY(engine->ready());
        // Before anything is added: the settings above must have been read, or the test would go out into the network.
        QCOMPARE(BitTorrent::Session::instance()->networkInterfaceAddress(), u"127.0.0.1"_s);
        QVERIFY(!BitTorrent::Session::instance()->isDHTEnabled());
        QSignalSpy failed {engine.get(), &Engine::failed};
        engine->add(u"/no/such/file.torrent"_s);
        QTRY_COMPARE(failed.count(), 1);
        engine->add(u"magnet:?xt=nonsense"_s);
        QTRY_COMPARE(failed.count(), 2);
        QCOMPARE(engine->torrents()->rowCount(), 0);
    }

    void onlyOneAtATime()
    {
        QLockFile other {m_profile + u"/torrent-quick-test/config/lock"_s};
        QVERIFY(other.tryLock());
        try
        {
            QbtEngine second {m_profile};
            QFAIL("a second one started");
        }
        catch (const AlreadyRunning &error)
        {
            // Both have to come to the same name for handing over.
            QCOMPARE(error.folder, m_profile + u"/torrent-quick-test/config"_s);
        }
    }

    void magnetIsDownloaded()
    {
        const auto engine = start();
        engine->add(m_magnet);
        QTRY_COMPARE(engine->torrents()->rowCount(), 1);
        QTRY_COMPARE_WITH_TIMEOUT(engine->torrents()->at(0).progress, 1.0, 75'000); // libtorrent waits 60 s when a first connection fails
        QTRY_COMPARE(engine->torrents()->at(0).name, u"sample.bin"_s);
        QCOMPARE(engine->torrents()->at(0).size, content.size());
        QTRY_COMPARE(state(*engine), Torrent::State::Seeding);
        QFile file {m_downloads + u"/sample.bin"_s};
        QTRY_VERIFY(file.exists());
        QVERIFY(file.open(QIODevice::ReadOnly));
        QVERIFY(file.readAll() == content);

        engine->selection()->click(0, false, false);
        QVERIFY(engine->details(0).value(u"fields"_s).toList().size() > 11);
        engine->stopSelected();
        QTRY_COMPARE(state(*engine), Torrent::State::Completed);
        QCOMPARE(engine->counts().at(TorrentModel::Completed), 1);

        QSignalSpy failed {engine.get(), &Engine::failed};
        engine->add(m_magnet);
        QTRY_COMPARE(failed.count(), 1);
        QCOMPARE(engine->torrents()->rowCount(), 1);
    }

    void torrentsComeBackAfterAStart()
    {
        const auto engine = start();
        QTRY_COMPARE(engine->torrents()->rowCount(), 1);
        QTRY_COMPARE(state(*engine), Torrent::State::Completed);
        QCOMPARE(engine->torrents()->at(0).name, u"sample.bin"_s);
        engine->selection()->click(0, false, false);
        engine->startSelected();
        QTRY_COMPARE(state(*engine), Torrent::State::Seeding);
    }

    void categoriesTagsAndTheMenu()
    {
        const auto engine = start();
        QTRY_COMPARE(engine->torrents()->rowCount(), 1);
        const auto torrent = [&]() -> const Torrent & { return engine->torrents()->at(0); };
        engine->selection()->click(0, false, false);

        QVERIFY(!engine->putCategory(u"wrong//name"_s, {}).isEmpty());
        QVERIFY(!engine->putCategory(u"Films"_s, u"not/absolute"_s).isEmpty());
        QCOMPARE(engine->putCategory(u"Films"_s, {}), QString());
        QCOMPARE(engine->addTag(u"keep"_s), QString());
        QVERIFY(!engine->addTag(u"a,b"_s).isEmpty());
        QTRY_COMPARE(engine->categories().size(), 2);
        QTRY_COMPARE(engine->tags().size(), 2);
        engine->setCategory(u"Films"_s);
        engine->setTag(u"keep"_s, true);
        QTRY_COMPARE(torrent().category, u"Films"_s);
        QTRY_COMPARE(torrent().tags, QStringList({u"keep"_s}));
        engine->torrents()->setCategory(u"="_s);
        QCOMPARE(engine->torrents()->rowCount(), 0);
        engine->torrents()->setCategory(u"=Films"_s);
        QCOMPARE(engine->torrents()->rowCount(), 1);
        engine->torrents()->setCategory({});
        engine->selection()->click(0, false, false);

        for (const QString &name : {u"sequential"_s, u"firstLast"_s, u"superSeeding"_s})
        {
            QCOMPARE(engine->optionsOfSelected().value(name).toInt(), 0);
            engine->setOption(name, true);
            QTRY_COMPARE(engine->optionsOfSelected().value(name).toInt(), 2);
            engine->setOption(name, false);
            QTRY_COMPARE(engine->optionsOfSelected().value(name).toInt(), 0);
        }
        QCOMPARE(engine->optionsOfSelected().value(u"category"_s), u"Films"_s);

        engine->rename(u"another name"_s);
        QTRY_COMPARE(torrent().name, u"another name"_s);
        const QString saved = m_dir.filePath(u"saved"_s);
        QVERIFY(QDir().mkpath(saved));
        engine->exportTo(saved);
        engine->exportTo(saved);
        QVERIFY(QFile::exists(saved + u"/another name.torrent"_s) && QFile::exists(saved + u"/another name (1).torrent"_s));

        // There and back, with the file itself.
        const QString moved = m_dir.filePath(u"moved"_s);
        QVERIFY(QDir().mkpath(moved));
        engine->moveTo(moved);
        QTRY_VERIFY_WITH_TIMEOUT(QFile::exists(moved + u"/sample.bin"_s) && !QFile::exists(m_downloads + u"/sample.bin"_s), 10'000);
        engine->moveTo(m_downloads);
        QTRY_VERIFY_WITH_TIMEOUT(QFile::exists(m_downloads + u"/sample.bin"_s) && !QFile::exists(moved + u"/sample.bin"_s), 10'000);

        engine->act(Engine::Recheck);
        engine->act(Engine::ForceStart);
        QTRY_COMPARE_WITH_TIMEOUT(state(*engine), Torrent::State::Seeding, 20'000);

        QSignalSpy mode {engine.get(), &Engine::modeChanged};
        engine->setPaused(true);
        engine->setSlow(true);
        QTRY_VERIFY(engine->isPaused() && engine->isSlow() && mode.count() >= 2);
        engine->setPaused(false);
        engine->setSlow(false);

        engine->removeTag(u"keep"_s);
        QTRY_VERIFY(torrent().tags.isEmpty());
        engine->removeCategory(u"Films"_s);
        QTRY_COMPARE(torrent().category, QString());
        QTRY_COMPARE(engine->categories().size(), 1);
    }

    void removingKeepsOrDeletesTheFiles()
    {
        const auto engine = start();
        QTRY_COMPARE(engine->torrents()->rowCount(), 1);
        engine->selection()->all();
        engine->removeSelected(false);
        QTRY_COMPARE(engine->torrents()->rowCount(), 0);
        QTest::qWait(300);
        QVERIFY(QFile::exists(m_downloads + u"/sample.bin"_s));

        // From the file this time; what is already there is found by checking.
        engine->addFiles({QUrl::fromLocalFile(m_dir.filePath(u"sample.torrent"_s))});
        QTRY_COMPARE(engine->torrents()->rowCount(), 1);
        QTRY_COMPARE_WITH_TIMEOUT(state(*engine), Torrent::State::Seeding, 20'000);
        engine->selection()->all();
        engine->removeSelected(true);
        QTRY_COMPARE(engine->torrents()->rowCount(), 0);
        QTRY_VERIFY_WITH_TIMEOUT(!QFile::exists(m_downloads + u"/sample.bin"_s) , 10'000);
    }

    void onlyChosenFilesAreDownloaded()
    {
        const auto engine = start();
        engine->setFollowFiles(true);
        QSignalSpy choose {engine.get(), &Engine::chooseFiles};
        engine->add(m_pack, true);
        QTRY_COMPARE(choose.count(), 1);
        FileModel &files = *engine->files();
        // The list comes with the metadata, and with it the torrent stops.
        QTRY_COMPARE_WITH_TIMEOUT(int(files.files()), 2, 20'000);
        QTRY_COMPARE(state(*engine), Torrent::State::Stopped);
        QCOMPARE(files.index(0).data().toString(), u"pack"_s);
        QCOMPARE(files.index(1).data().toString(), u"more"_s);
        files.toggle(1);
        QTRY_COMPARE(files.index(1).data(FileModel::TickRole).toInt(), 0);
        QCOMPARE(files.index(0).data(FileModel::TickRole).toInt(), 1);
        files.setPriority(2, FileModel::Highest);
        QCOMPARE(files.index(2).data(FileModel::PriorityRole).toInt(), int(FileModel::Highest));

        engine->startSelected();
        QTRY_COMPARE_WITH_TIMEOUT(state(*engine), Torrent::State::Seeding, 40'000);
        QCOMPARE(engine->torrents()->at(0).size, content.size());
        QFile wanted {m_downloads + u"/pack/wanted.bin"_s};
        QTRY_VERIFY(wanted.exists());
        QVERIFY(wanted.open(QIODevice::ReadOnly));
        QVERIFY(wanted.readAll() == content);
        QVERIFY(!QFile::exists(m_downloads + u"/pack/more/skipped.bin"_s));
        QVERIFY(files.index(1).data(FileModel::ProgressRole).toDouble() < 1);
    }

    void settingsAreKept()
    {
        const QString other = m_dir.filePath(u"other"_s);
        QVERIFY(QDir().mkpath(other));
        QVariantMap wanted;
        {
            const auto engine = start();
            wanted = engine->settings();
            QCOMPARE(wanted.value(u"dht"_s), false);
            QVERIFY(!engine->change({{u"folder"_s, m_dir.filePath(u"nowhere"_s)}}).isEmpty());
            QCOMPARE(engine->settings(), wanted);
            wanted[u"folder"_s] = QDir::toNativeSeparators(other);
            wanted[u"downloadLimit"_s] = 700;
            wanted[u"uploadLimit"_s] = 90;
            wanted[u"slowDownload"_s] = 25;
            wanted[u"port"_s] = 45'678;
            wanted[u"ratio"_s] = 1.5;
            wanted[u"active"_s] = 2;
            wanted[u"pex"_s] = true;
            QCOMPARE(engine->change(wanted), QString());
            QCOMPARE(engine->settings(), wanted);
        }
        const auto engine = start();
        QCOMPARE(engine->settings(), wanted);
        // What was skipped is still skipped.
        engine->setFollowFiles(true);
        engine->selection()->all();
        QTRY_COMPARE(engine->files()->index(1).data(FileModel::TickRole).toInt(), 0);
    }
};

QTEST_GUILESS_MAIN(TestEngine)
#include "tst_engine.moc"
