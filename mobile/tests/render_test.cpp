#include "appcontroller.h"
#include <QQmlApplicationEngine>
#include <QClipboard>
#include <QQuickItem>
#include <QQuickWindow>
#include <QtTest>

class RenderTest : public QObject {
    Q_OBJECT
    static int bubbles(QQuickItem *parent)
    {
        int count = 0;
        for (auto *child : parent->childItems())
            count += child->property("entry").isValid() && child->property("entry").toMap().contains("body")
                ? 1 : bubbles(child);
        return count;
    }

private slots:
    void initTestCase()
    {
        qmlRegisterUncreatableType<AppController>("Harbor.Mobile", 1, 0, "AppController", "fixture");
        qmlRegisterAnonymousType<Invitations>("Harbor.Mobile", 1);
        qmlRegisterAnonymousType<Conversation>("Harbor.Mobile", 1);
    }

    void completionMapping()
    {
        AppController app({});
        app.current = AppController::Ready;
        const QString key(64,'b'), other(64,'c');
        const auto code = QString("aaaa ").repeated(15) + "aaaa / " + QString("bbbb ").repeated(15) + "bbbb";
        auto *flow = app.invites();
        QJsonObject sent;
        flow->transmit = [&](const QJsonObject &op) { sent = op; return true; };
        flow->start({{"addr",QString(76,'a')},{"guardedDirectInvites",true}});
        app.chat()->start(QString(64,'a'), "fixture");
        app.model.resetSession(true);
        QQmlApplicationEngine engine;
        engine.setInitialProperties({{"controller", QVariant::fromValue(&app)}});
        engine.load(QUrl::fromLocalFile(HARBOR_MAIN_QML));
        QVERIFY(!engine.rootObjects().isEmpty());
        auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
        auto *label = window->findChild<QQuickItem *>("completionStatus");
        auto *display = window->findChild<QQuickItem *>("displayedCode");
        QVERIFY(label && display);
        int sequence = 0;
        auto project = [&](QString peer, QString state, QString id = "0") {
            const auto generation = QString::number(++sequence);
            app.model.receive({{"event","friend.list.begin"},{"generation",generation}});
            if (!peer.isEmpty())
                app.model.receive({{"event","friend.info"},{"generation",generation},{"id",id},{"key",peer},
                                   {"name","Fixture"},{"online",state != "offline"},{"status",state}});
            app.model.receive({{"event","friend.list.end"},{"generation",generation}});
        };
        auto added = [&] {
            flow->redeem("fixture");
            flow->receive({{"event","invite.redeemed"},{"kind","direct"},{"request",sent["id"]},
                           {"key",key},{"safety",code}});
            flow->mapped(app.model.mappings());
        };
        for (const auto &loss : {QString(), other, QString("invalid"), key}) {
            project(key,"offline");
            added();
            QTRY_VERIFY(label->isVisible() && label->property("text") == "Offline");
            QVERIFY(display->property("text").toString() == code);
            for (auto state : {"online", "afk"}) {
                project(key,state);
                QTRY_VERIFY(label->property("text") == "Connected");
            }
            project(loss,"online",loss == key ? "1" : "0");
            QTRY_VERIFY(!label->isVisible() && flow->receivedCode().isEmpty());
            QVERIFY(display->property("text").toString().isEmpty());
            project(key,"online");
            QVERIFY(!label->isVisible() && flow->receivedCode().isEmpty());
        }
    }

    void invitationLayout()
    {
        AppController app({});
        app.current = AppController::Ready;
        app.invites()->start({{"guardedDirectInvites",true},{"addr",QString(76,'a')}});
        QQmlApplicationEngine engine;
        engine.setInitialProperties({{"controller", QVariant::fromValue(&app)}});
        engine.load(QUrl::fromLocalFile(HARBOR_MAIN_QML));
        QVERIFY(!engine.rootObjects().isEmpty());
        auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
        auto item = [window](const char *name) { return window->findChild<QQuickItem *>(name); };
        auto bounds = [](QQuickItem *i) { return i->mapRectToScene(QRectF(QPointF(), i->size())); };
        auto *field = item("invitationInput");
        auto *add = item("redeem");
        QVERIFY(field && add && item("addContact") && item("useInvitation"));
        QTest::qWait(100);
        QTest::mouseClick(window, Qt::LeftButton, {}, bounds(item("addContact")).center().toPoint());
        QTRY_VERIFY(item("useInvitation")->isVisible());
        QTest::qWait(100);
        QTest::mouseClick(window, Qt::LeftButton, {}, bounds(item("useInvitation")).center().toPoint());
        QTRY_VERIFY(field->isVisible());
        QVERIFY(!add->isEnabled());
        if (QGuiApplication::platformName() == "offscreen") {
            auto *clipboard = QGuiApplication::clipboard();
            clipboard->setText("fixture");
            QTest::qWait(100);
            QVERIFY(field->property("text").toString().isEmpty());
            QTest::mouseClick(window, Qt::LeftButton, {}, bounds(item("pasteInvitation")).center().toPoint());
            QTRY_VERIFY(field->property("text").toString() == "fixture");
        } else {
            field->setProperty("text", "fixture");
        }
        field->forceActiveFocus();
        for (const QSize size : {QSize(300,540), QSize(1200,91)}) {
            window->resize(size);
            QTest::qWait(150);
            QRectF usable(0, 0, size.width() - (size.height() < 100 ? 80 : 0), size.height());
            QVERIFY(add->isEnabled() && usable.contains(bounds(add)));
            QVERIFY(field->width() >= 120 && usable.contains(bounds(field)));
        }
        QTest::keyClick(window, Qt::Key_Escape);
        QTRY_VERIFY(!field->isVisible() && field->property("text").toString().isEmpty());
        QVERIFY(!app.invites()->busy());
        if (QGuiApplication::platformName() == "offscreen") {
            window->resize(300, 540);
            app.invites()->receive({{"event","invite"},{"op","status"},{"url","synthetic&k=direct&"},
                                    {"expires",QDateTime::currentSecsSinceEpoch()+60}});
            for (auto name : {"addContact", "shareInvitation", "copyInvitation"}) {
                QTest::qWait(100);
                QVERIFY(item(name) && item(name)->isVisible());
                QVERIFY(QGuiApplication::clipboard()->text() == "fixture");
                QTest::mouseClick(window, Qt::LeftButton, {}, bounds(item(name)).center().toPoint());
            }
            QTRY_VERIFY(QGuiApplication::clipboard()->text() == app.invites()->link());
        }
    }

    void profileLayout()
    {
        AppController app({});
        app.current = AppController::Fresh;
        QQmlApplicationEngine engine;
        engine.setInitialProperties({{"controller", QVariant::fromValue(&app)}});
        engine.load(QUrl::fromLocalFile(HARBOR_MAIN_QML));
        QVERIFY(!engine.rootObjects().isEmpty());
        auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
        QVERIFY(window);
        auto *tabs = window->findChild<QQuickItem *>("tabs");
        auto *secret = window->findChild<QQuickItem *>("passphrase");
        auto *nickname = window->findChild<QQuickItem *>("nickname");
        auto *action = window->findChild<QQuickItem *>("profileAction");
        QVERIFY(tabs && secret && nickname && action);
        QVERIFY(!tabs->isVisible() && action->isVisible());
        for (const auto state : {AppController::Locked, AppController::Ready}) {
            app.current = state;
            emit app.changed();
            if (state == AppController::Ready) {
                tabs->setProperty("currentIndex", 2);
                nickname->setProperty("text", "Draft");
                app.version = 17;
                app.instance = "fixture";
                app.receive({{"event","nickname"},{"value","Other"}});
                emit app.changed();
                QCOMPARE(nickname->property("text").toString(), "Draft");
                app.request = "edit";
                app.submittedName = "Draft";
                app.receive({{"event","nickname"},{"value","Draft"}});
                QVERIFY(app.pending());
                tabs->setProperty("currentIndex", 0);
                tabs->setProperty("currentIndex", 2);
                QVERIFY(nickname->property("text").toString().isEmpty());
                app.receive({{"event","error"},{"code","nickname_group_sync_failed"},{"request","edit"}});
                QCOMPARE(nickname->property("text").toString(), "Draft");
                tabs->setProperty("currentIndex", 0);
                nickname->setProperty("text", "");
                tabs->setProperty("currentIndex", 2);
                QCOMPARE(nickname->property("text").toString(), "Draft");
                QVERIFY(app.feedback().contains("Group updates"));
                QVERIFY(secret->property("text").toString().isEmpty());
            } else {
                QVERIFY(!action->isEnabled());
                secret->setProperty("text", HarborClient::token("fixture-"));
                QVERIFY(secret->property("echoMode").toInt() != 0);
            }
            auto *field = state == AppController::Locked ? secret : nickname;
            for (const QSize size : {QSize(300,540), QSize(1200,91)}) {
                window->resize(size);
                QTest::qWait(100);
                QRectF usable(0, 0, size.width() - (size.height() < 100 ? 80 : 0), size.height());
                for (auto *item : {action, field}) {
                    QVERIFY(item->isVisible());
                    QVERIFY(item->width() > 80);
                    qInfo() << size << item->objectName() << item->mapRectToScene(QRectF(QPointF(), item->size()));
                    QVERIFY(usable.contains(item->mapRectToScene(QRectF(QPointF(), item->size()))));
                }
            }
        }
    }

    void layout()
    {
        AppController app({});
        app.current = AppController::Ready;
        auto *contacts = static_cast<ContactModel *>(app.contacts());
        const QString key(64, 'a');
        app.chat()->start("self", "instance");
        contacts->resetSession(true);
        contacts->receive({{"event","friend.list.begin"},{"generation","1"}});
        contacts->receive({{"event","friend.info"},{"generation","1"},{"id","0"},{"key",key},
                           {"name",QString("Long name ").repeated(10)},{"online",true},{"status","online"}});
        contacts->receive({{"event","friend.list.end"},{"generation","1"}});
        app.selectContact(0);
        QList<QJsonObject> writes;
        Conversation chat([&](const QJsonObject &request) { writes.append(request); return true; });
        chat.start("self", "instance");
        chat.contacts({{key,"0"}});
        chat.open(key);
        chat.receive({{"event","history"},{"conversation","0"},{"key",key},
                      {"request",writes.last()["id"]},{"items",QJsonArray{}}});
        QVERIFY(chat.isLoaded());
        QQmlApplicationEngine engine;
        engine.setInitialProperties({{"controller", QVariant::fromValue(&app)},
                                     {"chat", QVariant::fromValue(&chat)}, {"textScale",1.3}});
        engine.load(QUrl::fromLocalFile(HARBOR_MAIN_QML));
        QVERIFY(!engine.rootObjects().isEmpty());
        auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
        QVERIFY(window);
        auto *send = window->findChild<QQuickItem *>("send");
        auto *editor = window->findChild<QQuickItem *>("editor");
        auto *back = window->findChild<QQuickItem *>("back");
        auto *timeline = window->findChild<QQuickItem *>("timeline");
        auto *safety = window->findChild<QQuickItem *>("viewSafety");
        auto *compactSafety = window->findChild<QQuickItem *>("compactSafety");
        QVERIFY(send && editor && back && timeline && safety && compactSafety);
        auto rect = [](QQuickItem *item) { return item->mapRectToScene(item->boundingRect()); };
        auto arrive = [&](int id) {
            chat.receive({{"event","message"},{"key",key},{"conversation","0"},
                          {"id",QString::number(id)},{"ts",123},{"dir","in"},
                          {"text",QString("Message %1 with a longer line that wraps on a narrow screen.").arg(id)}});
        };
        for (int id = 1; id <= 10; ++id)
            arrive(id);
        for (auto size : {QSize(300,540), QSize(540,160), QSize(320,410)}) {
            window->resize(size);
            QVERIFY(!send->isEnabled());
            chat.edit("First line 🙂\nSecond line\nThird line");
            QTest::qWait(80);
            qInfo() << size << rect(back) << rect(timeline) << rect(editor) << rect(send);
            auto *action = window->property("compact").toBool() ? compactSafety : safety;
            QVERIFY(action->isVisible() && action->isEnabled());
            QVERIFY(QRectF(QPointF(), size).contains(rect(action)));
            QVERIFY(send->isEnabled() && send->width() > 0 && timeline->height() > 0);
            QVERIFY(rect(send).right() <= size.width() - window->property("keyboardClearance").toInt());
            QVERIFY(rect(send).bottom() <= size.height());
            QVERIFY(send->width() >= 48 && send->height() >= 48);
            QVERIFY(editor->width() > 80 && rect(editor).right() <= rect(send).left());
            QVERIFY(rect(back).top() >= 0 && rect(back).bottom() <= rect(timeline).top());
            QVERIFY(rect(timeline).bottom() <= rect(send).top());
            chat.edit("/tmp/clipboard/clipboard-image");
            QVERIFY(!send->isEnabled());
            QTest::qWait(60);
            QVERIFY(rect(send).bottom() <= size.height());
            chat.edit({});
        }
        // Omalauncher leaves this much height above the landscape keyboard and extra keys.
        auto *composer = window->findChild<QQuickItem *>("composer");
        QVERIFY(composer);
        window->setProperty("textScale", 1.2);
        const QString draft = "First line\nSecond line\nThird line";
        chat.edit(draft);
        editor->forceActiveFocus();
        window->resize(1200, 91);
        QTest::qWait(100);
        const QRectF screen(0, 0, 1200 - 80, 91);
        for (auto *item : {back, compactSafety, timeline, composer, send})
            QVERIFY(item->isVisible() && screen.contains(rect(item)));
        QVERIFY(rect(back).right() <= rect(timeline).left());
        QVERIFY(rect(timeline).right() <= rect(composer).left());
        QVERIFY(rect(composer).right() <= rect(send).left());
        QVERIFY(timeline->height() >= 80 && timeline->property("atYEnd").toBool());
        QVERIFY(composer->height() >= editor->property("implicitHeight").toReal());
        QVERIFY(send->isEnabled() && send->height() >= 48);
        QCOMPARE(editor->property("text").toString(), draft);
        chat.edit("/tmp/clipboard/clipboard-image");
        QTRY_VERIFY(!timeline->isVisible() && !send->isEnabled());
        auto *jump = window->findChild<QQuickItem *>("compactJump");
        QVERIFY(jump);
        timeline->setProperty("following", false);
        arrive(99);
        QVERIFY(timeline->property("incoming").toBool() && !jump->isVisible());
        chat.edit(draft);
        QTRY_VERIFY(jump->isVisible());
        QVERIFY(QMetaObject::invokeMethod(timeline, "latest"));
        window->setProperty("textScale", 1.3);
        // A warning leaves just the timestamp at the bottom in compact landscape.
        window->resize(540, 160);
        window->requestActivate();
        chat.edit("/tmp/clipboard/clipboard-image");
        QTRY_VERIFY(window->isActive() && timeline->height() < 35);
        const auto beforeRead = writes.size();
        chat.receive({{"event","unread"},{"key",key},{"conversation","0"},{"count",1}});
        arrive(11);
        QTest::qWait(850);
        QCOMPARE(writes.size(), beforeRead);
        window->resize(320, 540);
        chat.edit({});
        QTRY_COMPARE(writes.size(), beforeRead + 1);
        QCOMPARE(writes.last()["op"].toString(), "conversation.read");
        chat.edit("Tap once");
        const auto before = writes.size();
        const auto center = rect(send).center().toPoint();
        QTest::mouseClick(window, Qt::LeftButton, {}, center);
        QTest::mouseClick(window, Qt::LeftButton, {}, center);
        QCOMPARE(writes.size(), before + 1);
        QVERIFY(chat.draft().isEmpty());
        QVERIFY(editor->property("text").toString().isEmpty());
        QVERIFY(editor->property("placeholderText").toString().isEmpty());
        QTest::qWait(80);
        timeline->setProperty("following", false);
        timeline->setProperty("contentY", 650);
        QVERIFY(QMetaObject::invokeMethod(timeline, "rememberRow"));
        auto *row = timeline->property("readingRow").value<QQuickItem *>();
        QVERIFY(row);
        const auto offset = rect(row).top() - rect(timeline).top();
        arrive(12);
        window->resize(660, 200);
        QTest::qWait(100);
        QVERIFY(timeline->property("incoming").toBool());
        QVERIFY(qAbs(rect(row).top() - rect(timeline).top() - offset) <= 1);
        QVERIFY(QMetaObject::invokeMethod(timeline, "latest"));
        QTRY_VERIFY(timeline->property("atYEnd").toBool());
        auto *tabs = window->findChild<QQuickItem *>("tabs");
        auto *diagnostics = window->findChild<QQuickItem *>("diagnostics");
        auto *tab = window->findChild<QQuickItem *>("diagnosticsTab");
        QVERIFY(tabs && diagnostics && tab);
        window->resize(300, 540);
        tabs->setProperty("currentIndex", 1);
        QTRY_VERIFY(diagnostics->isVisible());
        QTest::qWait(100);
        auto *label = tab->property("contentItem").value<QQuickItem *>();
        QVERIFY(label && label->property("contentWidth").toReal() <= label->width());
        QVERIFY(diagnostics->property("contentWidth").toReal() <= diagnostics->width());
        tabs->setProperty("currentIndex", 0);

        // Omalauncher may keep the keyboard and extra keys open after Back.
        window->resize(1200, 91);
        QTRY_VERIFY(back->isVisible() && window->property("sideBySide").toBool());
        QTest::qWait(100);
        QTest::mouseClick(window, Qt::LeftButton, {}, rect(back).center().toPoint());
        auto *list = window->findChild<QQuickItem *>("contacts");
        QVERIFY(list);
        QTRY_VERIFY(list->isVisible());
        QTest::qWait(100);
        auto *first = list->property("currentItem").value<QQuickItem *>();
        QVERIFY(first && first->isVisible());
        QVERIFY(rect(list).contains(rect(first)));
        QVERIFY(screen.contains(rect(first)));
        QVERIFY(screen.contains(rect(tab)));
        QTest::mouseClick(window, Qt::LeftButton, {}, rect(first).center().toPoint());
        QTRY_VERIFY(back->isVisible());
    }

    void longChat()
    {
        AppController app({});
        app.current = AppController::Ready;
        auto *contacts = static_cast<ContactModel *>(app.contacts());
        auto *chat = app.chat();
        const QString key(64, 'a');
        chat->start("self", "instance");
        contacts->resetSession(true);
        contacts->receive({{"event","friend.list.begin"},{"generation","1"}});
        contacts->receive({{"event","friend.info"},{"generation","1"},{"id","0"},{"key",key},
                           {"name","Fixture"},{"online",true},{"status","online"}});
        contacts->receive({{"event","friend.list.end"},{"generation","1"}});
        app.selectContact(0);
        QQmlApplicationEngine engine;
        engine.setInitialProperties({{"controller", QVariant::fromValue(&app)}});
        engine.load(QUrl::fromLocalFile(HARBOR_MAIN_QML));
        QVERIFY(!engine.rootObjects().isEmpty());
        auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
        QVERIFY(window);
        const QString large = QString::fromUtf8("界🙂").repeated(1200);
        QElapsedTimer clock;
        clock.start();
        int peak = 0;
        for (int i = 0; i < 120; ++i) {
            QJsonObject msg{{"event","message"},{"key",key},{"conversation","0"},
                            {"id",QString::number(i)},{"ts",123},{"dir",i % 2 ? "in" : "out"},
                            {"text",i % 12 ? QString("fixture") : large}};
            chat->receive(msg);
            chat->receive(msg);
            if (!(i % 2)) {
                for (const QString state : {"read","delivered"})
                    chat->receive({{"event","receipt"},{"key",key},{"conversation","0"},
                                   {"id",msg.value("id")},{"state",state}});
            }
            QCoreApplication::processEvents();
            QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
            peak = qMax(peak, bubbles(window->contentItem()));
        }
        qInfo() << "rows" << chat->rowCount() << "peak delegates" << peak << "ms" << clock.elapsed();
        QVERIFY(peak > 0);
        QVERIFY(peak <= 50);
        QVERIFY(chat->rowCount() <= 50);
    }
};
QTEST_MAIN(RenderTest)
#include "render_test.moc"
