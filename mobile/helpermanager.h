#pragma once

#include "harborclient.h"

struct DevelopmentProfile {
    QString home;
    QString state;
    QString runtime;
    QString helper;
    bool allowCreation = false;
};

class HelperManager : public QObject {
    Q_OBJECT
public:
    explicit HelperManager(DevelopmentProfile profile, QObject *parent = nullptr);
    ~HelperManager() override;
    enum class ProfileState { Fresh, Existing, Unavailable, Uncertain };
    ProfileState inspect() const;
    void create();
    void start();
    void shutdown();
    void refresh();
    bool probe(const QString &request) { return phase == Phase::Idle && client.probe(request); }
    bool stillVerified() const { return client.authenticated() && client.stillVerified(); }
    bool profileRequest(bool unlocking, const QString &id, const QString &value)
    {
        return phase == Phase::Idle && client.profileRequest(unlocking, id, value);
    }
    bool invitationRequest(const QJsonObject &request) { return phase == Phase::Idle && client.invitationRequest(request); }
    bool chatRequest(const QJsonObject &request) { return phase == Phase::Idle && client.chatRequest(request); }

signals:
    void ready(const QJsonObject &snapshot);
    void eventReceived(const QJsonObject &event);
    void statusChanged(const QString &helper, const QString &ipc, const QString &error);
    void closingFinished(const QString &note);

private:
    enum class Phase { Idle, Connecting, ClosingStartup, Closing, Closed };

    bool registerPresence();
    bool launchIfAbsent();
    void onReady(const QJsonObject &snapshot);
    void onFailure(HarborClient::Failure kind);
    void receive(const QJsonObject &event);
    void shutdownVerifiedHelper();
    void finish(const QString &note);
    void releasePresence();
    int presenceLock(const QString &name) const;

    DevelopmentProfile profile;
    HarborClient client;
    QTimer timer;
    QString presenceDir;
    QString presenceName;
    QString launchNonce;
    QString shutdownRequest;
    int presenceFd = -1;
    int startupFd = -1;
    int exitFd = -1;
    qint64 launchedPid = 0;
    int retries = 0;
    Phase phase = Phase::Idle;
    bool creationRequested = false;
    bool startedInCycle = false;
};
