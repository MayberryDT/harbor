#include "helpermanager.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QSaveFile>
#include <fcntl.h>
#include <signal.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>

namespace {
bool privateDir(const QString &path)
{
    struct stat info {};
    return QDir::isAbsolutePath(path) && QFileInfo(path).canonicalFilePath() == path
        && lstat(QFile::encodeName(path).constData(), &info) == 0
        && S_ISDIR(info.st_mode) && info.st_uid == geteuid() && !(info.st_mode & 0077);
}

bool makePrivate(const QString &path)
{
    if (mkdir(QFile::encodeName(path).constData(), 0700) != 0 && errno != EEXIST)
        return false;
    return privateDir(path);
}

bool absent(const QString &path)
{
    struct stat info {};
    return lstat(QFile::encodeName(path).constData(), &info) < 0 && errno == ENOENT;
}

bool validHelper(const QString &path)
{
    const QFileInfo binary(path);
    return binary.isAbsolute() && binary.canonicalFilePath() == path
        && binary.isFile() && binary.isExecutable() && binary.ownerId() == geteuid()
        && !(binary.permissions() & (QFileDevice::WriteGroup | QFileDevice::WriteOther));
}

bool privateFile(const QString &path)
{
    struct stat info {};
    return lstat(QFile::encodeName(path).constData(), &info) == 0
        && S_ISREG(info.st_mode) && info.st_uid == geteuid() && info.st_nlink == 1
        && (info.st_mode & 0777) == 0600 && info.st_size > 0;
}

int privateLockFile(const QString &path, bool create)
{
    const int fd = open(QFile::encodeName(path).constData(),
                        O_RDWR | O_NONBLOCK | O_NOFOLLOW | O_CLOEXEC | (create ? O_CREAT : 0), 0600);
    if (fd < 0)
        return -1;
    struct stat info {};
    if (fstat(fd, &info) != 0 || !S_ISREG(info.st_mode) || info.st_uid != geteuid()
        || info.st_nlink != 1 || (info.st_mode & 0077)) {
        close(fd);
        return -1;
    }
    return fd;
}

void closeFd(int &fd)
{
    if (fd >= 0)
        close(fd);
    fd = -1;
}

QByteArray startedProof(const HelperMarker &marker)
{
    return (marker.instance + ' ' + marker.nonce).toLatin1();
}

bool matchesStarted(const QString &path, const HelperMarker &marker)
{
    QFile file;
    const int fd = privateLockFile(path, false);
    if (fd < 0)
        return false;
    if (!file.open(fd, QIODevice::ReadOnly, QFileDevice::AutoCloseHandle)) {
        close(fd);
        return false;
    }
    return !marker.nonce.isEmpty() && file.read(128) == startedProof(marker) && file.atEnd();
}
}

HelperManager::HelperManager(DevelopmentProfile selected, QObject *parent)
    : QObject(parent), profile(std::move(selected))
{
    timer.setSingleShot(true);
    connect(&timer, &QTimer::timeout, this, [this] {
        if (phase == Phase::Closing)
            finish(tr("Helper shutdown was not confirmed."));
        else
            client.connectTo(profile.state, launchedPid, launchNonce);
    });
    connect(&client, &HarborClient::ready, this, &HelperManager::onReady);
    connect(&client, &HarborClient::failed, this, &HelperManager::onFailure);
    connect(&client, &HarborClient::eventReceived, this, &HelperManager::receive);
}

HelperManager::~HelperManager()
{
    releasePresence();
    closeFd(startupFd);
    closeFd(exitFd);
}

int HelperManager::presenceLock(const QString &name) const
{
    int fd = privateLockFile(presenceDir + '/' + name, true);
    if (fd >= 0 && flock(fd, LOCK_EX | LOCK_NB) != 0)
        closeFd(fd);
    return fd;
}

bool HelperManager::registerPresence()
{
    if (presenceFd >= 0)
        return true;
    if (!privateDir(profile.home) || !privateDir(profile.state) || !privateDir(profile.runtime)
        || profile.home == profile.state || profile.home == profile.runtime
        || profile.state == profile.runtime)
        return false;
    // Use the CLI's exact state-path hash and exit lock to join its client set.
    const QString base = profile.runtime + "/omaq-cli";
    const auto scope = QCryptographicHash::hash(QFile::encodeName(profile.state),
                                                QCryptographicHash::Sha256).toHex().left(16);
    presenceDir = base + '/' + QString::fromLatin1(scope);
    if (!makePrivate(base) || !makePrivate(presenceDir))
        return false;
    int registering = presenceLock("exit.mutex");
    if (registering < 0)
        return false;
    presenceName = QString::number(getpid()) + ".lock";
    presenceFd = presenceLock(presenceName);
    closeFd(registering);
    return presenceFd >= 0;
}

void HelperManager::releasePresence()
{
    if (presenceFd < 0)
        return;
    QFile::remove(presenceDir + '/' + presenceName);
    closeFd(presenceFd);
}

HelperManager::ProfileState HelperManager::inspect() const
{
    const auto root = QFileInfo(profile.home).absolutePath();
    if (!validHelper(profile.helper))
        return ProfileState::Unavailable;
    if (profile.allowCreation && absent(root)
        && QFileInfo(root).dir().canonicalPath() == QFileInfo(root).absolutePath())
        return ProfileState::Fresh;
    if (!privateDir(root) || !privateDir(profile.home) || !privateDir(profile.state)
        || !privateDir(profile.runtime) || !privateFile(profile.home + "/tox.save")
        || !privateFile(profile.state + "/identity-presence")
        || !absent(profile.state + "/identity-primary-uncertain")
        || !absent(profile.state + "/identity-primary-ack.txn"))
        return ProfileState::Uncertain;
    return ProfileState::Existing;
}

void HelperManager::create()
{
    if (phase != Phase::Idle || client.authenticated())
        return;
    // Claim a previously absent root exclusively. Never resume an incomplete
    // directory as a new profile, even after an interrupted first launch.
    const auto root = QFileInfo(profile.home).absolutePath();
    if (inspect() != ProfileState::Fresh
        || mkdir(QFile::encodeName(root).constData(), 0700) != 0
        || mkdir(QFile::encodeName(profile.home).constData(), 0700) != 0
        || mkdir(QFile::encodeName(profile.state).constData(), 0700) != 0
        || mkdir(QFile::encodeName(profile.runtime).constData(), 0700) != 0) {
        emit statusChanged(tr("Unavailable"), tr("Disconnected"), tr("Could not start setup. Check the profile."));
        return;
    }
    creationRequested = true;
    start();
}

void HelperManager::start()
{
    if (phase != Phase::Idle || client.authenticated())
        return;
    if (!registerPresence()) {
        creationRequested = false;
        emit statusChanged(tr("Unavailable"), tr("Disconnected"),
                           tr("The development profile or its client lock is unavailable."));
        return;
    }
    phase = Phase::Connecting;
    retries = 0;
    startedInCycle = false;
    client.connectTo(profile.state, launchedPid, launchNonce);
    emit statusChanged(tr("Checking"), tr("Connecting"), {});
}

void HelperManager::refresh()
{
    if (phase != Phase::Idle)
        return;
    // Leave the current socket event before reopening it.
    QTimer::singleShot(0, this, [this] {
        if (phase != Phase::Idle || !client.authenticated())
            return;
        phase = Phase::Connecting;
        client.connectTo(profile.state, launchedPid, launchNonce);
        emit statusChanged(tr("Checking"), tr("Connecting"), {});
    });
}

bool HelperManager::launchIfAbsent()
{
    if (startedInCycle || (launchedPid > 0 && (kill(pid_t(launchedPid), 0) == 0 || errno != ESRCH)))
        return false;
    if (!privateDir(profile.home) || !privateDir(profile.state) || !privateDir(profile.runtime))
        return false;
    if (startupFd < 0)
        startupFd = presenceLock("mobile-start.mutex");
    if (startupFd < 0)
        return false;
    for (const auto *name : {"/omaq.sock", "/omaq.protocol", "/omaq.pid", "/omaq.uninstalling"}) {
        if (!absent(profile.state + name)) {
            closeFd(startupFd);
            return false;
        }
    }
    const bool creating = creationRequested;
    creationRequested = false;
    if (!validHelper(profile.helper) || (!creating && inspect() != ProfileState::Existing)) {
        closeFd(startupFd);
        return false;
    }

    startedInCycle = true;
    launchNonce = HarborClient::token("mobile-launch-");
    auto environment = QProcessEnvironment::systemEnvironment();
    if (creating)
        environment.remove("HARBOR_REQUIRE_EXISTING_IDENTITY");
    else
        environment.insert("HARBOR_REQUIRE_EXISTING_IDENTITY", "1");
    environment.insert("HARBOR_HOME", profile.home);
    environment.insert("HARBOR_STATE", profile.state);
    environment.insert("OMAQ_HOME", profile.home);
    environment.insert("OMAQ_STATE", profile.state);
    environment.insert("XDG_RUNTIME_DIR", profile.runtime);
    environment.insert("OMAQ_PROTOCOL_NONCE", launchNonce);
    QProcess process;
    process.setProgram(profile.helper);
    process.setProcessEnvironment(environment);
    process.setStandardInputFile(QProcess::nullDevice());
    process.setStandardOutputFile(QProcess::nullDevice());
    process.setStandardErrorFile(QProcess::nullDevice());
    if (process.startDetached(&launchedPid))
        return true;
    launchedPid = 0;
    launchNonce.clear();
    closeFd(startupFd);
    return false;
}

void HelperManager::onReady(const QJsonObject &snapshot)
{
    creationRequested = false;
    closeFd(startupFd);
    retries = 0;
    startedInCycle = false;
    const auto marker = client.marker();
    const bool ours = marker.pid == launchedPid && !launchNonce.isEmpty() && marker.nonce == launchNonce;
    if (ours && client.stillVerified()) {
        QSaveFile started(presenceDir + "/started");
        const auto proof = startedProof(marker);
        if (started.open(QIODevice::WriteOnly)
            && started.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner)
            && started.write(proof) == proof.size())
            started.commit();
    }
    if (phase == Phase::ClosingStartup) {
        shutdownVerifiedHelper();
        return;
    }
    phase = Phase::Idle;
    emit statusChanged(ours ? tr("Started by this app") : tr("Existing helper"),
                       tr("Connected"), {});
    emit ready(snapshot);
}

void HelperManager::onFailure(HarborClient::Failure kind)
{
    if (phase == Phase::Closing) {
        finish(tr("Helper shutdown was not confirmed."));
        return;
    }

    const bool closingStartup = phase == Phase::ClosingStartup;
    const bool retry = (kind == HarborClient::Failure::Unavailable || kind == HarborClient::Failure::Unsafe)
        && retries < 7;
    const bool launching = retry && !closingStartup && kind == HarborClient::Failure::Unavailable
        && launchIfAbsent();
    // The socket may appear a moment before the helper writes its marker.
    if (retry) {
        timer.start(qMin(200 << retries, 2000));
        ++retries;
    } else {
        creationRequested = false;
        closeFd(startupFd);
    }

    if (closingStartup) {
        if (!retry)
            finish(tr("The helper could not be verified before close and may still be running."));
        return;
    }
    phase = retry ? Phase::Connecting : Phase::Idle;
    if (launching)
        emit statusChanged(tr("Starting"), tr("Connecting"), {});
    else {
        QString error;
        switch (kind) {
        case HarborClient::Failure::Unavailable: error = tr("The helper is unavailable."); break;
        case HarborClient::Failure::Unsafe: error = tr("Helper authentication failed."); break;
        case HarborClient::Failure::Incompatible: error = tr("This helper protocol is incompatible."); break;
        case HarborClient::Failure::InvalidData: error = tr("The helper sent invalid IPC data."); break;
        }
        emit statusChanged(tr("Unavailable"), tr("Disconnected"), error);
    }
}

void HelperManager::shutdown()
{
    if (phase == Phase::ClosingStartup || phase == Phase::Closing || phase == Phase::Closed)
        return;
    if (phase == Phase::Connecting && launchedPid > 0 && !client.authenticated()) {
        // Keep the existing bounded attempt and startup lock until ownership can be verified.
        phase = Phase::ClosingStartup;
        return;
    }
    shutdownVerifiedHelper();
}

void HelperManager::shutdownVerifiedHelper()
{
    phase = Phase::Closing;
    timer.stop();
    const auto marker = client.marker();
    if (!client.authenticated() || marker.pid != launchedPid || launchNonce.isEmpty()
        || marker.nonce != launchNonce || !client.stillVerified()) {
        finish(launchedPid > 0 ? tr("The helper could not be verified before close and may still be running.")
                               : QString());
        return;
    }

    exitFd = presenceLock("exit.mutex");
    if (exitFd < 0 || !matchesStarted(presenceDir + "/started", marker)) {
        finish(tr("Helper left running because shutdown could not be coordinated."));
        return;
    }
    const auto names = QDir(presenceDir).entryList({"*.lock"}, QDir::AllEntries | QDir::System);
    for (const auto &name : names) {
        if (name == presenceName)
            continue;
        int fd = privateLockFile(presenceDir + '/' + name, false);
        if (fd < 0 || flock(fd, LOCK_EX | LOCK_NB) != 0) {
            closeFd(fd);
            finish(tr("Helper left running for another client."));
            return;
        }
        closeFd(fd);
    }
    shutdownRequest = HarborClient::token("mobile-exit-");
    if (!client.requestShutdown(shutdownRequest)) {
        finish(tr("Helper shutdown was not confirmed."));
        return;
    }
    timer.start(6000);
}

void HelperManager::receive(const QJsonObject &event)
{
    if (phase != Phase::Closing && phase != Phase::ClosingStartup) {
        emit eventReceived(event);
        return;
    }
    if (shutdownRequest.isEmpty() || event.value("request").toString() != shutdownRequest
        || event.value("instance").toString() != client.marker().instance)
        return;
    const auto name = event.value("event").toString();
    if (name == "helper.shutdown") {
        if (matchesStarted(presenceDir + "/started", client.marker()))
            QFile::remove(presenceDir + "/started");
        finish({});
    } else if (name == "helper.shutdown_blocked") {
        finish(tr("The helper declined shutdown and remains running."));
    }
}

void HelperManager::finish(const QString &note)
{
    phase = Phase::Closed;
    timer.stop();
    client.close();
    releasePresence();
    closeFd(startupFd);
    closeFd(exitFd);
    emit closingFinished(note);
}
