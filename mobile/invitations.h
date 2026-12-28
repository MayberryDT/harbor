#pragma once

#include <QJsonObject>
#include <QTimer>
#include <functional>

class Invitations : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool available READ available NOTIFY changed)
    Q_PROPERTY(bool interrupted READ unconfirmed NOTIFY changed)
    Q_PROPERTY(bool standard READ standard NOTIFY changed)
    Q_PROPERTY(bool busy READ busy NOTIFY changed)
    Q_PROPERTY(QString link READ link NOTIFY changed)
    Q_PROPERTY(QString policy READ policy NOTIFY changed)
    Q_PROPERTY(QString expiry READ expiry NOTIFY changed)
    Q_PROPERTY(QString feedback READ feedback NOTIFY changed)
    Q_PROPERTY(QString safety READ safety NOTIFY changed)
    Q_PROPERTY(QString receivedCode READ receivedCode NOTIFY changed)
    Q_PROPERTY(bool loadingCode READ loadingCode NOTIFY changed)
    Q_PROPERTY(bool conflict READ conflict NOTIFY changed)
public:
    explicit Invitations(std::function<bool(const QJsonObject &)> send);
    void start(const QJsonObject &snapshot = {});
    void receive(const QJsonObject &event);
    void mapped(const QHash<QString, QString> &contacts);
    bool available() const { return enabled && !occupied; }
    bool unconfirmed() const { return interrupted; }
    bool standard() const { return bearerSupported; }
    bool busy() const { return !request.isEmpty(); }
    QString link() const { return url; }
    QString policy() const;
    QString expiry() const;
    QString feedback() const { return message; }
    QString safety() const { return code; }
    QString receivedCode() const { return peerCode; }
    bool loadingCode() const { return !codeRequest.isEmpty(); }
    void viewCode(const QString &key, const QString &handle);
    void checkSelection(const QString &key, const QString &handle);
    bool conflict() const { return blocked; }

    Q_INVOKABLE void create(bool approval, bool brief);
    Q_INVOKABLE void revoke(bool replace, bool approval, bool brief);
    Q_INVOKABLE void redeem(const QString &input);
    Q_INVOKABLE void decide(bool accept);
    Q_INVOKABLE void mismatch();
    Q_INVOKABLE void dismissCode();
    Q_INVOKABLE void copyLink();
signals:
    void changed();
    void contextChanged();
    void codeInvalidated();
    void reconcile();
    void openContact(const QString &key);
private:
    friend class RenderTest;
    enum Action { Idle, Create, Revoke, Replace, Redeem, Accept, Decline, Mapping };
    void submit(Action action, QJsonObject operation);
    void finish(const QString &note = {});
    void uncertain();
    void clearLink();
    bool live() const;
    std::function<bool(const QJsonObject &)> transmit;
    QTimer deadline, clock, codeDeadline;
    QString codeRequest, codeKey, codeHandle, pendingCode;
    Action action = Idle;
    QString request, url, message, claimant, code, target, peerCode, self;
    qint64 expires = 0;
    bool interrupted = false;
    bool enabled = false, occupied = false, bearerSupported = false, bearer = false;
    bool blocked = false, nextApproval = true, nextBrief = false;
};
