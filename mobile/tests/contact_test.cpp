#include "contactmodel.h"

#include <QtTest>

namespace {
QJsonObject friendEvent(const QString &generation, const QString &id, QChar key, const QString &status)
{
    return {{"event", "friend.info"}, {"generation", generation}, {"id", id},
            {"key", QString(64, key)}, {"name", "Test Contact"},
            {"status", status}, {"online", status != "offline"}};
}
}

class ContactTest : public QObject {
    Q_OBJECT
private slots:
    void projectsCompleteSnapshotsAndTracksStableSelection()
    {
        ContactModel model;
        model.resetSession(true);
        model.receive({{"event", "friend.list.begin"}, {"generation", "1"}});
        model.receive(friendEvent("1", "0", 'a', "offline"));
        QCOMPARE(model.count(), 0);
        model.receive({{"event", "friend.list.end"}, {"generation", "1"}});
        QCOMPARE(model.count(), 1);
        model.select(0);
        QCOMPARE(model.selectedName(), QString("Test Contact"));
        QCOMPARE(model.selectedPresence(), QString("offline"));

        model.receive({{"event", "friend.list.begin"}, {"generation", "2"}});
        model.receive(friendEvent("2", "0", 'b', "offline"));
        model.receive(friendEvent("2", "1", 'a', "online"));
        model.receive({{"event", "friend.list.end"}, {"generation", "1"}});
        QCOMPARE(model.selectedPresence(), QString("offline"));
        model.receive({{"event", "friend.list.end"}, {"generation", "2"}});
        QCOMPARE(model.count(), 2);
        QCOMPARE(model.selectedPresence(), QString("online"));
        model.resetSession(false);
        QVERIFY(!model.current());
        QCOMPARE(model.count(), 0);
        QVERIFY(model.selectedName().isEmpty());
    }

    void displaysRemoteNamesOnOneLine()
    {
        ContactModel model;
        model.resetSession(true);
        model.receive({{"event", "friend.list.begin"}, {"generation", "1"}});
        auto contact = friendEvent("1", "0", 'a', "offline");
        contact.insert("name", QStringLiteral("Test\nName\u202E"));
        model.receive(contact);
        model.receive({{"event", "friend.list.end"}, {"generation", "1"}});
        QCOMPARE(model.data(model.index(0), ContactModel::NameRole).toString(),
                 QString("Test Name"));
    }

    void duplicateOrInvalidRowsCannotBecomeAuthoritative()
    {
        ContactModel model;
        model.resetSession(true);
        model.receive({{"event", "friend.list.begin"}, {"generation", "1"}});
        model.receive(friendEvent("1", "0", 'a', "offline"));
        model.receive(friendEvent("1", "1", 'a', "online"));
        model.receive({{"event", "friend.list.end"}, {"generation", "1"}});
        QVERIFY(!model.current());
        QCOMPARE(model.count(), 0);
        model.receive({{"event", "friend.list.begin"}, {"generation", "2"}});
        model.receive({{"event", "friend.list.end"}, {"generation", "2"}});
        QVERIFY(model.current());
        QCOMPARE(model.count(), 0);
        model.receive({{"event", "friend.list.begin"}, {"generation", "invalid"}});
        QVERIFY(!model.current());
    }
};
QTEST_GUILESS_MAIN(ContactTest)
#include "contact_test.moc"
