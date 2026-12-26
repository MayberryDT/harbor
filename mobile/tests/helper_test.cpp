#include "helpermanager.h"

#include <QCryptographicHash>
#include <QDir>
#include <QProcess>
#include <QTemporaryDir>
#include <QTextStream>
#include <QtTest>
#include <sys/file.h>

class HelperTest : public QObject {
    Q_OBJECT
private slots:
    void delayedRealHelperStartup_data()
    {
        QTest::addColumn<bool>("secondMobile");
        QTest::addColumn<bool>("withholdStartup");
        QTest::newRow("close during cold start") << false << false;
        QTest::newRow("close reports unverified startup") << false << true;
        QTest::newRow("two cold starts share one helper") << true << false;
    }

    void delayedRealHelperStartup()
    {
        QFETCH(bool, secondMobile);
        QFETCH(bool, withholdStartup);
        const auto binary = qEnvironmentVariable("HARBOR_MOBILE_TEST_HELPER");
        QVERIFY2(!binary.isEmpty(), "Set HARBOR_MOBILE_TEST_HELPER to the built helper");
        QTemporaryDir root("/tmp/harbor-mobile-test-XXXXXX");
        QVERIFY(root.isValid());
        const DevelopmentProfile profile{root.filePath("home"), root.filePath("state"),
                                         root.filePath("runtime"), root.filePath("delayed-helper")};
        for (const auto &path : {profile.home, profile.state, profile.runtime}) {
            QVERIFY(QDir().mkdir(path));
            QVERIFY(QFile::setPermissions(path, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner));
        }
        QFile launcher(profile.helper);
        QVERIFY(launcher.open(QIODevice::WriteOnly, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner));
        const QByteArray script = R"(#!/bin/sh
set -eu
: > "$XDG_RUNTIME_DIR/waiting"
printf 'launch\n' >> "$XDG_RUNTIME_DIR/launches"
for attempt in $(seq 200); do
    [ -d "$XDG_RUNTIME_DIR" ] || exit 1
    if [ -f "$XDG_RUNTIME_DIR/release" ]; then
        exec "$HARBOR_MOBILE_TEST_HELPER"
    fi
    sleep 0.05
done
exit 1
)";
        QCOMPARE(launcher.write(script), script.size());
        launcher.close();

        HelperManager owner(profile);
        QSignalSpy closed(&owner, &HelperManager::closingFinished);
        QSignalSpy ready(&owner, &HelperManager::ready);
        owner.start();
        QTRY_VERIFY(QFile::exists(profile.runtime + "/waiting"));
        // The launcher has started, but only exec can bring up the real helper.
        QVERIFY(!QFile::exists(profile.state + "/omaq.protocol"));
        QProcess observer;
        if (secondMobile) {
            observer.start(QCoreApplication::applicationFilePath(),
                           {"--observe-startup", profile.home, profile.state, profile.runtime, profile.helper});
            QVERIFY(observer.waitForStarted());
            QTRY_VERIFY(observer.canReadLine());
            QCOMPARE(observer.readLine().trimmed(), QByteArray("waiting"));
        } else {
            owner.shutdown();
            QVERIFY(closed.isEmpty());
        }
        if (!withholdStartup) {
            QFile release(profile.runtime + "/release");
            QVERIFY(release.open(QIODevice::WriteOnly));
        }

        if (secondMobile) {
            QTRY_COMPARE_WITH_TIMEOUT(ready.size(), 1, 12000);
            QTRY_COMPARE_WITH_TIMEOUT(observer.state(), QProcess::NotRunning, 12000);
            QCOMPARE(observer.exitStatus(), QProcess::NormalExit);
            QCOMPARE(observer.exitCode(), 0);
            QCOMPARE(observer.readAllStandardOutput().trimmed(),
                     ready.first().first().toJsonObject().value("instance").toString().toLatin1());
            QFile launches(profile.runtime + "/launches");
            QVERIFY(launches.open(QIODevice::ReadOnly));
            QCOMPARE(launches.readAll(), QByteArray("launch\n"));
            owner.shutdown();
        }

        QTRY_COMPARE_WITH_TIMEOUT(closed.size(), 1, 14000);
        const auto note = closed.first().first().toString();
        QTRY_VERIFY(!QFile::exists(profile.state + "/omaq.sock"));
        if (withholdStartup) {
            QCOMPARE(note, QString("The helper could not be verified before close and may still be running."));
            QVERIFY(!QFile::exists(profile.state + "/omaq.protocol"));
            return;
        }
        QVERIFY2(note.isEmpty(), qPrintable(note));
        QVERIFY(QFile::exists(profile.home + "/tox.save"));
    }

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
        QSet<QString> rejected;
        connect(&adopted, &HarborClient::eventReceived, this, [&](const QJsonObject &event) {
            if (event.value("conversation") == "0" && event.value("request") == "fixture")
                rejected.insert(event.value("event").toString());
        });
        // The fresh profile has no friend zero. No operation may bind by number alone.
        for (const QString op : {"history", "msg.send"}) {
            QJsonObject request{{"op", op}, {"conversation", "0"}, {"key", QString(64, 'a')},
                                {"id", "fixture"}};
            if (op == "msg.send")
                request.insert("text", "fixture");
            QVERIFY(adopted.chatRequest(request));
        }
        QTRY_VERIFY(rejected.contains("history.failed") && rejected.contains("message.failed"));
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

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    const auto args = app.arguments();
    if (args.size() == 6 && args[1] == "--observe-startup") {
        HelperManager observer({args[2], args[3], args[4], args[5]});
        QTextStream output(stdout);
        bool reportedWaiting = false;
        QObject::connect(&observer, &HelperManager::statusChanged, &app,
                         [&](const QString &, const QString &ipc, const QString &) {
            if (!reportedWaiting && ipc == "Disconnected") {
                reportedWaiting = true;
                output << "waiting" << Qt::endl;
            }
        });
        QObject::connect(&observer, &HelperManager::ready, &app, [&](const QJsonObject &snapshot) {
            output << snapshot.value("instance").toString() << Qt::endl;
            observer.shutdown();
        });
        QObject::connect(&observer, &HelperManager::closingFinished, &app, [&](const QString &note) {
            app.exit(note.isEmpty() ? 0 : 1);
        });
        QTimer::singleShot(0, &observer, &HelperManager::start);
        QTimer::singleShot(15000, &app, [&] { app.exit(1); });
        return app.exec();
    }
    HelperTest tests;
    return QTest::qExec(&tests, argc, argv);
}
#include "helper_test.moc"
