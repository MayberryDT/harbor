#pragma once

#include "contactmodel.h"
#include "helpermanager.h"

#include <QtQml/qqmlregistration.h>

class AppController : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("The application provides its controller")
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
    explicit AppController(DevelopmentProfile profile);
    QAbstractItemModel *contacts() { return &model; }
    int contactCount() const { return model.count(); }
    bool contactsCurrent() const { return model.current(); }
    QString selectedName() const { return model.selectedName(); }
    QString selectedPresence() const { return model.selectedPresence(); }
    Q_INVOKABLE void selectContact(int row) { model.select(row); }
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

private:
    void receive(const QJsonObject &event);
    void setNetwork(const QJsonObject &snapshot);

    ContactModel model;
    HelperManager manager;
    QString helperText;
    QString ipcText;
    QString networkText;
    QString errorText;
    QString instance;
    int version = 0;
    bool hasNetwork = false;
    bool closed = false;
};
