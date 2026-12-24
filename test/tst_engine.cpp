#include <fstream>

#include <QDirIterator>
#include <QProcess>
#include <QSettings>
#include <QSignalSpy>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QJsonDocument>
#include <QNetworkAccessManager>
#include <QNetworkProxy>
#include <QNetworkReply>
#include <QSet>
#include <QUuid>
#include <QtTest>

#include <libtorrent/create_torrent.hpp>
#include <libtorrent/hasher.hpp>
#include <libtorrent/magnet_uri.hpp>
#include <libtorrent/session.hpp>
#include <libtorrent/torrent_info.hpp>

#include "base/bittorrent/session.h"
#include "base/bittorrent/torrent.h"
#include "base/bittorrent/trackerentrystatus.h"
#include "base/logger.h"
#include "base/settingsstorage.h"
#include "both.h"
#include "maker.h"
#include "qbtengine.h"

using namespace Qt::Literals;

namespace
{
    const QByteArray content = []
    {
        QByteArray bytes;
        for (qint64 i = 0; i < 300'000; ++i)
            bytes += QByteArray::number(i * 7919);
        return bytes.first(174 * 16 * 1024); // whole pieces, so that files in one torrent share none
    }();

    // Not lt::set_piece_hashes(): on Windows that of libtorrent 2.1.3 leaves threads behind that use what it has freed.
    void hashPieces(lt::create_torrent &torrent, const QString &folder)
    {
        QByteArray all;
        for (const lt::file_index_t one : torrent.files().file_range())
        {
            QFile file {folder + u'/' + QString::fromStdString(torrent.files().file_path(one))};
            QVERIFY(file.open(QIODevice::ReadOnly));
            all += file.readAll();
        }
        for (const lt::piece_index_t piece : torrent.piece_range())
        {
            const auto length = torrent.piece_length();
            const QByteArray part = all.mid(qsizetype(static_cast<int>(piece)) * length, length);
            torrent.set_hash(piece, lt::hasher(part.constData(), int(part.size())).final());
        }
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
        if (QbtEngine::folderOf(m_profile, {}) != engine->folder())
            qFatal("the folder is not where it is looked for before there is an engine");
        if (!engine->ready())
            QSignalSpy(engine.get(), &Engine::readyChanged).wait(10'000);
        return engine;
    }
    /** Settings that keep the engine inside this computer from its very first start on. */
    void quiet(const QString &profile) const
    {
        const QString config = profile + u"/torrent-quick-test/config"_s;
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
    static Torrent::State state(QbtEngine &engine, const int row = 0) { return engine.list()->torrents()->at(row).state; }

    Both::Sources sources() const { return {m_dir.filePath(u"sample.torrent"_s), m_dir.filePath(u"pack.torrent"_s), m_dir.filePath(u"nothing.torrent"_s)}; }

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
        lt::create_torrent torrent {files, 0, lt::create_torrent::v1_only};
        hashPieces(torrent, seeds);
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
        write(seeds + u"/pack/more/skipped.bin"_s, content.right(80 * 16 * 1024));
        lt::file_storage two;
        lt::add_files(two, QString(seeds + u"/pack"_s).toStdString());
        lt::create_torrent pack2 {two, 16 * 1024, lt::create_torrent::v1_only};
        hashPieces(pack2, seeds);
        packed.clear();
        lt::bencode(std::back_inserter(packed), pack2.generate());
        write(m_dir.filePath(u"pack.torrent"_s), QByteArray(packed.data(), qsizetype(packed.size())));
        lt::add_torrent_params params2;
        params2.ti = std::make_shared<lt::torrent_info>(packed.data(), int(packed.size()));
        params2.save_path = seeds.toStdString();
        m_seeder->add_torrent(params2);
        m_pack = QString::fromStdString(lt::make_magnet_uri(*params2.ti)) + u"&x.pe=127.0.0.1:%1"_s.arg(port);

        m_magnet = QString::fromStdString(lt::make_magnet_uri(*params.ti)) + u"&x.pe=127.0.0.1:%1"_s.arg(port);

        quiet(m_profile);
    }

    /** The first tests go on with the torrents of one another, the later ones start with nothing. */
    void init()
    {
        static bool alone = false;
        const QString name = QString::fromLatin1(QTest::currentTestFunction());
        alone = alone || name == u"onlyChosenFilesAreDownloaded";
        const QString profile = m_dir.filePath(u"profile-"_s + name);
        if (!alone || m_profile == profile)
            return;
        m_profile = profile;
        m_downloads = m_dir.filePath(u"downloads-"_s + name);
        QVERIFY(QDir().mkpath(m_downloads));
        quiet(m_profile);
    }

    void wrongLinksAreTold()
    {
        const auto engine = start();
        QVERIFY(engine->ready());
        // Before anything is added: the settings above must have been read, or the test would go out into the network.
        QCOMPARE(BitTorrent::Session::instance()->networkInterfaceAddress(), u"127.0.0.1"_s);
        QVERIFY(!BitTorrent::Session::instance()->isDHTEnabled());
        QSignalSpy failed {engine.get(), &Engine::failed};
        engine->adding()->add(u"/no/such/file.torrent"_s);
        QTRY_COMPARE(failed.count(), 1);
        engine->adding()->add(u"magnet:?xt=nonsense"_s);
        QTRY_COMPARE(failed.count(), 2);
        QCOMPARE(engine->list()->torrents()->rowCount(), 0);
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
        engine->adding()->add(m_magnet);
        QTRY_COMPARE(engine->list()->torrents()->rowCount(), 1);
        QTRY_COMPARE_WITH_TIMEOUT(engine->list()->torrents()->at(0).progress, 1.0, 75'000); // libtorrent waits 60 s when a first connection fails
        QTRY_COMPARE(engine->list()->torrents()->at(0).name, u"sample.bin"_s);
        QCOMPARE(engine->list()->torrents()->at(0).size, content.size());
        QTRY_COMPARE(state(*engine), Torrent::State::Seeding);
        QFile file {m_downloads + u"/sample.bin"_s};
        QTRY_VERIFY(file.exists());
        QVERIFY(file.open(QIODevice::ReadOnly));
        QVERIFY(file.readAll() == content);

        engine->list()->selection()->click(0, false, false);
        QVERIFY(engine->list()->details(0).value(u"fields"_s).toList().size() > 11);
        engine->list()->stopSelected();
        QTRY_COMPARE(state(*engine), Torrent::State::Completed);
        QCOMPARE(engine->list()->counts().at(TorrentModel::Completed), 1);

        QSignalSpy failed {engine.get(), &Engine::failed};
        engine->adding()->add(m_magnet);
        QTRY_COMPARE(failed.count(), 1);
        QCOMPARE(engine->list()->torrents()->rowCount(), 1);
    }

    void torrentsComeBackAfterAStart()
    {
        const auto engine = start();
        QTRY_COMPARE(engine->list()->torrents()->rowCount(), 1);
        QTRY_COMPARE(state(*engine), Torrent::State::Completed);
        QCOMPARE(engine->list()->torrents()->at(0).name, u"sample.bin"_s);
        engine->list()->selection()->click(0, false, false);
        engine->list()->startSelected();
        QTRY_COMPARE(state(*engine), Torrent::State::Seeding);
    }

    void categoriesTagsAndTheMenu()
    {
        const auto engine = start();
        QTRY_COMPARE(engine->list()->torrents()->rowCount(), 1);
        const auto torrent = [&]() -> const Torrent & { return engine->list()->torrents()->at(0); };
        engine->list()->selection()->click(0, false, false);

        QVERIFY(!engine->list()->putCategory(u"wrong//name"_s, {}).isEmpty());
        QVERIFY(!engine->list()->putCategory(u"Films"_s, {{u"folder"_s, u"not/absolute"_s}}).isEmpty());
        QCOMPARE(engine->list()->putCategory(u"Films"_s, {}), QString());
        QCOMPARE(engine->list()->addTag(u"keep"_s), QString());
        QVERIFY(!engine->list()->addTag(u"a,b"_s).isEmpty());
        QTRY_COMPARE(engine->list()->categories().size(), 2);
        QTRY_COMPARE(engine->list()->tags().size(), 2);
        engine->list()->setCategory(u"Films"_s);
        engine->list()->setTag(u"keep"_s, true);
        QTRY_COMPARE(torrent().category, u"Films"_s);
        QTRY_COMPARE(torrent().tags, QStringList({u"keep"_s}));
        engine->list()->torrents()->setCategory(u"="_s);
        QCOMPARE(engine->list()->torrents()->rowCount(), 0);
        engine->list()->torrents()->setCategory(u"=Films"_s);
        QCOMPARE(engine->list()->torrents()->rowCount(), 1);
        engine->list()->torrents()->setCategory({});
        engine->list()->selection()->click(0, false, false);

        for (const QString &name : {u"sequential"_s, u"firstLast"_s, u"superSeeding"_s})
        {
            QCOMPARE(engine->list()->optionsOfSelected().value(name).toInt(), 0);
            engine->list()->setOption(name, true);
            QTRY_COMPARE(engine->list()->optionsOfSelected().value(name).toInt(), 2);
            engine->list()->setOption(name, false);
            QTRY_COMPARE(engine->list()->optionsOfSelected().value(name).toInt(), 0);
        }
        QCOMPARE(engine->list()->optionsOfSelected().value(u"category"_s), u"Films"_s);

        engine->list()->rename(u"another name"_s);
        QTRY_COMPARE(torrent().name, u"another name"_s);
        const QString saved = m_dir.filePath(u"saved"_s);
        QVERIFY(QDir().mkpath(saved));
        engine->list()->exportTo(saved);
        engine->list()->exportTo(saved);
        QVERIFY(QFile::exists(saved + u"/another name.torrent"_s) && QFile::exists(saved + u"/another name (1).torrent"_s));

        // There and back, with the file itself.
        const QString moved = m_dir.filePath(u"moved"_s);
        QVERIFY(QDir().mkpath(moved));
        engine->list()->moveTo(moved);
        QTRY_VERIFY_WITH_TIMEOUT(QFile::exists(moved + u"/sample.bin"_s) && !QFile::exists(m_downloads + u"/sample.bin"_s), 10'000);
        QTRY_COMPARE(QDir(torrent().folder), QDir(moved)); // until then the engine takes the old folder for the present one
        engine->list()->moveTo(m_downloads);
        QTRY_VERIFY_WITH_TIMEOUT(QFile::exists(m_downloads + u"/sample.bin"_s) && !QFile::exists(moved + u"/sample.bin"_s), 10'000);

        engine->list()->act(TorrentList::Recheck);
        engine->list()->act(TorrentList::ForceStart);
        QTRY_COMPARE_WITH_TIMEOUT(state(*engine), Torrent::State::Seeding, 20'000);

        QSignalSpy mode {engine.get(), &Engine::modeChanged};
        engine->setPaused(true);
        engine->setSlow(true);
        QTRY_VERIFY(engine->isPaused() && engine->isSlow() && mode.count() >= 2);
        engine->setPaused(false);
        engine->setSlow(false);

        engine->list()->removeTag(u"keep"_s);
        QTRY_VERIFY(torrent().tags.isEmpty());
        engine->list()->removeCategory(u"Films"_s);
        QTRY_COMPARE(torrent().category, QString());
        QTRY_COMPARE(engine->list()->categories().size(), 1);
    }

    void trackersPeersAndPieces()
    {
        const auto engine = start();
        QTRY_COMPARE(engine->list()->torrents()->rowCount(), 1);
        engine->list()->selection()->click(0, false, false);
        const auto torrent = [&]() -> const Torrent & { return engine->list()->torrents()->at(0); };
        QTRY_COMPARE(torrent().hashV1.size(), 40);
        QCOMPARE(torrent().totalSize, content.size());
        QTRY_COMPARE(torrent().have, content.size()); // told a little later
        QVERIFY(torrent().finished > 0);
        QCOMPARE(QDir(torrent().folder), QDir(m_downloads));
        QVERIFY(torrent().trackers.isEmpty());

        engine->list()->setFollowed(u"trackers"_s);
        QTRY_COMPARE(engine->list()->lines().size(), 3); // DHT, PeX, LSD
        QVERIFY(!engine->list()->addLines(u"trackers"_s, u"udp://127.0.0.1:9/announce\nnonsense"_s).isEmpty());
        // Nobody listens there, and nothing leaves this computer.
        QCOMPARE(engine->list()->addLines(u"trackers"_s, u"http://127.0.0.1:9/announce\n\nudp://127.0.0.1:9/announce"_s), QString());
        QTRY_COMPARE(engine->list()->lines().size(), 5);
        QTRY_COMPARE(torrent().trackers, QStringList {u"127.0.0.1"_s});
        QTRY_COMPARE(engine->list()->trackers().size(), 5);
        QVERIFY(engine->list()->trackersText().startsWith(u"http://127.0.0.1:9/announce\n\nudp:"_s));
        engine->list()->askTrackers({u"http://127.0.0.1:9/announce"_s});
        QTRY_VERIFY_WITH_TIMEOUT(torrent().trackerTrouble != 0, 30'000);
        engine->list()->torrents()->setTracker(u"=127.0.0.1"_s);
        QCOMPARE(engine->list()->torrents()->rowCount(), 1);
        engine->list()->torrents()->setTracker(u"="_s);
        QCOMPARE(engine->list()->torrents()->rowCount(), 0);
        engine->list()->torrents()->setTracker({});
        engine->list()->selection()->click(0, false, false);
        QCOMPARE(engine->list()->setTrackersText(u"udp://127.0.0.1:10/announce"_s), QString());
        QTRY_COMPARE(engine->list()->lines().size(), 4);
        engine->list()->removeLines(u"trackers"_s, {u"udp://127.0.0.1:10/announce"_s});
        QTRY_COMPARE(engine->list()->lines().size(), 3);
        QTRY_VERIFY(torrent().trackers.isEmpty());

        engine->list()->setFollowed(u"webSeeds"_s);
        QVERIFY(!engine->list()->addLines(u"webSeeds"_s, u"ftp:nothing"_s).isEmpty());
        QCOMPARE(engine->list()->addLines(u"webSeeds"_s, u"http://127.0.0.1:9/files/"_s), QString());
        QTRY_COMPARE(engine->list()->lines().size(), 1);
        engine->list()->removeLines(u"webSeeds"_s, {u"http://127.0.0.1:9/files/"_s});
        QTRY_COMPARE(engine->list()->lines().size(), 0);

        engine->list()->setFollowed(u"peers"_s);
        QVERIFY(!engine->list()->addLines(u"peers"_s, u"127.0.0.1"_s).isEmpty());
        QCOMPARE(engine->list()->addLines(u"peers"_s, u"127.0.0.1:9"_s), QString());

        engine->list()->setFollowed(u"pieces"_s);
        QTRY_COMPARE(engine->list()->pieces().count(1.0f), engine->list()->pieces().size());
        QVERIFY(engine->list()->pieces().size() > 1);
        QTRY_VERIFY(engine->speeds()->samples(60).size() > 1);
    }

    void removingKeepsOrDeletesTheFiles()
    {
        const auto engine = start();
        QTRY_COMPARE(engine->list()->torrents()->rowCount(), 1);
        engine->list()->selection()->all();
        engine->list()->removeSelected(false);
        QTRY_COMPARE(engine->list()->torrents()->rowCount(), 0);
        QTest::qWait(300);
        QVERIFY(QFile::exists(m_downloads + u"/sample.bin"_s));

        // From the file this time; what is already there is found by checking.
        engine->adding()->add(m_dir.filePath(u"sample.torrent"_s));
        QTRY_COMPARE(engine->list()->torrents()->rowCount(), 1);
        QTRY_COMPARE_WITH_TIMEOUT(state(*engine), Torrent::State::Seeding, 20'000);
        engine->list()->selection()->all();
        engine->list()->removeSelected(true);
        QTRY_COMPARE(engine->list()->torrents()->rowCount(), 0);
        QTRY_VERIFY_WITH_TIMEOUT(!QFile::exists(m_downloads + u"/sample.bin"_s) , 10'000);
    }

    void onlyChosenFilesAreDownloaded()
    {
        const auto engine = start();
        engine->list()->setFollowed(u"files"_s);
        connect(engine.get(), &Engine::failed, engine.get(), [](const QString &why) { qWarning() << why; });
        QVariantMap options = engine->adding()->usualOptions();
        options[u"stopAt"_s] = u"known"_s;
        QSignalSpy looked {engine->adding(), &Adding::looked};
        engine->adding()->look(m_pack);
        QTRY_VERIFY(!looked.isEmpty());
        QCOMPARE(engine->adding()->addLooked(options), QString()); // without waiting for the files
        QTRY_COMPARE(engine->list()->torrents()->rowCount(), 1);
        engine->list()->selection()->click(0, false, false);
        FileModel &files = *engine->list()->files();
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

        engine->list()->setFollowed(u"peers"_s);
        engine->list()->startSelected();
        QTRY_VERIFY_WITH_TIMEOUT(!engine->list()->lines().isEmpty() || state(*engine) == Torrent::State::Seeding, 40'000);
        QTRY_COMPARE_WITH_TIMEOUT(state(*engine), Torrent::State::Seeding, 40'000);
        engine->list()->setFollowed(u"files"_s);
        QCOMPARE(engine->list()->torrents()->at(0).size, content.size());
        QFile wanted {m_downloads + u"/pack/wanted.bin"_s};
        QTRY_VERIFY(wanted.exists());
        QVERIFY(wanted.open(QIODevice::ReadOnly));
        QVERIFY(wanted.readAll() == content);
        QVERIFY(!QFile::exists(m_downloads + u"/pack/more/skipped.bin"_s));
        QVERIFY(files.index(1).data(FileModel::ProgressRole).toDouble() < 1);
    }

    void newOnesAreLookedAtFirst()
    {
        const auto engine = start();
        const auto rows = engine->list()->torrents()->rowCount();
        QVariantMap about;
        connect(engine->adding(), &Adding::looked, engine.get(), [&](const QVariantMap &one) { about = one; });
        engine->adding()->look(m_dir.filePath(u"nothing.torrent"_s));
        QVERIFY(!about.value(u"problem"_s).toString().isEmpty());
        engine->adding()->look(m_dir.filePath(u"sample.torrent"_s));
        QCOMPARE(about.value(u"name"_s), u"sample.bin"_s);
        QVERIFY(about.value(u"known"_s).toBool());
        QCOMPARE(engine->adding()->newFiles()->count(), 1);
        engine->adding()->dropLooked();
        QCOMPARE(engine->adding()->newFiles()->count(), 0);
        QCOMPARE(engine->list()->torrents()->rowCount(), rows);

        engine->adding()->look(m_dir.filePath(u"sample.torrent"_s));
        engine->adding()->newFiles()->setAll(false);
        QVariantMap options = engine->adding()->usualOptions();
        options[u"category"_s] = u"New"_s;
        options[u"tags"_s] = QStringList {u"first"_s};
        options[u"start"_s] = false;
        options[u"name"_s] = u"chosen name"_s;
        options[u"downLimit"_s] = 70;
        options[u"limits"_s] = QVariantMap {{u"ratio"_s, 3.5}, {u"time"_s, -1}, {u"action"_s, u"remove"_s}};
        QVERIFY(!engine->adding()->addLooked(options).isEmpty()); // no file is chosen
        engine->adding()->newFiles()->setAll(true);
        QCOMPARE(engine->list()->putCategory(u"New"_s, {{u"limits"_s, QVariantMap {{u"ratio"_s, 7}}}}), QString());
        QCOMPARE(engine->adding()->addLooked(options), QString());
        QTRY_COMPARE(engine->list()->torrents()->rowCount(), rows + 1);
        int row = 0;
        while (engine->list()->torrents()->at(row).name != u"chosen name")
            QVERIFY(++row < engine->list()->torrents()->rowCount());
        const Torrent added = engine->list()->torrents()->at(row);
        QCOMPARE(added.category, u"New"_s);
        QCOMPARE(added.tags, QStringList {u"first"_s});
        QCOMPARE(added.downLimit, 70 * 1024);
        QCOMPARE(added.ratioLimit, 3.5);

        engine->list()->selection()->click(row, false, false);
        QVariantMap limits = engine->list()->limitsOfSelected();
        QCOMPARE(limits.value(u"downLimit"_s).toInt(), 70);
        QCOMPARE(limits.value(u"limits"_s).toMap().value(u"action"_s), u"remove"_s);
        QCOMPARE(engine->list()->setLimits({{u"upLimit"_s, 30}, {u"dht"_s, false}, {u"comment"_s, u"a word"_s}, {u"limits"_s, QVariantMap {{u"ratio"_s, -2}}}}), QString());
        limits = engine->list()->limitsOfSelected();
        QCOMPARE(limits.value(u"upLimit"_s).toInt(), 30);
        QTRY_COMPARE(engine->list()->limitsOfSelected().value(u"dht"_s).toBool(), false);
        QCOMPARE(limits.value(u"comment"_s), u"a word"_s);
        QCOMPARE(engine->list()->torrents()->at(row).ratioLimit, 7.0); // the one of the category now
        QCOMPARE(engine->list()->categoryOptions(u"New"_s).value(u"limits"_s).toMap().value(u"ratio"_s).toDouble(), 7.0);

        engine->list()->setFollowed(u"files"_s);
        QTRY_COMPARE(engine->list()->files()->count(), 1);
        QVERIFY(!engine->list()->renameFile(0, u"a/b"_s).isEmpty());
        QCOMPARE(engine->list()->renameFile(0, u"other.bin"_s), QString());
        QTRY_COMPARE(engine->list()->files()->pathOf(0), u"other.bin"_s);
        engine->list()->removeSelected(true);
        QTRY_COMPARE(engine->list()->torrents()->rowCount(), rows);
        engine->list()->removeCategory(u"New"_s);
        engine->list()->removeTag(u"first"_s);
    }

    void foldersAreWatched()
    {
        const auto engine = start();
        const auto rows = engine->list()->torrents()->rowCount();
        const QString folder = m_dir.filePath(u"watched"_s);
        QVERIFY(!engine->adding()->watch(folder, {}).isEmpty());
        QVERIFY(QDir().mkpath(folder));
        QCOMPARE(engine->adding()->watch(folder, {{u"start"_s, false}, {u"tags"_s, QStringList {u"seen"_s}}, {u"recursive"_s, true}}), QString());
        QCOMPARE(engine->adding()->watched().size(), 1);
        const QVariantMap options = engine->adding()->watched().first().toMap().value(u"options"_s).toMap();
        QCOMPARE(options.value(u"start"_s).toBool(), false);
        QVERIFY(options.value(u"recursive"_s).toBool() && !options.contains(u"managed"_s));
        QVERIFY(QFile::copy(m_dir.filePath(u"sample.torrent"_s), folder + u"/one.torrent"_s));
        QTRY_COMPARE_WITH_TIMEOUT(engine->list()->torrents()->rowCount(), rows + 1, 25'000);
        engine->adding()->unwatch(folder);
        QTRY_COMPARE(engine->adding()->watched().size(), 0);
        for (int row = 0; row < engine->list()->torrents()->rowCount(); ++row)
        {
            if (engine->list()->torrents()->at(row).tags.contains(u"seen"_s))
                engine->list()->selection()->click(row, false, false);
        }
        QCOMPARE(engine->list()->selection()->count(), 1);
        engine->list()->removeSelected(false);
        QTRY_COMPARE(engine->list()->torrents()->rowCount(), rows);
    }

    void torrentsAreMade()
    {
        const auto engine = start();
        const auto rows = engine->list()->torrents()->rowCount();
        QSignalSpy made {engine->adding(), &Adding::made};
        const QString folder = m_dir.filePath(u"made"_s);
        QVERIFY(QDir().mkpath(folder));
        write(folder + u"/мій файл.bin"_s, content);
        QVariantMap job {{u"path"_s, folder}, {u"file"_s, m_dir.filePath(u"made.torrent"_s)}, {u"format"_s, 2}, {u"pieceSize"_s, 16384}, {u"private"_s, true}, {u"comment"_s, u"слово"_s}
            , {u"trackers"_s, QStringList {u"http://127.0.0.1:9/announce"_s}}, {u"seed"_s, true}, {u"forever"_s, true}};
        QVERIFY(engine->adding()->piecesOf(job) >= content.size() / 16384);
        engine->adding()->make(job);
        QTRY_COMPARE_WITH_TIMEOUT(made.count(), 1, 20'000);
        QCOMPARE(made.first().at(1).toString(), QString());
        QVERIFY(QFile::exists(m_dir.filePath(u"made.torrent"_s)));
        QTRY_COMPARE(engine->list()->torrents()->rowCount(), rows + 1);
        int row = 0;
        while (engine->list()->torrents()->at(row).name != u"made")
            QVERIFY(++row < engine->list()->torrents()->rowCount());
        QTRY_COMPARE(state(*engine, row), Torrent::State::Seeding);
        QVERIFY(engine->list()->torrents()->at(row).isPrivate && !engine->list()->torrents()->at(row).hashV2.isEmpty() && !engine->list()->torrents()->at(row).hashV1.isEmpty());
        job[u"path"_s] = m_dir.filePath(u"nowhere"_s);
        engine->adding()->make(job);
        QTRY_COMPARE_WITH_TIMEOUT(made.count(), 2, 20'000);
        QVERIFY(!made.last().at(1).toString().isEmpty());
        engine->list()->selection()->click(row, false, false);
        engine->list()->removeSelected(false);
        QTRY_COMPARE(engine->list()->torrents()->rowCount(), rows);
    }

    void everySettingCanBeSetToWhatItIs()
    {
        const auto engine = start();
        const QVariantList lines = engine->settingLines();
        QVERIFY(lines.size() > 180);
        QSet<QString> keys;
        QVariantMap same;
        for (const QVariant &one : lines)
        {
            const QVariantMap line = one.toMap();
            const QString key = line.value(u"key"_s).toString();
            QVERIFY2(!keys.contains(key), qPrintable(key));
            keys.insert(key);
            const QString needs = line.value(u"needs"_s).toString();
            QVERIFY2(needs.isEmpty() || std::ranges::any_of(lines, [&](const QVariant &other) { return other.toMap().value(u"key"_s) == needs; }), qPrintable(key));
            QVERIFY(!line.value(u"page"_s).toString().isEmpty() && !line.value(u"group"_s).toString().isEmpty() && !line.value(u"name"_s).toString().isEmpty());
            if (line.value(u"kind"_s) != u"action"_s)
                same.insert(key, line.value(u"value"_s));
        }
        const QVariantMap before = engine->settings();
        QCOMPARE(engine->change(same), QString());
        QCOMPARE(engine->settings(), before);

        // Each switch turns and stays turned.
        for (const QVariant &one : lines)
        {
            const QVariantMap line = one.toMap();
            const QString key = line.value(u"key"_s).toString();
            if (line.value(u"kind"_s) != u"switch"_s || key.startsWith(u"web") || key == u"dyn" || key == u"dht" || key == u"lsd" || key == u"forwarding" || key.endsWith(u"Forwarding"))
                continue;
            const bool now = line.value(u"value"_s).toBool();
            QCOMPARE(engine->change({{key, !now}}), QString());
            QVERIFY2(engine->settings().value(key).toBool() == !now, qPrintable(key));
            QCOMPARE(engine->change({{key, now}}), QString());
        }
        for (const QVariantMap &wrong : QList<QVariantMap> {{{u"port"_s, 70'000}}, {{u"web"_s, true}}, {{u"cookies"_s, u"no"_s}}, {{u"banned"_s, u"300.1.1.1"_s}}, {{u"scheduleTo"_s, u"25:00"_s}}
            , {{u"encryption"_s, 9}}, {{u"webSubnetList"_s, u"here"_s}}, {{u"filterFile"_s, m_dir.filePath(u"none.dat"_s)}}})
            QVERIFY(!engine->change(wrong).isEmpty());
        QCOMPARE(engine->settings(), before);
    }

    void feedsAndTheirRulesWork()
    {
        // A small site with one feed.
        QTcpServer site;
        QVERIFY(site.listen(QHostAddress::LocalHost));
        const QString magnet = u"magnet:?xt=urn:btih:1234567890123456789012345678901234567890&dn=Show.S01E02"_s;
        QByteArray body = R"(<?xml version="1.0"?><rss version="2.0"><channel><title>My site</title>)";
        for (const QString &title : {u"Show S01E02 720p"_s, u"Show S01E02 1080p"_s, u"Something else"_s})
            body += u"<item><title>%1</title><guid>%1</guid><link>https://example.org/%2</link><description>&lt;b&gt;Text&lt;/b&gt;&lt;img src='http://127.0.0.1:%3/p.png'&gt;&lt;img src=http://127.0.0.1:%3/q.png&gt;&lt;p background=http://127.0.0.1:%3/r.png&gt;</description><enclosure type=\"application/x-bittorrent\" url=\"%4\"/></item>"_s
                .arg(title).arg(title.size()).arg(site.serverPort()).arg(magnet.toHtmlEscaped()).toUtf8();
        body += "</channel></rss>";
        QStringList asked;
        connect(&site, &QTcpServer::newConnection, &site, [&]
        {
            QTcpSocket *socket = site.nextPendingConnection();
            connect(socket, &QTcpSocket::readyRead, socket, [&, socket]
            {
                const QString path = QString::fromLatin1(socket->readAll()).section(u' ', 1, 1);
                asked.append(path);
                const QByteArray answer = path == u"/feed.xml" ? body : path == u"/p.png" ? QByteArray("picture") : QByteArray();
                socket->write((answer.isEmpty() ? QByteArray("HTTP/1.1 404 No\r\n") : QByteArray("HTTP/1.1 200 OK\r\n")) + "Connection: close\r\nContent-Length: " + QByteArray::number(answer.size()) + "\r\n\r\n" + answer);
                socket->disconnectFromHost();
            });
        });
        const QString url = u"http://127.0.0.1:%1/feed.xml"_s.arg(site.serverPort());
        {
            const auto engine = start();
            Feeds &feeds = *engine->feeds();
            QCOMPARE(engine->change({{u"rss"_s, true}, {u"rssDelay"_s, 0}}), QString());
            QCOMPARE(feeds.addFolder(u"Mine"_s), QString());
            QVERIFY(!feeds.addFolder(u"Mine"_s).isEmpty());
            QCOMPARE(feeds.addFeed(url, u"Mine"_s, 0), QString());
            QVERIFY(!feeds.addFeed(url, {}, 0).isEmpty());
            feeds.refresh({});
            QTRY_COMPARE_WITH_TIMEOUT(feeds.unread(), 3, 10'000);
            // The feed names itself.
            QTRY_COMPARE(feeds.items().at(1).toMap().value(u"path"_s).toString(), u"Mine\\My site"_s);
            const QVariantList articles = feeds.articles(u"Mine"_s, true);
            QCOMPARE(articles.size(), 3);
            const QString id = articles.first().toMap().value(u"id"_s).toString();
            const QVariantMap article = feeds.article(id);
            QVERIFY(article.value(u"text"_s).toString().contains(u"<b>Text</b>") && !article.value(u"text"_s).toString().contains(u"img") && !article.value(u"text"_s).toString().contains(u"background"));
            QCOMPARE(article.value(u"pictures"_s).toInt(), 2);
            QVERIFY(!asked.contains(u"/p.png"_s));
            QSignalSpy pictured {&feeds, &Feeds::pictured};
            feeds.askForPictures(id);
            QTRY_VERIFY(!pictured.isEmpty());
            QVERIFY(pictured.first().at(1).toString().contains(u"<img src=\"file:"));
            feeds.markRead({id});
            QTRY_COMPARE(feeds.unread(), 2);

            // The rule takes one version of the episode only, and with its own options.
            QVERIFY(!feeds.setRule({{u"name"_s, u"Show"_s}, {u"regex"_s, true}, {u"contains"_s, u"("_s}}).isEmpty());
            QVERIFY(!feeds.setRule({{u"name"_s, u"Show"_s}, {u"episodes"_s, u"seven"_s}}).isEmpty());
            QVERIFY(feeds.rules().isEmpty());
            QCOMPARE(feeds.setRule({{u"name"_s, u"Show"_s}, {u"on"_s, true}, {u"contains"_s, u"show"_s}, {u"episodes"_s, u"1x2-5;"_s}, {u"feeds"_s, QStringList {url}}
                , {u"options"_s, QVariantMap {{u"category"_s, u"Films"_s}, {u"start"_s, false}}}}), QString());
            QCOMPARE(feeds.matches(u"Show"_s).size(), 2);
            const int before = engine->list()->torrents()->rowCount();
            QCOMPARE(engine->change({{u"rssRules"_s, true}}), QString());
            QTRY_COMPARE_WITH_TIMEOUT(engine->list()->torrents()->rowCount(), before + 1, 10'000);
            const Torrent &added = engine->list()->torrents()->at(before);
            QCOMPARE(added.category, u"Films"_s);
            QCOMPARE(added.state, Torrent::State::Stopped);
            QTRY_VERIFY(!feeds.rules().first().toMap().value(u"last"_s).toString().isEmpty());

            QCOMPARE(feeds.copyRule(u"Show"_s, u"Other"_s), QString());
            QVERIFY(!feeds.renameRule(u"Other"_s, u"Show"_s).isEmpty());
            const QString file = m_dir.filePath(u"rules.json"_s);
            QCOMPARE(feeds.exportRules(file), QString());
            feeds.removeRule(u"Other"_s);
            QTRY_COMPARE(feeds.rules().size(), 1);
            QCOMPARE(feeds.importRules(file), QString());
            QCOMPARE(feeds.rules().size(), 2);
            QVERIFY(!feeds.importRules(m_dir.filePath(u"sample.torrent"_s)).isEmpty());
            QCOMPARE(feeds.move(u"Mine\\My site"_s, u"My site"_s), QString());
            feeds.remove(u"Mine"_s);
            engine->list()->selection()->click(before, false, false);
            engine->list()->removeSelected(false);
            QTRY_COMPARE(engine->list()->torrents()->rowCount(), before);
        }
        const auto engine = start();
        QTRY_COMPARE(engine->feeds()->items().size(), 1);
        QTRY_COMPARE(engine->feeds()->articles({}, false).size(), 3);
        QCOMPARE(engine->feeds()->rules().size(), 2);
        engine->feeds()->remove(u"My site"_s);
        engine->feeds()->removeRule(u"Show"_s);
        engine->feeds()->removeRule(u"Other"_s);
        QCOMPARE(engine->change({{u"rss"_s, false}, {u"rssRules"_s, false}}), QString());
    }

    void pluginsSearch()
    {
        const auto engine = start();
        Finder &finder = *engine->finder();
        if (!finder.missing().isEmpty())
            QSKIP(qPrintable(finder.missing()));
        // A plugin that needs no site.
        QFile plugin {m_dir.filePath(u"pretend.py"_s)};
        QVERIFY(plugin.open(QIODevice::WriteOnly));
        plugin.write(R"(#VERSION: 1.20
from novaprinter import prettyPrinter

class pretend(object):
    url = 'https://example.org'
    name = 'Pretend'
    supported_categories = {'all': '0', 'software': '1'}

    def search(self, what, cat='all'):
        for at in range(3):
            prettyPrinter({'link': 'magnet:?xt=urn:btih:%040x' % (at + 77), 'name': '%s %d %s' % (what.replace('%20', ' '), at, cat), 'size': '%d MB' % (at + 1), 'seeds': at * 10, 'leech': 2,
                'engine_url': self.url, 'desc_link': 'https://example.org/%d' % at, 'pub_date': 1700000000})
        prettyPrinter({'link': 'file:///x', 'name': 'other', 'size': '-1', 'seeds': -1, 'leech': -1, 'engine_url': self.url, 'desc_link': 'file:///etc/passwd', 'pub_date': -1})
)");
        plugin.close();
        QSignalSpy told {&finder, &Finder::told};
        connect(&finder, &Finder::failed, &finder, [](const QString &why) { qWarning() << why; });
        finder.install({plugin.fileName()});
        QTRY_COMPARE_WITH_TIMEOUT(finder.plugins().size(), 1, 20'000);
        QVERIFY(!told.isEmpty());
        QCOMPARE(finder.plugins().first().toMap().value(u"title"_s).toString(), u"Pretend"_s);
        QCOMPARE(finder.categoriesOf({u"pretend"_s}).size(), 2);

        const auto state = [&] { return finder.searches().first().toMap().value(u"state"_s).toInt(); };
        const int id = finder.start(u"free \"big words\""_s, u"software"_s, {u"enabled"_s});
        QVERIFY(id > 0);
        QTRY_VERIFY_WITH_TIMEOUT(state() == 1, 20'000);
        QCOMPARE(finder.history(), QStringList {u"free \"big words\""_s});
        QCOMPARE(finder.results(id, {{u"everywhere"_s, true}}).size(), 4);
        QCOMPARE(finder.results(id, {{u"everywhere"_s, true}, {u"leastSeeds"_s, 10}}).size(), 2);
        QCOMPARE(finder.results(id, {{u"everywhere"_s, true}, {u"regex"_s, true}, {u"text"_s, u"[12] soft"_s}}).size(), 2);
        QCOMPARE(finder.result(id, u"3"_s).value(u"page"_s).toString(), QString()); // never a local file
        QSignalSpy found {&finder, &Finder::found};
        finder.fetch(id, {u"1"_s}, true);
        QCOMPARE(found.size(), 1);
        QVERIFY(found.first().first().toStringList().first().startsWith(u"magnet:"));

        finder.setPlugin(u"pretend"_s, false);
        QSignalSpy failed {&finder, &Finder::failed};
        QTest::ignoreMessage(QtWarningMsg, QRegularExpression(u"No plugin"_s));
        QCOMPARE(finder.start(u"more"_s, u"all"_s, {u"enabled"_s}), 0);
        QCOMPARE(failed.size(), 1);
        finder.uninstall(u"pretend"_s);
        QVERIFY(finder.plugins().isEmpty());
        finder.close(id);
        QVERIFY(finder.searches().isEmpty());
    }

    void theWebInterfaceAnswers()
    {
        const auto engine = start();
        QTcpServer free;
        QVERIFY(free.listen(QHostAddress::LocalHost));
        const int port = free.serverPort();
        free.close();
        const QString password = QUuid::createUuid().toString();
        QCOMPARE(engine->change({{u"web"_s, true}, {u"webAddress"_s, u"127.0.0.1"_s}, {u"webPort"_s, port}, {u"webForwarding"_s, false}, {u"webUser"_s, u"tester"_s}, {u"webPassword"_s, password}}), QString());
        QNetworkAccessManager network;
        network.setProxy(QNetworkProxy::NoProxy);
        const auto ask = [&](const QString &path, const QByteArray &data)
        {
            QNetworkRequest request {QUrl(u"http://127.0.0.1:%1%2"_s.arg(port).arg(path))};
            request.setHeader(QNetworkRequest::ContentTypeHeader, u"application/x-www-form-urlencoded"_s);
            QNetworkReply *reply = data.isEmpty() ? network.get(request) : network.post(request, data);
            QSignalSpy done {reply, &QNetworkReply::finished};
            done.wait(5000);
            reply->deleteLater();
            return std::pair {reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt(), reply->readAll()};
        };
        QCOMPARE(ask(u"/api/v2/torrents/info"_s, {}).first, 403);
        QVERIFY(ask(u"/"_s, {}).second.contains("<html")); // the pages are built in
        ask(u"/api/v2/auth/login"_s, "username=tester&password=" + QUrl::toPercentEncoding(password));
        const auto [status, text] = ask(u"/api/v2/torrents/info"_s, {});
        QCOMPARE(status, 200);
        QVERIFY(QJsonDocument::fromJson(text).isArray());
        QCOMPARE(engine->change({{u"webLanguage"_s, u"uk"_s}}), QString());
        QVERIFY(ask(u"/"_s, {}).second.contains("Фільтри"_ba) || ask(u"/"_s, {}).second.contains("Файл"_ba));
        QCOMPARE(engine->change({{u"web"_s, false}}), QString());
        QCOMPARE(ask(u"/"_s, {}).first, 0);
    }

    void logSumsAndPassword()
    {
        const QString word = QUuid::createUuid().toString();
        {
            const auto engine = start();
            QSignalSpy told {engine.get(), &Engine::journalChanged};
            LogMsg(u"a word of the test"_s, Log::WARNING);
            QTRY_VERIFY(!told.isEmpty());
            const QVariantList lines = engine->journal(u"messages"_s); // the engine may have said more since
            const auto mine = std::ranges::find_if(lines, [](const QVariant &line) { return line.toMap().value(u"cells"_s).toStringList().at(2) == u"a word of the test"; });
            QVERIFY(mine != lines.end());
            QCOMPARE(mine->toMap().value(u"level"_s).toInt(), 2);
            Logger::instance()->addPeer(u"192.0.2.7"_s, true, u"for the test"_s);
            QCOMPARE(engine->journal(u"peers"_s).last().toMap().value(u"cells"_s).toStringList().at(1), u"192.0.2.7"_s);
            QVERIFY(engine->statistics().size() > 10);
            QVERIFY(engine->madeOf().contains(u"libtorrent"_s));
            QCOMPARE(engine->connection().value(u"nodes"_s).toInt(), -1); // DHT is off here

            engine->lock();
            QVERIFY(!engine->isLocked()); // nothing could open it again
            engine->setPassword(word);
            engine->lock();
            QVERIFY(engine->isLocked());
        }
        // A new start does not open it, and the password itself stands nowhere.
        const auto engine = start();
        QVERIFY(engine->isLocked());
        QDirIterator files {m_profile, QDir::Files, QDirIterator::Subdirectories};
        while (files.hasNext())
        {
            QFile file {files.next()};
            if (file.open(QIODevice::ReadOnly))
                QVERIFY2(!file.readAll().contains(word.toUtf8()), qPrintable(file.fileName()));
        }
        QVERIFY(!engine->unlock(u"wrong"_s));
        QVERIFY(engine->isLocked());
        QVERIFY(engine->unlock(word));
        QVERIFY(!engine->isLocked());
        engine->setPassword({});
        QVERIFY(!engine->hasPassword());
        QVERIFY(engine->change({{u"whenDone"_s, 2}}).isEmpty());
        QCOMPARE(engine->settings().value(u"whenDone"_s).toInt(), 2);
        QVERIFY(engine->change({{u"whenDone"_s, 0}}).isEmpty());
    }

    void torrentsOfQBittorrentAreTakenOver_data()
    {
        QTest::addColumn<bool>("theirDatabase");
        QTest::addColumn<bool>("ourDatabase");
        QTest::newRow("files to files") << false << false;
        QTest::newRow("database to files") << true << false;
        QTest::newRow("files to database") << false << true;
    }
    void torrentsOfQBittorrentAreTakenOver()
    {
        QFETCH(bool, theirDatabase);
        QFETCH(bool, ourDatabase);
        const QTemporaryDir place;
        const auto open = [&](const QString &name)
        {
            auto engine = std::make_unique<QbtEngine>(place.filePath(name));
            if (!engine->ready())
                QSignalSpy(engine.get(), &Engine::readyChanged).wait(10'000);
            return engine;
        };
        const auto kind = [](const bool database) { SettingsStorage::instance()->storeValue(u"BitTorrent/Session/ResumeDataStorageType"_s, database ? u"SQLite"_s : u"Legacy"_s); };
        for (const QString &one : {u"theirs"_s, u"ours"_s})
        {
            quiet(place.filePath(one));
            const auto first = open(one);
            kind(one == u"ours" ? ourDatabase : theirDatabase);
        }
        {
            const auto theirs = open(u"theirs"_s);
            QVERIFY(theirs->list()->putCategory(u"Films"_s, {}).isEmpty());
            QVERIFY(theirs->change({{u"downloadLimit"_s, 321}}).isEmpty());
            theirs->adding()->add(m_dir.filePath(u"sample.torrent"_s), {{u"start"_s, false}, {u"category"_s, u"Films"_s}, {u"folder"_s, m_dir.filePath(u"seeds"_s)}, {u"trust"_s, true}});
            QTRY_COMPARE(theirs->list()->torrents()->rowCount(), 1);
            theirs->adding()->add(u"magnet:?xt=urn:btih:%1&dn=second"_s.arg(QString(40, u'd')), {{u"start"_s, false}});
            QTRY_COMPARE(theirs->list()->torrents()->rowCount(), 2);
        }
        const QString application = QCoreApplication::applicationName();
        QVERIFY(QDir(place.filePath(u"theirs"_s)).rename(application, u"qBittorrent"_s));
        const auto everything = [&]
        {
            QMap<QString, QByteArray> all;
            QDirIterator files {place.filePath(u"theirs/qBittorrent"_s), QDir::Files, QDirIterator::Subdirectories};
            while (files.hasNext())
            {
                QFile file {files.next()};
                // Python, asked by them for their plugins, may still be writing its own.
                if (!file.fileName().contains(u"__pycache__"_s) && file.open(QIODevice::ReadOnly))
                    all.insert(file.fileName(), file.readAll());
            }
            return all;
        };
        const auto before = everything();
        QVERIFY(before.size() >= 3);

        {
            const auto ours = open(u"ours"_s);
            QVERIFY(ours->otherProgram(place.filePath(u"nowhere"_s)).isEmpty());
            const QVariantMap found = ours->otherProgram(place.filePath(u"theirs"_s));
            QCOMPARE(found.value(u"torrents"_s).toInt(), theirDatabase ? -1 : 2);
            QCOMPARE(found.value(u"categories"_s).toInt(), 1);
            QCOMPARE(ours->takeOver({{u"from"_s, place.filePath(u"theirs"_s)}, {u"torrents"_s, true}, {u"categories"_s, true}, {u"settings"_s, true}}), QString());
            QCOMPARE(ours->list()->torrents()->rowCount(), 0); // not before the next start
        }
        for (int start = 0; start < 2; ++start)
        {
            const auto ours = open(u"ours"_s);
            QTRY_COMPARE(ours->list()->torrents()->rowCount(), 2);
            const auto of = [&](const QString &wanted)
            {
                for (int row = 0; row < 2; ++row)
                {
                    if (ours->list()->torrents()->at(row).name == wanted)
                        return ours->list()->torrents()->at(row);
                }
                return Torrent {};
            };
            QTRY_COMPARE(of(u"sample.bin"_s).state, Torrent::State::Completed); // the resume data is looked at first
            const Torrent sample = of(u"sample.bin"_s);
            QCOMPARE(sample.category, u"Films"_s);
            QCOMPARE(sample.progress, 1.0); // what was there is not checked or loaded again
            QCOMPARE(of(u"second"_s).state, Torrent::State::Stopped);
            QCOMPARE(ours->settings().value(u"downloadLimit"_s).toInt(), 321);
        }
        const auto after = everything();
        QVERIFY2(after.keys() == before.keys(), qPrintable(after.keys().join(u'\n')));
        for (const auto &[file, content] : before.asKeyValueRange())
            QVERIFY2(after.value(file) == content, qPrintable(file + u'\n' + QString::fromLatin1(content.toPercentEncoding(" {}/:\"=")) + u'\n' + QString::fromLatin1(after.value(file).toPercentEncoding(" {}/:\"="))));
    }

    void aSecondSourceGivesItsTrackers()
    {
        const auto engine = start();
        const QString hash = u"magnet:?xt=urn:btih:%1"_s.arg(QString(40, u'c'));
        engine->adding()->add(hash, {{u"start"_s, false}});
        QTRY_COMPARE(engine->list()->torrents()->rowCount(), 1);
        QTRY_COMPARE(state(*engine), Torrent::State::Stopped);
        QSignalSpy here {engine->adding(), &Adding::alreadyHere};
        QSignalSpy failed {engine.get(), &Engine::failed};
        const auto torrent = [] { return BitTorrent::Session::instance()->torrents().first(); };
        engine->adding()->look(hash);
        QCOMPARE(here.size(), 0); // it brings nothing new
        QTRY_COMPARE(failed.size(), 1);
        engine->adding()->look(hash + u"&tr=http%3A%2F%2F127.0.0.1%3A9%2Fannounce"_s);
        QTRY_COMPARE(here.size(), 1);
        QCOMPARE(torrent()->trackers().size(), 0);
        engine->adding()->mergeTrackers();
        QTRY_COMPARE(torrent()->trackers().size(), 1);
        engine->list()->selection()->all();
        engine->list()->removeSelected(false);
        QTRY_COMPARE(engine->list()->torrents()->rowCount(), 0);
    }

    // The rules that Demo keeps too: see both.h
    void bothAdd() { const auto engine = start(); Both::adding(*engine, sources()); }
    void bothChangeTheSelected() { const auto engine = start(); Both::selected(*engine, sources()); }
    void bothTellOfTheCurrent() { const auto engine = start(); Both::current(*engine, sources()); }
    void bothKeepTheSession() { const auto engine = start(); Both::session(*engine); }

    void settingsAreKept()
    {
        const auto same = [](const QVariantMap &now, const QVariantMap &wanted)
        {
            for (const auto &[key, value] : wanted.asKeyValueRange())
                QVERIFY2(now.value(key) == value, qPrintable(u"%1: %2, not %3"_s.arg(key, now.value(key).toString(), value.toString())));
        };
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
            wanted[u"unfinishedFolder"_s] = QDir::toNativeSeparators(m_dir.filePath(u"unfinished"_s)); // else it goes with the other
            wanted[u"downloadLimit"_s] = 700;
            wanted[u"uploadLimit"_s] = 90;
            wanted[u"slowDownload"_s] = 25;
            wanted[u"port"_s] = 45'678;
            wanted[u"ratio"_s] = 1.5;
            wanted[u"queueing"_s] = true;
            wanted[u"activeDownloads"_s] = 2;
            wanted[u"activeTorrents"_s] = -1;
            wanted[u"seedTime"_s] = 90;
            wanted[u"proxyHost"_s] = u"127.0.0.1"_s;
            wanted[u"banned"_s] = u"10.1.2.3\n10.1.2.4"_s;
            wanted[u"cookies"_s] = u".example.org\tTRUE\t/\tFALSE\t4102444800\tname\tvalue"_s;
            wanted[u"scheduleFrom"_s] = u"09:05"_s;
            wanted[u"diskQueue"_s] = 2048;
            wanted[u"log"_s] = false;
            wanted[u"pex"_s] = true;
            QCOMPARE(engine->change(wanted), QString());
            same(engine->settings(), wanted);
        }
        const auto engine = start();
        same(engine->settings(), wanted);
        // What was skipped is still skipped.
        engine->list()->setFollowed(u"files"_s);
        engine->list()->selection()->all();
        QTRY_COMPARE(engine->list()->files()->index(1).data(FileModel::TickRole).toInt(), 0);
    }
};

int main(int argc, char *argv[])
{
    QGuiApplication app {argc, argv};
    // The engine starts this program once more when it makes a torrent.
    if (argc == 3 && app.arguments().at(1) == Maker::option)
        Maker::run(app.arguments().at(2));
    TestEngine test;
    return QTest::qExec(&test, argc, argv);
}

#include "tst_engine.moc"
