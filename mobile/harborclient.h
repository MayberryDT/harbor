#pragma once

#include "protocol.h"

#include <QLocalSocket>
#include <QTimer>
#include <sys/types.h>

struct HelperMarker {
    pid_t pid = 0;
    quint64 start = 0;
    int version = 0;
    QString instance;
    QString nonce;
    bool operator==(const HelperMarker &other) const;
};

class HarborClient : public QObject {
    Q_OBJECT
public:
    enum class Failure { Unavailable, Unsafe, Incompatible, InvalidData };
    Q_ENUM(Failure)
    static constexpr int MinimumProtocol = 17;

    explicit HarborClient(QObject *parent = nullptr);
    ~HarborClient() override;
    void connectTo(const QString &statePath, qint64 launchPid = 0, const QString &launchNonce = {});
    void close();
    bool authenticated() const { return verified; }
    HelperMarker marker() const { return peer; }
    bool stillVerified() const;
    bool invitationRequest(const QJsonObject &request);
    bool chatRequest(const QJsonObject &request);
    bool profileRequest(bool unlocking, const QString &id, const QString &value);
    bool probe(const QString &request);
    bool requestShutdown(const QString &request);
    static QString token(const QString &prefix);

signals:
    void ready(const QJsonObject &snapshot);
    void eventReceived(const QJsonObject &event);
    void failed(Failure kind);

private:
    void connected();
    void readEvents();
    void fail(Failure kind);
    bool send(const QJsonObject &request);

    QLocalSocket socket;
    QTimer deadline;
    Protocol protocol;
    QString state;
    QString challenge;
    QString expectedNonce;
    qint64 expectedPid = 0;
    HelperMarker peer;
    quint64 socketDevice = 0;
    quint64 socketInode = 0;
    quint64 attempt = 0;
    bool active = false;
    bool verified = false;
};
