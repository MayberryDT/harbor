#include "appcontroller.h"
#include "harborclient.h"
#include "helpermanager.h"

#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QLocalServer>
#include <QTemporaryDir>
#include <QtTest>
#include <sys/stat.h>
#include <unistd.h>

namespace {
const QString Instance = QString(32, 'a');

bool writeMarker(const QString &state, int version = 17, pid_t pid = getpid())
{
    QFile proc("/proc/self/stat");
    if (!proc.open(QIODevice::ReadOnly))
        return false;
    const auto line = proc.read(4096);
    const auto fields = line.mid(line.lastIndexOf(')') + 2).split(' ');
    QFile marker(state + "/omaq.protocol");
    if (!marker.open(QIODevice::WriteOnly, QFileDevice::ReadOwner | QFileDevice::WriteOwner))
        return false;
    const QJsonObject object{{"pid", pid}, {"start", fields[19].toLongLong()},
                             {"version", version}, {"instance", Instance}, {"nonce", ""}};
    return marker.write(QJsonDocument(object).toJson()) > 0 && marker.flush();
}
}

class ClientTest : public QObject {
    Q_OBJECT
private slots:
    void repeatedStartPreservesHandshakeDeadlineAndRecovers()
    {
        QTemporaryDir root("/tmp/harbor-mobile-client-XXXXXX");
        QVERIFY(root.isValid());
        const DevelopmentProfile profile{root.filePath("home"), root.filePath("state"),
                                         root.filePath("runtime"), {}};
        for (const auto &path : {profile.home, profile.state, profile.runtime})
            QVERIFY(QDir().mkdir(path) && chmod(QFile::encodeName(path).constData(), 0700) == 0);

        QLocalServer server;
        QVERIFY(server.listen(profile.state + "/omaq.sock"));
        QVERIFY(chmod(QFile::encodeName(server.fullServerName()).constData(), 0600) == 0);
        QVERIFY(writeMarker(profile.state));
        QSignalSpy connections(&server, &QLocalServer::newConnection);
        HelperManager manager(profile);
        QSignalSpy ready(&manager, &HelperManager::ready);
        QVERIFY(!manager.chatRequest({{"op", "history"}}));
        manager.start();
        QTRY_COMPARE(connections.size(), 1);
        auto *delayed = server.nextPendingConnection();
        QVERIFY(delayed);
        QTRY_VERIFY(delayed->canReadLine());
        QCOMPARE(QJsonDocument::fromJson(delayed->readLine()).object().value("op").toString(),
                 QString("status"));

        QTimer retryButton;
        connect(&retryButton, &QTimer::timeout, &manager, &HelperManager::start);
        retryButton.start(20);
        QTest::qWait(150);
        QCOMPARE(connections.size(), 1);
        QCOMPARE(delayed->state(), QLocalSocket::ConnectedState);
        QVERIFY(ready.isEmpty());
        // The original handshake must expire even while requests continue.
        QTRY_COMPARE_WITH_TIMEOUT(delayed->state(), QLocalSocket::UnconnectedState, 4000);
        QTRY_COMPARE_WITH_TIMEOUT(connections.size(), 2, 1500);

        const auto reply = [](QLocalSocket *peer) {
            const auto request = QJsonDocument::fromJson(peer->readLine()).object();
            const QJsonObject snapshot{{"event", "snapshot"}, {"request", request.value("id")},
                                       {"instance", Instance}, {"protocol", 17}, {"online", false}};
            peer->write(QJsonDocument(snapshot).toJson(QJsonDocument::Compact) + '\n');
        };
        auto *replacement = server.nextPendingConnection();
        QVERIFY(replacement);
        QTRY_VERIFY(replacement->canReadLine());
        reply(replacement);
        QTRY_COMPARE(ready.size(), 1);
        retryButton.stop();
        QCOMPARE(connections.size(), 2);

        replacement->disconnectFromServer();
        QTRY_COMPARE(connections.size(), 3);
        auto *reconnected = server.nextPendingConnection();
        QVERIFY(reconnected);
        QTRY_VERIFY(reconnected->canReadLine());
        reply(reconnected);
        QTRY_COMPARE(ready.size(), 2);
        const QJsonObject history{{"op", "history"}, {"key", QString(64, 'a')},
                                  {"conversation", "0"}, {"id", "test"}, {"limit", 50}};
        QVERIFY(manager.chatRequest(history));
        QTRY_VERIFY(reconnected->canReadLine());
        reconnected->readLine(); // identity.ready
        QTRY_VERIFY(reconnected->canReadLine());
        QCOMPARE(QJsonDocument::fromJson(reconnected->readLine()).object(), history);
    }

    void restoresDraftOnlyAfterVerifiedMapping_data()
    {
        QTest::addColumn<QString>("slot");
        QTest::addColumn<bool>("migration");
        QTest::newRow("profile-one-uncertain") << "one" << false;
        QTest::newRow("profile-two-migration") << "two" << true;
    }

    void restoresDraftOnlyAfterVerifiedMapping()
    {
        QFETCH(QString, slot);
        QFETCH(bool, migration);
        QTemporaryDir root("/tmp/harbor-mobile-controller-XXXXXX");
        QVERIFY(root.isValid());
        const DevelopmentProfile profile{root.filePath("home"), root.filePath("state"),
                                         root.filePath("runtime"), {}};
        for (const auto &path : {profile.home, profile.state, profile.runtime})
            QVERIFY(QDir().mkdir(path) && chmod(QFile::encodeName(path).constData(), 0700) == 0);
        QLocalServer server;
        QVERIFY(server.listen(profile.state + "/omaq.sock"));
        QVERIFY(chmod(QFile::encodeName(server.fullServerName()).constData(), 0600) == 0);
        QVERIFY(writeMarker(profile.state));
        auto selected = profile;
        selected.helper = QCoreApplication::applicationFilePath();
        for (const auto &path : {profile.home + "/tox.save", profile.state + "/identity-presence"}) {
            QFile file(path);
            QVERIFY(file.open(QIODevice::WriteOnly, QFile::ReadOwner | QFile::WriteOwner));
            QCOMPARE(file.write("fixture"), 7);
        }
        AppController app(selected);
        app.connectHelper();
        const QString key(64, migration ? 'd' : 'b');
        const QString draft = "draft-" + slot;
        QString oldProbe;
        bool watching = false, exposed = false;
        connect(&app, &AppController::changed, this, [&] {
            if (watching && (app.state() == AppController::Ready || app.contactsCurrent()
                             || app.contactCount() || !app.chat()->draft().isEmpty()))
                exposed = true;
        });
        QString previous;
        for (int cycle = 0; cycle < 4; ++cycle) {
            watching = true;
            QTRY_VERIFY(server.hasPendingConnections());
            auto *peer = server.nextPendingConnection();
            QTRY_VERIFY(peer->canReadLine());
            const auto status = QJsonDocument::fromJson(peer->readLine()).object();
            auto publish = [peer](const QJsonObject &event) {
                peer->write(QJsonDocument(event).toJson(QJsonDocument::Compact) + '\n');
            };
            publish({{"event", "snapshot"}, {"instance", Instance}, {"protocol", 17},
                     {"request", status.value("id")}, {"online", true}, {"addr", QString(76, migration ? 'e' : 'c')}});
            QTRY_VERIFY(app.connected());
            QVERIFY(app.chat()->draft().isEmpty());
            QTRY_VERIFY(peer->canReadLine());
            QCOMPARE(QJsonDocument::fromJson(peer->readLine()).object()["op"].toString(), "identity.ready");
            QTRY_VERIFY(peer->canReadLine());
            const auto check = QJsonDocument::fromJson(peer->readLine()).object();
            QCOMPARE(check.value("op").toString(), "helper.probe");
            const auto probe = check.value("request").toString();
            QVERIFY(!probe.isEmpty() && probe != oldProbe);
            const auto id = QString::number(cycle + (migration ? 10 : 0));
            publish({{"event", "friend.list.begin"}, {"generation", "1"}});
            publish({{"event", "friend.info"}, {"generation", "1"}, {"id", id}, {"key", key},
                     {"name", slot}, {"status", "online"}, {"online", true}});
            publish({{"event", "friend.list.end"}, {"generation", "1"}});
            publish({{"event","unread"},{"conversation",id},{"key",key},{"count",1}});
            peer->flush();
            QTest::qWait(30);
            QVERIFY(!exposed && !peer->bytesAvailable());
            if (cycle != 2 || migration)
                publish({{"event","identity.primary"},{"uncertain",false}});
            publish({{"event","helper.probe"},{"request",oldProbe},{"instance",Instance}});
            publish({{"event","helper.probe"},{"request",probe},{"instance","other"}});
            peer->flush();
            QTest::qWait(30);
            QVERIFY(!exposed && !peer->bytesAvailable());
            oldProbe = probe;
            if (cycle == 2) {
                if (migration)
                    publish({{"event","error"},{"code","direct_state_migration_failed"}});
                else
                    publish({{"event","identity.primary"},{"uncertain",true}});
                QTRY_COMPARE(app.state(), AppController::Uncertain);
                publish({{"event","helper.probe"},{"request",probe},{"instance",Instance}});
                peer->flush();
                QTest::qWait(50);
                QVERIFY(!exposed && !peer->bytesAvailable());
                app.connectHelper();
                continue;
            }
            watching = false;
            publish({{"event","helper.probe"},{"request",probe},{"instance",Instance}});
            QTRY_COMPARE(app.state(), AppController::Ready);
            QTRY_COMPARE(app.contactCount(), 1);
            auto *contacts = static_cast<ContactModel *>(app.contacts());
            QVERIFY(contacts->mappings() == (QHash<QString, QString>{{key,id}}));
            QCOMPARE(contacts->data(contacts->index(0), ContactModel::UnreadRole).toInt(), 1);
            if (cycle != 1) {
                app.selectContact(0);
                QVERIFY(app.chat()->draft().isEmpty());
            }
            QCOMPARE(app.selectedName(), slot);
            QTRY_VERIFY(peer->canReadLine());
            const auto request = QJsonDocument::fromJson(peer->readLine()).object();
            QCOMPARE(request.value("op").toString(), "history");
            QCOMPARE(request.value("key").toString(), key);
            QCOMPARE(request.value("conversation").toString(), id);
            QVERIFY(request.value("id").toString() != previous);
            previous = request.value("id").toString();
            if (cycle == 3) {
                publish({{"event", "snapshot"}, {"instance", Instance}, {"locked", true}});
                QTRY_COMPARE(app.contactCount(), 0);
                QVERIFY(app.chat()->draft().isEmpty());
            } else if (!cycle) {
                app.chat()->edit(draft);
                peer->disconnectFromServer();
                QTRY_VERIFY(!app.connected());
                QVERIFY(app.chat()->draft().isEmpty());
            } else {
                QCOMPARE(app.chat()->draft(), draft);
                publish({{"event", "friend.list.begin"}, {"generation", "2"}});
                publish({{"event", "friend.info"}, {"generation", "2"}, {"id", "bad"}});
                QTRY_COMPARE(app.contactCount(), 0);
                QVERIFY(app.chat()->draft().isEmpty());
                publish({{"event", "friend.list.begin"}, {"generation", "3"}});
                publish({{"event", "friend.info"}, {"generation", "3"}, {"id", id}, {"key", key},
                         {"name", slot}, {"status", "online"}, {"online", true}});
                publish({{"event", "friend.list.end"}, {"generation", "3"}});
                QTRY_COMPARE(app.chat()->draft(), draft);
                QTRY_VERIFY(peer->canReadLine());
                const auto retry = QJsonDocument::fromJson(peer->readLine()).object();
                QCOMPARE(retry.value("op").toString(), "history");
                QVERIFY(retry.value("id").toString() != previous);
                app.saveNickname("First");
                QTRY_VERIFY(peer->canReadLine());
                const auto first = QJsonDocument::fromJson(peer->readLine()).object()["id"].toString();
                QVERIFY(!first.isEmpty());
                publish({{"event","error"},{"code","nickname_invalid"},{"request",first}});
                QTRY_VERIFY(!app.pending());
                app.saveNickname("Second");
                QTRY_VERIFY(peer->canReadLine());
                const auto second = QJsonDocument::fromJson(peer->readLine()).object()["id"].toString();
                QVERIFY(!second.isEmpty() && first != second);
                publish({{"event","nickname"},{"value","First"},{"request",first}});
                publish({{"event","nickname"},{"value","Wrong"},{"request",second},{"instance","other"}});
                publish({{"event","connection"},{"state","connecting"}});
                QTRY_COMPARE(app.network(), "Connecting");
                QVERIFY(app.pending() && app.nickname().isEmpty());
                publish({{"event","nickname"},{"value","Second"},{"request",second}});
                QTRY_COMPARE(app.nickname(), "Second");
                app.saveNickname("Local");
                QTRY_VERIFY(peer->canReadLine());
                const auto third = QJsonDocument::fromJson(peer->readLine()).object()["id"].toString();
                publish({{"event","nickname"},{"value","Unrelated"}});
                publish({{"event","error"},{"code","nickname_group_sync_failed"},{"request",second}});
                publish({{"event","error"},{"code","nickname_group_sync_failed"},{"request",third},
                         {"instance","other"}});
                publish({{"event","connection"},{"state","online"}});
                QTRY_COMPARE(app.network(), "Online");
                QVERIFY(app.pending() && app.nickname() == "Second");
                publish({{"event","nickname"},{"value","Local"}});
                publish({{"event","error"},{"code","nickname_group_sync_failed"},{"request",third}});
                QTRY_VERIFY(!app.pending());
                QCOMPARE(app.nickname(), "Local");
                QVERIFY(app.feedback().contains("Group updates"));
                peer->disconnectFromServer();
                QTRY_VERIFY(!app.connected());
            }
        }
    }

    void rejectsUnsafeSocket()
    {
        QTemporaryDir state;
        QFile wrongType(state.filePath("omaq.sock"));
        QVERIFY(wrongType.open(QIODevice::WriteOnly));
        HarborClient client;
        QSignalSpy failed(&client, &HarborClient::failed);
        client.connectTo(state.path());
        QTRY_COMPARE(failed.size(), 1);
        QCOMPARE(failed.first()[0].value<HarborClient::Failure>(), HarborClient::Failure::Unsafe);
    }

    void rejectsWrongLaunchNonceBeforeStatus()
    {
        QTemporaryDir state;
        QLocalServer server;
        QVERIFY(server.listen(state.filePath("omaq.sock")));
        QVERIFY(chmod(QFile::encodeName(server.fullServerName()).constData(), 0600) == 0);
        QVERIFY(writeMarker(state.path()));
        HarborClient client;
        QSignalSpy failed(&client, &HarborClient::failed);
        client.connectTo(state.path(), getpid(), "expected-nonce");
        QTRY_COMPARE(failed.size(), 1);
        QCOMPARE(failed.first()[0].value<HarborClient::Failure>(), HarborClient::Failure::Unsafe);
        QTRY_VERIFY(server.hasPendingConnections());
        QVERIFY(!server.nextPendingConnection()->canReadLine());
    }

    void handshake_data()
    {
        QTest::addColumn<int>("markerVersion");
        QTest::addColumn<int>("snapshotVersion");
        QTest::addColumn<bool>("wrongPid");
        QTest::addColumn<bool>("wrongInstance");
        QTest::newRow("valid") << 17 << 17 << false << false;
        QTest::newRow("old helper") << 16 << 16 << false << false;
        QTest::newRow("wrong version") << 17 << 18 << false << false;
        QTest::newRow("wrong peer") << 17 << 17 << true << false;
        QTest::newRow("wrong instance") << 17 << 17 << false << true;
    }

    void handshake()
    {
        QFETCH(int, markerVersion);
        QFETCH(int, snapshotVersion);
        QFETCH(bool, wrongPid);
        QFETCH(bool, wrongInstance);
        QTemporaryDir state;
        QLocalServer server;
        QVERIFY(server.listen(state.filePath("omaq.sock")));
        QVERIFY(chmod(QFile::encodeName(server.fullServerName()).constData(), 0600) == 0);
        QVERIFY(writeMarker(state.path(), markerVersion, getpid() + int(wrongPid)));
        HarborClient client;
        QSignalSpy ready(&client, &HarborClient::ready);
        QSignalSpy events(&client, &HarborClient::eventReceived);
        QSignalSpy failed(&client, &HarborClient::failed);
        client.connectTo(state.path());
        if (wrongPid || markerVersion < 17) {
            QTRY_COMPARE(failed.size(), 1);
            QVERIFY(ready.isEmpty());
            return;
        }

        QTRY_VERIFY(server.hasPendingConnections());
        auto *peer = server.nextPendingConnection();
        QTRY_VERIFY(peer->canReadLine());
        const auto request = QJsonDocument::fromJson(peer->readLine()).object();
        QCOMPARE(request.value("op").toString(), QString("status"));
        QJsonObject snapshot{{"event", "snapshot"}, {"request", "unrelated"},
                             {"instance", wrongInstance ? QString(32, 'b') : Instance},
                             {"protocol", snapshotVersion}, {"online", false}};
        const auto frame = [&] { return QJsonDocument(snapshot).toJson(QJsonDocument::Compact) + '\n'; };
        peer->write(frame() + "{\"event\":\"connection\",\"state\":\"online\"}\n");
        snapshot.insert("request", request.value("id"));
        peer->write(frame());
        if (wrongInstance || snapshotVersion != markerVersion) {
            QTRY_COMPARE(failed.size(), 1);
            QVERIFY(ready.isEmpty());
            return;
        }
        QTRY_COMPARE(ready.size(), 1);
        QVERIFY(events.isEmpty());
        QTRY_VERIFY(peer->canReadLine());
        QCOMPARE(QJsonDocument::fromJson(peer->readLine()).object().value("op").toString(),
                 QString("identity.ready"));
        peer->disconnectFromServer();
        QTRY_COMPARE(failed.size(), 1);
        QVERIFY(!client.authenticated());
        client.connectTo(state.path());
        QTRY_VERIFY(server.hasPendingConnections());
        auto *replacement = server.nextPendingConnection();
        QTRY_VERIFY(replacement->canReadLine());
        const auto next = QJsonDocument::fromJson(replacement->readLine()).object().value("id");
        QVERIFY(next != request.value("id"));
        replacement->write(frame());
        snapshot.insert("request", next);
        replacement->write(frame());
        QTRY_COMPARE(ready.size(), 2);
    }
};
QTEST_GUILESS_MAIN(ClientTest)
#include "client_test.moc"
