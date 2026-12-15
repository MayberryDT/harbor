#include "helpermanager.h"

#include <QCryptographicHash>
#include <QDir>
#include <QProcess>
#include <QTemporaryDir>
#include <QtTest>
#include <sys/file.h>

class HelperTest : public QObject {
    Q_OBJECT
private slots:
    void startsAdoptsAndStopsRealHelper_data()
    {
        QTest::addColumn<bool>("cliPresent");
        QTest::newRow("mobile owns last connection") << false;
        QTest::newRow("CLI finishes shared shutdown") << true;
    }

    void startsAdoptsAndStopsRealHelper()
    {
        QFETCH(bool, cliPresent);
        const auto binary = qEnvironmentVariable("HARBOR_MOBILE_TEST_HELPER");
        QVERIFY2(!binary.isEmpty(), "Set HARBOR_MOBILE_TEST_HELPER to the built helper");
        QTemporaryDir root("/tmp/harbor-mobile-test-XXXXXX");
        QVERIFY(root.isValid());
        const DevelopmentProfile profile{root.filePath("home"), root.filePath("state"),
                                         root.filePath("runtime"), binary};
        for (const auto &path : {profile.home, profile.state, profile.runtime}) {
            QVERIFY(QDir().mkdir(path));
            QVERIFY(QFile::setPermissions(path, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner));
        }
        HelperManager owner(profile);
        QSignalSpy ownerReady(&owner, &HelperManager::ready);
        QSignalSpy ownerStatus(&owner, &HelperManager::statusChanged);
        owner.start();
        QTRY_COMPARE_WITH_TIMEOUT(ownerReady.size(), 1, 12000);
        QCOMPARE(ownerStatus.last().first().toString(), QString("Started by this app"));
        const auto snapshot = ownerReady.first().first().toJsonObject();
        QVERIFY(snapshot.value("online").isBool());
        QCOMPARE(snapshot.value("protocol").toInt(), 17);

        HarborClient adopted;
        QSignalSpy adoptedReady(&adopted, &HarborClient::ready);
        adopted.connectTo(profile.state);
        QTRY_COMPARE(adoptedReady.size(), 1);
        QCOMPARE(adoptedReady.first().first().toJsonObject().value("instance"),
                 snapshot.value("instance"));
        adopted.close();
        QVERIFY(QFile::exists(profile.state + "/omaq.sock"));

        QProcess cli;
        if (cliPresent) {
            const auto scope = QCryptographicHash::hash(QFile::encodeName(profile.state),
                                                      QCryptographicHash::Sha256).toHex().left(16);
            QFile exitMutex(profile.runtime + "/omaq-cli/" + QString::fromLatin1(scope) + "/exit.mutex");
            QVERIFY(exitMutex.open(QIODevice::ReadWrite));
            QVERIFY(flock(exitMutex.handle(), LOCK_EX | LOCK_NB) == 0);
            auto environment = QProcessEnvironment::systemEnvironment();
            environment.insert("HARBOR_HOME", profile.home);
            environment.insert("HARBOR_STATE", profile.state);
            environment.insert("XDG_RUNTIME_DIR", profile.runtime);
            cli.setProcessEnvironment(environment);
            cli.start(QStringLiteral(HARBOR_TEST_PYTHON), {QStringLiteral(HARBOR_TEST_CLI_PEER)});
            QVERIFY(cli.waitForStarted());
            QTRY_VERIFY(cli.canReadLine());
            QCOMPARE(cli.readLine().trimmed(), QByteArray("starting"));
            QTest::qWait(350);
            QVERIFY(!cli.canReadLine());
            exitMutex.close();
            QTRY_VERIFY_WITH_TIMEOUT(cli.canReadLine(), 15000);
            QCOMPARE(cli.readLine().trimmed(), QByteArray("ready"));
        }

        QSignalSpy ownerClosed(&owner, &HelperManager::closingFinished);
        owner.shutdown();
        QTRY_COMPARE_WITH_TIMEOUT(ownerClosed.size(), 1, 7000);
        const auto note = ownerClosed.first().first().toString();
        if (cliPresent) {
            QCOMPARE(note, QString("Helper left running for another client."));
            QVERIFY(QFile::exists(profile.state + "/omaq.sock"));
            cli.closeWriteChannel();
            QTRY_COMPARE_WITH_TIMEOUT(cli.state(), QProcess::NotRunning, 12000);
            QCOMPARE(cli.exitCode(), 0);
        } else {
            QVERIFY2(note.isEmpty(), qPrintable(note));
        }
        QTRY_VERIFY(!QFile::exists(profile.state + "/omaq.sock"));
    }
};
QTEST_GUILESS_MAIN(HelperTest)
#include "helper_test.moc"
