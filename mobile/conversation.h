#pragma once

#include <QJsonObject>
#include <QTimer>
#include <QVariantList>
#include <functional>

class Conversation : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantList messages READ messages NOTIFY rowsChanged)
    Q_PROPERTY(QString draft READ draft WRITE edit NOTIFY draftChanged)
    Q_PROPERTY(QString warning READ warning NOTIFY draftChanged)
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
    QVariantList messages() const;
    QString draft() const;
    QString warning() const;
    QString status() const;
    bool earlier() const { return hidden > 0; }
    bool isLoaded() const { return loaded; }
    bool failed() const { return !loaded && history.isEmpty(); }
    Q_INVOKABLE void edit(const QString &text);
    Q_INVOKABLE void submit();
    Q_INVOKABLE void read(bool visible, bool atEnd);
    Q_INVOKABLE void more();
    Q_INVOKABLE void reload();
signals:
    void rowsChanged();
    void draftChanged();
    void arrived();
    void unreadChanged(const QString &key, int count);
    void opened(const QString &key);
private:
    struct Row {
        QString id, request, text;
        qint64 time = 0;
        int level = 0;
        bool unsaved = false;
    };
    struct Thread {
        QList<Row> rows;
        QString draft;
        QHash<QString, int> receipts;
        int unread = 0;
        int unseen = 0;
    };
    static bool parse(const QJsonObject &object, Row &row);
    static void invalidate(Thread &thread);
    QJsonObject command(const QString &op) const;
    Writer write;
    QTimer timeout, readDelay;
    QHash<QString, Thread> threads;
    QHash<QString, QString> ids;
    QString owner, session, active, resume, history;
    int hidden = 0;
    bool loaded = false;
};
