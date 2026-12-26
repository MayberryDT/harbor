#include "conversation.h"
#include "harborclient.h"

#include <QDateTime>
#include <QJsonArray>
#include <QRegularExpression>

namespace {
constexpr int Tail = 50;
constexpr int ProtectedLimit = 16;
enum Level { Unknown = -3, Failed, Pending, Incoming, Sent, Delivered, Read };

int receipt(const QString &state)
{
    return state == "read" ? Read : state == "delivered" ? Delivered : 0;
}

bool validId(const QString &id)
{
    static const QRegularExpression syntax(R"(\A[a-zA-Z0-9_.:-]{1,96}\z)");
    return syntax.match(id).hasMatch();
}

bool validText(const QString &text, bool incoming = false)
{
    static const QRegularExpression controls(R"([\x00-\x08\x0b\x0c\x0e-\x1f])");
    return text.isValidUtf16() && text.toUtf8().size() <= 65536
        && (incoming || !text.contains('\r')) && !controls.match(text).hasMatch();
}
}

Conversation::Conversation(Writer writer) : write(std::move(writer))
{
    connect(this, &Conversation::rowsChanged, this, &Conversation::project);
    connect(this, &Conversation::rowsChanged, this, &Conversation::warningChanged);
    connect(this, &Conversation::draftChanged, this, &Conversation::warningChanged);
    timeout.setSingleShot(true);
    readDelay.setSingleShot(true);
    connect(&timeout, &QTimer::timeout, this, [this] {
        history.clear();
        emit rowsChanged();
    });
}

void Conversation::invalidate(Thread &thread)
{
    thread.unread = thread.unseen = 0;
    thread.receipts.clear();
    for (auto &row : thread.rows) {
        row.request.clear();
        if (row.level == Pending)
            row.level = Unknown;
    }
    thread.rows.removeIf([](const Row &row) { return row.level >= Incoming && !row.unsaved; });
}

void Conversation::disconnectSession()
{
    session.clear();
    suspendMappings();
}

void Conversation::suspendMappings()
{
    if (!active.isEmpty())
        resume = active;
    for (auto &thread : threads)
        invalidate(thread);
    ids.clear();
    open({});
}

void Conversation::start(const QString &identity, const QString &instance)
{
    disconnectSession();
    if (owner != identity || identity.isEmpty()) {
        threads.clear();
        resume.clear();
    }
    owner = identity;
    session = instance;
}

void Conversation::contacts(const QHash<QString, QString> &mapping)
{
    if (owner.isEmpty() || session.isEmpty())
        return;
    const auto old = ids;
    ids = mapping;
    for (const auto &key : threads.keys()) {
        if (!ids.contains(key))
            threads.remove(key);
        else if (old.value(key) != ids.value(key))
            invalidate(threads[key]);
    }
    if (!resume.isEmpty())
        open(std::exchange(resume, {}));
    else if (!active.isEmpty() && ids.value(active) != old.value(active))
        open(active);
}

void Conversation::open(const QString &key)
{
    if (!active.isEmpty() && threads.contains(active))
        threads[active].rows.removeIf([](const Row &row) { return !row.protectedSend(); });
    active = ids.contains(key) ? key : QString();
    // onOpened resets the viewport synchronously, before the next history fetch.
    loaded = pinned = false;
    following = true;
    hidden = 0;
    readDelay.stop();
    emit opened(active);
    emit draftChanged();
    reload();
}

QJsonObject Conversation::command(const QString &op) const
{
    return {{"op", op}, {"key", active}, {"conversation", ids.value(active)}};
}

void Conversation::reload()
{
    loaded = false;
    pinned = false;
    viewed.clear();
    evicted.clear();
    unreadDuringLoad = false;
    timeout.stop();
    history.clear();
    if (!active.isEmpty()) {
        // Only arrivals after this request may supplement the new tail.
        threads[active].rows.removeIf([](const Row &row) {
            return row.level >= Incoming && !row.unsaved;
        });
        hidden = 0;
        auto request = command("history");
        history = HarborClient::token("history-");
        request.insert("id", history);
        request.insert("limit", 50);
        if (write(request))
            timeout.start(6000);
        else
            history.clear();
    }
    emit rowsChanged();
}

QString Conversation::draft() const
{
    return threads.value(active).draft;
}

void Conversation::edit(const QString &text)
{
    if (!active.isEmpty() && draft() != text) {
        threads[active].draft = text;
        emit draftChanged();
    }
}

QString Conversation::warning() const
{
    const auto text = draft();
    // Omalauncher can insert a temporary file path for a keyboard image.
    // Never open it or pass it to the helper as message text.
    if (text.contains("/tmp/clipboard/clipboard-", Qt::CaseInsensitive))
        return tr("Remove the clipboard path. Use a text emoji instead.");
    int protectedCount = 0;
    const auto thread = threads.constFind(active);
    if (thread != threads.cend()) {
        for (const auto &row : thread->rows)
            if (row.protectedSend() && ++protectedCount >= ProtectedLimit)
                return tr("Too many unresolved sends here. Move failed messages to a draft or save unsent text before closing.");
    }
    return validText(text) ? QString() : tr("Use up to 65,536 UTF-8 bytes and remove control characters.");
}

void Conversation::moveFailed(int index, const QString &text)
{
    if (active.isEmpty() || !draft().isEmpty() || index < 0 || index >= shown.size())
        return;
    auto &rows = threads[active].rows;
    const auto pos = hidden + index;
    if (pos >= rows.size() || rows[pos].level != Failed || rows[pos].text != text)
        return;
    edit(text);
    rows.removeAt(pos);
    pinned = false;
    emit rowsChanged();
}

void Conversation::sendDraft()
{
    const auto text = draft();
    if (!loaded || text.trimmed().isEmpty() || !warning().isEmpty())
        return;
    auto &thread = threads[active];
    auto request = command("msg.send");
    const auto token = HarborClient::token("send-");
    request.insert("id", token);
    request.insert("text", text);
    const bool queued = write(request);
    thread.rows.append({{}, token, text, 0, queued ? Pending : Unknown});
    edit({});
    emit rowsChanged();
    if (queued) {
        QTimer::singleShot(60000, this, [this, token, key = active] {
            if (!threads.contains(key))
                return;
            for (auto &row : threads[key].rows) {
                if (row.request == token && row.level == Pending) {
                    row.level = Unknown;
                    emit rowsChanged();
                    break;
                }
            }
        });
    }
}

// Match the helper's newest N incoming rows, skipping outgoing messages.
// A conversation-wide read cannot safely cover a gap in this range.
int Conversation::unreadRemaining(bool &missing) const
{
    missing = false;
    const auto current = threads.constFind(active);
    if (!loaded || current == threads.cend())
        return 0;
    const auto &thread = current.value();
    int needed = thread.unread;
    int remaining = 0;
    for (auto it = thread.rows.crbegin(); needed && it != thread.rows.crend(); ++it) {
        if (it->level != Incoming)
            continue;
        --needed;
        if (!viewed.contains(it->id))
            ++remaining;
    }
    missing = needed > 0;
    return remaining + needed;
}

QString Conversation::readHint() const
{
    bool missing;
    const int count = unreadRemaining(missing);
    if (missing)
        return tr("Some unread messages are outside the latest 50. Chat stays unread.");
    if (count && hidden)
        return tr("Scroll through unread messages. Show earlier messages if needed.");
    if (count > 0)
        return tr("Scroll through unread messages, then return to the latest.");
    return {};
}

void Conversation::read(bool visible, bool atEnd, const QVariantList &visibleIds)
{
    if (!visible || !loaded || pinned || !threads.contains(active))
        return;
    const auto &thread = threads.constFind(active).value();
    if (!thread.unread || thread.unseen)
        return;
    const auto before = viewed.size();
    for (const auto &row : std::as_const(shown))
        if (row.level == Incoming && visibleIds.contains(row.id))
            viewed.insert(row.id);
    if (viewed.size() != before)
        emit rowsChanged();
    bool missing;
    if (atEnd && !unreadRemaining(missing) && !readDelay.isActive()
        && write(command("conversation.read")))
        readDelay.start(5000);
}

bool Conversation::parse(const QJsonObject &object, Row &row)
{
    row.id = object.value("id").toString();
    row.time = object.value("ts").toInteger(-1);
    row.text = object.value("text").toString();
    const auto dir = object.value("dir").toString();
    const int ack = receipt(object.value("receipt").toString());
    if (!validId(row.id) || row.time < 0 || !object.value("text").isString()
        || !validText(row.text, true) || (dir != "in" && dir != "out")
        || (object.contains("receipt") && (!ack || dir != "out")))
        return false;
    row.level = dir == "out" ? qMax(int(Sent), ack) : Incoming;
    if (object.value("deleted").toBool())
        row.text = tr("Message deleted");
    else if (object.contains("kind"))
        row.text = tr("Attachment");
    return true;
}

void Conversation::receive(const QJsonObject &event)
{
    const auto cid = event.value("conversation").toString();
    const auto key = ids.key(cid);
    const auto type = event.value("event").toString();
    const auto request = event.value("request").toString();
    const bool failure = type == "history.failed" || type == "message.failed";
    if (key.isEmpty() || (event.contains("instance") && event.value("instance") != session)
        || ((!failure || event.contains("key")) && event.value("key") != key))
        return;
    auto &thread = threads[key];
    auto &rows = thread.rows;
    const auto id = event.value("id").toString();
    if (type == "unread") {
        const int count = event.value("count").toInt(-1);
        if (count >= 0) {
            // The helper publishes unread before the corresponding message.
            if (active == key && !loaded)
                unreadDuringLoad = true;
            if (active == key && count > thread.unread)
                thread.unseen += count - thread.unread;
            if (!count)
                thread.unseen = 0;
            thread.unread = count;
            emit unreadChanged(key, count);
            if (key == active) {
                if (!count)
                    viewed.clear();
                emit rowsChanged();
            }
        }
        return;
    }
    if (type == "history" || type == "history.failed") {
        if (key != active || request.isEmpty() || request != history)
            return;
        timeout.stop();
        history.clear();
        const auto items = event.value("items").toArray();
        QList<Row> merged;
        QSet<QString> seen;
        const int unread = event.value("unread").toInt(-1);
        bool valid = !failure && event.value("items").isArray() && items.size() <= 50
            && (!event.contains("unread") || unread >= 0);
        for (const auto &item : items) {
            Row row;
            if (!parse(item.toObject(), row) || seen.contains(row.id)) {
                valid = false;
                break;
            }
            seen.insert(row.id);
            if (row.level > Incoming)
                row.level = qMax(row.level, thread.receipts.value(row.id));
            merged.append(row);
        }
        if (valid) {
            hidden = qMax(0, int(merged.size()) - 15);
            int arrivals = 0;
            for (const auto &row : std::as_const(rows)) {
                if (!seen.contains(row.id)) {
                    if (row.level == Incoming)
                        ++arrivals;
                    merged.append(row);
                    continue;
                }
                for (auto &saved : merged) {
                    if (saved.id == row.id && saved.level > Incoming && row.level > Incoming) {
                        saved.level = qMax(saved.level, row.level);
                        saved.request = row.request;
                        saved.unsaved = row.unsaved;
                    }
                }
            }
            rows = std::move(merged);
            if (unread >= 0) {
                // The tail may predate a live unread event. Only distinct
                // arrivals after that snapshot can fill the remaining gap.
                if (!unreadDuringLoad)
                    thread.unread = unread;
                thread.unseen = qMax(0, thread.unread - unread - arrivals);
                emit unreadChanged(key, thread.unread);
            }
            trim(thread);
            loaded = true;
        }
    } else if (type == "message.failed") {
        if (request.isEmpty() || !event.value("delivered").isBool()
            || event.value("code").toString().isEmpty()
            || (event.value("delivered").toBool() && event.value("code") != "history_failed"))
            return;
        for (auto &row : rows) {
            if (row.request != request)
                continue;
            if (event.value("delivered").toBool()) {
                row.level = qMax(row.level, int(Sent));
                row.unsaved = true;
            } else if (row.level == Pending || row.level == Unknown) {
                row.level = Failed;
            }
        }
    } else if (type == "receipt") {
        const int level = receipt(event.value("state").toString());
        if (!validId(id) || !level)
            return;
        if (thread.receipts.size() >= 128 && !thread.receipts.contains(id))
            thread.receipts.erase(thread.receipts.begin());
        thread.receipts[id] = qMax(level, thread.receipts.value(id));
        for (auto &row : rows)
            if (row.id == id && row.level > Incoming)
                row.level = qMax(row.level, level);
    } else if (type == "message") {
        Row next;
        if (!parse(event, next) || event.contains("receipt"))
            return;
        if (next.level == Sent)
            next.level = qMax(next.level, thread.receipts.value(id));
        if (event.contains("request")) {
            if (request.isEmpty() || next.level == Incoming)
                return;
            for (auto &row : rows) {
                if (row.request != request)
                    continue;
                if (!row.id.isEmpty() || row.text != next.text)
                    return;
                next.request = request;
                next.unsaved = row.unsaved || !next.time;
                // A history response may have supplied the ID before this echo.
                for (int i = 0; i < rows.size(); ++i) {
                    if (rows[i].id != id)
                        continue;
                    if (rows[i].level <= Incoming || rows[i].text != next.text)
                        return;
                    next.level = qMax(next.level, rows[i].level);
                    rows[i] = next;
                    rows.removeIf([&](const Row &r) { return r.request == request && r.id.isEmpty(); });
                    if (key == active)
                        emit rowsChanged();
                    return;
                }
                row = next;
                trim(thread);
                if (key == active)
                    emit rowsChanged();
                else
                    emit warningChanged();
                return;
            }
            return;
        }
        if (key != active || evicted.contains(id))
            return;
        for (const auto &row : std::as_const(rows))
            if (row.id == id)
                return;
        if (next.level == Incoming && thread.unseen)
            --thread.unseen;
        rows.append(next);
        trim(thread);
        emit arrived();
    } else {
        return;
    }
    if (key == active)
        emit rowsChanged();
    else if (type == "message.failed")
        emit warningChanged();
}

void Conversation::more()
{
    hidden = qMax(0, hidden - 15);
    emit rowsChanged();
}

QString Conversation::status() const
{
    if (!loaded)
        return failed() ? tr("History unavailable") : tr("Loading messages…");
    return threads.value(active).rows.isEmpty() ? tr("No messages") : tr("Recent history · Up to 50 messages");
}

void Conversation::trim(Thread &thread)
{
    if (active.isEmpty() || &thread != &threads.constFind(active).value()) {
        thread.rows.removeIf([](const Row &row) { return !row.protectedSend(); });
        return;
    }
    int settled = 0;
    for (int i = thread.rows.size() - 1; i >= 0; --i) {
        const auto &row = thread.rows.at(i);
        if (row.protectedSend() || ++settled <= Tail)
            continue;
        if (i < hidden)
            --hidden;
        else if (!following)
            pinned = true;
        viewed.remove(row.id);
        evicted.append(row.id);
        if (evicted.size() > 256)
            evicted.removeFirst();
        thread.rows.removeAt(i);
    }
}

void Conversation::follow(bool enabled)
{
    following = enabled;
    if (enabled && pinned) {
        pinned = false;
        emit rowsChanged();
    }
}

// Keep the visible delegates stable on append, receipt and tail eviction.
// While reading older rows, hold one bounded snapshot until returning to latest.
void Conversation::project()
{
    if (pinned)
        return;
    const auto next = threads.value(active).rows.mid(hidden);
    int offset = 0;
    while (offset < shown.size() && !next.isEmpty() && shown[offset].id != next.first().id)
        ++offset;
    if (offset > 0 && offset < shown.size()) {
        beginRemoveRows({}, 0, offset - 1);
        shown.remove(0, offset);
        endRemoveRows();
    }
    if (shown.size() > next.size() || (offset && offset >= shown.size())) {
        beginResetModel();
        shown = next;
        endResetModel();
        return;
    }
    for (int i = 0; i < shown.size(); ++i) {
        const auto &a = shown.at(i);
        const auto &b = next.at(i);
        if (a.id == b.id && a.level == b.level && a.unsaved == b.unsaved
            && a.text == b.text && a.time == b.time)
            continue;
        shown[i] = b;
        emit dataChanged(index(i), index(i));
    }
    if (shown.size() < next.size()) {
        beginInsertRows({}, shown.size(), next.size() - 1);
        shown = next;
        endInsertRows();
    }
}

int Conversation::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : int(shown.size());
}

QHash<int, QByteArray> Conversation::roleNames() const
{
    return {{Qt::UserRole, "entry"}};
}

QVariant Conversation::data(const QModelIndex &index, int role) const
{
    if (role != Qt::UserRole || !index.isValid() || index.row() >= shown.size())
        return {};
    const auto &row = shown.at(index.row());
    const QStringList labels{tr("Send uncertain"), tr("Failed"), tr("Pending"), {},
                             tr("Sent"), tr("Delivered"), tr("Read")};
    const auto date = QDateTime::fromSecsSinceEpoch(row.time);
    const auto stamp = row.time ? date.toString(date.date() == QDate::currentDate()
        ? "HH:mm" : "yyyy-MM-dd HH:mm") : QString();
    return QVariantMap{{"id", row.id}, {"body", row.text}, {"outgoing", row.level != Incoming},
        {"recover", row.level == Failed || row.level == Unknown}, {"failed", row.level == Failed},
        {"stamp", stamp}, {"state", labels[row.level - Unknown]
            + (row.unsaved ? tr(" · Not saved") : QString())}};
}
