#include "contactmodel.h"

#include <QRegularExpression>
#include <algorithm>

namespace {
constexpr int MaxContacts = 64;

QString displayName(QString name, quint32 id)
{
    // Keep labels on one line and remove control and bidirectional override characters.
    static const QRegularExpression controls(QStringLiteral("[\\p{Cc}\\p{Zl}\\p{Zp}\\x{202A}-\\x{202E}\\x{2066}-\\x{2069}]"));
    name.replace(controls, QStringLiteral(" "));
    name = name.trimmed();
    return name.isEmpty() ? QObject::tr("Friend %1").arg(id) : name;
}
}

ContactModel::ContactModel(QObject *parent) : QAbstractListModel(parent)
{
    deadline.setSingleShot(true);
    connect(&deadline, &QTimer::timeout, this, &ContactModel::discardSnapshot);
}

int ContactModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : count();
}

QVariant ContactModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() < 0 || index.row() >= count())
        return {};
    const auto &row = rows[index.row()];
    if (role == NameRole)
        return row.name;
    if (role == UnreadRole)
        return row.unread;
    if (role == PresenceRole)
        return row.presence;
    return {};
}

QHash<int, QByteArray> ContactModel::roleNames() const
{
    return {{NameRole, "contactName"}, {PresenceRole, "presence"}, {UnreadRole, "unread"}};
}

const ContactModel::Contact *ContactModel::selected() const
{
    for (const auto &row : rows) {
        if (row.key == selectedKey)
            return &row;
    }
    return nullptr;
}

QString ContactModel::selectedName() const
{
    const auto *row = selected();
    return row ? row->name : QString();
}

QString ContactModel::selectedPresence() const
{
    const auto *row = selected();
    return row ? row->presence : QString();
}

void ContactModel::select(int row)
{
    selectedKey = row >= 0 && row < count() ? rows[row].key : QString();
    emit changed();
}

void ContactModel::replace(QList<Contact> next, bool valid)
{
    for (auto &contact : next)
        for (const auto &old : std::as_const(rows))
            if (old.key == contact.key)
                contact.unread = old.unread;
    beginResetModel();
    rows = std::move(next);
    complete = valid;
    if (!selected())
        selectedKey.clear();
    endResetModel();
    emit changed();
}

void ContactModel::resetSession(bool available)
{
    enabled = available;
    generation = 0;
    discardSnapshot();
}

void ContactModel::discardSnapshot()
{
    deadline.stop();
    collecting = false;
    pending.clear();
    replace({}, false);
}

void ContactModel::receive(const QJsonObject &event)
{
    if (!enabled)
        return;
    const auto type = event.value("event").toString();
    if (type != "friend.list.begin" && type != "friend.list.end" && type != "friend.info")
        return;
    const auto rawGeneration = event.value("generation").toString();
    const auto sequence = rawGeneration.toULongLong();
    if (!sequence || rawGeneration != QString::number(sequence)) {
        discardSnapshot();
        return;
    }
    if (type == "friend.list.begin") {
        if (sequence > generation) {
            generation = sequence;
            pending.clear();
            collecting = true;
            deadline.start(3000);
        }
        return;
    }
    if (!collecting || sequence != generation)
        return;
    if (type == "friend.list.end") {
        deadline.stop();
        collecting = false;
        replace(std::exchange(pending, {}), true);
        return;
    }

    const auto rawId = event.value("id").toString();
    const quint32 id = rawId.toUInt();
    const QString key = event.value("key").toString();
    const auto name = event.value("name");
    const auto presence = event.value("status").toString();
    const auto online = event.value("online");
    static const QRegularExpression keySyntax(QStringLiteral("\\A[0-9a-f]{64}\\z"));
    if (pending.size() >= MaxContacts || rawId != QString::number(id)
        || !keySyntax.match(key).hasMatch() || !name.isString() || name.toString().toUtf8().size() > 128
        || (presence != "online" && presence != "offline" && presence != "afk")
        || !online.isBool() || online.toBool() != (presence != "offline")
        || std::any_of(pending.cbegin(), pending.cend(), [&](const auto &row) {
               return row.id == id || row.key == key;
           })) {
        discardSnapshot();
        return;
    }
    pending.append({id, key, displayName(name.toString(), id), presence});
}

QHash<QString, QString> ContactModel::mappings() const
{
    QHash<QString, QString> result;
    for (const auto &row : rows)
        result.insert(row.key, QString::number(row.id));
    return result;
}

void ContactModel::setUnread(const QString &key, int count)
{
    for (int i = 0; i < rows.size(); ++i) {
        if (rows[i].key == key) {
            rows[i].unread = count;
            emit dataChanged(index(i), index(i), {UnreadRole});
            return;
        }
    }
}

int ContactModel::rowFor(const QString &key) const
{
    for (int i = 0; i < rows.size(); ++i)
        if (rows[i].key == key)
            return i;
    return -1;
}
