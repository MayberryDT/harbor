#include "appcontroller.h"

#include <QJsonDocument>
#include <QProcess>
#include <QTemporaryDir>
#include <QtTest>

class IdentityTest : public QObject {
    Q_OBJECT
    QTemporaryDir root;
    DevelopmentProfile profile(const QString &slot)
    {
        const auto base = root.filePath(slot);
        return {base + "/home", base + "/state", base + "/runtime",
                qEnvironmentVariable("HARBOR_MOBILE_TEST_HELPER"), true};
    }

    static void closeApp(AppController &app, const DevelopmentProfile &p)
    {
        app.requestClose();
        QTRY_VERIFY_WITH_TIMEOUT(app.canClose(), 8000);
        QTRY_VERIFY(!QFile::exists(p.state + "/omaq.sock"));
    }

private slots:
    void invitations()
    {
        const auto a = profile("issuer");
        const auto b = profile("recipient");
        AppController issuer(a), recipient(b);
        for (auto *app : {&issuer, &recipient}) {
            app->connectHelper();
            app->createIdentity();
            QTRY_COMPARE_WITH_TIMEOUT(app->state(), AppController::Ready, 12000);
            QVERIFY(app->invites()->available() && app->invites()->standard());
        }
        auto *out = issuer.invites();
        auto *in = recipient.invites();
        out->create(false, false);
        out->create(true, true);
        QTRY_VERIFY(!out->busy() && !out->link().isEmpty());
        QVERIFY(out->policy().contains("Anyone"));
        const auto original = out->link();
        const auto ttl = [](const QString &s) {
            return s.section("&e=", 1).section('&', 0, 0).toLongLong() - QDateTime::currentSecsSinceEpoch();
        };
        QVERIFY(ttl(original) > 86380 && ttl(original) <= 86400);
        bool cleared = false;
        connect(out, &Invitations::changed, this, [&] { cleared |= out->link().isEmpty(); });
        issuer.connectHelper();
        QTRY_VERIFY(cleared && issuer.state() == AppController::Ready && out->link() == original);
        out->revoke(true, true, true);
        QTRY_VERIFY(!out->busy() && !out->link().isEmpty() && out->link() != original);
        QVERIFY(out->policy().contains("approval"));
        const auto link = out->link();
        QVERIFY(ttl(link) > 280 && ttl(link) <= 300);
        in->redeem("malformed");
        QTRY_VERIFY(!in->busy() && in->feedback().contains("Invalid"));
        in->redeem(link.section("&k=", 0, 0) + "&k=group&g=" + QString(64,'a') + "&r=member");
        QTRY_VERIFY(!in->busy() && in->feedback().contains("Group"));
        in->redeem(link.section("&e=", 0, 0) + "&e=1&k=" + link.section("&k=", 1));
        QTRY_VERIFY(!in->busy() && in->feedback().contains("expired"));
        QCOMPARE(recipient.contactCount(), 0);
        in->redeem(QString(link).replace("harbor:", "omaq:"));
        in->redeem(original);
        QTRY_VERIFY(!in->busy() && recipient.contactCount() == 1);
        QVERIFY(!recipient.selectedName().isEmpty() && !in->receivedCode().isEmpty());
        const auto expected = in->receivedCode();
        in->dismissCode();
        recipient.chat()->edit("pending draft");
        recipient.selectContact(-1);
        recipient.selectContact(0);
        recipient.viewSafetyCode();
        QTRY_VERIFY(in->receivedCode() == expected);
        in->dismissCode();
        recipient.selectContact(-1);
        in->redeem(link);
        QTRY_VERIFY(!in->busy() && !recipient.selectedName().isEmpty());
        QCOMPARE(recipient.contactCount(), 1);
        QVERIFY(recipient.chat()->draft() == "pending draft");
        QString changed = link;
        changed.back() = changed.back() == 'a' ? 'b' : 'a';
        recipient.selectContact(-1);
        in->redeem(changed);
        QTRY_VERIFY(!in->busy() && in->feedback().contains("changed"));
        QVERIFY(recipient.selectedName().isEmpty());
        closeApp(recipient, b);
        AppController restarted(b);
        restarted.connectHelper();
        QTRY_COMPARE_WITH_TIMEOUT(restarted.state(), AppController::Ready, 12000);
        QCOMPARE(restarted.contactCount(), 1);
        QVERIFY(!restarted.invites()->busy() && restarted.invites()->link().isEmpty());
        restarted.selectContact(0);
        restarted.viewSafetyCode();
        QTRY_VERIFY(restarted.invites()->receivedCode() == expected);
        restarted.selectContact(-1);
        QVERIFY(restarted.invites()->receivedCode().isEmpty());
        closeApp(restarted, b);
        closeApp(issuer, a);
    }

    void init()
    {
        QVERIFY(root.isValid());
    }

    void cancelAndInterruptedSetup()
    {
        auto p = profile("cancel");
        for (int i = 0; i < 2; ++i) {
            AppController app(p);
            app.connectHelper();
            QCOMPARE(app.state(), AppController::Fresh);
            closeApp(app, p);
            QVERIFY(!QFile::exists(root.filePath("cancel")));
        }
        p.allowCreation = false;
        AppController paired(p);
        paired.connectHelper();
        QCOMPARE(paired.state(), AppController::Uncertain);
        p.allowCreation = true;
        AppController raced(p);
        raced.connectHelper();
        QVERIFY(QDir().mkdir(root.filePath("cancel")));
        raced.createIdentity();
        QVERIFY(raced.state() != AppController::Fresh);
        AppController interrupted(p);
        interrupted.connectHelper();
        QCOMPARE(interrupted.state(), AppController::Uncertain);
        interrupted.createIdentity();
        QVERIFY(!QFile::exists(p.home));
        p.helper += ".missing";
        AppController missing(p);
        missing.connectHelper();
        QCOMPARE(missing.state(), AppController::Unavailable);
    }

    void existingOnlyRefusesEmptyHome()
    {
        const auto p = profile("existing");
        const auto mode = QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner;
        QVERIFY(QDir().mkdir(root.filePath("existing"), mode));
        for (const auto &dir : {p.home, p.state, p.runtime})
            QVERIFY(QDir().mkdir(dir, mode));
        QProcess helper;
        auto env = QProcessEnvironment::systemEnvironment();
        env.insert("HARBOR_HOME", p.home);
        env.insert("HARBOR_STATE", p.state);
        env.insert("XDG_RUNTIME_DIR", p.runtime);
        env.insert("HARBOR_REQUIRE_EXISTING_IDENTITY", "1");
        helper.setProcessEnvironment(env);
        helper.setStandardErrorFile(QProcess::nullDevice());
        helper.start(p.helper, QStringList{});
        QVERIFY(helper.waitForStarted());
        QTRY_VERIFY(QFile::exists(p.state + "/omaq.protocol"));
        HarborClient client;
        QSignalSpy ready(&client, &HarborClient::ready);
        client.connectTo(p.state);
        QTRY_COMPARE(ready.size(), 1);
        QVERIFY(!ready.first().first().toJsonObject().contains("addr"));
        helper.terminate();
        QVERIFY(helper.waitForFinished());
        QVERIFY(!QFile::exists(p.home + "/tox.save"));
    }

    void isolatedRestarts()
    {
        for (const QString slot : {"one", "two", "one", "two"}) {
            const auto p = profile(slot);
            const bool exists = QFile::exists(p.home);
            AppController app(p);
            app.connectHelper();
            if (!exists) {
                QCOMPARE(app.state(), AppController::Fresh);
                app.createIdentity();
                app.createIdentity();
            }
            QTRY_COMPARE_WITH_TIMEOUT(app.state(), AppController::Ready, 12000);
            QVERIFY(app.chat()->draft().isEmpty());
            QCOMPARE(app.contactCount(), 0);
            if (exists) {
                QCOMPARE(app.nickname(), slot);
            } else {
                QVERIFY(app.nickname().isEmpty());
                app.saveNickname(QString(19, 'a'));
                QTRY_VERIFY(!app.pending());
                QVERIFY(app.feedback().contains("1–18"));
                app.saveNickname(slot);
                QVERIFY(app.pending());
                app.saveNickname("duplicate");
                QTRY_COMPARE(app.nickname(), slot);
            }
            closeApp(app, p);
        }
    }

    void isolatedContactDrafts()
    {
        // Reuse one stable peer across identities so a process-wide cache
        // keyed by peer alone would incorrectly restore the previous draft.
        const QString shared(64, 'a');
        for (const QString slot : {"first", "second", "first"}) {
            AppController app(profile(slot));
            const bool first = slot == "first";
            const QString other(64, first ? 'b' : 'c');
            const QString handle = first ? "1" : "2";
            auto *contacts = static_cast<ContactModel *>(app.contacts());
            app.chat()->start(QString(64, first ? 'd' : 'e'), slot);
            contacts->resetSession(true);
            contacts->receive({{"event","friend.list.begin"},{"generation","1"}});
            for (const auto &key : {shared, other})
                contacts->receive({{"event","friend.info"},{"generation","1"},{"key",key},
                                   {"id",key == shared ? handle : QString("0")},
                                   {"name",slot},{"status","online"},{"online",true}});
            contacts->receive({{"event","friend.list.end"},{"generation","1"}});
            const QHash<QString, QString> expected{{shared,handle},{other,"0"}};
            QVERIFY(contacts->mappings() == expected);
            app.selectContact(contacts->rowFor(shared));
            QVERIFY(app.chat()->draft().isEmpty());
            const auto draft = "private draft " + slot;
            app.chat()->edit(draft);
            app.selectContact(contacts->rowFor(other));
            QVERIFY(app.chat()->draft().isEmpty());
            app.selectContact(contacts->rowFor(shared));
            QCOMPARE(app.chat()->draft(), draft);
        }
    }

    void lockedRestart()
    {
        auto p = profile("locked");
        QVERIFY(QDir().mkdir(root.filePath("locked"), QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner));
        for (const auto &dir : {p.home, p.state, p.runtime})
            QVERIFY(QDir().mkdir(dir, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner));
        // Seed an encrypted fixture through the helper's private stdin.
        QProcess helper;
        auto env = QProcessEnvironment::systemEnvironment();
        env.insert("HARBOR_HOME", p.home);
        env.insert("HARBOR_STATE", p.state);
        env.insert("XDG_RUNTIME_DIR", p.runtime);
        env.remove("HARBOR_REQUIRE_EXISTING_IDENTITY");
        helper.setProcessEnvironment(env);
        helper.setStandardErrorFile(QProcess::nullDevice());
        helper.start(p.helper, QStringList{});
        QVERIFY(helper.waitForStarted());
        const auto secret = HarborClient::token("fixture-");
        const QJsonObject protect{{"op","identity.protect"},{"passphrase",secret},{"id","protect"}};
        helper.write(QJsonDocument(protect).toJson(QJsonDocument::Compact) + '\n');
        bool protectedSave = false;
        QTRY_VERIFY_WITH_TIMEOUT(([&] {
            while (helper.canReadLine()) {
                const auto event = QJsonDocument::fromJson(helper.readLine()).object();
                if (event.value("op") == "protect" && event.value("protected").toBool())
                    protectedSave = true;
            }
            return protectedSave;
        })(), 10000);
        helper.terminate();
        QVERIFY(helper.waitForFinished());
        const auto save = p.home + "/tox.save";
        const auto aside = p.home + "/fixture-aside";
        const auto presence = [&] {
            QFile file(p.state + "/identity-presence");
            return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
        };
        const auto original = presence();
        QVERIFY(!original.isEmpty());
        helper.start(p.helper, QStringList{});
        QVERIFY(helper.waitForStarted());
        QTRY_VERIFY(QFile::exists(p.state + "/omaq.protocol"));
        {
            AppController adopted(p);
            bool exposed = false;
            connect(&adopted, &AppController::changed, this, [&] {
                exposed |= adopted.state() == AppController::Ready || adopted.contactsCurrent()
                    || adopted.contactCount() != 0;
            });
            adopted.connectHelper();
            QTRY_COMPARE(adopted.state(), AppController::Locked);
            QVERIFY(QFile::rename(save, aside));
            adopted.unlock(secret);
            QVERIFY(adopted.pending());
            QTRY_VERIFY(!adopted.pending());
            QVERIFY(adopted.connected() && !exposed);
            QVERIFY(!QFile::exists(save));
            QVERIFY(presence() == original);
            adopted.requestClose();
            QTRY_VERIFY(adopted.canClose());
        }
        helper.terminate();
        QVERIFY(helper.waitForFinished());
        QVERIFY(!QFile::exists(save) && presence() == original);
        QVERIFY(QFile::rename(aside, save));

        // A locked helper cannot certify absence of groups. Keep its owner
        // alive while another mobile client cancels and then rejoins.
        helper.start(p.helper, QStringList{});
        QVERIFY(helper.waitForStarted());
        QTRY_VERIFY(QFile::exists(p.state + "/omaq.protocol"));
        for (int i = 0; i < 2; ++i) {
            AppController app(p);
            app.connectHelper();
            QTRY_COMPARE_WITH_TIMEOUT(app.state(), AppController::Locked, 12000);
            QVERIFY(!app.contactsCurrent());
            if (i) {
                app.unlock(HarborClient::token("wrong-"));
                app.unlock(secret);
                QTRY_VERIFY(!app.pending());
                QCOMPARE(app.state(), AppController::Locked);
                QVERIFY(!app.feedback().isEmpty());
                app.unlock(secret);
                QTRY_COMPARE_WITH_TIMEOUT(app.state(), AppController::Ready, 12000);
            }
            app.requestClose();
            QTRY_VERIFY(app.canClose());
            QVERIFY(QFile::exists(p.state + "/omaq.sock"));
        }
        HarborClient owner;
        QSignalSpy ready(&owner, &HarborClient::ready);
        owner.connectTo(p.state);
        QTRY_COMPARE(ready.size(), 1);
        QVERIFY(owner.requestShutdown(HarborClient::token("fixture-")));
        QTRY_COMPARE_WITH_TIMEOUT(helper.state(), QProcess::NotRunning, 8000);
        QTRY_VERIFY(!QFile::exists(p.state + "/omaq.sock"));
    }
};

QTEST_GUILESS_MAIN(IdentityTest)
#include "identity_test.moc"
