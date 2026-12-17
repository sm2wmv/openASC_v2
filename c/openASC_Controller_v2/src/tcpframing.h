// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef OPENASC_TCP_FRAMING_H
#define OPENASC_TCP_FRAMING_H
#include <QByteArray>

// Panel -> Controller: FE FE CMD LENGTH_H LENGTH_L DATA FD.
// Controller -> panel retains the different, 8-bit length format.
class TCPFrameDecoder {
public:
    static constexpr int MaxPayload = 2048;
    bool append(const QByteArray &bytes) {
        if (buffer.size() + bytes.size() > 8192) { reset(); return false; }
        buffer.append(bytes);
        return true;
    }
    void reset() { buffer.clear(); }
    bool next(QByteArray &message) {
        const QByteArray preamble(2, char(0xfe));
        for (;;) {
            const auto start = buffer.indexOf(preamble);
            if (start < 0) {
                const bool trailing = !buffer.isEmpty() && quint8(buffer.back()) == 0xfe;
                buffer = trailing ? QByteArray(1, char(0xfe)) : QByteArray();
                return false;
            }
            if (start) buffer.remove(0, start);
            if (buffer.size() < 5) return false;
            const unsigned length = (unsigned(quint8(buffer[3])) << 8) | quint8(buffer[4]);
            if (length > MaxPayload) { buffer.remove(0, 1); continue; }
            if (buffer.size() < int(length + 6)) return false;
            if (quint8(buffer[int(length + 5)]) != 0xfd) { buffer.remove(0, 1); continue; }
            message = buffer.mid(2, int(length + 3));
            buffer.remove(0, int(length + 6));
            return true;
        }
    }
private:
    QByteArray buffer;
};
#endif
