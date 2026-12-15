#pragma once

#include <QAbstractListModel>
#include <QJsonObject>
#include <QTimer>

class ContactModel : public QAbstractListModel {
    Q_OBJECT
    Q_PROPERTY(int count READ count NOTIFY changed)
    Q_PROPERTY(bool current READ current NOTIFY changed)
    Q_PROPERTY(QString selectedName READ selectedName NOTIFY changed)
    Q_PROPERTY(QString selectedPresence READ selectedPresence NOTIFY changed)
public:
    enum Role { NameRole = Qt::UserRole + 1, PresenceRole };
    explicit ContactModel(QObject *parent = nullptr);
    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;
    int count() const { return int(rows.size()); }
    bool current() const { return complete; }
    QString selectedName() const;
    QString selectedPresence() const;

    void resetSession(bool available);
    void receive(const QJsonObject &event);
    Q_INVOKABLE void select(int row);

signals:
    void changed();

private:
    struct Contact {
        quint32 id;
        QString key;
        QString name;
        QString presence;
    };
    const Contact *selected() const;
    void replace(QList<Contact> next, bool valid);
    void discardSnapshot();

    QList<Contact> rows;
    QList<Contact> pending;
    QTimer deadline;
    QString selectedKey;
    quint64 generation = 0;
    bool collecting = false;
    bool complete = false;
    bool enabled = false;
};
