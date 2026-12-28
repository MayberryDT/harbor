#include "appcontroller.h"

#include <QJsonDocument>
#include <QSysInfo>
#include <QRegularExpression>

AppController::AppController(DevelopmentProfile profile)
    : manager(std::move(profile)),
      conversation([this](const QJsonObject &request) { return manager.chatRequest(request); }),
      invitations([this](const QJsonObject &op) {
          return current == Ready && hasNetwork && manager.invitationRequest(op);
      }),
      helperText(tr("Checking")),
      ipcText(tr("Disconnected")), networkText(tr("Unknown"))
{
    connect(&invitations, &Invitations::reconcile, this, [this] {
        current = Checking;
        hasNetwork = false;
        manager.refresh();
        emit changed();
    });
    connect(&invitations, &Invitations::openContact, this, [this](const QString &key) {
        if (current == Ready && model.current() && model.rowFor(key) >= 0)
            selectContact(model.rowFor(key));
    });
    verificationDeadline.setSingleShot(true);
    connect(&verificationDeadline, &QTimer::timeout, this, &AppController::rejectIdentity);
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
    connect(&model, &ContactModel::changed, this, [this] {
        const auto key = model.selection();
        invitations.checkSelection(key, model.mappings().value(key));
        emit changed();
    });
    connect(&manager, &HelperManager::statusChanged, this,
            [this](const QString &helper, const QString &ipc, const QString &error) {
        discardVerification();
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
        if (snapshot.value("locked").toBool() || !snapshot.contains("addr")) {
            setNetwork(snapshot);
        } else {
            // Status emits friends and primary state before migration errors.
            // The single-threaded helper processes this fresh probe only after
            // finishing status, even if its output spans several socket reads.
            candidate = snapshot;
            probeId = HarborClient::token("mobile-check-");
            if (!manager.probe(probeId)) {
                rejectIdentity();
                return;
            }
            verificationDeadline.start(5000);
        }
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

void AppController::viewSafetyCode()
{
    if (current != Ready || !hasNetwork || !model.current() || !manager.stillVerified())
        return;
    const auto key = model.selection();
    invitations.viewCode(key, model.mappings().value(key));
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
    submittedName.clear();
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
        if (manager.profileRequest(unlocking, request, value)) {
            if (!unlocking)
                submittedName = value;
            deadline.start(10000);
        } else {
            request.clear();
            current = Checking;
            manager.refresh();
        }
    }
    emit changed();
}

void AppController::requestClose()
{
    discardVerification();
    resetRequest();
    manager.shutdown();
}

void AppController::discardVerification()
{
    profileKey.clear();
    invitations.start();
    verificationDeadline.stop();
    probeId.clear();
    primaryClear = false;
    candidate = {};
    staged.clear();
}

void AppController::rejectIdentity()
{
    discardVerification();
    resetRequest();
    current = Uncertain;
    name.clear();
    hasNetwork = false;
    conversation.start({}, {});
    model.resetSession(false);
    errorText = tr("The helper could not verify this profile.");
    emit changed();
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
    invitations.start(hasNetwork ? snapshot : QJsonObject());
    model.resetSession(hasNetwork);
    profileKey = hasNetwork ? addr.left(64).toLower() : QString();
    conversation.start(profileKey, instance);
}

void AppController::receive(const QJsonObject &event)
{
    const auto type = event.value("event").toString();
    if (!connected() || (event.contains("instance") && event.value("instance").toString() != instance))
        return;
    if (type == "snapshot" && event.contains("addr") && !event.value("locked").toBool()
        && (current == Ready || !probeId.isEmpty())) {
        const auto expected = probeId.isEmpty() ? profileKey : candidate.value("addr").toString().left(64).toLower();
        if (event.value("addr").toString().left(64).toLower() != expected) {
            rejectIdentity();
            return;
        }
    }
    const bool matches = pending() && event.value("request").toString() == request;
    if (!probeId.isEmpty()) {
        if (type == "helper.probe") {
            if (event.value("request") != probeId || event.value("instance") != instance)
                return;
            if (!primaryClear || !manager.stillVerified()) {
                rejectIdentity();
                return;
            }
            const auto snapshot = candidate;
            const auto events = staged;
            discardVerification();
            setNetwork(snapshot);
            for (const auto &item : events)
                receive(item);
            emit changed();
            return;
        }
        if (type == "identity.primary")
            primaryClear = !event.value("uncertain").toBool(true);
        if (type == "friend.list.begin" || type == "friend.info" || type == "friend.list.end"
            || type == "invite" || type == "request" || type == "request.conflict"
            || type == "connection" || (type == "unread" && event.contains("key"))) {
            // Bound the unpublished projection independently of the socket.
            if (staged.size() >= 256 || QJsonDocument(event).toJson(QJsonDocument::Compact).size() > 4096)
                rejectIdentity();
            else
                staged.append(event);
            return;
        }
    }
    if (current == Ready && hasNetwork) {
        if (type == "safety" && !manager.stillVerified()) {
            rejectIdentity();
            return;
        }
        invitations.receive(event);
        if (type == "contact.decided" && model.current())
            invitations.mapped(model.mappings());
    }
    if (type == "snapshot") {
        // Broadcast status can revoke access. Only the authenticated handshake
        // can grant it, including after unlock.
        if (event.value("locked").toBool() && (current == Ready || !probeId.isEmpty())) {
            discardVerification();
            setNetwork(event);
            emit changed();
        }
    } else if (type == "nickname") {
        if (current == Ready && matches && event.value("value").isString()) {
            name = event.value("value").toString();
            resetRequest();
            result = tr("Nickname saved.");
            emit nicknameConfirmed();
            emit changed();
        }
    } else if (type == "identity") {
        const auto operation = event.value("op").toString();
        if (operation == "import" || operation == "recovered"
            || (operation == "unlock" && current == Locked && (matches || !pending()))) {
            discardVerification();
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
            rejectIdentity();
        } else if (type == "error" && matches) {
            // The helper persists exactly the submitted name before reporting
            // a group sync failure. Its uncorrelated broadcast is not proof.
            const auto localName = submittedName;
            resetRequest();
            if (current == Locked)
                result = tr("Could not unlock. Check the passphrase and try again.");
            else if (code == "nickname_invalid")
                result = tr("Use 1–18 characters without control characters.");
            else if (current == Ready && code == "nickname_group_sync_failed") {
                name = localName;
                result = tr("Saved locally. Group updates were not confirmed.");
                emit nicknameConfirmed();
            } else
                result = tr("Could not confirm the nickname change.");
            emit changed();
        }
    } else if (hasNetwork) {
        model.receive(event);
        conversation.receive(event);
        if (type == "friend.list.end" && model.current())
            invitations.mapped(model.mappings());
    }
}
