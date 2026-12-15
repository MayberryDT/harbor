#include "helpermanager.h"

#include <QDir>
#include <QTemporaryDir>
#include <QtTest>

class HelperTest : public QObject {
    Q_OBJECT
private slots:
    void startsAdoptsAndStopsRealHelper()
    {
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

        QSignalSpy ownerClosed(&owner, &HelperManager::closingFinished);
        owner.shutdown();
        QTRY_COMPARE_WITH_TIMEOUT(ownerClosed.size(), 1, 7000);
        QVERIFY2(ownerClosed.first().first().toString().isEmpty(),
                 qPrintable(ownerClosed.first().first().toString()));
        QTRY_VERIFY(!QFile::exists(profile.state + "/omaq.sock"));
    }
};
QTEST_GUILESS_MAIN(HelperTest)
#include "helper_test.moc"
