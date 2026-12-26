#include "conversation.h"
#include <QtTest>
extern "C" {
#include "../../helper/message.h"
}

class ConversationTest : public QObject {
    Q_OBJECT
    const QString a = QString(64, 'a'), b = QString(64, 'b');
    QList<QJsonObject> writes;
    Conversation chat{[this](const QJsonObject &o) { writes.append(o); return true; }};
    QJsonObject event(QString type) {
        return {{"event", type}, {"conversation", "0"}, {"key", a}};
    }
    QJsonObject history(QJsonArray items = {}) {
        auto result = event("history");
        result["request"] = writes.last().value("id");
        result["items"] = items;
        return result;
    }
    QVariantMap entry(int i) { return chat.index(i).data(Qt::UserRole).toMap(); }
    QString state() { return entry(chat.rowCount() - 1)["state"].toString(); }
private slots:
    void init() {
        chat.start({}, {});
        chat.start("self", "one");
        chat.contacts({{a,"0"}, {b,"1"}});
        chat.open(a);
    }
    void unreadRange_data() {
        QTest::addColumn<int>("count");
        QTest::addColumn<int>("outgoing");
        for (int n : {15, 16, 30, 50, 51, 80})
            QTest::newRow(qPrintable(QString::number(n))) << n << 0;
        QTest::newRow("mixed") << 15 << 10;
        QTest::newRow("mixed-unavailable") << 40 << 15;
    }
    void unreadRange() {
        QFETCH(int, count);
        QFETCH(int, outgoing);
        QJsonArray items;
        for (int i = 0; i < qMin(count + outgoing, 50); ++i)
            items.append(QJsonObject{{"id",QString::number(i)},{"text","fixture"},{"ts",123},
                                     {"dir",i < qMin(count + outgoing, 50) - outgoing ? "in" : "out"}});
        auto tail = history(items);
        tail["unread"] = count;
        chat.receive(tail);
        const auto before = writes.size();
        chat.read(true, true);
        QCOMPARE(writes.size(), before);
        QVariantList ids;
        for (int i = 0; i < chat.rowCount(); ++i)
            ids.append(entry(i)["id"]);
        chat.read(false, true, ids);
        QCOMPARE(writes.size(), before);
        while (chat.earlier())
            chat.more();
        chat.read(true, true);
        QCOMPARE(writes.size(), before);
        if (count + outgoing > 15) {
            chat.read(true, true, ids);
            QCOMPARE(writes.size(), before);
        }
        for (int i = 0; i < chat.rowCount(); ++i)
            chat.read(true, false, {entry(i)["id"]});
        QCOMPARE(writes.size(), before);
        chat.read(true, true, {entry(chat.rowCount() - 1)["id"]});
        if (count + outgoing > 50) {
            QCOMPARE(writes.size(), before);
            QVERIFY(chat.readHint().contains("50"));
        } else {
            QCOMPARE(writes.size(), before + 1);
            QCOMPARE(writes.last()["op"].toString(), "conversation.read");
            QCOMPARE(writes.last()["key"].toString(), a);
            QCOMPARE(writes.last()["conversation"].toString(), "0");
        }
    }
    void arrivalWhileLoading() {
        auto tail = history({QJsonObject{{"id","old"},{"ts",10},{"dir","in"},{"text","old"}}});
        tail["unread"] = 1;
        auto count = event("unread");
        count["count"] = 2;
        chat.receive(count);
        auto live = event("message");
        live["id"] = "new";
        live["dir"] = "in";
        live["ts"] = 11;
        live["text"] = "new";
        chat.receive(live);
        chat.receive(tail);
        const auto before = writes.size();
        chat.read(true, true, {"new"});
        QCOMPARE(writes.size(), before);
        chat.read(true, false, {"old"});
        QCOMPARE(writes.size(), before);
        chat.read(true, true, {"new"});
        QCOMPARE(writes.size(), before + 1);
        QCOMPARE(writes.last()["op"].toString(), "conversation.read");
    }
    void evictionWhileReading() {
        chat.receive(history());
        auto count = event("unread");
        auto msg = event("message");
        msg["ts"] = 15;
        msg["dir"] = "in";
        msg["text"] = "fixture";
        for (int i = 0; i < 52; ++i) {
            if (i == 50)
                chat.follow(false);
            count["count"] = i+1;
            chat.receive(count);
            msg["id"] = QString::number(i);
            chat.receive(msg);
        }
        QCOMPARE(entry(0)["id"].toString(), "0");
        const auto before = writes.size();
        chat.follow(true);
        QCOMPARE(entry(0)["id"].toString(), "2");
        msg["id"] = "0";
        chat.receive(msg);
        QCOMPARE(entry(0)["id"].toString(), "2");
        for (int i = 0; i < chat.rowCount(); ++i)
            chat.read(true, true, {entry(i)["id"]});
        QCOMPARE(writes.size(), before);
        QVERIFY(chat.readHint().contains("50"));
    }
    void leavePinnedChat() {
        chat.receive(history());
        chat.follow(false);
        auto msg = event("message");
        msg["ts"] = 15;
        msg["dir"] = "in";
        msg["text"] = "fixture";
        for (int i = 0; i < 51; ++i) {
            msg["id"] = QString::number(i);
            chat.receive(msg);
        }
        const auto connection = connect(&chat, &Conversation::opened, this, [this] {
            chat.follow(true);
            QVERIFY(!chat.isLoaded());
            QVERIFY(chat.readHint().isEmpty());
        });
        chat.open({});
        disconnect(connection);
        QCOMPARE(chat.rowCount(), 0);
    }
    void failedSendLimit() {
        chat.receive(history());
        auto fail = event("message.failed");
        fail["code"] = "offline";
        fail["delivered"] = false;
        for (int i = 0; i < 16; ++i) {
            chat.edit(QString::number(i));
            chat.sendDraft();
            fail["request"] = writes.last().value("id");
            chat.receive(fail);
        }
        QVERIFY(!chat.warning().isEmpty());
        chat.open(b);
        chat.receive(history());
        QVERIFY(chat.warning().isEmpty());
        chat.open(a);
        chat.receive(history());
        chat.moveFailed(0, "other");
        QCOMPARE(chat.rowCount(), 16);
        chat.moveFailed(0, "0");
        QCOMPARE(chat.rowCount(), 15);
        QCOMPARE(chat.draft(), "0");
        QVERIFY(chat.warning().isEmpty());
    }
    void protectedEviction() {
        chat.receive(history());
        auto fail = event("message.failed");
        for (const QString text : {"failed","unsaved","pending"}) {
            chat.edit(text);
            chat.sendDraft();
            if (text == "pending")
                break;
            fail["request"] = writes.last().value("id");
            fail["code"] = text == "unsaved" ? "history_failed" : "offline";
            fail["delivered"] = text == "unsaved";
            chat.receive(fail);
        }
        chat.edit("draft");
        auto msg = event("message");
        msg["ts"] = 15;
        msg["dir"] = "out";
        msg["text"] = "fixture";
        for (int i = 0; i < 300; ++i) {
            msg["id"] = QString::number(i);
            chat.receive(msg);
        }
        QCOMPARE(chat.rowCount(), 53);
        QCOMPARE(entry(0)["state"].toString(), "Failed");
        QCOMPARE(entry(1)["state"].toString(), "Sent · Not saved");
        QCOMPARE(entry(2)["state"].toString(), "Pending");
        auto ack = event("receipt");
        ack["id"] = "299";
        ack["state"] = "read";
        chat.receive(ack);
        ack["state"] = "delivered";
        chat.receive(ack);
        QCOMPARE(state(), "Read");
        chat.open(b);
        QVERIFY(chat.draft().isEmpty());
        chat.open(a);
        chat.receive(history());
        QCOMPARE(chat.rowCount(), 3);
        QCOMPARE(state(), "Pending");
        chat.disconnectSession();
        chat.start("self", "two");
        chat.contacts({{a,"2"}});
        chat.receive(history());
        QCOMPARE(chat.rowCount(), 3);
        QCOMPARE(state(), "Send uncertain");
        QCOMPARE(chat.draft(), "draft");
    }
    void longSession() {
        chat.receive(history());
        chat.edit("draft");
        auto message = event("message");
        message["dir"] = "in";
        message["ts"] = 123;
        message["text"] = QString::fromUtf8("界🙂").repeated(1200);
        for (int i = 0; i < 1000; ++i) {
            message["id"] = QString::number(i);
            chat.receive(message);
            chat.receive(message);
        }
        qInfo() << "long session rows" << chat.rowCount();
        QCOMPARE(chat.draft(), "draft");
        QCOMPARE(chat.rowCount(), 50);
    }
    void switching() {
        chat.edit("draft");
        auto old = history();
        chat.open(b);
        QVERIFY(chat.draft().isEmpty());
        chat.open(a);
        QCOMPARE(chat.draft(), "draft");
        chat.receive(old);
        auto wrong = history();
        wrong["key"] = b;
        chat.receive(wrong);
        chat.sendDraft();
        QCOMPARE(writes.last()["op"].toString(), "history");
        chat.receive(history({42}));
        QVERIFY(chat.failed());
        chat.contacts({{b,"0"}});
        QVERIFY(chat.draft().isEmpty());
    }
    void overlapAndRead() {
        auto msg = event("message");
        msg["text"] = "hello";
        msg["dir"] = "in";
        msg["id"] = "first";
        msg["ts"] = 123;
        auto unread = event("unread");
        unread["count"] = 1;
        chat.receive(unread);
        chat.receive(msg);
        chat.receive(msg);
        chat.read(true, true);
        chat.receive(history({msg}));
        QCOMPARE(chat.rowCount(), 1);
        chat.read(false, true);
        chat.read(true, false);
        QCOMPARE(writes.last()["op"].toString(), "history");
        chat.read(true, true, {entry(0)["id"]});
        QCOMPARE(writes.last()["op"].toString(), "conversation.read");
        QCOMPARE(writes.last()["key"].toString(), a);
    }
    void splitUnreadAndMessage() {
        chat.receive(history());
        auto unread = event("unread");
        unread["count"] = 1;
        chat.receive(unread);
        chat.read(true, true);
        QCOMPARE(writes.last()["op"].toString(), "history");
        auto incoming = event("message");
        incoming["id"] = "one";
        incoming["ts"] = 10;
        incoming["dir"] = "in";
        incoming["text"] = "test";
        incoming["key"] = b;
        chat.receive(incoming);
        chat.read(true, true);
        QCOMPARE(writes.last()["op"].toString(), "history");
        incoming["key"] = a;
        chat.receive(incoming);
        chat.read(true, true, {entry(0)["id"]});
        QCOMPARE(writes.last()["op"].toString(), "conversation.read");
        chat.open(b);
        chat.receive(history());
        chat.read(true, true);
        QCOMPARE(writes.last()["op"].toString(), "history");
    }
    void historyBeforeEcho() {
        chat.receive(history());
        chat.edit("test");
        chat.sendDraft();
        const auto token = writes.last().value("id");
        chat.open(b);
        chat.open(a);
        QJsonObject item{{"id", "one"}, {"text", "test"}, {"dir", "out"}, {"ts", 42}};
        chat.receive(history({item}));
        item["event"] = "message";
        item["conversation"] = "0";
        item["key"] = a;
        item["request"] = token;
        chat.receive(item);
        QCOMPARE(chat.rowCount(), 1);
        QCOMPARE(state(), "Sent");
        chat.reload();
        chat.receive(history());
        QVERIFY(chat.rowCount() == 0);
    }
    void correlatedFailure() {
        chat.receive(history());
        chat.edit("test");
        chat.sendDraft();
        QJsonObject failure{{"event","message.failed"}, {"conversation","1"},
                            {"request", writes.last().value("id")}, {"code","offline"},
                            {"delivered",false}};
        chat.receive(failure);
        QCOMPARE(state(), "Pending");
        failure["conversation"] = "0";
        chat.receive(failure);
        QCOMPARE(state(), "Failed");
        QVERIFY(entry(0)["recover"].toBool());
    }
    void keyboardImagePath() {
        chat.receive(history());
        const auto before = writes.size();
        for (const QString &path : {QString("/tmp/clipboard/clipboard-fixture.png"),
                                    QString("text\nfile:///tmp/clipboard/clipboard-fixture.webp")}) {
            chat.edit(path);
            QVERIFY(!chat.warning().isEmpty());
            chat.sendDraft();
            QCOMPARE(chat.draft(), path);
            QCOMPARE(writes.size(), before);
        }
        const auto emoji = QString::fromUtf8("👩🏽‍🚀");
        chat.edit(emoji);
        QVERIFY(chat.warning().isEmpty());
        chat.sendDraft();
        QCOMPARE(writes.last()["text"].toString(), emoji);
    }
    void sending() {
        chat.receive(history());
        const QString body = QString::fromUtf8("😀").repeated(16384);
        chat.edit(body + "x");
        chat.sendDraft();
        QCOMPARE(chat.draft(), body + "x");
        chat.edit(body);
        chat.sendDraft();
        chat.sendDraft();
        QCOMPARE(chat.rowCount(), 1);
        QCOMPARE(state(), "Pending");
        auto echo = event("message");
        echo["request"] = writes.last().value("id");
        echo["id"] = "second";
        echo["ts"] = 0;
        echo["dir"] = "out";
        echo["text"] = body;
        auto ack = event("receipt");
        ack["id"] = "second";
        ack["state"] = "read";
        chat.receive(ack);
        chat.receive(echo);
        chat.receive(echo);
        ack["state"] = "delivered";
        chat.receive(ack);
        auto failure = event("message.failed");
        failure.remove("key");
        failure["request"] = echo.value("request");
        failure["delivered"] = true;
        failure["code"] = "history_failed";
        chat.receive(failure);
        QCOMPARE(state(), "Read · Not saved");
        QCOMPARE(chat.rowCount(), 1);
    }
    void reconnect() {
        chat.receive(history());
        chat.edit("one");
        chat.sendDraft();
        chat.edit("two");
        chat.disconnectSession();
        QVERIFY(chat.rowCount() == 0);
        chat.start("self", "two");
        chat.contacts({{a,"2"}});
        QCOMPARE(writes.last()["conversation"].toString(), "2");
        chat.receive(history());
        QCOMPARE(state(), "Send uncertain");
        QCOMPARE(chat.draft(), "two");
        chat.start("other", "three");
        chat.contacts({{a,"2"}});
        chat.open(a);
        QVERIFY(chat.rowCount() == 0);
        QVERIFY(chat.draft().isEmpty());
    }
    void storedTail() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        auto path = QFile::encodeName(dir.path());
        for (int i = 0; i < 56; ++i)
            QCOMPARE(omaq_message_append(path, "test", "me", QByteArray::number(i), "out"), 0);
        char *buffer = nullptr;
        size_t length = 0;
        QCOMPARE(omaq_message_history(path, "test", 100, &buffer, &length), 0);
        QByteArray data(buffer, length);
        free(buffer);
        QJsonArray items;
        for (const auto &line : data.trimmed().split('\n'))
            items.append(QJsonDocument::fromJson(line).object());
        QCOMPARE(items.size(), 50);
        chat.receive(history(items));
        QCOMPARE(chat.rowCount(), 15);
        while (chat.earlier())
            chat.more();
        QCOMPARE(chat.rowCount(), 50);
        QCOMPARE(entry(0)["body"].toString(), "6");
        QCOMPARE(entry(chat.rowCount() - 1)["body"].toString(), "55");
    }
};
QTEST_GUILESS_MAIN(ConversationTest)
#include "conversation_test.moc"
