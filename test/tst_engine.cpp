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
        lt::set_piece_hashes(torrent, seeds.toStdString());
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
        QVERIFY_THROWS_EXCEPTION(std::runtime_error, QbtEngine {m_profile});
    }

    void magnetIsDownloaded()
    {
        const auto engine = start();
        engine->add(m_magnet);
        QTRY_COMPARE(engine->torrents()->rowCount(), 1);
        QTRY_COMPARE_WITH_TIMEOUT(engine->torrents()->at(0).progress, 1.0, 40'000);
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
};

QTEST_GUILESS_MAIN(TestEngine)
#include "tst_engine.moc"
