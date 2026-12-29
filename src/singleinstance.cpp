#include "singleinstance.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocalSocket>

#ifdef Q_OS_UNIX
#include <unistd.h>
#endif

namespace {
QString defaultServerName() {
#ifdef Q_OS_UNIX
    return QStringLiteral("deskmd-%1").arg(static_cast<qulonglong>(::getuid()));
#else
    return QStringLiteral("deskmd-instance");
#endif
}
}

SingleInstance::SingleInstance(const QString &name, QObject *parent)
    : QObject(parent), m_serverName(name.isEmpty() ? defaultServerName() : name) {}

bool SingleInstance::sendToRunningInstance(const QStringList &files) {
    QLocalSocket socket;
    socket.connectToServer(m_serverName, QIODevice::WriteOnly);
    if (!socket.waitForConnected(250)) return false;

    QJsonObject payload;
    QJsonArray arr;
    for (const auto &f : files) arr.append(f);
    payload.insert(QStringLiteral("files"), arr);
    const QByteArray data = QJsonDocument(payload).toJson(QJsonDocument::Compact) + '\n';
    socket.write(data);
    socket.flush();
    socket.waitForBytesWritten(500);
    socket.disconnectFromServer();
    return true;
}

bool SingleInstance::listen() {
    m_server.setSocketOptions(QLocalServer::UserAccessOption);
    if (!m_server.listen(m_serverName)) {
        // Remove stale socket left behind after a crash, then retry.
        QLocalServer::removeServer(m_serverName);
        if (!m_server.listen(m_serverName)) return false;
    }
    connect(&m_server, &QLocalServer::newConnection, this, [this] {
        while (auto *client = m_server.nextPendingConnection()) {
            connect(client, &QLocalSocket::readyRead, this, [this, client] {
                const QByteArray raw = client->readAll().trimmed();
                const auto doc = QJsonDocument::fromJson(raw);
                QStringList files;
                if (doc.isObject()) {
                    const auto arr = doc.object().value(QStringLiteral("files")).toArray();
                    for (const auto &v : arr) {
                        const QString s = v.toString();
                        if (!s.isEmpty()) files.append(s);
                    }
                }
                emit activateRequested(files);
                client->disconnectFromServer();
            });
            connect(client, &QLocalSocket::disconnected, client, &QObject::deleteLater);
        }
    });
    return true;
}
