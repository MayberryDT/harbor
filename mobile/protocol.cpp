#include "protocol.h"
#include <QJsonDocument>
#include <QJsonParseError>

bool Protocol::feed(const QByteArray &bytes, QList<QJsonObject> &events)
{
    if (failed) return false;
    QList<QJsonObject> parsed;
    qsizetype offset = 0;
    while (offset < bytes.size()) {
        const auto end = bytes.indexOf('\n', offset);
        const auto length = (end < 0 ? bytes.size() : end) - offset;
        if (length > MaxLine - pending.size()) {
            failed = true;
            pending.clear();
            return false;
        }
        pending.append(bytes.constData() + offset, length);
        if (end < 0) break;
        QJsonParseError error;
        const auto document = QJsonDocument::fromJson(pending, &error);
        pending.clear();
        if (error.error != QJsonParseError::NoError || !document.isObject()) {
            failed = true;
            return false;
        }
        parsed.append(document.object());
        offset = end + 1;
    }
    events.append(parsed);
    return true;
}

void Protocol::reset()
{
    pending.clear();
    failed = false;
}
