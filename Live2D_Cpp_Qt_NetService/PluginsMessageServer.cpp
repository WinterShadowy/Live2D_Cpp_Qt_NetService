#include "PluginsMessageServer.h"
#include <QHostAddress>
#include <QDebug>

// ----------- PluginServer -----------
PluginServer::PluginServer(QObject* parent) 
    : QTcpServer(parent)
{ 
    m_sender = new SenderThread(this);
    m_sender->start();
}

PluginServer::~PluginServer()
{
    Stop();
}

bool PluginServer::StartListen(quint16 port)
{
    if (!listen(QHostAddress::Any, port))
    {
        return false;
    }
    return true;
}

void PluginServer::Stop()
{
    close();  // 不再接受新连接
    if(m_sender)
    {
        delete m_sender;
        m_sender = nullptr;
    }
}

void PluginServer::SubmitToSend(const JsonPacket& pkt)
{
    m_sender->Enqueue(pkt);
    return;
}

void PluginServer::incomingConnection(qintptr handle)
{
    auto* client = new QTcpSocket(this);
    if (!client->setSocketDescriptor(handle)) 
    {
        client->deleteLater();
        return;
    }

    // 统一长度头协议
    connect(client, &QTcpSocket::readyRead, [this, client]() {
        while (true) 
        {
            // 先收 4 字节头
            if (client->bytesAvailable() < 4)
                return;
            char head[4];
            if (client->peek(head, 4) != 4)
                return;
            quint32 expect = qFromBigEndian<quint32>(*reinterpret_cast<quint32*>(head));
            if (expect == 0) 
            { // 非法长度
                client->close();
                return;
            }
            // 再收 body
            if (client->bytesAvailable() < 4 + expect)
                return;
            client->read(4); // 把头消耗掉
            QByteArray body = client->read(expect);
            QJsonDocument doc = QJsonDocument::fromJson(body);
            if (doc.isObject()) 
            {
                JsonPacket pkt;
                pkt.replyId = m_idMaker.fetchAndAddRelaxed(1);
                pkt.json = doc.object();
                pkt.sender = client;
                emit newRequest(pkt);
            }
        }
        });

    connect(client, &QTcpSocket::disconnected, [this, client]() {
        m_sender->RemoveSocket(client);
        client->deleteLater();
        });

    m_sender->InsertSocket(client);
}
// ----------- SenderThread -----------

SenderThread::SenderThread(QObject* parent) :
	QThread(parent)
{
}

SenderThread::~SenderThread()
{
    Stop();
    wait();
}
void SenderThread::Enqueue(const JsonPacket& p)
{
    QMutexLocker l(&m_sendMtx);
    m_sendQ.enqueue(p);
    m_sendWait.wakeOne();
}

void SenderThread::RemoveSocket(QTcpSocket* s)
{
    m_alive.remove(s);
}

void SenderThread::Stop()
{
    m_quit = true;
    m_sendWait.wakeOne();  // 唤醒等待
    quit();
}

void SenderThread::InsertSocket(QTcpSocket* client)
{
	QMutexLocker l(&m_sendMtx);
	m_alive.insert(client);
}

void SenderThread::run()
{
    forever
    {
        JsonPacket pkt;
        {
            QMutexLocker l(&m_sendMtx);
            while (!m_quit && m_sendQ.isEmpty())
                m_sendWait.wait(&m_sendMtx);
            if (m_quit) break;
            pkt = m_sendQ.dequeue();
        }
        // 双重检查：指针非空 & 仍在存活表
        if (!pkt.sender || !m_alive.contains(pkt.sender))
            continue;   // 跳过已销毁的 socket

        QByteArray body = QJsonDocument(pkt.json).toJson(QJsonDocument::Compact);
        QByteArray head;
        head.resize(4);
        quint32 netLen = qToBigEndian<quint32>(body.size());
        memcpy(head.data(), &netLen, 4);

        pkt.sender->write(head);
        pkt.sender->write(body);
        pkt.sender->flush();
    }
}