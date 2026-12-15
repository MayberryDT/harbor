#include "harborclient.h"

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
