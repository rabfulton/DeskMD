#pragma once

#include <QLocalServer>
#include <QObject>
#include <QStringList>

class SingleInstance : public QObject {
    Q_OBJECT
public:
    explicit SingleInstance(const QString &name = {}, QObject *parent = nullptr);
    bool sendToRunningInstance(const QStringList &files);
    bool listen();
signals:
    void activateRequested(const QStringList &files);
private:
    QString m_serverName;
    QLocalServer m_server;
};
