
#pragma once

#include <QTcpServer>
#include <QTcpSocket>
#include <QThread>
#include <QQueue>
#include <QMutex>
#include <QWaitCondition>
#include <QJsonObject>
#include <QJsonDocument>
#include <QMutexLocker>
#include <QPointer>

#include "PublicDataStruct.h"

/* 全局对象池，线程安全由调用者保证 */
static ObjectPool<QByteArray> linePool;

// ========== 插件服务器（纯内部类） ==========
class PluginServer : public QTcpServer
{
    Q_OBJECT
public:
    explicit PluginServer(QObject* parent = nullptr);
    ~PluginServer();
    bool StartListen(quint16 port);
    void Stop(); // 同步停
    void SubmitToSend(const JsonPacket& pkt); // 回送到发送线程
signals:
    void newRequest(const JsonPacket& pkt);   // 给分类器
    void msgQueueFull(JsonPacket& p);   // 给分类器 - 消息满

private:
    void incomingConnection(qintptr handle) override;
private:
    class SenderThread* m_sender = nullptr;
    QAtomicInt  m_idMaker{ 1 };
};

// ---------- 纯发送线程 ----------
class SenderThread : public QThread
{
    Q_OBJECT
public:
    explicit SenderThread(QObject* parent = nullptr);
    ~SenderThread();
    void Enqueue(const JsonPacket& p);
    void RemoveSocket(QTcpSocket* s);
    void Stop();
    void InsertSocket(QTcpSocket* client);
protected:
    void run() override;
private:
    QQueue<JsonPacket> m_sendQ;
    QMutex m_sendMtx;
    QWaitCondition m_sendWait;
    bool m_quit = false;
    QSet<QTcpSocket*> m_alive;
};