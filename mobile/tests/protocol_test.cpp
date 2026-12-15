#include "protocol.h"
#include <QtTest>

class ProtocolTest : public QObject {
    Q_OBJECT
private slots:
    void fragmentedAndMultiple() {
        Protocol p; QList<QJsonObject> events;
        QVERIFY(p.feed("{\"event\":", events));
        QVERIFY(events.isEmpty());
        QVERIFY(p.feed("\"one\"}\n{\"event\":\"two\"}\n", events));
        QCOMPARE(events.size(), 2);
        QCOMPARE(events[0].value("event").toString(), QString("one"));
        QCOMPARE(events[1].value("event").toString(), QString("two"));
    }
    void rejectsInvalidAndRecoversOnlyAfterReset() {
        Protocol p; QList<QJsonObject> events;
        QVERIFY(!p.feed("{broken}\n", events));
        QVERIFY(!p.feed("{}\n", events));
        p.reset();
        QVERIFY(p.feed("{}\n", events));
        QVERIFY(!p.feed("[]\n", events));
    }
    void boundsUnterminatedAndCompleteLines() {
        Protocol p; QList<QJsonObject> events;
        QVERIFY(p.feed(QByteArray(Protocol::MaxLine, 'x'), events));
        QVERIFY(!p.feed("x", events));
        p.reset();
        QVERIFY(!p.feed(QByteArray(Protocol::MaxLine + 1, 'x') + '\n', events));
    }
    void failureDoesNotPublishPartialBatch() {
        Protocol p; QList<QJsonObject> events;
        QVERIFY(!p.feed("{}\ninvalid\n", events));
        QVERIFY(events.isEmpty());
        p.reset();
        QVERIFY(p.feed("{", events));
        p.reset();
        QVERIFY(p.feed("{}\n", events));
        QCOMPARE(events.size(), 1);
    }
    void invalidUtf8AndEmptyLines() {
        Protocol p; QList<QJsonObject> events;
        QVERIFY(!p.feed(QByteArray("{\"x\":\"") + char(0xff) + "\"}\n", events));
        p.reset();
        QVERIFY(!p.feed("\n", events));
    }
};
QTEST_GUILESS_MAIN(ProtocolTest)
#include "protocol_test.moc"
