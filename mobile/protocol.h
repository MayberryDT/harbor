#pragma once

#include <QByteArray>
#include <QJsonObject>
#include <QList>

// Framing only. No data from a helper is authoritative before its handshake.
class Protocol {
public:
    static constexpr qsizetype MaxRequest = 65536 * 6 + 2048;
    static constexpr qsizetype MaxLine = 8 * 1024 * 1024; // Helper CLIENT_OUT_MAX includes history.
    bool feed(const QByteArray &bytes, QList<QJsonObject> &events);
    void reset();
private:
    QByteArray pending;
    bool failed = false;
};
