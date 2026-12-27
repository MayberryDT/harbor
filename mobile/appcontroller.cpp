#include "appcontroller.h"

#include <QSysInfo>
#include <QRegularExpression>

AppController::AppController(DevelopmentProfile profile)
    : manager(std::move(profile)),
      conversation([this](const QJsonObject &request) { return manager.chatRequest(request); }),
      helperText(tr("Checking")),
      ipcText(tr("Disconnected")), networkText(tr("Unknown"))
{
    deadline.setSingleShot(true);
    connect(&deadline, &QTimer::timeout, this, [this] {
        resetRequest();
        current = Checking;
        manager.refresh();
        emit changed();
    });
    connect(&conversation, &Conversation::opened, &model, &ContactModel::selectKey);
    connect(&conversation, &Conversation::unreadChanged, &model, &ContactModel::setUnread);
    connect(&model, &ContactModel::modelReset, this, [this] {
        if (model.current())
            conversation.contacts(model.mappings());
        else
            conversation.suspendMappings();
    });
    connect(&model, &ContactModel::changed, this, &AppController::changed);
    connect(&manager, &HelperManager::statusChanged, this,
            [this](const QString &helper, const QString &ipc, const QString &error) {
        resetRequest();
        current = error.isEmpty() ? Checking : Unavailable;
        name.clear();
        helperText = helper;
        ipcText = ipc;
        errorText = error;
        instance.clear();
        version = 0;
        hasNetwork = false;
        networkText = tr("Unknown");
        conversation.disconnectSession();
        model.resetSession(false);
        emit changed();
    });
    connect(&manager, &HelperManager::ready, this, [this](const QJsonObject &snapshot) {
        instance = snapshot.value("instance").toString();
        version = snapshot.value("protocol").toInt();
        setNetwork(snapshot);
        emit changed();
    });
    connect(&manager, &HelperManager::eventReceived, this, &AppController::receive);
    connect(&manager, &HelperManager::closingFinished, this, [this](const QString &note) {
        if (!note.isEmpty())
            qInfo("%s", qPrintable(note));
        closed = true;
        emit changed();
        emit closeReady();
    });
}

QString AppController::protocolVersion() const
{
    return version > 0 ? QString::number(version) : tr("Unknown");
}

QString AppController::architecture() const
{
    return QSysInfo::buildCpuArchitecture();
}

QString AppController::revision() const
{
    return QStringLiteral(HARBOR_SOURCE_REVISION);
}

void AppController::connectHelper()
{
    if (connected()) {
        manager.refresh();
        return;
    }
    switch (manager.inspect()) {
    case HelperManager::ProfileState::Fresh: current = Fresh; break;
    case HelperManager::ProfileState::Existing: manager.start(); return;
    case HelperManager::ProfileState::Unavailable: current = Unavailable; break;
    case HelperManager::ProfileState::Uncertain: current = Uncertain; break;
    }
    emit changed();
}

void AppController::createIdentity()
{
    if (current != Fresh)
        return;
    current = Checking;
    emit changed();
    manager.create();
}

void AppController::resetRequest()
{
    deadline.stop();
    request.clear();
    result.clear();
}

void AppController::clearFeedback()
{
    if (!result.isEmpty()) {
        result.clear();
        emit changed();
    }
}

void AppController::unlock(const QString &passphrase)
{
    if (current == Locked && !pending())
        submit(passphrase);
}

void AppController::saveNickname(const QString &nickname)
{
    if (current == Ready && !pending())
        submit(nickname);
}

void AppController::submit(const QString &value)
{
    const bool unlocking = current == Locked;
    resetRequest();
    if (value.isEmpty() || value.toUtf8().size() > 128 || value.contains(QChar::Null)
        || !value.isValidUtf16()) {
        result = unlocking ? tr("Enter a passphrase of up to 128 bytes.")
                           : tr("Use 1–18 characters.");
    } else {
        request = HarborClient::token("profile-");
        if (manager.profileRequest(unlocking, request, value))
            deadline.start(10000);
        else {
            request.clear();
            current = Checking;
            manager.refresh();
        }
    }
    emit changed();
}

void AppController::requestClose()
{
    resetRequest();
    manager.shutdown();
}

void AppController::setNetwork(const QJsonObject &snapshot)
{
    const bool locked = snapshot.value("locked").toBool();
    const auto online = snapshot.value("online");
    static const QRegularExpression address(R"(\A[0-9a-fA-F]{76}\z)");
    const auto addr = snapshot.value("addr").toString();
    resetRequest();
    hasNetwork = !locked && online.isBool() && address.match(addr).hasMatch()
        && (!snapshot.contains("locked") || snapshot.value("locked").isBool());
    current = locked ? Locked : hasNetwork ? Ready : Uncertain;
    name = hasNetwork ? snapshot.value("nickname").toString() : QString();

    networkText = locked ? tr("Identity locked")
                         : !hasNetwork ? tr("Unavailable")
                                       : online.toBool() ? tr("Online") : tr("Connecting");
    model.resetSession(hasNetwork);
    conversation.start(hasNetwork ? addr.left(64).toLower() : QString(), instance);
}

void AppController::receive(const QJsonObject &event)
{
    const auto type = event.value("event").toString();
    if (!connected() || (event.contains("instance") && event.value("instance").toString() != instance))
        return;
    const bool matches = pending() && event.value("request").toString() == request;
    if (type == "snapshot") {
        // Broadcast status can revoke access. Only the authenticated handshake
        // can grant it, including after unlock.
        if (event.value("locked").toBool() && current == Ready) {
            setNetwork(event);
            emit changed();
        }
    } else if (type == "nickname") {
        if (current == Ready && matches && event.value("value").isString()) {
            name = event.value("value").toString();
            resetRequest();
            result = tr("Nickname saved.");
            emit changed();
        }
    } else if (type == "identity") {
        const auto operation = event.value("op").toString();
        if (operation == "import" || operation == "recovered"
            || (operation == "unlock" && current == Locked && (matches || !pending()))) {
            resetRequest();
            current = Checking;
            hasNetwork = false;
            conversation.start({}, {});
            model.resetSession(false);
            emit changed();
            manager.refresh();
        }
    } else if (type == "connection" && hasNetwork) {
        const auto state = event.value("state").toString();
        if (state == "online" || state == "connecting") {
            networkText = state == "online" ? tr("Online") : tr("Connecting");
            emit changed();
        }
    } else if (type == "error" || type == "identity.primary") {
        const auto code = event.value("code").toString();
        if ((type == "identity.primary" && event.value("uncertain").toBool(true))
            || code == "direct_state_migration_failed" || code == "identity_primary_uncertain"
            || code == "runtime_marker_failed" || code == "identity_guard_invalid"
            || code == "identity_missing" || code == "identity_mismatch") {
            resetRequest();
            current = Uncertain;
            name.clear();
            hasNetwork = false;
            conversation.start({}, {});
            model.resetSession(false);
            errorText = tr("The helper reported a profile or runtime error.");
            emit changed();
        } else if (type == "error" && matches) {
            resetRequest();
            if (current == Locked)
                result = tr("Could not unlock. Check the passphrase and try again.");
            else if (code == "nickname_invalid")
                result = tr("Use 1–18 characters without control characters.");
            else if (code == "nickname_group_sync_failed")
                result = tr("Saved locally. Group updates were not confirmed.");
            else
                result = tr("Could not confirm the nickname change.");
            emit changed();
        }
    } else if (hasNetwork) {
        model.receive(event);
        conversation.receive(event);
    }
}
