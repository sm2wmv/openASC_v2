// SPDX-License-Identifier: GPL-3.0-or-later
#include "hostsocket.h"
#include <QHostAddress>

HostSocket::HostSocket(QObject *parent) : QTcpSocket(parent), connectTimeout(this)
{
    setReadBufferSize(8192);
    connectTimeout.setObjectName(QStringLiteral("hostConnectTimeout"));
    connectTimeout.setSingleShot(true);
    connect(&connectTimeout, &QTimer::timeout, this, [this] {
        fail(state() == HostLookupState
            ? tr("DNS lookup timed out for %1").arg(host)
            : tr("Connection to %1:%2 timed out").arg(host).arg(port));
    });
    connect(this, &QTcpSocket::stateChanged, this, [this](SocketState state) {
        if (state == ConnectingState)
            emit connectionStatusChanged(tr("Connecting to %1:%2...").arg(host).arg(port));
        else if (state == ConnectedState) {
            connectTimeout.stop();
            setSocketOption(KeepAliveOption, 1);
            emit connectionStatusChanged(tr("Connected to %1 (%2):%3")
                                         .arg(host, peerAddress().toString()).arg(port));
        } else if (state == UnconnectedState) connectTimeout.stop();
    });
    connect(this, &QTcpSocket::disconnected, this, [this] {
        if (!failed) emit connectionStatusChanged(tr("Disconnected"));
    });
    const auto onError = [this](SocketError error) {
        fail(error == HostNotFoundError
            ? tr("Could not resolve %1. Check the hostname and DNS connection.").arg(host)
            : tr("Connection to %1:%2 failed: %3").arg(host).arg(port).arg(errorString()));
    };
#if QT_VERSION >= QT_VERSION_CHECK(5, 15, 0)
    connect(this, &QTcpSocket::errorOccurred, this, onError);
#else
    connect(this, QOverload<SocketError>::of(&QTcpSocket::error), this, onError);
#endif
}
void HostSocket::openHost(const QString &name, unsigned int number)
{
    closeHost();
    failed = false;
    host = name.trimmed();
    if (host.isEmpty() || !number || number > 65535) {
        fail(tr("Enter a hostname or IP address and a TCP port from 1 to 65535."));
        return;
    }
    port = quint16(number);
    const QHostAddress address(host);
    emit connectionStatusChanged(address.isNull() ? tr("Resolving %1...").arg(host)
        : tr("Connecting to %1:%2...").arg(host).arg(port));
    // Start first: cached DNS and localhost can connect synchronously in Qt.
    connectTimeout.start(10000);
    if (address.isNull()) connectToHost(host, port);
    else connectToHost(address, port);
}
bool HostSocket::isConnecting() const
{ return state() == HostLookupState || state() == ConnectingState; }
void HostSocket::closeHost()
{
    connectTimeout.stop();
    abort(); // Also cancels an outstanding Qt host lookup.
    if (!failed) emit connectionStatusChanged(tr("Disconnected"));
}
void HostSocket::fail(const QString &message)
{
    failed = true;
    closeHost();
    emit connectionStatusChanged(message);
    emit connectionError(message);
}
