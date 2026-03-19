#pragma once
#include <QObject>
#include <QThread>
#include <QQueue>
#include <QMutex>
#include <QWaitCondition>
#include <QAtomicInt>
#include <QJsonObject>
#include <QSet>
#include <functional>
#include <unordered_map>

#include "PluginsMessageServer.h"

using SignalsLambda = std::function<void(const JsonPacket&)>;  // 我也不知道怎么取名了，奶奶滴！！！！！！！

class JsonDispatcher : public QObject
{
    Q_OBJECT
public:
    explicit JsonDispatcher(QObject* parent = nullptr);
    ~JsonDispatcher();
    bool Start(quint16 port);
    void SubmitToSend(const JsonPacket& pkt);
    void Stop();
private slots:
    void Enqueue(const JsonPacket& pkt);
    void onTrigger();  // 消费队列
private:

    QThread m_dispatchThread;
    QQueue<JsonPacket> m_inQ;
    QMutex m_mtx;
    QWaitCondition m_wait;
    bool m_quit = false;
    PluginServer* m_server = nullptr;

    std::unordered_map<QString, SignalsLambda> signals_table;
signals:
    void serverListenSuccess();     // 服务器启动成功
    void serverListenFailed();      // 服务器启动失败
    void inQueueFull(JsonPacket p);     // 消息队列满
    void queueSize(int size);       // 消息队列大小
    void packetInfo(const JsonPacket& pkt); // 消息
    void trigger();     // 触发

    void requestAI(const JsonPacket& pkt);  // 请求AI
    void testRequestAI(const JsonPacket& pkt);  // 测试请求AI
    void showMsg(const JsonPacket& pkt);    // 显示消息
    void testShowMsg(const JsonPacket& pkt); // 测试显示消息
    void getAccountInfo(const JsonPacket& pkt);  // 获取账户信息
    void getJsonTemplate(const JsonPacket& pkt); // 获取Json模板
    void getServerInfo(const JsonPacket& pkt);  // 获取服务器信息
    void getProcessInfo(const JsonPacket& pkt);  // 获取进程信息

};