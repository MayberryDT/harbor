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
    void invitationTimeout()
    {
        int attempts = 0;
        Invitations flow([&](const QJsonObject &) { ++attempts; return true; });
        const QJsonObject status{{"addr",QString(76,'a')},{"guardedDirectInvites",true}};
        QSignalSpy refresh(&flow, &Invitations::reconcile);
        flow.start(status);
        flow.create(true, false);
        QTRY_COMPARE_WITH_TIMEOUT(refresh.size(), 1, 12000);
        QVERIFY(!flow.available() && !flow.busy());
        flow.start(status);
        QVERIFY(flow.unconfirmed() && !flow.feedback().isEmpty());
        QCOMPARE(attempts, 1);
    }

    void delayedSafetyCode()
    {
        QJsonObject sent;
        Invitations flow([&](const QJsonObject &op) { sent = op; return true; });
        const QString peer(64, 'b'), other(64, 'c');
        flow.start({{"addr",QString(76,'a')}});
        flow.viewCode(peer, "1");
        const auto code = QString("aaaa ").repeated(15) + "aaaa / " + QString("bbbb ").repeated(15) + "bbbb";
        QJsonObject reply{{"event","safety"},{"request",sent["id"]},{"conversation","1"},{"code",code}};
        flow.checkSelection(other, "2");
        flow.receive(reply);
        QVERIFY(!flow.loadingCode() && flow.receivedCode().isEmpty());
        flow.viewCode(peer, "1");
        flow.receive(reply);
        QVERIFY(flow.loadingCode() && flow.receivedCode().isEmpty());
        reply.insert("request", sent["id"]);
        reply.insert("conversation", "2");
        flow.receive(reply);
        QVERIFY(!flow.loadingCode() && flow.receivedCode().isEmpty());
        flow.viewCode(peer, "1");
        reply.insert("request", sent["id"]);
        reply.insert("conversation", "1");
        flow.dismissCode();
        flow.receive(reply);
        QVERIFY(flow.receivedCode().isEmpty());
    }

    void consentAndCorrelation()
    {
        QList<QJsonObject> writes;
        Invitations flow([&](const QJsonObject &op) { writes.append(op); return true; });
        QSignalSpy opens(&flow, &Invitations::openContact);
        const QString self(64, 'a'), peer(64, 'b');
        QJsonObject status{{"addr",self + QString(12,'0')}};
        flow.start(status);
        flow.redeem("input");
        QVERIFY(writes.isEmpty());
        status.insert("guardedDirectInvites", true);
        flow.start(status);
        flow.create(false, false);
        QVERIFY(writes.isEmpty());
        flow.create(true, false);
        QVERIFY(writes.size() == 1 && !writes.first().contains("accept"));
        QJsonObject link{{"event","invite"},{"op","create"},{"url","fixture&k=direct&"},
                         {"expires",QDateTime::currentSecsSinceEpoch()+300},
                         {"request",writes.first().value("request")}};
        flow.receive(link);
        QVERIFY(!flow.busy() && flow.policy().contains("approval"));
        const auto code = QString("aaaa ").repeated(15) + "aaaa / " + QString("bbbb ").repeated(15) + "bbbb";
        QJsonObject claim{{"event","request"},{"kind","direct"},{"key",peer},{"safety",code}};
        flow.receive(claim);
        flow.mismatch();
        flow.decide(true);
        QVERIFY(flow.conflict() && writes.size() == 2);
        flow.decide(false);
        flow.decide(false);
        QVERIFY(writes.size() == 2 && writes.last()["key"] == peer && !writes.last()["accept"].toBool());
        flow.receive({{"event","contact.decided"},{"request","stale"},{"ok",true}});
        QVERIFY(flow.busy());
        flow.receive({{"event","invite"},{"op","clear"},{"url",""},{"expires",0}});
        flow.receive({{"event","contact.decided"},{"request",writes.last()["id"]},{"ok",true}});
        QVERIFY(!flow.busy() && flow.safety().isEmpty());
        status.insert("bearerInvites",true);
        flow.start(status);
        link.remove("request");
        link.insert("op","status");
        flow.receive(link);
        flow.revoke(true,false,true);
        QVERIFY(writes.size() == 3 && writes.last()["op"] == "invite.revoke");
        flow.receive({{"event","invite"},{"op","revoke"},{"url",""},{"expires",0},
                      {"request",writes.last()["request"]}});
        QVERIFY(writes.size() == 4 && writes.last()["accept"].toBool());
        flow.start(status);
        flow.receive(link);
        flow.receive(claim);
        flow.receive({{"event","request.conflict"},{"kind","direct"},{"key",QString(64,'c')}});
        flow.decide(true);
        QVERIFY(flow.conflict() && writes.size() == 4);
        flow.start(status);
        flow.redeem("input");
        flow.redeem("input");
        QVERIFY(writes.size() == 5 && writes.last()["kind"] == "direct");
        claim.insert("event","invite.redeemed");
        claim.insert("request","old");
        flow.receive(claim);
        flow.mapped({{peer,"1"}});
        QVERIFY(opens.isEmpty());
        claim.insert("request",writes.last()["id"]);
        flow.receive(claim);
        flow.mapped({{QString(64,'c'),"1"}});
        QVERIFY(opens.isEmpty());
        flow.mapped({{peer,"2"}});
        QVERIFY(opens.size() == 1 && opens.first().first() == peer);
        flow.receive(link);
        flow.receive({{"event","request"},{"kind","direct"},{"key",peer},{"safety",code}});
        flow.decide(true);
        QVERIFY(flow.receivedCode().isEmpty());
        flow.start();
        QVERIFY(flow.receivedCode().isEmpty() && !flow.available());
    }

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
        QString oldProbe, oldSafety;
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
                     {"guardedDirectInvites",true},{"request", status.value("id")}, {"online", true}, {"addr", QString(76, migration ? 'e' : 'c')}});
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
            publish({{"event","invite"},{"op","status"},{"url","test&k=direct&"},
                     {"expires",QDateTime::currentSecsSinceEpoch()+120}});
            const QString one = migration ? "dddd" : "bbbb", two = migration ? "eeee" : "cccc";
            publish({{"event","request"},{"kind","direct"},{"key",key},
                     {"safety",(one+" ").repeated(15)+one+" / "+(two+" ").repeated(15)+two}});
            publish({{"event", "friend.list.begin"}, {"generation", "1"}});
            publish({{"event", "friend.info"}, {"generation", "1"}, {"id", id}, {"key", key},
                     {"name", slot}, {"status", "online"}, {"online", true}});
            publish({{"event", "friend.list.end"}, {"generation", "1"}});
            publish({{"event","unread"},{"conversation",id},{"key",key},{"count",1}});
            peer->flush();
            QTest::qWait(30);
            QVERIFY(!exposed && !peer->bytesAvailable() && app.invites()->safety().isEmpty());
            if (cycle != 2 || migration)
                publish({{"event","identity.primary"},{"uncertain",false}});
            publish({{"event","helper.probe"},{"request",oldProbe},{"instance",Instance}});
            publish({{"event","helper.probe"},{"request",probe},{"instance","other"}});
            peer->flush();
            QTest::qWait(30);
            QVERIFY(!exposed && !peer->bytesAvailable() && app.invites()->safety().isEmpty());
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
                QVERIFY(!exposed && !peer->bytesAvailable() && app.invites()->safety().isEmpty());
                app.connectHelper();
                continue;
            }
            watching = false;
            publish({{"event","helper.probe"},{"request",probe},{"instance",Instance}});
            QTRY_COMPARE(app.state(), AppController::Ready);
            QTRY_COMPARE(app.contactCount(), 1);
            QVERIFY(!app.invites()->safety().isEmpty());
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
            app.viewSafetyCode();
            QTRY_VERIFY(peer->canReadLine());
            const auto safety = QJsonDocument::fromJson(peer->readLine()).object();
            QVERIFY(safety["op"] == "safety.get" && safety["key"] == key && safety["conversation"] == id);
            const auto token = safety["id"].toString();
            QVERIFY(!token.isEmpty() && token != oldSafety);
            QJsonObject reply{{"event","safety"},{"conversation",id},{"request",oldSafety},
                              {"code",(one+" ").repeated(15)+one+" / "+(two+" ").repeated(15)+two}};
            publish(reply);
            reply.insert("request",token);
            reply.insert("instance","other");
            publish(reply);
            peer->flush();
            QTest::qWait(40);
            QVERIFY(app.invites()->loadingCode() && app.invites()->receivedCode().isEmpty());
            reply.remove("instance");
            oldSafety = token;
            if (cycle == 3) {
                publish({{"event", "snapshot"}, {"instance", Instance}, {"locked", true}});
                QTRY_COMPARE(app.contactCount(), 0);
                publish(reply);
                QTest::qWait(40);
                QVERIFY(!app.invites()->loadingCode() && app.invites()->receivedCode().isEmpty());
                QVERIFY(app.chat()->draft().isEmpty());
            } else if (!cycle) {
                app.chat()->edit(draft);
                peer->disconnectFromServer();
                QTRY_VERIFY(!app.connected());
                QVERIFY(app.chat()->draft().isEmpty());
            } else {
                QCOMPARE(app.chat()->draft(), draft);
                publish(reply);
                QTRY_VERIFY(!app.invites()->receivedCode().isEmpty());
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
                QVERIFY(app.invites()->receivedCode().isEmpty());
                app.viewSafetyCode();
                QTRY_VERIFY(peer->canReadLine());
                reply.insert("request", QJsonDocument::fromJson(peer->readLine()).object()["id"]);
                publish({{"event","friend.list.begin"},{"generation","4"}});
                publish({{"event","friend.info"},{"generation","4"},{"id",id},{"key",QString(64,'f')},
                         {"name","Replacement"},{"online",false},{"status","offline"}});
                publish({{"event","friend.list.end"},{"generation","4"}});
                QTRY_VERIFY(app.selectedName().isEmpty());
                app.selectContact(0);
                publish(reply);
                QTest::qWait(40);
                QVERIFY(!app.invites()->loadingCode() && app.invites()->receivedCode().isEmpty());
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
