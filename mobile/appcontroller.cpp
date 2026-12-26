#include "appcontroller.h"

#include <QSysInfo>
#include <QRegularExpression>

AppController::AppController(DevelopmentProfile profile)
    : manager(std::move(profile)),
      conversation([this](const QJsonObject &request) { return manager.chatRequest(request); }),
      helperText(tr("Checking")),
      ipcText(tr("Disconnected")), networkText(tr("Unknown"))
{
    connect(&conversation, &Conversation::opened, &model, &ContactModel::selectKey);
    connect(&conversation, &Conversation::unreadChanged, &model, &ContactModel::setUnread);
    connect(&model, &ContactModel::modelReset, this, [this] {
        if (model.current())
            conversation.contacts(model.mappings());
        else
            conversation.disconnectSession();
    });
    connect(&model, &ContactModel::changed, this, &AppController::changed);
    connect(&manager, &HelperManager::statusChanged, this,
            [this](const QString &helper, const QString &ipc, const QString &error) {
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
    if (connected())
        manager.refresh();
    else
        manager.start();
}

void AppController::requestClose()
{
    manager.shutdown();
}

void AppController::setNetwork(const QJsonObject &snapshot)
{
    const bool locked = snapshot.value("locked").toBool();
    const auto online = snapshot.value("online");
    static const QRegularExpression address(R"(\A[0-9a-fA-F]{76}\z)");
    const auto addr = snapshot.value("addr").toString();
    hasNetwork = !locked && online.isBool() && address.match(addr).hasMatch();

    networkText = locked ? tr("Identity locked")
                         : !hasNetwork ? tr("Unavailable")
                                       : online.toBool() ? tr("Online") : tr("Connecting");
    model.resetSession(hasNetwork);
    conversation.start(hasNetwork ? addr.left(64).toLower() : QString(), instance);
}

void AppController::receive(const QJsonObject &event)
{
    const auto type = event.value("event").toString();
    if (type == "snapshot" && event.value("instance").toString() == instance && connected()) {
        setNetwork(event);
        emit changed();
    } else if (type == "identity") {
        const auto operation = event.value("op").toString();
        if (operation == "import" || operation == "recovered" || operation == "unlock") {
            hasNetwork = false;
            conversation.start({}, {});
            model.resetSession(false);
            manager.refresh();
        }
    } else if (type == "connection" && hasNetwork) {
        const auto state = event.value("state").toString();
        if (state == "online" || state == "connecting") {
            networkText = state == "online" ? tr("Online") : tr("Connecting");
            emit changed();
        }
    } else if (type == "error") {
        const auto code = event.value("code").toString();
        if (code == "direct_state_migration_failed" || code == "identity_primary_uncertain"
            || code == "runtime_marker_failed") {
            conversation.disconnectSession();
            model.resetSession(false);
            errorText = tr("The helper reported a profile or runtime error.");
            emit changed();
        }
    } else {
        model.receive(event);
        conversation.receive(event);
    }
}
