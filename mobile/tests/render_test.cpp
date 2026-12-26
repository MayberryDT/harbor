#include "appcontroller.h"
#include <QQmlApplicationEngine>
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
    void longChat()
    {
        qmlRegisterUncreatableType<AppController>("Harbor.Mobile", 1, 0, "AppController", "fixture");
        qmlRegisterAnonymousType<Conversation>("Harbor.Mobile", 1);
        AppController app({});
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
