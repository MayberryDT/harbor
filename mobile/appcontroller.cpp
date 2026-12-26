#include "appcontroller.h"

#include <QSysInfo>

AppController::AppController(DevelopmentProfile profile)
    : manager(std::move(profile)), helperText(tr("Checking")),
      ipcText(tr("Disconnected")), networkText(tr("Unknown"))
{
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
    hasNetwork = !locked && online.isBool();
    networkText = locked ? tr("Identity locked")
                         : !hasNetwork ? tr("Unavailable")
                                       : online.toBool() ? tr("Online") : tr("Connecting");
    model.resetSession(hasNetwork);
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
            errorText = tr("The helper reported a profile or runtime error.");
            emit changed();
        }
    } else {
        model.receive(event);
    }
}
