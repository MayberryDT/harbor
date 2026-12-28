#include "harborclient.h"

#include <QFile>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QUuid>
#include <fcntl.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <unistd.h>

namespace {
bool privateSocket(const QByteArray &path, struct stat &info)
{
    return lstat(path.constData(), &info) == 0 && S_ISSOCK(info.st_mode)
        && info.st_uid == geteuid() && !(info.st_mode & 0077);
}

quint64 processStart(pid_t pid)
{
    QFile file(QStringLiteral("/proc/%1/stat").arg(pid));
    if (!file.open(QIODevice::ReadOnly))
        return 0;
    const auto line = file.read(4096);
    const auto closeName = line.lastIndexOf(')');
    if (closeName < 0)
        return 0;
    const auto fields = line.mid(closeName + 2).split(' ');
    if (fields.size() <= 19 || fields[0] == "Z" || fields[0] == "X")
        return 0;
    return fields[19].toULongLong();
}

HelperMarker readMarker(const QString &state)
{
    QFile file(state + "/omaq.protocol");
    const int fd = open(QFile::encodeName(file.fileName()).constData(),
                        O_RDONLY | O_CLOEXEC | O_NOFOLLOW | O_NONBLOCK);
    if (fd < 0)
        return {};
    struct stat info {};
    if (fstat(fd, &info) != 0 || !S_ISREG(info.st_mode) || info.st_uid != geteuid()
        || (info.st_mode & 0077) || info.st_nlink != 1
        || !file.open(fd, QIODevice::ReadOnly, QFileDevice::AutoCloseHandle)) {
        close(fd);
        return {};
    }

    const auto data = file.read(1025);
    if (data.size() > 1024 || !file.atEnd())
        return {};
    const auto object = QJsonDocument::fromJson(data).object();
    const auto pid = object.value("pid").toInt();
    const auto start = object.value("start").toInteger();
    const auto version = object.value("version").toInt();
    const auto instance = object.value("instance").toString();
    const auto nonce = object.value("nonce").toString();
    static const QRegularExpression instanceSyntax(QStringLiteral("\\A[0-9a-f]{32}\\z"));
    static const QRegularExpression nonceSyntax(QStringLiteral("\\A[a-z0-9-]{0,80}\\z"));
    if (pid <= 0 || start <= 0 || version <= 0 || !object.value("nonce").isString()
        || !instanceSyntax.match(instance).hasMatch() || !nonceSyntax.match(nonce).hasMatch())
        return {};
    return {pid, quint64(start), version, instance, nonce};
}
}

bool HelperMarker::operator==(const HelperMarker &other) const
{
    return pid == other.pid && start == other.start && version == other.version
        && instance == other.instance && nonce == other.nonce;
}

HarborClient::HarborClient(QObject *parent) : QObject(parent)
{
    socket.setReadBufferSize(65536);
    deadline.setSingleShot(true);
    connect(&deadline, &QTimer::timeout, this, [this] { fail(Failure::Unavailable); });
    connect(&socket, &QLocalSocket::connected, this, &HarborClient::connected);
    connect(&socket, &QLocalSocket::readyRead, this, &HarborClient::readEvents);
    connect(&socket, &QLocalSocket::disconnected, this, [this] { fail(Failure::Unavailable); });
    connect(&socket, &QLocalSocket::errorOccurred, this, [this](auto) { fail(Failure::Unavailable); });
}

HarborClient::~HarborClient()
{
    close();
}

QString HarborClient::token(const QString &prefix)
{
    return prefix + QUuid::createUuid().toString(QUuid::Id128);
}

void HarborClient::connectTo(const QString &statePath, qint64 launchPid, const QString &launchNonce)
{
    close();
    active = true;
    state = statePath;
    expectedPid = launchPid;
    expectedNonce = launchNonce;
    const auto path = QFile::encodeName(state + "/omaq.sock");
    struct stat info {};
    if (!path.startsWith('/') || path.contains('\0')
        || size_t(path.size()) >= sizeof(sockaddr_un::sun_path)) {
        fail(Failure::Unsafe);
        return;
    }
    if (!privateSocket(path, info)) {
        const int result = lstat(path.constData(), &info);
        fail(result < 0 && errno == ENOENT ? Failure::Unavailable : Failure::Unsafe);
        return;
    }
    socketDevice = info.st_dev;
    socketInode = info.st_ino;
    deadline.start(3000);
    socket.connectToServer(state + "/omaq.sock");
}

void HarborClient::connected()
{
    peer = readMarker(state);
    if (!stillVerified() || (peer.pid == expectedPid && peer.nonce != expectedNonce)) {
        fail(Failure::Unsafe);
        return;
    }
    if (peer.version < MinimumProtocol) {
        fail(Failure::Incompatible);
        return;
    }
    challenge = token(QStringLiteral("mobile-status-"));
    if (!send({{"op", "status"}, {"id", challenge}}))
        fail(Failure::Unavailable);
}

bool HarborClient::stillVerified() const
{
    struct stat info {};
    struct ucred credentials {};
    socklen_t size = sizeof(credentials);
    return active && peer.pid > 0
        && privateSocket(QFile::encodeName(state + "/omaq.sock"), info)
        && info.st_dev == socketDevice && info.st_ino == socketInode
        && getsockopt(int(socket.socketDescriptor()), SOL_SOCKET, SO_PEERCRED,
                      &credentials, &size) == 0
        && size == sizeof(credentials) && credentials.uid == geteuid()
        && credentials.pid == peer.pid && processStart(peer.pid) == peer.start
        && readMarker(state) == peer;
}

bool HarborClient::send(const QJsonObject &request)
{
    const QByteArray bytes = QJsonDocument(request).toJson(QJsonDocument::Compact) + '\n';
    return bytes.size() <= Protocol::MaxRequest && socket.state() == QLocalSocket::ConnectedState && socket.write(bytes) == bytes.size();
}

bool HarborClient::probe(const QString &request)
{
    return verified && stillVerified()
        && send({{"op", "helper.probe"}, {"id", peer.instance}, {"request", request}});
}

bool HarborClient::requestShutdown(const QString &request)
{
    return verified && stillVerified()
        && send({{"op", "helper.shutdown_if_no_groups"}, {"id", peer.instance}, {"request", request}});
}

void HarborClient::readEvents()
{
    QList<QJsonObject> events;
    if (!protocol.feed(socket.read(65536), events)) {
        fail(Failure::InvalidData);
        return;
    }
    for (const auto &event : events) {
        if (!active)
            return;
        const auto type = event.value("event").toString();
        if (!verified) {
            if (type != "snapshot" || event.value("request").toString() != challenge)
                continue;
            const auto version = event.value("protocol").toInt();
            if (version < MinimumProtocol || version != peer.version) {
                fail(Failure::Incompatible);
                return;
            }
            if (event.value("instance").toString() != peer.instance || !stillVerified()) {
                fail(Failure::Unsafe);
                return;
            }
            if (!send({{"op", "identity.ready"}, {"id", peer.instance}})) {
                fail(Failure::Unavailable);
                return;
            }
            deadline.stop();
            verified = true;
            emit ready(event);
        } else {
            emit eventReceived(event);
        }
    }
}

void HarborClient::close()
{
    ++attempt;
    active = false;
    verified = false;
    peer = {};
    deadline.stop();
    protocol.reset();
    socket.abort();
}

void HarborClient::fail(Failure kind)
{
    if (!active)
        return;
    active = false;
    verified = false;
    // QLocalSocket can emit during its own connection setup or teardown.
    QTimer::singleShot(0, this, [this, kind, id = attempt] {
        if (attempt != id)
            return;
        close();
        emit failed(kind);
    });
}

bool HarborClient::chatRequest(const QJsonObject &request)
{
    const QString op = request.value("op").toString();
    return (op == "history" || op == "msg.send" || op == "conversation.read")
        && verified && stillVerified() && send(request);
}

bool HarborClient::profileRequest(bool unlocking, const QString &id, const QString &value)
{
    return verified && stillVerified()
        && send({{"op", unlocking ? "identity.unlock" : "nickname.set"}, {"id", id},
                 {unlocking ? "passphrase" : "nickname", value}});
}

bool HarborClient::invitationRequest(const QJsonObject &request)
{
    const auto op = request.value("op").toString();
    const bool direct = request.value("kind") == "direct";
    return verified && stillVerified()
        && ((direct && (op == "invite.create" || op == "invite.revoke" || op == "invite.redeem"))
            || (op == "safety.get" && request.contains("id") && request.contains("conversation")
                && request.contains("key"))
            || (op == "contact.decide" && request.contains("key") && request.contains("payload")))
        && send(request);
}
