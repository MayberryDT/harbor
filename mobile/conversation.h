#pragma once

#include <QAbstractListModel>
#include <QJsonObject>
#include <QSet>
#include <QTimer>
#include <QVariantList>
#include <functional>

class Conversation : public QAbstractListModel {
    Q_OBJECT
    Q_PROPERTY(QString readHint READ readHint NOTIFY rowsChanged)
    Q_PROPERTY(QString draft READ draft WRITE edit NOTIFY draftChanged)
    Q_PROPERTY(QString warning READ warning NOTIFY warningChanged)
    Q_PROPERTY(QString status READ status NOTIFY rowsChanged)
    Q_PROPERTY(bool earlier READ earlier NOTIFY rowsChanged)
    Q_PROPERTY(bool loaded READ isLoaded NOTIFY rowsChanged)
    Q_PROPERTY(bool failed READ failed NOTIFY rowsChanged)
public:
    using Writer = std::function<bool(const QJsonObject &)>;
    explicit Conversation(Writer write);
    void suspendMappings();
    void disconnectSession();
    void start(const QString &identity, const QString &instance);
    void contacts(const QHash<QString, QString> &mapping);
    void open(const QString &key);
    void receive(const QJsonObject &event);
    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;
    QString readHint() const;
    Q_INVOKABLE void follow(bool enabled);
    QString draft() const;
    QString warning() const;
    QString status() const;
    bool earlier() const { return hidden > 0; }
    bool isLoaded() const { return loaded; }
    bool failed() const { return !loaded && history.isEmpty(); }
    Q_INVOKABLE void edit(const QString &text);
    Q_INVOKABLE void sendDraft();
    Q_INVOKABLE void moveFailed(int index, const QString &text);
    Q_INVOKABLE void read(bool visible, bool atEnd, const QVariantList &visibleIds = {});
    Q_INVOKABLE void more();
    Q_INVOKABLE void reload();
signals:
    void rowsChanged();
    void draftChanged();
    void warningChanged();
    void arrived();
    void unreadChanged(const QString &key, int count);
    void opened(const QString &key);
private:
    struct Row {
        QString id, request, text;
        qint64 time = 0;
        int level = 0;
        bool unsaved = false;
        bool protectedSend() const { return level < 0 || unsaved; }
    };
    struct Thread {
        QList<Row> rows;
        QString draft;
        QHash<QString, int> receipts;
        int unread = 0;
        int unseen = 0;
    };
    void project();
    void trim(Thread &thread);
    int unreadRemaining(bool &missing) const;
    static bool parse(const QJsonObject &object, Row &row);
    static void invalidate(Thread &thread);
    QJsonObject command(const QString &op) const;
    Writer write;
    QTimer timeout, readDelay;
    QHash<QString, Thread> threads;
    QHash<QString, QString> ids;
    QString owner, session, active, resume, history;
    QList<Row> shown;
    QSet<QString> viewed;
    QList<QString> evicted;
    bool following = true;
    bool pinned = false;
    bool unreadDuringLoad = false;
    int hidden = 0;
    bool loaded = false;
};
