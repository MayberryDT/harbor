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
    QString state() { return chat.messages().last().toMap()["state"].toString(); }
private slots:
    void init() {
        chat.start({}, {});
        chat.start("self", "one");
        chat.contacts({{a,"0"}, {b,"1"}});
        chat.open(a);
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
        chat.submit();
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
        QCOMPARE(chat.messages().size(), 1);
        chat.read(false, true);
        chat.read(true, false);
        QCOMPARE(writes.last()["op"].toString(), "history");
        chat.read(true, true);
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
        chat.read(true, true);
        QCOMPARE(writes.last()["op"].toString(), "conversation.read");
        chat.open(b);
        chat.receive(history());
        chat.read(true, true);
        QCOMPARE(writes.last()["op"].toString(), "history");
    }
    void historyBeforeEcho() {
        chat.receive(history());
        chat.edit("test");
        chat.submit();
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
        QCOMPARE(chat.messages().size(), 1);
        QCOMPARE(state(), "Sent");
        chat.reload();
        chat.receive(history());
        QVERIFY(chat.messages().isEmpty());
    }
    void correlatedFailure() {
        chat.receive(history());
        chat.edit("test");
        chat.submit();
        QJsonObject failure{{"event","message.failed"}, {"conversation","1"},
                            {"request", writes.last().value("id")}, {"code","offline"},
                            {"delivered",false}};
        chat.receive(failure);
        QCOMPARE(state(), "Pending");
        failure["conversation"] = "0";
        chat.receive(failure);
        QCOMPARE(state(), "Failed");
        QVERIFY(chat.messages().first().toMap()["recover"].toBool());
    }
    void keyboardImagePath() {
        chat.receive(history());
        const auto before = writes.size();
        for (const QString &path : {QString("/tmp/clipboard/clipboard-fixture.png"),
                                    QString("text\nfile:///tmp/clipboard/clipboard-fixture.webp")}) {
            chat.edit(path);
            QVERIFY(!chat.warning().isEmpty());
            chat.submit();
            QCOMPARE(chat.draft(), path);
            QCOMPARE(writes.size(), before);
        }
        const auto emoji = QString::fromUtf8("👩🏽‍🚀");
        chat.edit(emoji);
        QVERIFY(chat.warning().isEmpty());
        chat.submit();
        QCOMPARE(writes.last()["text"].toString(), emoji);
    }
    void sending() {
        chat.receive(history());
        const QString body = QString::fromUtf8("😀").repeated(16384);
        chat.edit(body + "x");
        chat.submit();
        QCOMPARE(chat.draft(), body + "x");
        chat.edit(body);
        chat.submit();
        chat.submit();
        QCOMPARE(chat.messages().size(), 1);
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
        QCOMPARE(chat.messages().size(), 1);
    }
    void reconnect() {
        chat.receive(history());
        chat.edit("one");
        chat.submit();
        chat.edit("two");
        chat.disconnectSession();
        QVERIFY(chat.messages().isEmpty());
        chat.start("self", "two");
        chat.contacts({{a,"2"}});
        QCOMPARE(writes.last()["conversation"].toString(), "2");
        chat.receive(history());
        QCOMPARE(state(), "Send uncertain");
        QCOMPARE(chat.draft(), "two");
        chat.start("other", "three");
        chat.contacts({{a,"2"}});
        chat.open(a);
        QVERIFY(chat.messages().isEmpty());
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
        QCOMPARE(chat.messages().size(), 15);
        while (chat.earlier())
            chat.more();
        QCOMPARE(chat.messages().size(), 50);
        QCOMPARE(chat.messages().first().toMap()["body"].toString(), "6");
        QCOMPARE(chat.messages().last().toMap()["body"].toString(), "55");
    }
};
QTEST_GUILESS_MAIN(ConversationTest)
#include "conversation_test.moc"
