#pragma once

#include <QByteArray>
#include <QJsonObject>
#include <QList>

// Framing only. No data from a helper is authoritative before its handshake.
class Protocol {
public:
    static constexpr qsizetype MaxLine = 65536 * 6 + 2048;
    bool feed(const QByteArray &bytes, QList<QJsonObject> &events);
    void reset();
private:
    QByteArray pending;
    bool failed = false;
};
