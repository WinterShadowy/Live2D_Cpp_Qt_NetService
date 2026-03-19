#include "dispatcher.h"
#include <QJsonDocument>
#include <QDebug>
#include <QCoreApplication>

JsonDispatcher::JsonDispatcher(QObject* parent)
    : QObject(parent)
{
    moveToThread(&m_dispatchThread);          // 自己搬到子线程
    connect(this, &JsonDispatcher::trigger, this, &JsonDispatcher::onTrigger, Qt::QueuedConnection);

    // 记录信号和槽的对应关系
    this->signals_table.insert(std::make_pair(REQUEST_AI,           [this](const JsonPacket& p) { emit requestAI(p); }));
    this->signals_table.insert(std::make_pair(TEST_REQUEST_AI,      [this](const JsonPacket& p) { emit testRequestAI(p); }));
    this->signals_table.insert(std::make_pair(SHOW_MSG,             [this](const JsonPacket& p) { emit showMsg(p); }));
    this->signals_table.insert(std::make_pair(TEST_SHOW_MSG,        [this](const JsonPacket& p) { emit testShowMsg(p); }));
    this->signals_table.insert(std::make_pair(GET_ACCOUNT_INFO,     [this](const JsonPacket& p) { emit getAccountInfo(p); }));
    this->signals_table.insert(std::make_pair(GET_JSON_TEMPLATE,    [this](const JsonPacket& p) { emit getJsonTemplate(p); }));
    this->signals_table.insert(std::make_pair(GET_PROCESS_INFO,     [this](const JsonPacket& p) { emit getProcessInfo(p); }));
    this->signals_table.insert(std::make_pair(GET_SERVER_INFO,      [this](const JsonPacket& p) { emit getServerInfo(p); }));

    return;
}

JsonDispatcher::~JsonDispatcher() 
{ 
    Stop(); 
}

bool JsonDispatcher::Start(quint16 port)
{
    m_server = new PluginServer();
    connect(m_server, &PluginServer::newRequest, this, &JsonDispatcher::Enqueue, Qt::QueuedConnection);
    connect(this, &JsonDispatcher::inQueueFull, this, &JsonDispatcher::SubmitToSend, Qt::QueuedConnection);

    if (!m_server->StartListen(port))
    {
        emit serverListenFailed();
        return false;
    }
    emit serverListenSuccess();
    m_dispatchThread.start();
    return true;
}

void JsonDispatcher::Stop()
{
    if (m_server)
    {
        m_server->Stop();
        delete m_server;
        m_server = nullptr;
        m_quit = true;
        m_dispatchThread.quit();
        m_dispatchThread.wait();
    }
}

// 主线程通过 QueuedConnection 调进来
void JsonDispatcher::Enqueue(const JsonPacket& pkt)
{
    QMutexLocker l(&m_mtx);
    if (m_inQ.size() > 1000) // 简单背压
    {          
        emit inQueueFull(pkt);
        return;
    }
    m_inQ.enqueue(pkt);
    emit trigger();   // 触发本线程的 onTrigger
}

// 真正工作在子线程
void JsonDispatcher::onTrigger()
{
    forever{
        m_mtx.lock();
        if (m_inQ.isEmpty()) 
        { 
            m_mtx.unlock(); 
            break;
        }
        JsonPacket pkt = m_inQ.dequeue();
        m_mtx.unlock();
        QJsonObject jsonBuf = pkt.json;
        QString type;
        // 获取消息类型
        if (jsonBuf.contains("type") == true)
        {
            type = jsonBuf["type"].toString();
        }
        else 
        {
            continue;
        }
        // 根据消息类型进行处理
        auto it = signals_table.find(type);
        if (it != signals_table.end()) // 执行消息
        {
            it->second(pkt);
        }
        else
        {
            continue;
        }
        // 打印调试信息
        emit packetInfo(pkt);
        emit queueSize(m_inQ.size());
    }
}

void JsonDispatcher::SubmitToSend(const JsonPacket& pkt)
{
    if (m_server) 
    {
        m_server->SubmitToSend(pkt);
    }
}