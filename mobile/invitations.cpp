#include "invitations.h"
#include "harborclient.h"
#include <QClipboard>
#include <QDateTime>
#include <QGuiApplication>
#include <QRegularExpression>

namespace {
bool validKey(const QString &key)
{
    static const QRegularExpression syntax(R"(\A[0-9a-f]{64}\z)");
    return syntax.match(key).hasMatch();
}

// Check that the helper's display data belongs to this exact pair.
bool paired(const QString &self, const QString &key, const QString &safety)
{
    static const QRegularExpression syntax(R"(\A(?:[a-f0-9]{4} ){15}[a-f0-9]{4} / (?:[a-f0-9]{4} ){15}[a-f0-9]{4}\z)");
    return validKey(key) && key != self && syntax.match(safety).hasMatch()
        && QString(safety).remove(' ') == qMin(self, key) + "/" + qMax(self, key);
}
}

Invitations::Invitations(std::function<bool(const QJsonObject &)> send)
    : transmit(std::move(send))
{
    codeDeadline.setSingleShot(true);
    connect(&codeDeadline, &QTimer::timeout, this, [this] {
        codeRequest.clear();
        emit changed();
    });
    deadline.setSingleShot(true);
    connect(&deadline, &QTimer::timeout, this, &Invitations::uncertain);
    connect(&clock, &QTimer::timeout, this, [this] {
        if (expires <= QDateTime::currentSecsSinceEpoch()) {
            const bool refresh = !claimant.isEmpty() || occupied;
            clearLink();
            message = tr("Invitation expired.");
            if (refresh && !busy())
                emit reconcile();
            emit changed();
        }
    });
}

void Invitations::start(const QJsonObject &snapshot)
{
    interrupted |= busy();
    self = snapshot.value("addr").toString().left(64).toLower();
    enabled = validKey(self) && snapshot.value("guardedDirectInvites").toBool();
    bearerSupported = enabled && snapshot.value("bearerInvites").toBool();
    dismissCode();
    clearLink();
    finish(enabled && interrupted ? tr("Last action unconfirmed. Check Contacts and the current link before retrying.") : QString());
}

void Invitations::clearLink()
{
    clock.stop();
    expires = 0;
    occupied = bearer = blocked = false;
    url.clear();
    claimant.clear();
    code.clear();
    emit contextChanged();
}

bool Invitations::live() const
{
    return !url.isEmpty() && expires > QDateTime::currentSecsSinceEpoch();
}

QString Invitations::policy() const
{
    return bearer ? tr("Anyone with this link can add you once. Send it privately.")
                  : tr("Your approval is required. Compare safety codes before accepting.");
}

QString Invitations::expiry() const
{
    return tr("Expires %1").arg(QDateTime::fromSecsSinceEpoch(expires).toString("yyyy-MM-dd HH:mm:ss"));
}

void Invitations::finish(const QString &note)
{
    deadline.stop();
    action = Idle;
    request.clear();
    target.clear();
    pendingCode.clear();
    message = note;
    emit changed();
}

void Invitations::uncertain()
{
    start();
    emit reconcile();
}

void Invitations::submit(Action next, QJsonObject operation)
{
    interrupted = false;
    action = next;
    request = HarborClient::token("invite-");
    operation.insert(next == Redeem || next == Accept || next == Decline ? "id" : "request", request);
    message.clear();
    deadline.start(10000);
    if (!transmit(operation))
        uncertain();
    emit changed();
}

void Invitations::create(bool approval, bool brief)
{
    if (!available() || busy() || !url.isEmpty() || (!approval && !standard()))
        return;
    QJsonObject op{{"op","invite.create"},{"kind","direct"},{"replace",false},{"ttlSec",brief ? 300 : 86400}};
    if (!approval)
        op.insert("accept", true);
    submit(Create, op);
}

void Invitations::revoke(bool replace, bool approval, bool brief)
{
    if (!available() || busy() || !live() || !claimant.isEmpty() || (replace && !approval && !standard()))
        return;
    nextApproval = approval;
    nextBrief = brief;
    submit(replace ? Replace : Revoke, {{"op","invite.revoke"},{"kind","direct"},{"payload",url}});
}

void Invitations::redeem(const QString &input)
{
    if (!available() || busy())
        return;
    const auto value = input.trimmed();
    static const QRegularExpression printable(R"(\A[!-~]{1,511}\z)");
    if (!printable.match(value).hasMatch()) {
        finish(tr("Enter one complete invitation link."));
        return;
    }
    dismissCode();
    submit(Redeem, {{"op","invite.redeem"},{"kind","direct"},{"payload",value}});
}

void Invitations::decide(bool accept)
{
    if (!available() || busy() || !live() || claimant.isEmpty() || (accept && blocked))
        return;
    dismissCode();
    target = claimant;
    submit(accept ? Accept : Decline, {{"op","contact.decide"},{"key",claimant},
                                      {"accept",accept},{"payload",url}});
}

void Invitations::mismatch()
{
    if (!claimant.isEmpty() && !busy()) {
        blocked = true;
        decide(false);
        emit changed();
    }
}

void Invitations::viewCode(const QString &key, const QString &handle)
{
    if (busy() || loadingCode() || !validKey(self) || !validKey(key) || handle.isEmpty())
        return;
    peerCode.clear();
    codeKey = key;
    codeHandle = handle;
    codeRequest = HarborClient::token("safety-");
    codeDeadline.start(5000);
    if (!transmit({{"op","safety.get"},{"id",codeRequest},{"conversation",handle},{"key",key}})) {
        codeDeadline.stop();
        codeRequest.clear();
    }
    emit changed();
}

void Invitations::checkSelection(const QString &key, const QString &handle)
{
    if (!codeKey.isEmpty() && (key != codeKey || handle != codeHandle)) {
        dismissCode();
        emit codeInvalidated();
    }
}

void Invitations::dismissCode()
{
    codeDeadline.stop();
    codeKey.clear();
    codeHandle.clear();
    codeRequest.clear();
    peerCode.clear();
    emit changed();
}

void Invitations::copyLink()
{
    if (!available() || busy() || !live() || !claimant.isEmpty())
        return;
    QGuiApplication::clipboard()->setText(url);
    message = tr("Copy requested. Check the clipboard before sharing.");
    emit changed();
}

void Invitations::receive(const QJsonObject &event)
{
    const auto type = event.value("event").toString();
    if (loadingCode() && event.value("request") == codeRequest && (type == "safety" || type == "error")) {
        const auto value = event.value("code").toString();
        if (type == "safety" && event.value("conversation") == codeHandle
            && (!event.contains("key") || event.value("key") == codeKey) && paired(self, codeKey, value))
            peerCode = value;
        codeDeadline.stop();
        codeRequest.clear();
        emit changed();
        return;
    }
    if (!enabled)
        return;
    const bool matches = busy() && event.value("request") == request;
    const auto key = event.value("key").toString();
    const auto safety = event.value("safety").toString();
    if (type == "invite" && !event.contains("qr")) {
        const auto op = event.value("op").toString();
        const auto link = event.value("url").toString();
        const auto end = event.value("expires").toInteger(-1);
        if (!event.value("url").isString() || (link.isEmpty() ? end != 0 : end <= 0))
            return uncertain();
        // Status and clear are broadcasts. A different client's mutation
        // requires a fresh authenticated snapshot, never completion here.
        if (op != "status" && op != "clear" && !matches)
            return uncertain();
        if (link != url || link.isEmpty()) {
            if (op == "clear" && live() && !busy())
                message = tr("Link no longer active. Check Contacts.");
            clearLink();
        }
        if (!link.isEmpty()) {
            if (!link.contains("&k=direct&") || link.size() > 511
                || (event.contains("bearer") && !event.value("bearer").isBool())) {
                occupied = true;
                expires = end;
                clock.start(1000);
                emit changed();
                return;
            }
            url = link;
            expires = end;
            bearer = event.value("bearer").toBool();
            clock.start(1000);
        }
        if (matches && op == "create" && action == Create && live())
            finish();
        else if (matches && op == "revoke" && link.isEmpty() && (action == Revoke || action == Replace)) {
            const bool replace = action == Replace;
            finish(tr("Link revoked."));
            if (replace)
                create(nextApproval, nextBrief);
        } else
            emit changed();
        return;
    }
    if ((type == "request" || type == "request.conflict") && event.value("kind") == "direct") {
        if (!live())
            return;
        if (type == "request.conflict" || !paired(self, key, safety)
            || (!claimant.isEmpty() && claimant != key)) {
            blocked = true;
        } else if (claimant.isEmpty()) {
            claimant = key;
            code = safety;
            bearer = false;
            emit contextChanged();
        }
        emit changed();
        return;
    }
    if (!matches || action == Mapping)
        return;
    if (type == "error" || (type == "contact.decided" && (action == Accept || action == Decline)
                            && !event.value("ok").toBool())) {
        const auto reason = event.value("code").toString();
        if (reason == "invite_changed" || reason == "busy" || reason == "identity_changed")
            return uncertain();
        if (reason == "safety_key_changed")
            blocked = true;
        finish(reason == "invite_expired" ? tr("Invitation expired.")
            : reason == "direct_invite_required" ? tr("Group links can’t add a contact.")
            : reason == "invite_self" ? tr("This is your own invitation.")
            : reason == "unsupported" ? tr("Invalid or unsupported invitation.")
            : reason == "safety_key_changed" ? tr("Identity changed. Stop and verify privately.")
            : tr("Could not confirm the invitation. Check Contacts before retrying."));
    } else if (action == Redeem && (type == "invite.redeemed" || type == "invite.existing")) {
        if (event.value("kind") != "direct" || !validKey(key) || key == self
            || (type == "invite.redeemed" && !paired(self, key, safety)))
            return uncertain();
        target = key;
        pendingCode = type == "invite.redeemed" ? safety : QString();
        action = Mapping;
    } else if (type == "contact.decided" && event.value("ok").toBool()) {
        if (action == Accept)
            action = Mapping;
        else if (action == Decline)
            finish(tr("Request declined. Link revoked."));
    }
}

void Invitations::mapped(const QHash<QString, QString> &contacts)
{
    if (action != Mapping || !contacts.contains(target))
        return;
    const auto key = target;
    if (!pendingCode.isEmpty()) {
        codeKey = key;
        codeHandle = contacts.value(key);
        peerCode = pendingCode;
    }
    finish();
    emit openContact(key);
}
