#pragma once

#include "contactmodel.h"
#include "conversation.h"
#include "helpermanager.h"
#include "invitations.h"

#include <QtQml/qqmlregistration.h>

struct InvitationRegistration {
    Q_GADGET
    QML_FOREIGN(Invitations)
    QML_ANONYMOUS
};

struct ConversationRegistration {
    Q_GADGET
    QML_FOREIGN(Conversation)
    QML_ANONYMOUS
};

class AppController : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("The application provides its controller")
    Q_PROPERTY(State state READ state NOTIFY changed)
    Q_PROPERTY(QString nickname READ nickname NOTIFY changed)
    Q_PROPERTY(QString feedback READ feedback NOTIFY changed)
    Q_PROPERTY(bool pending READ pending NOTIFY changed)
    Q_PROPERTY(Invitations *invites READ invites CONSTANT)
    Q_PROPERTY(Conversation *chat READ chat CONSTANT)
    Q_PROPERTY(QAbstractItemModel *contacts READ contacts CONSTANT)
    Q_PROPERTY(int contactCount READ contactCount NOTIFY changed)
    Q_PROPERTY(bool contactsCurrent READ contactsCurrent NOTIFY changed)
    Q_PROPERTY(QString selectedName READ selectedName NOTIFY changed)
    Q_PROPERTY(QString selectedPresence READ selectedPresence NOTIFY changed)
    Q_PROPERTY(QString helper READ helper NOTIFY changed)
    Q_PROPERTY(QString ipc READ ipc NOTIFY changed)
    Q_PROPERTY(QString network READ network NOTIFY changed)
    Q_PROPERTY(QString error READ error NOTIFY changed)
    Q_PROPERTY(QString protocolVersion READ protocolVersion NOTIFY changed)
    Q_PROPERTY(QString architecture READ architecture CONSTANT)
    Q_PROPERTY(QString revision READ revision CONSTANT)
    Q_PROPERTY(bool connected READ connected NOTIFY changed)
    Q_PROPERTY(bool canClose READ canClose NOTIFY changed)
public:
    enum State { Checking, Fresh, Locked, Ready, Unavailable, Uncertain };
    Q_ENUM(State)
    State state() const { return current; }
    QString nickname() const { return name; }
    QString feedback() const { return result; }
    bool pending() const { return !request.isEmpty(); }
    Q_INVOKABLE void createIdentity();
    Q_INVOKABLE void clearFeedback();
    Q_INVOKABLE void unlock(const QString &passphrase);
    Q_INVOKABLE void saveNickname(const QString &nickname);
    explicit AppController(DevelopmentProfile profile);
    Invitations *invites() { return &invitations; }
    Conversation *chat() { return &conversation; }
    QAbstractItemModel *contacts() { return &model; }
    int contactCount() const { return model.count(); }
    bool contactsCurrent() const { return model.current(); }
    QString selectedName() const { return model.selectedName(); }
    QString selectedPresence() const { return model.selectedPresence(); }
    Q_INVOKABLE void viewSafetyCode();
    Q_INVOKABLE void selectContact(int row) { model.select(row); conversation.open(model.selection()); }
    QString helper() const { return helperText; }
    QString ipc() const { return ipcText; }
    QString network() const { return networkText; }
    QString error() const { return errorText; }
    QString protocolVersion() const;
    QString architecture() const;
    QString revision() const;
    bool connected() const { return version > 0; }
    bool canClose() const { return closed; }
    Q_INVOKABLE void connectHelper();
    Q_INVOKABLE void requestClose();

signals:
    void changed();
    void closeReady();
    void nicknameConfirmed();

private:
    friend class RenderTest;
    void submit(const QString &value);
    void resetRequest();
    void receive(const QJsonObject &event);
    void discardVerification();
    void rejectIdentity();
    void setNetwork(const QJsonObject &snapshot);

    State current = Checking;
    QString name;
    QString request;
    QString submittedName;
    QString profileKey;
    QString probeId;
    QJsonObject candidate;
    QList<QJsonObject> staged;
    QTimer verificationDeadline;
    bool primaryClear = false;
    QString result;
    QTimer deadline;
    ContactModel model;
    HelperManager manager;
    Conversation conversation;
    Invitations invitations;
    QString helperText;
    QString ipcText;
    QString networkText;
    QString errorText;
    QString instance;
    int version = 0;
    bool hasNetwork = false;
    bool closed = false;
};
